"""TH12 adapter machine-code regression tests. Requires Unicorn."""
from x86_test_support import *
import math

check_player_dispatch(0x436bbe, 0x4375e8, 0x436f90)

# C6 / S6: TH12 gates player.state_timer (+0xa30/+0xa34/+0xa38) on frame boundaries across ALL states (0..4).
speed_cell = ARENA + 0x800
for state in range(5):
    for major in (0, 1):
        reset(major)
        player = u.reg_read(UC_X86_REG_EDI)
        wi(player + 0xa28, state)
        wi(player + 0xa30, 10)
        wi(player + 0xa34, 11)
        wf(player + 0xa38, 11.0)
        wi(player + 0xa3c, speed_cell)
        wf(speed_cell, 0.25)
        wi(meta['player_timer_prev_frame'], 99)
        run(0x437405, 0x437475)
        if major:
            assert ri(player + 0xa30) == 11 and ri(player + 0xa34) == 12
            assert rf(player + 0xa38) == 12.0 and ri(meta['player_timer_prev_frame']) == 11
        else:
            assert ri(player + 0xa30) == 10 and ri(player + 0xa34) == 11
            assert rf(player + 0xa38) == 11.0 and ri(meta['player_timer_prev_frame']) == 99

for rate in (60, 100, 144, 160, 170, 240, 360):
    reset()
    player = u.reg_read(UC_X86_REG_EDI)
    wi(player + 0xa28, 4)
    wi(player + 0xa30, 0xffffffff)
    wi(player + 0xa34, 0)
    wf(player + 0xa38, 0.0)
    wi(player + 0xa3c, speed_cell)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    window_frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        wf(speed_cell, (starts[i + 1] - start) / 256.0)
        if major and ri(player + 0xa34) < 8:
            window_frames += 1
        u.emu_start(BOOT, BOOT + 2)
        run(0x437405, 0x437475)
        if ri(player + 0xa34) >= 8 and major:
            break
    assert window_frames == 8 and ri(player + 0xa34) == 8, (rate, window_frames)

for rate, logical in ((60, 1), (144, 1), (160, 1), (160, 0.5), (360, 1)):
    reset()
    player = u.reg_read(UC_X86_REG_EDI)
    wi(player + 0xa28, 2)
    wi(player + 0xa3c, speed_cell)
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
        if major and run(0x436dd9, 0x436de6, 0x436e91) == 0x436de6:
            pulses.append(expected)
        wf(speed_cell, logical * (starts[i + 1] - start) / 256)
        u.emu_start(BOOT, BOOT + 2)
        run(0x437405, 0x437475)
        if major:
            expected += logical
        assert rf(player + 0xa38) == expected and ri(player + 0xa34) == int(expected)
        if expected == 5:
            break
    assert expected == 5 and pulses == [3], (rate, logical, pulses)
print('PASS: TH12 all-state boundary timer, 8-frame deathbomb (60..360 Hz), and single frame-3 drop')

for start,n,skip,reg,prev,cur in (
    (0x409fdb,5,0x409ff7,UC_X86_REG_EBP,0x4e4,0x4e8),
    (0x42979a,6,0x4297ab,UC_X86_REG_EDI,0x14,0x18),
    (0x42c90c,6,0x42c91d,UC_X86_REG_ESI,0x14,0x18),
    (0x42adef,6,0x42ae00,UC_X86_REG_EDI,0x14,0x18),
    (0x429a55,9,0x429a76,UC_X86_REG_EDI,0x28,0x2c),
    (0x42cbf7,9,0x42cc1d,UC_X86_REG_ESI,0x28,0x2c),
    (0x42b068,9,0x42b089,UC_X86_REG_EDI,0x14,0x18),
):
    for changed in (0,1):
        reset();obj=u.reg_read(reg);wi(obj+prev,5);wi(obj+cur,5+changed)
        assert run(start,start+n,skip)==(start+n if changed else skip)
        assert u.reg_read(UC_X86_REG_ESP)==STACK
