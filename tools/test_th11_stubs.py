"""TH11 adapter machine-code regression tests. Requires Unicorn."""
from x86_test_support import *
import math

check_player_dispatch(0x43108e, 0x431ba4, 0x43155b)

# C6 / S6: TH11 gates player.state_timer (+0x944/+0x948/+0x94c) on frame boundaries across ALL states (0..4).
speed_cell = ARENA + 0x800
for state in range(5):
    for major in (0, 1):
        reset(major)
        player = u.reg_read(UC_X86_REG_ESI)
        wi(player + 0x928, state)
        wi(player + 0x944, 10)
        wi(player + 0x948, 11)
        wf(player + 0x94c, 11.0)
        wi(player + 0x950, speed_cell)
        wf(speed_cell, 0.25)
        wi(meta['player_timer_prev_frame'], 99)
        run(0x4319bf, 0x431a2f)
        if major:
            assert ri(player + 0x944) == 11 and ri(player + 0x948) == 12
            assert rf(player + 0x94c) == 12.0 and ri(meta['player_timer_prev_frame']) == 11
        else:
            assert ri(player + 0x944) == 10 and ri(player + 0x948) == 11
            assert rf(player + 0x94c) == 11.0 and ri(meta['player_timer_prev_frame']) == 99

for rate in (60, 100, 144, 160, 170, 240, 360):
    reset()
    player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x928, 4)
    wi(player + 0x944, 0xffffffff)
    wi(player + 0x948, 0)
    wf(player + 0x94c, 0.0)
    wi(player + 0x950, speed_cell)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    window_frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        wf(speed_cell, (starts[i + 1] - start) / 256.0)
        if major and ri(player + 0x948) < 8:
            window_frames += 1
        u.emu_start(BOOT, BOOT + 2)
        run(0x4319bf, 0x431a2f)
        if ri(player + 0x948) >= 8 and major:
            break
    assert window_frames == 8 and ri(player + 0x948) == 8, (rate, window_frames)

for rate, logical in ((60, 1), (144, 1), (160, 1), (160, 0.5), (360, 1)):
    reset()
    player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x928, 2)
    wi(player + 0x950, speed_cell)
    wi(meta['player_timer_prev_frame'], 0)
    wf(meta['logical'], logical)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    expected = 0.0
    pulses = []
    for i, start in enumerate(starts[:-1]):
        if start < 2 * 256:
            continue
        major = start // 256 != starts[i - 1] // 256
        wi(meta['major'], int(major))
        if major and run(0x4312c6, 0x4312d3, 0x4313e6) == 0x4312d3:
            pulses.append(expected)
        wf(speed_cell, logical * (starts[i + 1] - start) / 256)
        u.emu_start(BOOT, BOOT + 2)
        run(0x4319bf, 0x431a2f)
        if major:
            expected += logical
        assert rf(player + 0x94c) == expected and ri(player + 0x948) == int(expected)
        if expected == 5:
            break
    assert expected == 5 and pulses == [3], (rate, logical, pulses)
print('PASS: TH11 all-state boundary timer, 8-frame deathbomb (60..360 Hz), and single frame-3 drop')

