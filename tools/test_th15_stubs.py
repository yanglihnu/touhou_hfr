"""TH15 adapter machine-code regression tests. Requires Unicorn.
Usage: python tools/test_th15_stubs.py build/tests/th15.exe
"""
from x86_test_support import *

SPEED, RATE_TABLE = 0x4e73e8, 0x4ca620
map_region(SPEED, 8)
assert ri(RATE_TABLE) == SPEED, 'rate table entry 0 must be the game speed'

def set_xmm(reg, val):
    u.reg_write(reg, struct.unpack('<I', struct.pack('<f', val))[0])

def get_xmm(reg):
    return struct.unpack('<f', bytes(u.reg_read(reg).to_bytes(16, 'little')[:4]))[0]

# Player state dispatch (0x454a96): only state 1 (alive) runs on minor ticks.
cases = [ri(0x455950 + state * 4) for state in range(5)]
for major in (0, 1):
    for state, entry in enumerate(cases):
        reset(major)
        u.reg_write(UC_X86_REG_EAX, state)
        saved = [u.reg_read(r) for r in regs]
        assert run(0x454a96, *cases, 0x454de9) == (entry if major or state == 1 else 0x454de9)
        assert [u.reg_read(r) for r in regs] == saved
        assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH15 player state dispatch on boundary and minor ticks')

# C1/C6/C8: Player state_timer (0x45564f..0x4556bd) advances on boundary ticks only by g_logical,
# leaving xmm1 = 1.0f ([0x4cfe98]) on both paths for the following timers. Frame-3 death drops
# (0x454bd2) fire once per integer transition; lives < 0 Timer::tick (0x454d26, ret 4) uses
# g_logical; invuln blink (0x454fc8) holds across minor ticks; 0x4594ff stays native (unhooked).
assert u.mem_read(0x4594ff, 1)[0] != 0xe9, '0x4594ff must remain native (no g_ptf hook)'
assert u.mem_read(0x458f0a, 1)[0] != 0xe9, 'dead 0x458f0a must not be hooked'
assert u.mem_read(0x459156, 1)[0] != 0xe9, 'dead 0x459156 must not be hooked'
assert u.mem_read(0x44b88f, 1)[0] != 0xe9, 'timer_rewind 0x44b88f must remain native (wrapped at 0x4557f5)'

PL = 0x22000000
map_region(PL, 0x17000)
for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major)
        wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
        u.reg_write(UC_X86_REG_EDI, PL)
        wi(PL + 0x62c, 3); wi(PL + 0x630, 4); wf(PL + 0x634, 4.0); wi(PL + 0x638, 0)
        set_xmm(UC_X86_REG_XMM1, 99.0)
        run(0x455647, 0x4556bd)
        assert abs(get_xmm(UC_X86_REG_XMM1) - 1.0) < 1e-6, 'xmm1 must be 1.0f for following timers'
        if major:
            want = 4.0 + logical
            assert ri(PL + 0x62c) == 4
            assert abs(rf(PL + 0x634) - want) < 1e-6
            assert ri(PL + 0x630) == int(want)
        else:
            assert ri(PL + 0x62c) == 3 and ri(PL + 0x630) == 4 and rf(PL + 0x634) == 4.0

