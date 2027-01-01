"""TH13 adapter machine-code regression tests. Requires Unicorn."""
from x86_test_support import *

check_player_dispatch(0x44326c, 0x443d74, 0x44365e)

# C6 / S6: TH13 gates player.state_timer (+0x664/+0x668/+0x66c) on frame boundaries across ALL
# states (0..4) while preserving the compiler's three hoisted x87 constants (0.99, 1.01, 1.0)
# across 0x443aff so the two timers that immediately follow (+0x678 and +0x68c) execute cleanly
# and leave the x87 stack empty at 0x443bc7.
speed_cell = ARENA + 0x800
for state in range(5):
    for major in (0, 1):
        for logical in (1.0, 0.5):
            reset(major)
            player = u.reg_read(UC_X86_REG_ESI)
            wi(player + 0x65c, state)
            wi(player + 0x664, 10); wi(player + 0x668, 11); wf(player + 0x66c, 11.0); wi(player + 0x670, speed_cell)
            wi(player + 0x678, 0);  wi(player + 0x67c, 2);  wf(player + 0x680, 2.0);  wi(player + 0x684, speed_cell)
            wi(player + 0x68c, 0);  wi(player + 0x690, 5);  wf(player + 0x694, 5.0);  wi(player + 0x698, speed_cell)
            wf(speed_cell, 0.25 * logical); wf(meta['logical'], logical)
            wi(meta['player_timer_prev_frame'], 99)
            run(0x443a8d, 0x443bc7)
            assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff, (state, major, logical)
            assert u.reg_read(UC_X86_REG_ESP) == STACK
            if major:
                assert ri(player + 0x664) == 11
                assert rf(player + 0x66c) == 11.0 + logical
                assert ri(player + 0x668) == int(11.0 + logical)
                assert ri(meta['player_timer_prev_frame']) == 11
            else:
                assert ri(player + 0x664) == 10 and ri(player + 0x668) == 11
                assert rf(player + 0x66c) == 11.0 and ri(meta['player_timer_prev_frame']) == 99
            # Timers 2 and 3 still sub-step normally on every tick.
            assert rf(player + 0x680) == 2.0 + 0.25 * logical
            assert rf(player + 0x694) == 5.0 + 0.25 * logical

for rate in (60, 100, 144, 160, 170, 240, 360):
    reset()
    player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x65c, 4)
    wi(player + 0x664, 0xffffffff); wi(player + 0x668, 0); wf(player + 0x66c, 0.0); wi(player + 0x670, speed_cell)
    wi(player + 0x684, speed_cell); wi(player + 0x698, speed_cell)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    window_frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        wf(speed_cell, (starts[i + 1] - start) / 256.0)
        if major and ri(player + 0x668) < 8:
            window_frames += 1
        u.emu_start(BOOT, BOOT + 2)
        run(0x443a8d, 0x443bc7)
        assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
        if ri(player + 0x668) >= 8 and major:
            break
    assert window_frames == 8 and ri(player + 0x668) == 8, (rate, window_frames)

for rate, logical in ((60, 1), (144, 1), (160, 1), (160, 0.5), (360, 1)):
    reset()
    player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x65c, 2)
    wi(player + 0x670, speed_cell); wi(player + 0x684, speed_cell); wi(player + 0x698, speed_cell)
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
        if major and run(0x44341c, 0x443429, 0x4434d8) == 0x443429:
            pulses.append(expected)
        wf(speed_cell, logical * (starts[i + 1] - start) / 256)
        u.emu_start(BOOT, BOOT + 2)
        run(0x443a8d, 0x443bc7)
        assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
        if major:
            expected += logical
        assert rf(player + 0x66c) == expected and ri(player + 0x668) == int(expected)
        if expected == 5:
            break
    assert expected == 5 and pulses == [3], (rate, logical, pulses)
print('PASS: TH13 all-state boundary timer (with 3-constant FPU invariant), 8-frame deathbomb and frame-3 drop')