# Both branches of every ordinary gate, with stack/register/flag preservation
# checked on the skipped path. Execute only the displaced prefix on the other.
gates=[
 (0x408a4b,5,0x408c5f,UC_X86_REG_EBX,-1),
 (0x408cbc,5,0x408cd8,UC_X86_REG_EBX,0x464),
 (0x402bc5,10,0x40311b,UC_X86_REG_EBX,-1),
 (0x403121,6,0x403127,UC_X86_REG_EBX,-1),
 (0x425de0,6,0x425df1,UC_X86_REG_EBP,0x14),
 (0x426097,9,0x4260f6,UC_X86_REG_EBP,0x28),
 (0x427580,9,0x4275ec,UC_X86_REG_ESI,0x14),
 (0x4316c8,6,0x431704,UC_X86_REG_ESI,-1),
 (0x43065f,6,0x430665,UC_X86_REG_EBP,-1),
 (0x43078f,6,0x4307ab,UC_X86_REG_EBP,-1),
 (0x430b48,6,0x430b4e,UC_X86_REG_EBP,-1),
 (0x430b4e,6,0x430d91,UC_X86_REG_EBP,-1),
]
for start,n,skip,reg,timer in gates:
    for changed in (0,1):
        reset(changed)
        if timer>=0:
            obj=u.reg_read(reg);wi(obj+timer,5);wi(obj+timer+4,5+changed)
        before=[u.reg_read(r) for r in regs];flags=u.reg_read(UC_X86_REG_EFLAGS)
        pc=run(start,start+n,skip)
        assert pc==(start+n if changed else skip)
        assert u.reg_read(UC_X86_REG_ESP)==STACK
        if not changed:
            assert before==[u.reg_read(r) for r in regs]
            assert flags==u.reg_read(UC_X86_REG_EFLAGS)
# 0x431ab6 requires both boundary tick AND prev != cur.
for major, prev, cur, want in ((0, 59, 60, 0x431af7), (1, 60, 60, 0x431af7), (1, 59, 60, 0x431abc)):
    reset(major); obj=u.reg_read(UC_X86_REG_ESI); wi(obj+0x944, prev); wi(obj+0x948, cur)
    assert run(0x431ab6, 0x431abc, 0x431af7) == want
print(f'PASS: {2 * len(gates) + 3} guard paths, including preserved flags/registers/stack')

for start,n,reg,timer in ((0x408070,7,UC_X86_REG_ECX,0x5c),(0x452420,9,UC_X86_REG_ECX,0x5c)):
    for changed in (0,1):
        reset();obj=u.reg_read(reg);wi(obj+timer,5);wi(obj+timer+4,5+changed)
        wi(STACK,BOOT+128)
        pc=run(start,start+n,BOOT+128)
        assert pc==(start+n if changed else BOOT+128)
        if not changed:
            assert u.reg_read(UC_X86_REG_EAX)==0 and u.reg_read(UC_X86_REG_ESP)==STACK+4
for start,n in ((0x434e30,6),(0x4352a0,6)):
    for major,changed in ((0,1),(1,0),(1,1)):
        reset(major);obj=u.reg_read(UC_X86_REG_EDX);wi(obj,5);wi(obj+4,5+changed)
        wi(STACK,BOOT+128)
        want_run = bool(major and changed)
        pc=run(start,start+n,BOOT+128)
        assert pc==(start+n if want_run else BOOT+128)
        if not want_run:
            assert u.reg_read(UC_X86_REG_EAX)==0 and u.reg_read(UC_X86_REG_ESP)==STACK+4
print('PASS: mesh and shot callbacks gate correctly on boundary + integer timer')

# State-5 items: preserve all five pending x87 pops and signed expiry branch.
for major,count,target in ((0,0,0x423ec3),(1,0,0x4235c6),(1,2,0x423ec3)):
    reset(major);obj=u.reg_read(UC_X86_REG_EDI);wi(obj+0x474,count)
    for i in range(5):fpush(i+1)
    pc=run(0x4235af,0x423ec3,0x4235c6)
    assert pc==target and ri(obj+0x474)==(count-major)&0xffffffff
    assert u.reg_read(UC_X86_REG_FPTAG)==0xffff
print('PASS: item countdown expires once, with a balanced x87 stack')

reset();wi(STACK+0x2c,640);wi(STACK+0x10,-320)
run(0x43066e,0x4306ce)
assert ri(STACK+0x2c)==1280 and ri(STACK+0x10)==(-640)&0xffffffff
assert u.reg_read(UC_X86_REG_ESP)==STACK
print('PASS: Reimu C speed bonus applies on minor ticks without spawning extra particles')