# Multi-rate simulation of state_timer across 60/75/144/160/165/240/360 Hz: exact 8-frame deathbomb
# window, single frame-3 death drop (including ECL 0.5x slow-mo), and exact frame 15/30 hits.
for rate, logical in ((60, 1.0), (75, 1.0), (144, 1.0), (160, 1.0), (165, 1.0), (240, 1.0), (360, 1.0), (160, 0.5)):
    reset()
    wf(meta['logical'], logical)
    u.reg_write(UC_X86_REG_EDI, PL)
    wi(PL + 0x62c, 0xffffffff); wi(PL + 0x630, 0); wf(PL + 0x634, 0.0); wi(PL + 0x638, 0)
    starts = [i * 60 * 256 // rate for i in range(rate * 2 + 1)]
    frame3_drops = 0
    seen_major_ints = set()
    deathbomb_frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        dt = (starts[i + 1] - start) / 256.0
        wf(meta['factor'], dt); wf(SPEED, logical * dt)
        if major:
            cur = ri(PL + 0x630)
            seen_major_ints.add(cur)
            if cur < 8:
                deathbomb_frames += 1
            if run(0x454bd2, 0x454bdf, 0x454ca9) == 0x454bdf:
                frame3_drops += 1
        run(0x455647, 0x4556bd)
        if ri(PL + 0x630) >= 32:
            break
    assert frame3_drops == 1, (rate, logical, frame3_drops)
    assert deathbomb_frames == int(8 / logical), (rate, logical, deathbomb_frames)
    assert {3, 8, 15, 30}.issubset(seen_major_ints), (rate, logical)
print('PASS: TH15 C1/C6/C8 player state_timer, 8-frame deathbomb, frame-3 drops, and frame 15/30 hits at 60..360 Hz')

# C1: State 2 lives < 0 Timer::tick call at 0x454d26 (callee 0x408ba0 ends with ret 4).
for factor, logical in ((0.25, 1.0), (1.0 / 6.0, 1.0), (0.25, 0.5)):
    reset(1)
    wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
    u.reg_write(UC_X86_REG_EDI, PL)
    wi(PL + 0x62c, 1); wi(PL + 0x630, 2); wf(PL + 0x634, 2.0); wi(PL + 0x638, 0)
    run(0x454d1f, 0x454d2b)
    want = 2.0 + logical
    assert ri(PL + 0x62c) == 2 and ri(PL + 0x630) == int(want) and abs(rf(PL + 0x634) - want) < 1e-6
    assert abs(rf(SPEED) - factor * logical) < 1e-6
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH15 state 2 lives < 0 Timer::tick uses logical speed and preserves ret 4 stack balance')

# C1/C8: Invincibility blink gate_block at 0x454fc8 -> 0x455005 holds blink state on minor ticks.
for major in (0, 1):
    reset(major)
    u.reg_write(UC_X86_REG_EDI, PL)
    wi(PL + 0x62c, 5); wi(PL + 0x630, 6)  # cur != prev && cur % 3 == 0 -> sets blink on major
    wi(PL + 0x28, 0)
    assert run(0x454fc8, 0x455005) == 0x455005
    assert ri(PL + 0x28) == (0x20000 if major else 0), (major, hex(ri(PL + 0x28)))
    # Minor tick also preserves an active blink when cur == prev (no flicker clear)
    reset(major)
    u.reg_write(UC_X86_REG_EDI, PL)
    wi(PL + 0x62c, 6); wi(PL + 0x630, 6)
    wi(PL + 0x28, 0x20000)
    assert run(0x454fc8, 0x455005) == 0x455005
    assert ri(PL + 0x28) == (0 if major else 0x20000), (major, hex(ri(PL + 0x28)))
print('PASS: TH15 invincibility blink updates on major ticks and holds across minor ticks')

# Focus counter [+0x162cc]++ (0x454664 -> 0x45466a) advances on boundary ticks only,
# even while state_timer retains prev != cur across minor ticks.
for major in (0, 1):
    reset(major)
    u.reg_write(UC_X86_REG_EDI, PL)
    wi(PL + 0x62c, 3); wi(PL + 0x630, 4)
    wi(PL + 0x162cc, 10)
    assert run(0x454664, 0x45466a) == 0x45466a
    assert ri(PL + 0x162cc) == (11 if major else 10), (major, ri(PL + 0x162cc))
print('PASS: TH15 focus counter increments on boundary ticks only')

# S12: Player speed_mod = 1.0f reset (0x454de9 -> 0x454df3) gated to boundary ticks only.
for major in (0, 1):
    reset(major)
    u.reg_write(UC_X86_REG_EDI, PL)
    wf(PL + 0x162d0, 0.2)
    assert run(0x454de9, 0x454df3) == 0x454df3
    assert abs(rf(PL + 0x162d0) - (1.0 if major else 0.2)) < 1e-6
print('PASS: TH15 S12 player speed_mod persists across minor ticks and resets on boundary ticks')

# S13: Damage-volume loop gated at 0x454e13 -> 0x454f36, and its Motion::step calls at 0x454e2e
# wrapped with logical speed & g_factor = 1.0f.
for major in (0, 1):
    reset(major)
    u.reg_write(UC_X86_REG_EDI, PL)
    assert run(0x454e13, 0x454e19, 0x454f36) == (0x454e19 if major else 0x454f36)

SCRATCH = BOOT + 0x280
orig_404050 = bytes(u.mem_read(0x404050, 32))
orig_404170 = bytes(u.mem_read(0x404170, 32))
u.mem_write(0x404050, (
    b'\xa1' + struct.pack('<I', SPEED) +
    b'\xa3' + struct.pack('<I', SCRATCH) +
    b'\xa1' + struct.pack('<I', meta['factor']) +
    b'\xa3' + struct.pack('<I', SCRATCH + 4) +
    b'\x89\x0d' + struct.pack('<I', SCRATCH + 8) +
    b'\xc3'
))
u.mem_write(0x404170, (
    b'\xa1' + struct.pack('<I', SPEED) +
    b'\xa3' + struct.pack('<I', SCRATCH + 12) +
    b'\xa1' + struct.pack('<I', meta['factor']) +
    b'\xa3' + struct.pack('<I', SCRATCH + 16) +
    b'\x89\x0d' + struct.pack('<I', SCRATCH + 20) +
    b'\xc3'
))
for factor, logical in ((0.25, 1.0), (1.0 / 6.0, 1.0), (0.25, 0.5)):
    reset(1)
    wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
    dmg = ARENA + 0x4000
    u.reg_write(UC_X86_REG_EDI, dmg)
    run(0x454e2b, 0x454e3b)
    assert abs(rf(SCRATCH) - logical) < 1e-6 and abs(rf(SCRATCH + 4) - 1.0) < 1e-6
    assert ri(SCRATCH + 8) == dmg - 0x4c
    assert abs(rf(SCRATCH + 12) - logical) < 1e-6 and abs(rf(SCRATCH + 16) - 1.0) < 1e-6
    assert ri(SCRATCH + 20) == dmg - 0x4c
    assert abs(rf(SPEED) - factor * logical) < 1e-6
    assert abs(rf(meta['factor']) - factor) < 1e-6
    assert u.reg_read(UC_X86_REG_ESP) == STACK
u.mem_write(0x404050, orig_404050)
u.mem_write(0x404170, orig_404170)
print('PASS: TH15 S13 damage-volume loop gated to boundary ticks with logical speed')

# 0x454ec4: the shot cadence countdown, counting down on boundary ticks only. Timer at edi-8.
for major in (0, 1):
    reset(major)
    wf(SPEED, 0.25)
    t = u.reg_read(UC_X86_REG_EDI)
    wi(t - 8, 9); wi(t - 4, 7); wf(t, 7.0); wi(t + 4, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x454ec4, 0x454f09)
    assert ri(t - 8) == 7, 'prev must be set to the integer on every tick'
    got = get_xmm(UC_X86_REG_XMM0)
    assert got == (6.0 if major else 7.0), f'major={major}: {got}'
print('PASS: TH15 shot cadence counts down a whole frame on the boundary tick only')

# S5: fire_bullets (0x458de0) caller wrapped at 0x4557f5 (boundary tick only, [SPEED]=g_logical,
# g_factor=1.0f), so native timer_rewind (0x44b870) inside fire_bullets rewinds by 14 * g_logical.
orig_458de0 = bytes(u.mem_read(0x458de0, 64))
TIMER_SLOT = ARENA + 0x5000
fire_stub = (
    b'\xa1' + struct.pack('<I', SPEED) +
    b'\xa3' + struct.pack('<I', SCRATCH) +
    b'\xa1' + struct.pack('<I', meta['factor']) +
    b'\xa3' + struct.pack('<I', SCRATCH + 4) +
    b'\x89\x0d' + struct.pack('<I', SCRATCH + 8) +
    b'\x6a\x0e' +                                     # push 14
    b'\xb9' + struct.pack('<I', TIMER_SLOT)           # mov ecx, TIMER_SLOT
)
fire_stub += (
    b'\xe8' + struct.pack('<i', 0x44b870 - (0x458de0 + len(fire_stub) + 5)) +  # call timer_rewind
    b'\xb8' + struct.pack('<I', 0x1234) +             # mov eax, 0x1234
    b'\xc3'
)
u.mem_write(0x458de0, fire_stub)
for major in (0, 1):
    for factor, logical in ((0.25, 1.0), (1.0 / 6.0, 1.0), (0.25, 0.5)):
        reset(major)
        wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
        wi(SCRATCH, 0); wi(SCRATCH + 4, 0); wi(SCRATCH + 8, 0)
        wi(TIMER_SLOT + 0, 13); wi(TIMER_SLOT + 4, 14); wf(TIMER_SLOT + 8, 14.0); wi(TIMER_SLOT + 12, 0)
        u.reg_write(UC_X86_REG_ECX, PL)
        run(0x4557f5, 0x4557fa)
        if major:
            assert u.reg_read(UC_X86_REG_EAX) == 0x1234
            assert abs(rf(SCRATCH) - logical) < 1e-6 and abs(rf(SCRATCH + 4) - 1.0) < 1e-6
            assert ri(SCRATCH + 8) == PL
            want = 14.0 - 14.0 * logical
            assert abs(rf(TIMER_SLOT + 8) - want) < 1e-5
            assert ri(TIMER_SLOT + 4) == int(want) and ri(TIMER_SLOT + 0) == 14
        else:
            assert u.reg_read(UC_X86_REG_EAX) == 0
            assert ri(SCRATCH) == 0 and rf(TIMER_SLOT + 8) == 14.0
        assert abs(rf(SPEED) - factor * logical) < 1e-6
        assert abs(rf(meta['factor']) - factor) < 1e-6
        assert u.reg_read(UC_X86_REG_ESP) == STACK
u.mem_write(0x458de0, orig_458de0)
print('PASS: TH15 S5 fire_bullets runs on boundary ticks with logical speed and rewinds full shot cycles')

# S1: Live weapon loop (0x4591c0) callback dispatch at 0x459220 and weapon timer at 0x459463.
FAKE_CB = BOOT + 0x200
cb_code = (
    b'\x8b\x15' + struct.pack('<I', SPEED) +          # mov edx, [SPEED]
    b'\x89\x15' + struct.pack('<I', SCRATCH) +        # mov [SCRATCH], edx
    b'\x89\x0d' + struct.pack('<I', SCRATCH + 4) +    # mov [SCRATCH+4], ecx
    b'\xb8' + struct.pack('<I', 0x42) +               # mov eax, 0x42
    b'\xc3'                                            # ret
)
u.mem_write(FAKE_CB, cb_code)
for major in (0, 1):
    for present in (0, 1):
        for logical in (1.0, 0.5):
            reset(major)
            wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
            wi(SCRATCH, 0); wi(SCRATCH + 4, 0)
            shot_def = ARENA + 0x9000
            weapon = ARENA + 0x9200
            wi(shot_def + 0x2c, FAKE_CB if present else 0)
            ebp = u.reg_read(UC_X86_REG_EBP)
            wi(ebp - 0x38, weapon)
            u.reg_write(UC_X86_REG_EAX, shot_def)
            pc = run(0x459220, 0x45922c, 0x459234)
            if major and present:
                assert pc == 0x45922c, (major, present, hex(pc))
                assert u.reg_read(UC_X86_REG_EAX) == 0x42
                assert abs(rf(SCRATCH) - logical) < 1e-6
                assert ri(SCRATCH + 4) == weapon
                assert abs(rf(SPEED) - 0.25 * logical) < 1e-6
            else:
                assert pc == 0x459234, (major, present, hex(pc))
                assert ri(SCRATCH) == 0
            assert u.reg_read(UC_X86_REG_ESP) == STACK

for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major)
        wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
        w = u.reg_read(UC_X86_REG_EDI)
        wi(w - 4, 3); wi(w, 5); wf(w + 4, 5.0); wi(w + 8, 0)
        u.reg_write(UC_X86_REG_ECX, SPEED)
        run(0x459463, 0x4594aa)
        assert ri(w - 4) == 5, 'prev must be set to integer on every tick'
        want = 5.0 + logical if major else 5.0
        assert ri(w) == int(want) and abs(rf(w + 4) - want) < 1e-6, (major, logical, ri(w), rf(w + 4))