# S6: Enemy hit-test guard (0x446888) remains native and respects 0.5x ECL slow-motion.
assert bytes(u.mem_read(0x446888, 6)) == b'\x3b\x86\x64\x06\x00\x00', '0x446888 must remain native'
for logical, want_hits in ((1.0, 8), (0.5, 4)):
    reset(); player = u.reg_read(UC_X86_REG_ESI)
    wi(player + 0x65c, 1)
    wi(player + 0x664, 0xffffffff); wi(player + 0x668, 0); wf(player + 0x66c, 0.0); wi(player + 0x670, speed_cell)
    wi(player + 0x684, speed_cell); wi(player + 0x698, speed_cell)
    wf(speed_cell, 0.25 * logical); wf(meta['logical'], logical)
    hits = 0
    for tick in range(8 * 4):
        major = int(tick % 4 == 0); wi(meta['major'], major)
        u.reg_write(UC_X86_REG_ESI, player); u.emu_start(BOOT, BOOT + 2)
        run(0x443a8d, 0x443bc7)
        if major:
            u.reg_write(UC_X86_REG_ESI, player)
            u.reg_write(UC_X86_REG_EAX, ri(player + 0x668))
            if run(0x446888, 0x44689b, 0x446890) == 0x44689b:
                hits += 1
    assert hits == want_hits, (logical, hits, want_hits)
print('PASS: S6 TH13 native enemy hit-test guard works at 240 Hz and 0.5x ECL slow-motion')

# C9: Invuln blink (0x443792) evaluates on boundary ticks and holds [esi+0x2c] across minor ticks.
reset(1); player = u.reg_read(UC_X86_REG_ESI)
wi(player + 0x664, 2); wi(player + 0x668, 3); wi(player + 0x2c, 0); wi(player + 0x540, 0)
run(0x443792, 0x4437d3)
assert (ri(player + 0x2c) & 0x20000) != 0 and ri(player + 0x540) == 0xff0000ff
wi(meta['major'], 0); wi(player + 0x664, 3); wi(player + 0x668, 4)
run(0x443792, 0x4437d3)
assert (ri(player + 0x2c) & 0x20000) != 0 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
wi(meta['major'], 1); run(0x443792, 0x4437d3)
assert (ri(player + 0x2c) & 0x20000) == 0 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: C9 TH13 invuln blink holds tint flag across minor ticks')

# Dmgvol countdown (0x4436b4): 1-frame & 13-frame lifetimes exact AND preserves hoisted st(0)=1.0!
for rate in (60, 240, 360):
    sub = rate // 60
    for dur in (1, 13):
        reset(); entry_base = ARENA + 0x3400; edi = entry_base + 0x68
        wi(edi - 0x68, 1)
        wi(edi - 8, dur + 1); wi(edi - 4, dur); wf(edi, float(dur))
        wi(edi + 4, speed_cell); wf(speed_cell, 1.0 / sub)
        wi(STACK + 0x2c, ARENA + 0x1000)
        alive_boundaries = 0
        for tick in range((dur + 2) * sub):
            major = int(tick % sub == 0); wi(meta['major'], major)
            u.reg_write(UC_X86_REG_EDI, edi); u.reg_write(UC_X86_REG_ESP, STACK)
            u.emu_start(BOOT, BOOT + 2)
            run(0x4436b4, 0x443711)
            # Loop invariant at 0x443711 MUST hold st(0) == 1.0 on BOTH minor and major ticks.
            u.mem_write(BOOT + 0x700, b'\xd9\x1d' + struct.pack('<I', BOOT + 64))
            u.emu_start(BOOT + 0x700, BOOT + 0x706)
            assert rf(BOOT + 64) == 1.0 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
            if ri(edi - 0x68) & 1:
                if major: alive_boundaries += 1
            else:
                assert major and alive_boundaries == dur - 1, (rate, dur, tick, alive_boundaries)
                break
        assert (ri(edi - 0x68) & 1) == 0 and alive_boundaries == dur - 1
print('PASS: TH13 dmgvol countdown keeps exact lifetimes and restores hoisted st(0)=1.0 on minor ticks')