reset();obj=u.reg_read(UC_X86_REG_EBX)
for i,value in enumerate((10,20,30,4,-8,12)):wf(obj+i*4,value)
run(0x45959c,0x4595b7)
assert [rf(obj+i*4) for i in range(3)]==[11,18,33]
assert u.reg_read(UC_X86_REG_FPTAG)==0xffff
for start,stop,reg in ((0x4315a5,0x4315ac,UC_X86_REG_EDI),(0x434562,0x434569,UC_X86_REG_ESI)):
    reset();obj=u.reg_read(reg);wf(obj+0x18,4);wf(obj+0x14,3)
    run(start,stop)
    # Execute displaced value's following store to inspect the x87 result.
    run(stop,stop+3);assert rf(obj+0x14)==4
    assert u.reg_read(UC_X86_REG_ESP)==STACK-4
for start,reg in ((0x4315af,UC_X86_REG_EDI),(0x43456c,UC_X86_REG_ESI)):
    reset();obj=u.reg_read(reg);wf(obj+0xc,4);wf(obj+0x10,3)
    run(start,start+6)
    u.mem_write(BOOT,b'\xd9\x1d'+struct.pack('<I',BOOT+64));ends=set();u.emu_start(BOOT,BOOT+6)
    assert rf(BOOT+64)==4
print('PASS: Cartesian motion, acceleration and angular increments scale by the sub-step')

# Exercise the actual game's ftol as well as our remainder-carry stub.
for sse in (0,1):
    for value in (3.75,-3.75,0.25,-0.25):
        reset();wi(0x4c9ccc,sse)
        total=0
        for _ in range(4):
            fpush(value);run(0x430722,0x430727)
            result=u.reg_read(UC_X86_REG_EAX);total+=result if result<2**31 else result-2**32
            assert u.reg_read(UC_X86_REG_ESP)==STACK
            assert u.reg_read(UC_X86_REG_FPTAG)==0xffff
        assert total==int(value*4),(sse,value,total)
        reset();wf(meta['factor'],1);wf(meta['residual'],0.75);wi(0x4c9ccc,sse)
        fpush(value);run(0x430722,0x430727)
        assert u.reg_read(UC_X86_REG_EAX)==int(value)&0xffffffff
print('PASS: positive/negative fixed-point residuals, SSE/x87 ftol paths, and stock truncation')

# Constant timer offsets (D1 ex_wrap_x/y and ANM wait) must not be scaled by dt; uses ret 4.
for call_site, delta in ((0x40aac0, -1.0), (0x40ab4e, -1.0), (0x4355cd, -14.0)):
    reset();obj=u.reg_read(UC_X86_REG_ESI);wi(obj+4,17);wf(obj+8,17.25)
    wf(STACK,delta);run(call_site,call_site+5)
    assert rf(obj+8)==17.25+delta and ri(obj+4)==int(17.25+delta) and ri(obj)==17
    assert u.reg_read(UC_X86_REG_ESP)==STACK+4
print('PASS: D1 ex_wrap_x/y and ANM constant Timer::add subtraction and stack cleanup')

# S6: Enemy hit-test guard (0x434814) remains native and respects 0.5x ECL slow-motion.
assert bytes(u.mem_read(0x434814, 6)) == b'\x3b\x87\x44\x09\x00\x00', '0x434814 must remain native'
for logical, want_hits in ((1.0, 8), (0.5, 4)):
    reset(); player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x928, 1); wi(player + 0x944, 0xffffffff); wi(player + 0x948, 0); wf(player + 0x94c, 0.0)
    wi(player + 0x950, speed_cell); wf(speed_cell, 0.25 * logical); wf(meta['logical'], logical)
    hits = 0
    for tick in range(8 * 4):
        major = int(tick % 4 == 0); wi(meta['major'], major)
        u.reg_write(UC_X86_REG_ESI, player); u.emu_start(BOOT, BOOT + 2)
        run(0x4319bf, 0x431a2f)
        if major:
            u.reg_write(UC_X86_REG_EDI, player)
            u.reg_write(UC_X86_REG_EAX, ri(player + 0x948))
            if run(0x434814, 0x434827, 0x43481c) == 0x434827:
                hits += 1
    assert hits == want_hits, (logical, hits, want_hits)
print('PASS: S6 TH11 native enemy hit-test guard works at 240 Hz and 0.5x ECL slow-motion')