print('PASS: TH15 S1 live weapon callbacks (0x459220) and timer (0x459463) step on boundary ticks only')

# C7: ItemManager magnet acceleration (+0.2f at [0x4cfe0c]) scaled by g_factor at both sites.
mag_step = rf(0x4cfe0c)
assert abs(mag_step - 0.2) < 1e-6
for addr in (0x43fca4, 0x43fe0f):
    for factor in (1.0, 0.25, 1.0 / 6.0):
        reset()
        wf(meta['factor'], factor)
        set_xmm(UC_X86_REG_XMM0, 3.5)
        set_xmm(UC_X86_REG_XMM1, 7.25)
        run(addr, addr + 8)
        assert abs(get_xmm(UC_X86_REG_XMM0) - (3.5 + mag_step * factor)) < 1e-6
        assert get_xmm(UC_X86_REG_XMM1) == 7.25, 'xmm1 must be preserved'
print('PASS: TH15 C7 ItemManager magnet acceleration scales by g_factor at 0x43fca4 and 0x43fe0f')

# 0x44017b: the graze slow-down factor recovers by a constant per pass with no speed multiply.
ITEMS = 0x21000000
map_region(ITEMS + 0xe5def0, 16)
step = rf(0x4cfdf0)
assert step > 0
for factor in (1.0, 0.25, 1.0 / 6.0):
    reset()
    wf(meta['factor'], factor)
    u.reg_write(UC_X86_REG_EBX, ITEMS)
    wf(ITEMS + 0xe5def0, 0.3)
    run(0x440162, 0x44018b)
    got = rf(ITEMS + 0xe5def0)
    assert abs(got - (0.3 + step * factor)) < 1e-6, f'factor {factor}: {got}'