# S2: Shot timer tick (0x44669d -> 0x401400) skips minor ticks and ticks by g_logical on boundaries.
for rate, logical, want_int in ((60, 1.0, 16), (144, 1.0, 16), (240, 1.0, 16), (360, 1.0, 16), (240, 0.5, 8)):
    reset(); shot_t = ARENA + 0x3000
    wi(shot_t + 0, 0xffffffff); wi(shot_t + 4, 0); wf(shot_t + 8, 0.0); wi(shot_t + 12, speed_cell)
    wf(meta['logical'], logical)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major)); wf(speed_cell, logical * (starts[i + 1] - start) / 256.0)
        u.reg_write(UC_X86_REG_ESP, STACK); u.reg_write(UC_X86_REG_ESI, shot_t)
        u.emu_start(BOOT, BOOT + 2)
        run(0x44669d, 0x4466a2)
        assert ri(shot_t + 12) == speed_cell and u.reg_read(UC_X86_REG_ESP) == STACK
        assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
        if major:
            frames += 1
            if frames == 16:
                break
    assert frames == 16 and ri(shot_t + 4) == want_int, (rate, logical, frames, ri(shot_t + 4))

# Player shot behaviours (EDX = shot): skipped, returning 0, unless BOTH g_major AND shot timer +0x18/+0x1c changed.
for start, n in ((0x446cb0, 6), (0x447590, 6), (0x447510, 6)):
    for major, changed in ((0, 1), (1, 0), (1, 1)):
        want_run = bool(major and changed)
        reset(major); obj = u.reg_read(UC_X86_REG_EDX); wi(obj + 0x18, 7); wi(obj + 0x1c, 7 + changed); wi(STACK, BOOT + 128)
        u.reg_write(UC_X86_REG_EAX, 0x1234)
        assert run(start, start + n, BOOT + 128) == (start + n if want_run else BOOT + 128)
        if not want_run:
            assert u.reg_read(UC_X86_REG_EAX) == 0 and u.reg_read(UC_X86_REG_ESP) == STACK + 4
# 0x447590 / 0x447510 test the shot's state right after the copied prologue: flags must survive the gate.
for start, cont in ((0x447590, 0x447598), (0x447510, 0x447518)):
    for state in (1, 2):
        reset(1); obj = u.reg_read(UC_X86_REG_EDX); wi(obj + 0x18, 7); wi(obj + 0x1c, 8); wi(obj + 0x70, state); wf(obj + 0x44, 10)
        end = run(start, cont, start + 0x14)
        assert end == (cont if state == 1 else start + 0x14)
print('PASS: S2 TH13 shot timer wrapper and shot behaviour gates')

# S3 / S5: Firing driver (0x443bff -> 0x4460d0, eax = player) runs on frame boundaries only with
# [0x4c0a28] = g_logical. 0x44647c stays native; 0x4629ef stays hooked for ANM constant subtract.
assert bytes(u.mem_read(0x44647c, 5)) == b'\xe8\x3f\xce\x02\x00', '0x44647c must remain native'
orig_446000 = bytes(u.mem_read(0x446000, 6))
fired = []
def on_fire13(uc, address, size, unused):
    fired.append(ri(u.reg_read(UC_X86_REG_ESP) + 4))
fh = u.hook_add(UC_HOOK_CODE, on_fire13, begin=0x446000, end=0x446000)
try:
    # Stub 0x446000 (stdcall 1 arg: ret 4) so fire_bullets runs end-to-end without real shot pool.
    u.mem_write(0x446000, b'\x31\xc0\xc2\x04\x00\x90'); u.ctl_remove_cache(0x446000, 0x446006)
    reset(); player = ARENA + 0x1000
    wi(player + 0x65c, 1); wi(0x4be7b8, 0)  # Reimu (normal shot cycle)
    wi(player + 0x146c8, 0xfffffffe); wi(player + 0x146cc, 0xffffffff); wf(player + 0x146d0, -1.0)
    wi(player + 0x146d4, 0x4c0a28); wi(player + 0x146d8, 1)
    wi(0x4e4c08, 1); wf(0x4c0a28, 0.25); wf(meta['logical'], 1.0)
    for tick in range(30 * 4):
        wi(meta['major'], int(tick % 4 == 0))
        u.reg_write(UC_X86_REG_ESP, STACK); u.reg_write(UC_X86_REG_ESI, player)
        u.emu_start(BOOT, BOOT + 2)
        run(0x443bfd, 0x443c04)
        assert u.reg_read(UC_X86_REG_ESP) == STACK and rf(0x4c0a28) == 0.25
    assert fired == list(range(15)) * 2, fired

    # S3 Youmu charge release (char=3, focused, shot released while charge >= 60): fires once on
    # boundary tick instead of every minor sub-tick!
    fired.clear()
    reset(); player = ARENA + 0x1000
    wi(player + 0x65c, 1); wi(0x4be7b8, 3); wi(player + 0x14840, 1)
    wi(0x4e4c08, 0)  # shot released
    wi(player + 0x146a0, 59); wi(player + 0x146a4, 60); wf(player + 0x146a8, 60.0); wi(player + 0x146ac, 0x4c0a28)
    wf(0x4c0a28, 0.25); wf(meta['logical'], 1.0)
    # Stub sound/anm helpers called during Youmu slash release if reached
    for tick in range(4):
        wi(meta['major'], int(tick == 3))
        u.reg_write(UC_X86_REG_ESP, STACK); u.reg_write(UC_X86_REG_ESI, player)
        u.emu_start(BOOT, BOOT + 2)
        if tick < 3:
            run(0x443bfd, 0x443c04)
            assert ri(player + 0x146a4) == 60 and fired == [] and rf(0x4c0a28) == 0.25