# 0x4374fc and 0x4368f7 require BOTH boundary tick AND state_timer prev != cur.
for major, changed in ((0, 1), (1, 0), (1, 1)):
    want = bool(major and changed)
    reset(major); obj=u.reg_read(UC_X86_REG_EDI); wi(obj+0xa30,5); wi(obj+0xa34,5+changed)
    assert run(0x4374fc, 0x437502, 0x43753d) == (0x437502 if want else 0x43753d)
    wi(obj+0xc418, 10); run(0x4368f7, 0x4368fd)
    assert ri(obj+0xc418) == 10 + int(want)
for changed in (0,1):
    reset(changed);obj=u.reg_read(UC_X86_REG_EBX);wi(obj+0x35dc,1)
    assert run(0x403145,0x4036dd,0x403155)==(0x403155 if changed else 0x4036dd)
    wi(obj+0x35d8,10);run(0x4036dd,0x4036e8);assert ri(obj+0x35d8)==10+changed
    reset(changed);obj=u.reg_read(UC_X86_REG_EDI);wi(obj+0x9c0,1)
    assert run(0x425c5c,0x425c63,0x426f53)==(0x425c63 if changed else 0x426f53)
    assert ri(obj+0x9c0)==1-changed
    reset();obj=u.reg_read(UC_X86_REG_ECX);wi(obj+0x68,5);wi(obj+0x6c,5+changed);wi(STACK,BOOT+128)
    assert run(0x45dcd0,0x45dcd9,BOOT+128)==(0x45dcd9 if changed else BOOT+128)
print('PASS: TH12 bullet/player/laser/stage/item/mesh gate branches and counters')

reset();obj=u.reg_read(UC_X86_REG_EBX)
for i,value in enumerate((10,20,30,4,-8,12)):wf(obj+i*4,value)
run(0x464dbc,0x464dd7)
assert [rf(obj+i*4) for i in range(3)]==[11,18,33]
assert u.reg_read(UC_X86_REG_FPTAG)==0xffff
for start,reg in ((0x436fe2,UC_X86_REG_ESI),(0x439b72,UC_X86_REG_EDI)):
    reset();obj=u.reg_read(reg);wf(obj+0x18,4);wf(obj+0x14,3)
    run(start,start+10);assert rf(obj+0x14)==4
    assert u.reg_read(UC_X86_REG_ESP)==STACK-4
for start,reg,sp_off in ((0x436fec,UC_X86_REG_ESI,0x1c),(0x439b7c,UC_X86_REG_EDI,0x20)):
    reset();obj=u.reg_read(reg);wf(obj+0x0c,2.0);wf(obj+0x10,1.0)
    run(start,start+10);assert rf(STACK+sp_off)==1.5
    assert u.reg_read(UC_X86_REG_FPTAG)==0xffff
reset();obj=u.reg_read(UC_X86_REG_ESI);dest=ARENA+0x8000
wf(obj-0x20,4);wf(obj-0x18,-8);wf(obj-0x1c,20);wi(STACK+0x10,dest);wf(dest,10)
run(0x437016,0x43702a);assert rf(dest)==11 and rf(obj-0x1c)==18
print('PASS: TH12 motion, shot acceleration and displacement scale correctly')

for sse in (0,1):
    for value in (3.75,-3.75,0.25,-0.25):
        for site in (0x4367ca,0x4367dd):
            reset();wi(0x4d52dc,sse);total=0
            for _ in range(4):
                fpush(value);run(site,site+5);result=u.reg_read(UC_X86_REG_EAX)
                total+=result if result<2**31 else result-2**32
                assert u.reg_read(UC_X86_REG_ESP)==STACK and u.reg_read(UC_X86_REG_FPTAG)==0xffff
            assert total==int(value*4)
            reset();wf(meta['factor'],1);wf(meta['residual'],0.75);wi(0x4d52dc,sse)
            fpush(value);run(site,site+5);assert u.reg_read(UC_X86_REG_EAX)==int(value)&0xffffffff
# D1 ex_wrap_x/y and ANM constant Timer::add subtraction.
for call_site, delta in ((0x40c070, -1.0), (0x40c10e, -1.0), (0x43adbd, -14.0)):
    reset();obj=u.reg_read(UC_X86_REG_ESI);wi(obj+4,17);wf(obj+8,17.25);wf(STACK,delta)
    run(call_site,call_site+5)
    assert rf(obj+8)==17.25+delta and ri(obj+4)==int(17.25+delta) and ri(obj)==17 and u.reg_read(UC_X86_REG_ESP)==STACK+4