print('PASS: TH15 graze slow-down recovers by its constant per frame, not per tick')

# D2: Bullet ex_moveto (D2A 0x41da29 start_pos guard, D2B 0x41dab8 vel /= g_factor),
# Interp3::step (0x40a64c) and Interp1::step (0x41f0ed) modes 7 & 0x11.
for prev, cur, want in ((0xffffffff, 0, 0x41da31), (0, 0, 0x41da45)):
    reset()
    b = u.reg_read(UC_X86_REG_ESI); map_region(b, 0x1500)
    wi(b + 0x11fc, prev); wi(b + 0x1200, cur)
    wf(b + 0xc38, 12.0); wf(b + 0xc3c, 34.0)
    assert run(0x41da29, 0x41da31, 0x41da45) == want

for factor in (1.0, 0.25, 1.0 / 6.0):
    reset()
    wf(meta['factor'], factor)
    b = u.reg_read(UC_X86_REG_ESI); map_region(b, 0x1500)
    wf(b + 0xc44, 2.0); wf(b + 0xc48, -4.0); wf(b + 0xc4c, 1.5)
    set_xmm(UC_X86_REG_XMM1, 11.0); set_xmm(UC_X86_REG_XMM2, 22.0)
    run(0x41dab8, 0x41dac0)
    assert abs(rf(b + 0xc44) - 2.0 / factor) < 1e-5
    assert abs(rf(b + 0xc48) - (-4.0 / factor)) < 1e-5
    assert abs(rf(b + 0xc4c) - 1.5 / factor) < 1e-5
    assert get_xmm(UC_X86_REG_XMM1) == 11.0 and get_xmm(UC_X86_REG_XMM2) == 22.0