# C9: Invuln blink (0x4316c8) evaluates on boundary ticks and holds [esi+0x418] on minor ticks.
reset(1); player = u.reg_read(UC_X86_REG_ESI)
wi(player + 0x944, 2); wi(player + 0x948, 3); wi(player + 0x418, 0); wi(player + 0x38c, 0)
run(0x4316c8, 0x431704)
assert (ri(player + 0x418) & 0x8000) != 0 and ri(player + 0x38c) == 0xff0000ff
wi(meta['major'], 0); wi(player + 0x944, 3); wi(player + 0x948, 4)
run(0x4316c8, 0x431704)
assert (ri(player + 0x418) & 0x8000) != 0
wi(meta['major'], 1); run(0x4316c8, 0x431704)
assert (ri(player + 0x418) & 0x8000) == 0
print('PASS: C9 TH11 invuln blink holds tint flag across minor ticks')

# S2: Shot timer (0x434724) ticks on boundary ticks only, restoring exact modulo-4 laser DPS (0x433d60).
mod4_entry = BOOT + 0x600
u.mem_write(mod4_entry, b'\x6a\x04\xe8' + struct.pack('<i', 0x433d60 - (mod4_entry + 7)))
for rate, logical, want_hits in ((60, 1.0, 4), (144, 1.0, 4), (240, 1.0, 4), (360, 1.0, 4), (240, 0.5, 2)):
    reset(); shot = ARENA + 0x3000
    wi(shot + 0x00, 0xffffffff); wi(shot + 0x04, 0); wf(shot + 0x08, 0.0); wi(shot + 0x0c, speed_cell)
    wf(meta['logical'], logical)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    hits = frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major)); wf(speed_cell, logical * (starts[i + 1] - start) / 256.0)
        u.reg_write(UC_X86_REG_ESP, STACK); wi(STACK + 0x14, shot); u.reg_write(UC_X86_REG_ESI, shot + 0x20)
        u.emu_start(BOOT, BOOT + 2)
        run(0x434724, 0x43479d)
        assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
        if major:
            u.reg_write(UC_X86_REG_ECX, shot); u.reg_write(UC_X86_REG_ESP, STACK)
            run(mod4_entry, mod4_entry + 7)
            assert u.reg_read(UC_X86_REG_ESP) == STACK
            if u.reg_read(UC_X86_REG_EAX) != 0:
                hits += 1
            frames += 1
            if frames == 16:
                break
    assert frames == 16 and hits == want_hits, (rate, logical, frames, hits)
print('PASS: S2 TH11 shot timer boundary tick restores exact modulo-4 laser DPS at 60..360 Hz')

# S4: Dmgvol countdown (0x4315e4) keeps 1-frame and 13-frame lifetimes exact at 60/240/360 Hz.
for rate in (60, 240, 360):
    sub = rate // 60
    for dur in (1, 13):
        reset(); vol = ARENA + 0x3400
        wi(vol + 0x28, dur + 1); wi(vol + 0x2c, dur); wf(vol + 0x30, float(dur))
        wi(vol + 0x34, speed_cell); wf(speed_cell, 1.0 / sub); wi(vol + 0x4c, 1)
        alive_boundaries = 0
        for tick in range((dur + 2) * sub):
            major = int(tick % sub == 0); wi(meta['major'], major)
            u.reg_write(UC_X86_REG_EDI, vol); u.emu_start(BOOT, BOOT + 2)
            run(0x4315e4, 0x431641)
            # Native dmgvol loop invariant leaves 1.0 on st(0) at 0x431641 on both branches.
            u.mem_write(BOOT + 0x700, b'\xd9\x1d' + struct.pack('<I', BOOT + 64))
            ends = set(); u.emu_start(BOOT + 0x700, BOOT + 0x706)
            assert rf(BOOT + 64) == 1.0 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
            if ri(vol + 0x4c) & 1:
                if major: alive_boundaries += 1
            else:
                assert major and alive_boundaries == dur - 1, (rate, dur, tick, alive_boundaries)
                break
        assert (ri(vol + 0x4c) & 1) == 0 and alive_boundaries == dur - 1