print('PASS: TH12 residuals on both axes, native SSE/x87 truncation and D1/ANM constant Timer::add')

# D10: LaserCurve (ESI = laser) shifts its node ring strictly on g_major (not laser timer).
for major in (0,1):
    reset(major);obj=u.reg_read(UC_X86_REG_ESI);ring=ARENA+0x9000
    wi(obj+0xf9c,ring);wi(obj+0x470,3);wi(obj+0x28,5);wi(obj+0x2c,5 + (1 - major))
    for i in range(3):
        for j in range(5):wf(ring+i*20+j*4,float(i*10+j))
    assert run(0x42c925,0x42c965)==0x42c965
    assert u.reg_read(UC_X86_REG_EDX)==ring and u.reg_read(UC_X86_REG_ESP)==STACK
    assert rf(ring+40)==(10.0 if major else 20.0) and rf(ring+20)==(0.0 if major else 10.0) and rf(ring)==0.0
    wf(obj+0x5c,8);wf(obj+0x60,-4);wf(obj+0x64,16);wf(ring,100);wf(ring+4,200);wf(ring+8,300)
    run(0x42c965,0x42c97e)
    assert [rf(ring+i*4) for i in range(3)]==[102,199,304] and u.reg_read(UC_X86_REG_FPTAG)==0xffff
# Player shot behaviours (EDX = shot): skipped unless boundary tick AND shot timer +0/+4 changed.
for start,n in ((0x43a480,6),(0x43a810,8),(0x43aa50,9),(0x43ab60,6)):
    for major,changed in ((0,1),(1,0),(1,1)):
        want_run = bool(major and changed)
        reset(major);obj=u.reg_read(UC_X86_REG_EDX);wi(obj,7);wi(obj+4,7+changed);wi(STACK,BOOT+128)
        u.reg_write(UC_X86_REG_EAX,0x1234)
        assert run(start,start+n,BOOT+128)==(start+n if want_run else BOOT+128)
        if not want_run:assert u.reg_read(UC_X86_REG_EAX)==0 and u.reg_read(UC_X86_REG_ESP)==STACK+4
# The option laser grows by 28 * factor per call.
reset();obj=u.reg_read(UC_X86_REG_ESI);wf(obj+0x6c,100);fpush(100)
run(0x43a750,0x43a759);assert rf(obj+0x6c)==107 and u.reg_read(UC_X86_REG_FPTAG)==0xffff
print('PASS: TH12 D10 curved laser ring/head, shot behaviour gates and option laser growth')

# S6: Enemy hit-test guard (0x439ef2) remains native and respects 0.5x ECL slow-motion.
assert bytes(u.mem_read(0x439ef2, 6)) == b'\x3b\x86\x30\x0a\x00\x00', '0x439ef2 must remain native'
for logical, want_hits in ((1.0, 8), (0.5, 4)):
    reset(); player = u.reg_read(UC_X86_REG_EDI)
    wi(player + 0xa28, 1); wi(player + 0xa30, 0xffffffff); wi(player + 0xa34, 0); wf(player + 0xa38, 0.0)
    wi(player + 0xa3c, speed_cell); wf(speed_cell, 0.25 * logical); wf(meta['logical'], logical)
    hits = 0
    for tick in range(8 * 4):
        major = int(tick % 4 == 0); wi(meta['major'], major)
        u.reg_write(UC_X86_REG_EDI, player); u.emu_start(BOOT, BOOT + 2)
        run(0x437405, 0x437475)
        if major:
            u.reg_write(UC_X86_REG_ESI, player)
            u.reg_write(UC_X86_REG_EAX, ri(player + 0xa34))
            if run(0x439ef2, 0x439f05, 0x439efa) == 0x439f05:
                hits += 1
    assert hits == want_hits, (logical, hits, want_hits)
print('PASS: S6 TH12 native enemy hit-test guard works at 240 Hz and 0.5x ECL slow-motion')