# Interp3::step (0x40a64c): mode 7 (vel), mode 0x11 (vel+acc), mode 8 (fallback -> 0x40a71c).
reset()
i3 = u.reg_read(UC_X86_REG_ESI)
wf(meta['factor'], 1.0 / 6.0)
wf(i3 + 0x00, 10.0); wf(i3 + 0x04, 20.0); wf(i3 + 0x08, 30.0)
wf(i3 + 0x0c, 1.2);  wf(i3 + 0x10, -2.4); wf(i3 + 0x14, 0.6)
for _ in range(6):
    u.reg_write(UC_X86_REG_ECX, 7)
    assert run(0x40a64c, 0x40a8ba, 0x40a71c) == 0x40a8ba
for off, want in ((0x00, 11.2), (0x04, 17.6), (0x08, 30.6), (0x30, 11.2), (0x34, 17.6), (0x38, 30.6)):
    assert abs(rf(i3 + off) - want) < 1e-5, (hex(off), rf(i3 + off), want)

reset()
i3 = u.reg_read(UC_X86_REG_ESI)
wf(meta['factor'], 0.25)
wf(i3 + 0x00, 1.0); wf(i3 + 0x04, 2.0); wf(i3 + 0x08, 3.0)
wf(i3 + 0x0c, 0.8); wf(i3 + 0x10, 1.2); wf(i3 + 0x14, -0.4)   # acc
wf(i3 + 0x24, 4.0); wf(i3 + 0x28, -8.0); wf(i3 + 0x2c, 2.0)   # vel
u.reg_write(UC_X86_REG_ECX, 0x11)
assert run(0x40a64c, 0x40a8ba, 0x40a71c) == 0x40a8ba
for off, want in ((0x00, 2.0), (0x04, 0.0), (0x08, 3.5), (0x30, 2.0), (0x34, 0.0), (0x38, 3.5),
                  (0x24, 4.2), (0x28, -7.7), (0x2c, 1.9)):
    assert abs(rf(i3 + off) - want) < 1e-5, (hex(off), rf(i3 + off), want)