print('PASS: S4 TH11 dmgvol 1-frame and 13-frame lifetimes exact at 60/240/360 Hz')

# S5: Firing driver (0x431b15) skips minor ticks and runs exact 15-frame cycle (0..14), restoring [0x4a7948].
assert bytes(u.mem_read(0x4343fc, 5)) == b'\xe8\x0f\x4e\x02\x00', '0x4343fc must remain native'
orig_4342f0 = bytes(u.mem_read(0x4342f0, 4))
fired = []
def on_fire11(uc, address, size, unused):
    fired.append(u.reg_read(UC_X86_REG_EBX))
fh = u.hook_add(UC_HOOK_CODE, on_fire11, begin=0x4342f0, end=0x4342f0)
try:
    u.mem_write(0x4342f0, b'\x31\xc0\xc3\x90'); u.ctl_remove_cache(0x4342f0, 0x4342f4)
    reset(); player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x928, 1); wi(player + 0x920, 0)
    wi(player + 0x930, 0xfffffffe); wi(player + 0x934, 0xffffffff); wf(player + 0x938, -1.0)
    wi(player + 0x93c, 0x4a7948); wi(player + 0x940, 1)
    wi(0x4c93c0, 1); wf(0x4a7948, 0.25); wf(meta['logical'], 1.0)
    for tick in range(30 * 4):
        wi(meta['major'], int(tick % 4 == 0))
        u.reg_write(UC_X86_REG_ESP, STACK); u.reg_write(UC_X86_REG_ESI, player)
        u.emu_start(BOOT, BOOT + 2)
        run(0x431b13, 0x431b1a)
        assert u.reg_read(UC_X86_REG_ESP) == STACK and rf(0x4a7948) == 0.25
    assert fired == list(range(15)) * 2, fired
finally:
    u.hook_del(fh); u.mem_write(0x4342f0, orig_4342f0); u.ctl_remove_cache(0x4342f0, 0x4342f4)
print('PASS: S5 TH11 fire_bullets runs exact 15-frame cycle (0..14) on boundaries and restores [0x4a7948]')

# D2B: ex_moveto (0x40ad49) divides vel.xyz by g_factor when sub-stepped, no-op at 1.0.
for factor, want in ((0.25, [8.0, -16.0, 24.0]), (1.0, [2.0, -4.0, 6.0])):
    reset(); wf(meta['factor'], factor); b = u.reg_read(UC_X86_REG_ESI)
    wf(b + 0x448, 2.0); wf(b + 0x44c, -4.0); wf(b + 0x450, 6.0)
    run(0x40ad49, 0x40ad4f)
    assert [rf(b + 0x448 + i * 4) for i in range(3)] == want
print('PASS: D2B TH11 ex_moveto divides velocity by g_factor')

# D2C: Interp3::step (0x4052dd) scales mode 7 and mode 0x11 by g_factor; other modes fall through.
for mode in (7, 0x11, 8):
    reset(); wf(meta['factor'], 0.25)
    interp = u.reg_read(UC_X86_REG_EDI); out = u.reg_read(UC_X86_REG_EBX)
    for i in range(3):
        wf(interp + i * 4, 10.0 + i)
        wf(interp + 0x0c + i * 4, 4.0)
        wf(interp + 0x24 + i * 4, 8.0)
    u.reg_write(UC_X86_REG_EAX, mode)
    pc = run(0x4052dd, 0x4053c9, 0x4053ce)
    if mode == 8:
        assert pc == 0x4053ce and u.reg_read(UC_X86_REG_EAX) == 8
    elif mode == 7:
        assert pc == 0x4053c9 and u.reg_read(UC_X86_REG_EAX) == out
        assert [rf(out + i * 4) for i in range(3)] == [11.0, 12.0, 13.0]
        assert [rf(interp + i * 4) for i in range(3)] == [11.0, 12.0, 13.0]
    else:
        assert pc == 0x4053c9 and u.reg_read(UC_X86_REG_EAX) == out
        assert [rf(out + i * 4) for i in range(3)] == [12.0, 13.0, 14.0]
        assert [rf(interp + 0x24 + i * 4) for i in range(3)] == [9.0, 9.0, 9.0]
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: D2C TH11 Interp3::step modes 7 and 0x11 scale by g_factor')