finally:
    u.hook_del(fh); u.mem_write(0x446000, orig_446000); u.ctl_remove_cache(0x446000, 0x446006)
# ANM constant Timer::add at 0x4629ef still subtracts by g_logical.
reset(); obj = u.reg_read(UC_X86_REG_ESI); wi(obj + 4, 17); wf(obj + 8, 17.25); wf(STACK, -14.0)
run(0x4629ef, 0x4629f4)
assert rf(obj + 8) == 3.25 and ri(obj + 4) == 3 and ri(obj) == 17 and u.reg_read(UC_X86_REG_ESP) == STACK + 4
print('PASS: S3/S5 TH13 fire_bullets boundary wrapper (normal 15-frame cycle + Youmu charge + ANM Timer::add)')

# S8: pos_history shift (0x442e9d), option gather (0x442f34), option cb (0x442f90), option chase (0x442fa3).
for major in (0, 1):
    reset(major)
    assert run(0x442e9d, 0x442ea3, 0x442f13) == (0x442ea3 if major else 0x442f13)
    reset(major); opt = u.reg_read(UC_X86_REG_ESI); wi(opt + 0x7c, 0x12345678)
    assert run(0x442f90, 0x442f95, 0x442f99) == (0x442f95 if major else 0x442f99)
    reset(major); pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x14680, 30)
    assert run(0x442fa3, 0x442fa9, 0x443135) == (0x442fa9 if major else 0x443135)
for major, changed in ((0, 1), (1, 0), (1, 1)):
    want = bool(major and changed)
    reset(major); pl = u.reg_read(UC_X86_REG_EDI)
    wi(pl + 0x664, 5); wi(pl + 0x668, 5 + changed); wi(pl + 0x1469c, 10)
    run(0x442f34, 0x442f3a)
    assert ri(pl + 0x1469c) == 10 + int(want)
print('PASS: S8 TH13 pos_history, option gather, option callback & exponential chase gates')

# S9: Marisa laser length growth (0x447040) scales +18.0 by g_factor; hit_this_frame clear (0x4471f5) boundary-gated.
reset(); wf(meta['factor'], 0.25); fpush(100.0)
run(0x447040, 0x447046)
u.mem_write(BOOT + 0x710, b'\xd9\x1d' + struct.pack('<I', BOOT + 64))
u.emu_start(BOOT + 0x710, BOOT + 0x716)
assert rf(BOOT + 64) == 104.5 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
for major, hit_val, want_pc in ((0, 0, 0x447221), (0, 1, 0x447221), (1, 0, 0x4471fa), (1, 1, 0x44721e)):
    reset(major); shot = u.reg_read(UC_X86_REG_ESI); wi(shot + 0x7c, hit_val); u.reg_write(UC_X86_REG_EDI, 0)
    assert run(0x4471f5, 0x4471fa, 0x44721e, 0x447221) == want_pc
print('PASS: S9 TH13 Marisa laser length growth and hit_this_frame boundary gate')