u.reg_write(UC_X86_REG_ECX, 8)
assert run(0x40a64c, 0x40a8ba, 0x40a71c) == 0x40a71c

# Interp1::step (0x41f0ed): mode 7, mode 0x11, mode 8 (fallback -> 0x41f133).
reset()
i1 = u.reg_read(UC_X86_REG_ESI)
wf(meta['factor'], 1.0 / 6.0)
wf(i1 + 0x00, 10.0); wf(i1 + 0x04, 1.8)
for _ in range(6):
    u.reg_write(UC_X86_REG_ECX, 7)
    assert run(0x41f0ed, 0x41f104, 0x41f133) == 0x41f104
assert abs(rf(i1 + 0x00) - 11.8) < 1e-5 and abs(rf(i1 + 0x10) - 11.8) < 1e-5
assert abs(get_xmm(UC_X86_REG_XMM0) - 11.8) < 1e-5

reset()
i1 = u.reg_read(UC_X86_REG_ESI)
wf(meta['factor'], 0.25)
wf(i1 + 0x00, 5.0); wf(i1 + 0x04, 0.8); wf(i1 + 0x0c, 2.0)
u.reg_write(UC_X86_REG_ECX, 0x11)
assert run(0x41f0ed, 0x41f104, 0x41f133) == 0x41f104
assert abs(rf(i1 + 0x00) - 5.5) < 1e-5 and abs(rf(i1 + 0x10) - 5.5) < 1e-5
assert abs(rf(i1 + 0x0c) - 2.2) < 1e-5 and abs(get_xmm(UC_X86_REG_XMM0) - 5.5) < 1e-5
u.reg_write(UC_X86_REG_ECX, 8)
assert run(0x41f0ed, 0x41f104, 0x41f133) == 0x41f133
print('PASS: TH15 D2 ex_moveto, Interp3::step, and Interp1::step scale cleanly at high FPS')

# D5: Shared SSE countdown ceil at Timer::sub (0x41270b) and all 7 inlined countdown sites.
# A 3-frame countdown at k=6 expires on exact tick 18 (not tick 13), absorbs +0.0005f drift,
# handles negatives, preserves xmm0 bit-for-bit, and matches stock truncation at g_factor == 1.0f.
reset()
wf(meta['factor'], 1.0 / 6.0)
t = u.reg_read(UC_X86_REG_ECX)
fval = 3.0
expire_tick = None
for tick in range(1, 25):
    fval -= 1.0 / 6.0
    set_xmm(UC_X86_REG_XMM0, fval)
    run(0x41270b, 0x412717)
    assert rf(t + 8) == struct.unpack('<f', struct.pack('<f', fval))[0], 'xmm0 must be preserved bit-for-bit'
    if ri(t + 4) == 0 and expire_tick is None:
        expire_tick = tick
assert expire_tick == 18, f'3-frame countdown at k=6 expired on tick {expire_tick}, expected 18'

for factor, val, want in (
    (1.0 / 6.0, 0.0005, 0),
    (1.0 / 6.0, 0.001, 0),
    (1.0 / 6.0, 0.0, 0),
    (1.0 / 6.0, -0.5, 0),
    (1.0 / 6.0, -1.5, 0xffffffff),
    (1.0 / 6.0, 1.0005, 1),
    (1.0,       0.5, 0),
    (1.0,       2.833333, 2),
):
    reset()
    wf(meta['factor'], factor)
    t = u.reg_read(UC_X86_REG_ECX)
    set_xmm(UC_X86_REG_XMM0, val)
    run(0x41270b, 0x412717)
    assert ri(t + 4) == want, (factor, val, ri(t + 4), want)