# C9: Invuln blink (0x43710e) evaluates on boundary ticks and holds [edi+0x490] across minor ticks.
reset(1); player = u.reg_read(UC_X86_REG_EDI)
wi(player + 0xa30, 2); wi(player + 0xa34, 3); wi(player + 0x490, 0); wi(player + 0x3d4, 0)
run(0x43710e, 0x43714a)
assert (ri(player + 0x490) & 0x10000) != 0 and ri(player + 0x3d4) == 0xff0000ff
wi(meta['major'], 0); wi(player + 0xa30, 3); wi(player + 0xa34, 4)
run(0x43710e, 0x43714a)
assert (ri(player + 0x490) & 0x10000) != 0
wi(meta['major'], 1); run(0x43710e, 0x43714a)
assert (ri(player + 0x490) & 0x10000) == 0
print('PASS: C9 TH12 invuln blink holds tint flag across minor ticks')

# S2: Shot timer call (0x439d72) skips minor ticks and ticks by g_logical on boundary ticks (0x407700 mod-4).
mod4_entry = BOOT + 0x600
u.mem_write(mod4_entry, b'\x6a\x04\xe8' + struct.pack('<i', 0x407700 - (mod4_entry + 7)))
for rate, logical, want_hits in ((60, 1.0, 4), (144, 1.0, 4), (240, 1.0, 4), (360, 1.0, 4), (240, 0.5, 2)):
    reset(); shot = ARENA + 0x3000
    wi(shot + 0x00, 0xffffffff); wi(shot + 0x04, 0); wf(shot + 0x08, 0.0); wi(shot + 0x0c, speed_cell)
    wf(meta['logical'], logical)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    hits = frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major)); wf(speed_cell, logical * (starts[i + 1] - start) / 256.0)
        u.reg_write(UC_X86_REG_ESP, STACK); u.reg_write(UC_X86_REG_ESI, shot)
        u.emu_start(BOOT, BOOT + 2)
        run(0x439d72, 0x439d77)
        assert ri(shot + 0x0c) == speed_cell and u.reg_read(UC_X86_REG_ESP) == STACK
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
print('PASS: S2 TH12 shot timer boundary wrapper restores exact modulo-4 laser DPS at 60..360 Hz')

# S4: Dmgvol countdown (0x43702a) keeps 1-frame and 13-frame lifetimes exact at 60/240/360 Hz.
for rate in (60, 240, 360):
    sub = rate // 60
    for dur in (1, 13):
        reset(); vol = ARENA + 0x3400
        wi(vol + 0x28, dur + 1); wi(vol + 0x2c, dur); wf(vol + 0x30, float(dur))
        wi(vol + 0x34, speed_cell); wf(speed_cell, 1.0 / sub); wi(vol + 0x4c, 1)
        alive_boundaries = 0
        for tick in range((dur + 2) * sub):
            major = int(tick % sub == 0); wi(meta['major'], major)
            u.reg_write(UC_X86_REG_ESI, vol); u.emu_start(BOOT, BOOT + 2)
            run(0x43702a, 0x437087)
            # Native dmgvol loop invariant leaves 1.0 on st(0) at 0x437087 on both branches.
            u.mem_write(BOOT + 0x700, b'\xd9\x1d' + struct.pack('<I', BOOT + 64))
            ends = set(); u.emu_start(BOOT + 0x700, BOOT + 0x706)
            assert rf(BOOT + 64) == 1.0 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
            if ri(vol + 0x4c) & 1:
                if major: alive_boundaries += 1
            else:
                assert major and alive_boundaries == dur - 1, (rate, dur, tick, alive_boundaries)
                break
        assert (ri(vol + 0x4c) & 1) == 0 and alive_boundaries == dur - 1
print('PASS: S4 TH12 dmgvol 1-frame and 13-frame lifetimes exact at 60/240/360 Hz')

# S5: Firing driver (0x43755a, stdcall 1 arg) skips minor ticks (ret 4) and runs exact 15-frame cycle (0..14).
assert bytes(u.mem_read(0x439ac2, 5)) == b'\xe8\x59\xaf\x02\x00', '0x439ac2 must remain native'
orig_4399d0 = bytes(u.mem_read(0x4399d0, 4))
fired = []
def on_fire12(uc, address, size, unused):
    fired.append(u.reg_read(UC_X86_REG_EDI))