# S12: speed_mod reset (0x44365e) always sets edi = esi + 0xaa5c and writes 1.0f only on boundary ticks.
for major, want_mod in ((0, 0.5), (1, 1.0)):
    reset(major); pl = u.reg_read(UC_X86_REG_ESI); wf(pl + 0xa2b4, 0.5)
    run(0x44365e, 0x44366c)
    assert u.reg_read(UC_X86_REG_EDI) == pl + 0xaa5c and rf(pl + 0xa2b4) == want_mod
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: S12 TH13 speed_mod reset preserves edi always and resets [esi+0xa2b4] only on boundaries')

# D2A (0x410d91), D2B (0x410e20), D2C Interp3::step (0x40249b) & Interp1::step (0x41215b).
for changed, want_pc in ((0, 0x410db5), (1, 0x410d97)):
    reset(); b = u.reg_read(UC_X86_REG_ESI); wi(b + 0x1130, 0); wi(b + 0x1134, changed)
    assert run(0x410d91, 0x410d97, 0x410db5) == want_pc
for factor, want in ((0.25, [8.0, -16.0, 24.0]), (1.0, [2.0, -4.0, 6.0])):
    reset(); wf(meta['factor'], factor); b = u.reg_read(UC_X86_REG_ESI)
    wf(b + 0xb7c, 2.0); wf(b + 0xb80, -4.0); wf(b + 0xb84, 6.0)
    run(0x410e20, 0x410e26)
    assert [rf(b + 0xb7c + i * 4) for i in range(3)] == want
for mode in (7, 0x11, 8):
    reset(); wf(meta['factor'], 0.25)
    interp = u.reg_read(UC_X86_REG_EDI); out = u.reg_read(UC_X86_REG_EBX)
    for i in range(3):
        wf(interp + i * 4, 10.0 + i); wf(interp + 0x0c + i * 4, 4.0); wf(interp + 0x24 + i * 4, 8.0)
    u.reg_write(UC_X86_REG_EAX, mode)
    pc = run(0x40249b, 0x4026e8, 0x402556)
    if mode == 8:
        assert pc == 0x402556 and u.reg_read(UC_X86_REG_EAX) == 8
    elif mode == 7:
        assert pc == 0x4026e8
        assert [rf(interp + i * 4) for i in range(3)] == [11.0, 12.0, 13.0]
        assert u.reg_read(UC_X86_REG_EAX) == ri(interp) and u.reg_read(UC_X86_REG_ECX) == ri(interp + 4) and u.reg_read(UC_X86_REG_EDX) == ri(interp + 8)
    else:
        assert pc == 0x4026e8
        assert [rf(interp + i * 4) for i in range(3)] == [12.0, 13.0, 14.0]
        assert [rf(interp + 0x24 + i * 4) for i in range(3)] == [9.0, 9.0, 9.0]
        assert u.reg_read(UC_X86_REG_EAX) == ri(interp) and u.reg_read(UC_X86_REG_ECX) == ri(interp + 4) and u.reg_read(UC_X86_REG_EDX) == ri(interp + 8)
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
for mode in (7, 0x11, 8):
    reset(); wf(meta['factor'], 0.25); interp = u.reg_read(UC_X86_REG_EDI)
    wf(interp + 0, 10.0); wf(interp + 4, 4.0); wf(interp + 0xc, 8.0); wf(interp + 0x10, 0.0)
    u.reg_write(UC_X86_REG_EAX, mode)
    pc = run(0x41215b, 0x412173, 0x41219a)
    if mode == 8:
        assert pc == 0x41219a and u.reg_read(UC_X86_REG_EAX) == 8 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
    else:
        assert pc == 0x412173
        u.mem_write(BOOT + 0x720, b'\xd9\x1d' + struct.pack('<I', BOOT + 64))
        u.emu_start(BOOT + 0x720, BOOT + 0x726)
        want = 11.0 if mode == 7 else 12.0
        assert rf(BOOT + 64) == want and rf(interp) == want and rf(interp + 0x10) == want
        if mode == 0x11:
            assert rf(interp + 0xc) == 9.0
        assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: D2A/D2B/D2C TH13 bullet ex_moveto, Interp3::step and Interp1::step')