for addr, reg, off in (
    (0x41dd5b, UC_X86_REG_EBX, 0x12dc),
    (0x44322e, UC_X86_REG_EBX, 0x1f4),
    (0x443481, UC_X86_REG_EBX, 0x5a8),
    (0x443510, UC_X86_REG_EBX, 0x5bc),
    (0x448363, UC_X86_REG_ESI, 0x1f4),
    (0x448610, UC_X86_REG_ESI, 0x5a8),
    (0x44a300, UC_X86_REG_ECX, 0x3a4),
):
    for factor, want in ((1.0 / 6.0, 3), (1.0, 2)):
        reset()
        wf(meta['factor'], factor)
        obj = u.reg_read(reg); map_region(obj, 0x1400)
        set_xmm(UC_X86_REG_XMM0, 2.833333)
        run(addr, addr + 12)
        assert u.reg_read(UC_X86_REG_EAX) == want, (hex(addr), factor, u.reg_read(UC_X86_REG_EAX))
        assert abs(rf(obj + off) - 2.833333) < 1e-6
print('PASS: TH15 D5 Timer::sub and all 7 inlined countdowns expire at exact logical frames')

# D11: LaserManager deferred-deletion 2-bit counter at 0x441800 advances on boundary ticks only.
for major, init_flags, want_flags, want_pc in (
    (0, 0x101, 0x101, 0x441813),
    (0, 0x103, 0x103, 0x441813),
    (1, 0x101, 0x103, 0x441813),
    (1, 0x103, 0x105, 0x441834),
):
    reset(major)
    obj = u.reg_read(UC_X86_REG_ESI)
    wi(obj + 0xc, init_flags)
    u.reg_write(UC_X86_REG_ECX, init_flags)
    pc = run(0x4417fb, 0x441813, 0x441834)
    assert pc == want_pc and ri(obj + 0xc) == want_flags, (major, hex(init_flags), hex(pc), hex(ri(obj + 0xc)))
print('PASS: TH15 D11 LaserManager deferred-deletion counter advances on boundary ticks only')

# D12: Cancel/hit spark speed loads at 0x4197f2 (state 5) and 0x419c32 (Bullet::cancel) read g_logical.
for addr in (0x4197f2, 0x419c32):
    for logical in (1.0, 0.5):
        reset()
        wf(SPEED, 0.25 * logical); wf(meta['logical'], logical)
        run(addr, addr + 8)
        assert abs(get_xmm(UC_X86_REG_XMM0) - logical) < 1e-6, (hex(addr), logical, get_xmm(UC_X86_REG_XMM0))
print('PASS: TH15 D12 cancel/hit spark velocity reads g_logical at 0x4197f2 and 0x419c32')

# D13: All 4 pause-set and 4 pause-restore speed sites are patched to stubs.
for addr in (0x450f2b, 0x4510cc, 0x45126e, 0x4513f0, 0x45149a, 0x451540, 0x451590, 0x4529a0):
    op = u.mem_read(addr, 1)[0]
    assert op in (0xe8, 0xe9), f'pause speed site {addr:#x} not patched (op={op:#x})'
print('PASS: TH15 D13 all 8 pause speed set/restore sites are hooked')

# 0x419d0f: the grazed bullet's tint and shake, behind a switch, and single frame-45 event.
RNG = 0x4e9a40
map_region(RNG, 16)
def graze(on, t, prev=0):
    reset(); wi(meta['th15_graze_bullets'], on)
    b = u.reg_read(UC_X86_REG_EDI); map_region(b, 0x1500)
    wi(b + 0x1450, prev); wi(b + 0x1454, t); wi(b + 0x40, 0x40000); u.mem_write(RNG, bytes([1, 2, 3, 4, 5, 6, 7, 8]))
    pc = run(0x419d0f, 0x419d8e, 0x419d9b)
    return pc, ri(b + 0x40), bytes(u.mem_read(RNG, 8))