fh = u.hook_add(UC_HOOK_CODE, on_fire12, begin=0x4399d0, end=0x4399d0)
try:
    u.mem_write(0x4399d0, b'\x31\xc0\xc3\x90'); u.ctl_remove_cache(0x4399d0, 0x4399d4)
    reset(); player = ARENA + 0x1000
    wi(player + 0xa28, 1); wi(player + 0xa20, 0)
    wi(player + 0xc420, 0xfffffffe); wi(player + 0xc424, 0xffffffff); wf(player + 0xc428, -1.0)
    wi(player + 0xc42c, 0x4b2ed0); wi(player + 0xc430, 1)
    wi(0x4d49d0, 1); wf(0x4b2ed0, 0.25); wf(meta['logical'], 1.0)
    for tick in range(30 * 4):
        wi(meta['major'], int(tick % 4 == 0))
        u.reg_write(UC_X86_REG_ESP, STACK); u.reg_write(UC_X86_REG_EDI, player)
        u.emu_start(BOOT, BOOT + 2)
        run(0x437559, 0x43755f)
        assert u.reg_read(UC_X86_REG_ESP) == STACK and rf(0x4b2ed0) == 0.25
    assert fired == list(range(15)) * 2, fired
finally:
    u.hook_del(fh); u.mem_write(0x4399d0, orig_4399d0); u.ctl_remove_cache(0x4399d0, 0x4399d4)
print('PASS: S5 TH12 stdcall fire_bullets runs exact 15-frame cycle (0..14), cleans stack & restores [0x4b2ed0]')

# S8: Option callback (0x43694b) and exponential chase (0x436965) gate to g_major, keeping st(0) intact.
for major in (0, 1):
    reset(major); fpush(1.0 / 128.0)
    opt = u.reg_read(UC_X86_REG_ESI); wi(opt + 0x7c, 0x12345678); u.reg_write(UC_X86_REG_EBP, 0)
    assert run(0x43694b, 0x436950, 0x43695c) == (0x436950 if major else 0x43695c)
    assert u.reg_read(UC_X86_REG_FPTAG) != 0xffff  # 1/128.0 still on st(0)
    reset(major); fpush(1.0 / 128.0)
    pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0xc3fc, 30)
    assert run(0x436965, 0x43696b, 0x436a1f) == (0x43696b if major else 0x436a1f)
    assert u.reg_read(UC_X86_REG_FPTAG) != 0xffff
print('PASS: S8 TH12 option callback & exponential chase gated to boundaries with FPU st(0) intact')

# S12: speed_mod reset (0x436f90) always sets esi = edi + 0x8988 and writes 1.0f only on boundary ticks.
for major, want_mod in ((0, 0.5), (1, 1.0)):
    reset(major); pl = u.reg_read(UC_X86_REG_EDI); wf(pl + 0x825c, 0.5)
    run(0x436f90, 0x436f9e)
    assert u.reg_read(UC_X86_REG_ESI) == pl + 0x8988 and rf(pl + 0x825c) == want_mod
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: S12 TH12 speed_mod reset preserves esi always and resets [edi+0x825c] only on boundaries')

# D2B: ex_moveto (0x40c328) divides vel.xyz by g_factor when sub-stepped.
for factor, want in ((0.25, [8.0, -16.0, 24.0]), (1.0, [2.0, -4.0, 6.0])):
    reset(); wf(meta['factor'], factor); b = u.reg_read(UC_X86_REG_ESI)
    wf(b + 0x4c8, 2.0); wf(b + 0x4cc, -4.0); wf(b + 0x4d0, 6.0)
    run(0x40c328, 0x40c32e)
    assert [rf(b + 0x4c8 + i * 4) for i in range(3)] == want
print('PASS: D2B TH12 ex_moveto divides velocity by g_factor')