# D5: Timer::add (0x459265) ceils negative countdowns, absorbs +0.0005f drift, truncates positive adds.
tadd = BOOT + 0x680
for delta_bits, start_f, speed_v, want_int in (
    (0x3f800000, 0.0, 0.25, 0),
    (0xbf800000, 0.2505, 0.25, 0),
    (0xbf800000, 1.0, 0.25, 1),
    (0xbf800000, 1.25, 0.25, 1),         # exact 1.0f -> ceil(1.0 - 0.001) = 1 (not 2!)
    (0xbf800000, 1.0, 1.0, 0),
):
    reset(); t = ARENA + 0x3e00
    wi(t + 0, 0); wi(t + 4, int(start_f)); wf(t + 8, start_f); wi(t + 12, speed_cell)
    wf(speed_cell, speed_v); wf(meta['factor'], speed_v)
    u.mem_write(tadd, b'\x68' + struct.pack('<I', delta_bits) + b'\xe8' + struct.pack('<i', 0x459210 - (tadd + 10)))
    u.ctl_remove_cache(tadd, tadd + 10)
    u.reg_write(UC_X86_REG_ESI, t); u.reg_write(UC_X86_REG_ESP, STACK)
    run(tadd, tadd + 10)
    assert u.reg_read(UC_X86_REG_ESP) == STACK and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
    assert ri(t + 4) == want_int, (hex(delta_bits), start_f, speed_v, ri(t + 4), want_int)
print('PASS: D5 TH11 Timer::add countdown ceil, drift absorption, and positive truncation')

# D11: LaserManager deferred-deletion counter (0x424c2c) increments on boundary ticks only.
for major, want in ((0, 1), (1, 2)):
    reset(major); laser = u.reg_read(UC_X86_REG_ESI)
    u.mem_write(laser + 0x68, b'\x01'); u.reg_write(UC_X86_REG_EAX, 1)
    run(0x424c2c, 0x424c31)
    assert u.mem_read(laser + 0x68, 1)[0] == want and (u.reg_read(UC_X86_REG_EAX) & 0xff) == want
print('PASS: D11 TH11 LaserManager deferred-deletion counter gated to frame boundaries')

# W1 Option B: Native F10 size-cycle guard (0x42908a -> skip 0x4290b2, body 0x429096).
for key, ext, wflags, pressed, want_pc in (
    (0x79, 0, 0x04, 0x800000, 0x4290b2),  # F10 + windowed mode 1 -> suppress native
    (0x79, 0, 0x08, 0x800000, 0x4290b2),  # F10 + windowed mode 2 -> suppress native
    (0x79, 0, 0x0c, 0x800000, 0x4290b2),  # F10 + windowed mode 3 -> suppress native
    (0x79, 0, 0x00, 0x800000, 0x429096),  # F10 + mode 0 fullscreen -> keep native exit
    (0x79, 1, 0x04, 0x800000, 0x429096),  # external renderer -> keep native
    (0x78, 0, 0x04, 0x800000, 0x429096),  # custom size_cycle_key -> keep native
    (0x78, 0, 0x04, 0x000000, 0x4290b2),  # custom key, F10 not pressed -> skip
):
    reset(1)
    wi(meta['size_cycle_key'], key); wi(meta['external'], ext)
    wi(0x4c3dc0, wflags); wi(0x4c92b4, pressed)
    saved = [u.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)]
    assert run(0x42908a, 0x429096, 0x4290b2) == want_pc, (key, ext, wflags, pressed)
    assert [u.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)] == saved
print('PASS: W1 TH11 native F10 size-cycle guard suppresses windowed F10 and preserves mode-0/external/custom-key')