pc_on, flags_on, rng_on = graze(1, 10, 9)
pc_off, flags_off, rng_off = graze(0, 10, 9)
assert pc_on == pc_off == 0x419d8e
assert flags_on == 0x20000 and flags_off == 0x40000, (hex(flags_on), hex(flags_off))
assert rng_on == rng_off != bytes([1, 2, 3, 4, 5, 6, 7, 8]), 'the switch must not move the random stream'
init_rng = bytes([1, 2, 3, 4, 5, 6, 7, 8])
for on in (0, 1):
    assert graze(on, 0x2d, 0x2c)[0] == 0x419d9b, 'entering frame 45 runs the game\'s own event either way'
    pc, flags, rng = graze(on, 0x2d, 0x2d)
    assert pc == 0x419d8e and flags == 0x40000 and rng == init_rng, 'minor ticks on frame 45 must not drop extra items'
    pc, flags, rng = graze(on, 0x2e, 0x2d)
    assert pc == 0x419d8e and flags == 0x40000 and rng == init_rng
print('PASS: TH15 grazed-bullet tint and shake follow their switch; random stream and single frame-45 event preserved')

# Laser ex-wait [laser+0x5c8]-- (0x443240 LaserLine, 0x44586f LaserBeam, 0x448375 LaserCurve):
for addr, skip, reg in (
    (0x443240, 0x443251, UC_X86_REG_EBX),
    (0x44586f, 0x445880, UC_X86_REG_EBX),
    (0x448375, 0x448386, UC_X86_REG_ESI),
):
    for major in (0, 1):
        for init, want in ((5, 4 if major else 5), (0, 0)):
            reset(major)
            obj = u.reg_read(reg); map_region(obj, 0x1000)
            wi(obj + 0x5c8, init)
            assert run(addr, skip) == skip, (hex(addr), major, init)
            assert ri(obj + 0x5c8) == want, (hex(addr), major, init, ri(obj + 0x5c8))
print('PASS: TH15 laser ex-wait countdowns step on major ticks only')

# Laser graze % 3 checks (0x4437a1 LaserLine, 0x445c3f LaserBeam, 0x448852 LaserCurve):
for addr, graze_enter, skip in (
    (0x4437a1, 0x4437b0, 0x443826),
    (0x445c3f, 0x445c4e, 0x445cc4),
    (0x448852, 0x448861, 0x44887b),
):
    for major in (0, 1):
        for prev, cur, want in (
            (0xffffffff, 0, graze_enter),
            (0, 0, skip),
            (0, 1, skip),
            (1, 2, skip),
            (2, 3, graze_enter),
            (3, 3, skip),
        ):
            reset(major)
            obj = u.reg_read(UC_X86_REG_ESI); map_region(obj, 0x1000)
            wi(obj + 0x2c, prev); wi(obj + 0x30, cur)
            assert run(addr, graze_enter, skip) == want, (hex(addr), major, prev, cur)
print('PASS: TH15 laser graze % 3 checks require a timer integer advance')

# 0x45484f: the player's graze glow.
def glow(switch, handle, timer):
    reset(); wi(meta['th15_graze_glow'], switch)
    u.reg_write(UC_X86_REG_EDI, PL)
    wi(PL + 0x16228, handle); wi(PL + 0x1622c, timer - 1); wi(PL + 0x16230, timer); wf(PL + 0x16234, float(timer))
    return run(0x45484f, 0x45485c, 0x454a62)
assert glow(1, 0, 10) == 0x45485c and ri(PL + 0x16230) == 10
assert glow(1, 0, 0) == 0x454a62
assert glow(0, 0, 10) == 0x454a62 and ri(PL + 0x16230) == 0 and rf(PL + 0x16234) == 0.0 and ri(PL + 0x1622c) == 0xffffffff
assert glow(0, 77, 10) == 0x45485c and ri(PL + 0x16230) == 1 and rf(PL + 0x16234) == 1.0 and ri(PL + 0x16228) == 77
print('PASS: TH15 graze glow follows its switch, and an existing glow is handed to the game to delete')

# 0x4589d9: muzzle Motion::step (0x404050) at shot creation runs with logical speed.
u.mem_write(0x404050, b'\xa1' + struct.pack('<I', SPEED) + b'\xc3')
for factor, logical in ((0.25, 1.0), (0.5, 0.5), (1.0, 1.0)):
    reset(); wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
    run(0x4589d9, 0x4589de)
    assert u.reg_read(UC_X86_REG_EAX) == struct.unpack('<I', struct.pack('<f', logical))[0]
    assert abs(rf(SPEED) - factor * logical) < 1e-6
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH15 shot creation steps the muzzle by a whole frame')
