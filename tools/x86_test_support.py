"""Emulate the actual x86 stubs emitted by tools/test_hfr.c. Requires unicorn.
Usage: python tools/test_th12_stubs.py build/tests/th12.exe   (one module per game)
The .game/.stubs/.json files are local test artifacts, never release contents.
"""
import json
import struct
import sys
from pathlib import Path
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

prefix=sys.argv[1]
meta=json.loads(Path(prefix+'.json').read_text())
u=Uc(UC_ARCH_X86,UC_MODE_32)
mapped=set()
def map_region(address,size):
    for page in range(address&~4095,(address+size+4095)&~4095,4096):
        if page not in mapped:
            u.mem_map(page,4096);mapped.add(page)
def wi(address,value):u.mem_write(address,struct.pack('<I',value&0xffffffff))
def ri(address):return struct.unpack('<I',u.mem_read(address,4))[0]
def wf(address,value):u.mem_write(address,struct.pack('<f',value))
def rf(address):return struct.unpack('<f',u.mem_read(address,4))[0]
for name,base in (('game',0x400000),('stubs',meta['stub_base'])):
    data=Path(prefix+'.'+name).read_bytes();map_region(base,len(data));u.mem_write(base,data)
for name,address in meta.items():   # the runtime's variables the stubs use (the scratch is 32 bytes)
    if name!='stub_base' and isinstance(address,int):map_region(address,32)
ARENA=0x20000000;STACK=ARENA+0xf0000;BOOT=ARENA+0xe0000
map_region(ARENA,0x100000)
regs=[UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_EBP]
def reset(major=0):
    u.mem_write(ARENA,bytes(0x10000));u.reg_write(UC_X86_REG_ESP,STACK)
    for i,reg in enumerate(regs):u.reg_write(reg,ARENA+0x1000+i*0x100)
    u.reg_write(UC_X86_REG_EFLAGS,0x247)
    wi(meta['major'],major);wf(meta['factor'],0.25);wf(meta['logical'],1)
    wf(meta['residual'],0);wf(meta['residual']+4,0)
    u.mem_write(BOOT,b'\xdb\xe3');u.emu_start(BOOT,BOOT+2)
def fpush(value):
    wf(BOOT+64,value);u.mem_write(BOOT,b'\xd9\x05'+struct.pack('<I',BOOT+64))
    u.emu_start(BOOT,BOOT+6)
ends=set()
def on_code(uc,address,size,unused):
    if address in ends:uc.emu_stop()
u.hook_add(UC_HOOK_CODE,on_code)
def run(start,*stop):
    global ends
    ends=set(stop);u.emu_start(start,0,count=2000)
    pc=u.reg_read(UC_X86_REG_EIP)
    assert pc in ends,f'Unexpected endpoint {pc:x}, wanted {[hex(x) for x in ends]}'
    return pc


def check_player_dispatch(start, table, tail):
    cases = [ri(table + state * 4) for state in range(5)]
    for major in (0, 1):
        for state, entry in enumerate(cases):
            reset(major)
            u.reg_write(UC_X86_REG_EAX, state)
            registers = [u.reg_read(reg) for reg in regs]
            flags = u.reg_read(UC_X86_REG_EFLAGS)
            assert run(start, *cases, tail) == (entry if major or state == 1 else tail)
            assert [u.reg_read(reg) for reg in regs] == registers
            assert u.reg_read(UC_X86_REG_ESP) == STACK
            assert u.reg_read(UC_X86_REG_EFLAGS) == flags
    print('PASS: player state dispatch on boundary and minor ticks')


def check_player_death_timer(tick, timer_end, reg, state_off, cur_off, compare, effect, skip):
    speed = ARENA + 0x800
    for state in (0, 1, 3, 4):
        for major in (0, 1):
            reset(major)
            player = u.reg_read(reg)
            wi(player + state_off, state)
            wi(player + cur_off + 8, speed)
            wf(speed, 0.25)
            run(tick, timer_end)
            assert rf(player + cur_off + 4) == (float(major) if state == 3 else 0.25)

    for rate, logical in ((60, 1), (144, 1), (160, 1), (160, 0.5), (360, 1)):
        reset()
        player = u.reg_read(reg)
        wi(player + state_off, 2)
        wi(player + cur_off + 8, speed)
        wi(meta['player_timer_prev_frame'], 0)
        wf(meta['logical'], logical)
        # Start on frame 2, where a sub-stepped timer would skip frame three at 144 Hz
        # and present it twice at 160 Hz. Sample the death script before each boundary tick.
        starts = [i * 60 * 256 // rate for i in range(rate + 1)]
        expected = 0.0
        pulses = []
        for i, start in enumerate(starts[:-1]):
            if start < 2 * 256:
                continue
            major = start // 256 != starts[i - 1] // 256
            wi(meta['major'], int(major))
            if major and run(compare, effect, skip) == effect:
                pulses.append(expected)
            wf(speed, logical * (starts[i + 1] - start) / 256)
            u.emu_start(BOOT, BOOT + 2)  # reinitialise the FPU before running this part of the tail
            run(tick, timer_end)
            if major:
                expected += logical
            assert rf(player + cur_off + 4) == expected
            assert ri(player + cur_off) == int(expected)
            if expected == 5:
                break
        assert expected == 5 and pulses == [3], (rate, logical, pulses)
    print('PASS: death and stage-clear timers and one frame-three effect at 60/144/160/360 Hz')