# D2C: Interp3::step (0x40599d) scales mode 7 and mode 0x11 by g_factor; other modes fall through.
for mode in (7, 0x11, 8):
    reset(); wf(meta['factor'], 0.25)
    interp = u.reg_read(UC_X86_REG_EDI); out = u.reg_read(UC_X86_REG_EBX)
    for i in range(3):
        wf(interp + i * 4, 10.0 + i); wf(interp + 0x0c + i * 4, 4.0); wf(interp + 0x24 + i * 4, 8.0)
    u.reg_write(UC_X86_REG_EAX, mode)
    pc = run(0x40599d, 0x405a89, 0x405a8e)
    if mode == 8:
        assert pc == 0x405a8e and u.reg_read(UC_X86_REG_EAX) == 8
    elif mode == 7:
        assert pc == 0x405a89 and u.reg_read(UC_X86_REG_EAX) == out
        assert [rf(out + i * 4) for i in range(3)] == [11.0, 12.0, 13.0]
    else:
        assert pc == 0x405a89 and u.reg_read(UC_X86_REG_EAX) == out
        assert [rf(out + i * 4) for i in range(3)] == [12.0, 13.0, 14.0]
        assert [rf(interp + 0x24 + i * 4) for i in range(3)] == [9.0, 9.0, 9.0]
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: D2C TH12 Interp3::step modes 7 and 0x11 scale by g_factor')

# D5: Timer::add (0x464a75) + 3 inlined Laser countdown ftols (0x42978f, 0x42c901, 0x42caef).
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
    u.mem_write(tadd, b'\x68' + struct.pack('<I', delta_bits) + b'\xe8' + struct.pack('<i', 0x464a20 - (tadd + 10)))
    u.ctl_remove_cache(tadd, tadd + 10)
    u.reg_write(UC_X86_REG_ESI, t); u.reg_write(UC_X86_REG_ESP, STACK)
    run(tadd, tadd + 10)
    assert u.reg_read(UC_X86_REG_ESP) == STACK and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
    assert ri(t + 4) == want_int
for site in (0x42978f, 0x42c901, 0x42caef):
    for factor, val, want in ((0.25, 0.75, 1), (0.25, 1.0, 1), (0.25, 0.0005, 0), (1.0, 0.75, 0)):
        reset(); wf(meta['factor'], factor); fpush(val)
        run(site, site + 5)
        assert u.reg_read(UC_X86_REG_EAX) == want and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: D5 TH12 Timer::add and 3 Laser countdown ftols ceil cleanly at HFR')

# D6 (0x409c8e), D7 (0x409dcf), D11 (0x42828c).
for major, want_pc in ((0, 0x409f6e), (1, 0x409c93)):
    reset(major); assert run(0x409c8e, 0x409c93, 0x409f6e) == want_pc
for changed, init_val, want_val in ((0, 5, 5), (1, 5, 4), (1, 0, 0)):
    reset(); b = u.reg_read(UC_X86_REG_EBP); wi(b + 0x4e4, 7); wi(b + 0x4e8, 7 + changed); wi(b + 4, init_val)
    run(0x409dcf, 0x409dda); assert ri(b + 4) == want_val
for major, want in ((0, 1), (1, 2)):
    reset(major); laser = u.reg_read(UC_X86_REG_ESI)
    u.mem_write(laser + 0x7c, b'\x01'); u.reg_write(UC_X86_REG_EAX, 1)
    run(0x42828c, 0x428291)
    assert u.mem_read(laser + 0x7c, 1)[0] == want and (u.reg_read(UC_X86_REG_EAX) & 0xff) == want
print('PASS: D6 bullet state 2->1, D7 EX invuln decrement, and D11 LaserManager deferred-delete')

# W1 Option B: Native F10 size-cycle guard (0x42f05a -> skip 0x42f082, body 0x42f066).
for key, ext, wflags, pressed, want_pc in (
    (0x79, 0, 0x04, 0x800000, 0x42f082),
    (0x79, 0, 0x08, 0x800000, 0x42f082),
    (0x79, 0, 0x0c, 0x800000, 0x42f082),
    (0x79, 0, 0x00, 0x800000, 0x42f066),
    (0x79, 1, 0x04, 0x800000, 0x42f066),
    (0x78, 0, 0x04, 0x800000, 0x42f066),
    (0x78, 0, 0x04, 0x000000, 0x42f082),
):
    reset(1)
    wi(meta['size_cycle_key'], key); wi(meta['external'], ext)
    wi(0x4cf428, wflags); wi(0x4d48c4, pressed)
    saved = [u.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)]
    assert run(0x42f05a, 0x42f066, 0x42f082) == want_pc, (key, ext, wflags, pressed)
    assert [u.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)] == saved
print('PASS: W1 TH12 native F10 size-cycle guard suppresses windowed F10 and preserves mode-0/external/custom-key')