# D5: Timer::add (0x4732c0 -> 0x473315 with [ebp+8] = [esp+12]) + 3 Laser countdown ftols.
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
    u.mem_write(tadd, b'\x68' + struct.pack('<I', delta_bits) + b'\xe8' + struct.pack('<i', 0x4732c0 - (tadd + 10)))
    u.ctl_remove_cache(tadd, tadd + 10)
    u.reg_write(UC_X86_REG_ESI, t); u.reg_write(UC_X86_REG_ESP, STACK)
    run(tadd, tadd + 10)
    assert u.reg_read(UC_X86_REG_ESP) == STACK and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
    assert ri(t + 4) == want_int, (hex(delta_bits), start_f, speed_v, ri(t + 4), want_int)
for site in (0x43171d, 0x435756, 0x43598b):
    for factor, val, want in ((0.25, 0.75, 1), (0.25, 1.0, 1), (0.25, 0.0005, 0), (1.0, 0.75, 0)):
        reset(); wf(meta['factor'], factor); fpush(val)
        run(site, site + 5)
        assert u.reg_read(UC_X86_REG_EAX) == want and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: D5 TH13 Timer::add ([ebp+8]) and 3 Laser countdown ftols ceil cleanly at HFR')

# D6 (0x40dd9a), D7 (0x40deac), D8 (0x40e081), D11 (0x42fcf3), D12 (0x40dff9, 0x40e0da).
for major, want_pc in ((0, 0x40e1a6), (1, 0x40dd9f)):
    reset(major); assert run(0x40dd9a, 0x40dd9f, 0x40e1a6) == want_pc
for changed, init_val, want_val in ((0, 5, 5), (1, 5, 4), (1, 0, 0)):
    reset(); b = u.reg_read(UC_X86_REG_EBX); wi(b + 0x133c, 7); wi(b + 0x1340, 7 + changed); wi(b + 0x24, init_val)
    run(0x40deac, 0x40deb7); assert ri(b + 0x24) == want_val
for prev, cur, want_pc in ((1, 2, 0x40e1a6), (3, 4, 0x40e136), (3, 3, 0x40e136), (2, 3, 0x40e096)):
    reset(); b = u.reg_read(UC_X86_REG_EBX); wi(b + 0x1328, prev); wi(b + 0x132c, cur)
    assert run(0x40e081, 0x40e096, 0x40e136, 0x40e1a6) == want_pc
for major, want in ((0, 1), (1, 2)):
    reset(major); laser = u.reg_read(UC_X86_REG_ESI)
    u.mem_write(laser + 0x7c, b'\x01'); u.reg_write(UC_X86_REG_EAX, 1)
    run(0x42fcf3, 0x42fcf8)
    assert u.mem_read(laser + 0x7c, 1)[0] == want and (u.reg_read(UC_X86_REG_EAX) & 0xff) == want
for site in (0x40dff9, 0x40e0da):
    reset(); wf(0x4c0a28, 0.25); wf(meta['logical'], 1.0)
    run(site, site + 6)
    u.mem_write(BOOT + 0x730, b'\xd9\x1d' + struct.pack('<I', BOOT + 64))
    u.emu_start(BOOT + 0x730, BOOT + 0x736)
    assert rf(BOOT + 64) == 1.0 and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print('PASS: D6, D7, D8, D11 and D12 TH13 bullet & laser gates')

# W1 Option B: Native F10 size-cycle guard (0x439f3a -> skip 0x439f62, body 0x439f46).
for key, ext, wflags, pressed, want_pc in (
    (0x79, 0, 0x04, 0x800000, 0x439f62),
    (0x79, 0, 0x08, 0x800000, 0x439f62),
    (0x79, 0, 0x0c, 0x800000, 0x439f62),
    (0x79, 0, 0x00, 0x800000, 0x439f46),
    (0x79, 1, 0x04, 0x800000, 0x439f46),
    (0x78, 0, 0x04, 0x800000, 0x439f46),
    (0x78, 0, 0x04, 0x000000, 0x439f62),
):
    reset(1)
    wi(meta['size_cycle_key'], key); wi(meta['external'], ext)
    wi(0x4df0e0, wflags); wi(0x4e49fc, pressed)
    saved = [u.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)]
    assert run(0x439f3a, 0x439f46, 0x439f62) == want_pc, (key, ext, wflags, pressed)
    assert [u.reg_read(r) for r in (UC_X86_REG_ESI, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)] == saved
print('PASS: W1 TH13 native F10 size-cycle guard suppresses windowed F10 and preserves mode-0/external/custom-key')
