"""TH16 adapter machine-code regression tests. Requires Unicorn.
Usage: python tools/test_th16_stubs.py build/tests/fix_th16

Exercises every emitted TH16 stub on the harness's patched fixture of th16.exe.
"""
from x86_test_support import *

SPEED, RATE_TABLE = 0x4a5788, 0x490eb0
map_region(SPEED, 8)
assert ri(RATE_TABLE) == SPEED, 'rate table entry 0 must be the game speed'

def xmm(reg):
    return struct.unpack('<f', bytes(u.reg_read(reg).to_bytes(16, 'little')[:4]))[0]
def set_xmm(reg, value):
    u.reg_write(reg, int.from_bytes(struct.pack('<f', value) + bytes(12), 'little'))

# 0x41214b: bullet behaviour wait counter [esi+0x24]--, gated on outer timer +0x144c/+0x1450.
for changed in (0, 1):
    for wait in (0, 5):
        reset()
        b = u.reg_read(UC_X86_REG_ESI)
        wi(b + 0x144c, 10); wi(b + 0x1450, 11 if changed else 10); wi(b + 0x24, wait)
        pc = run(0x41214b, 0x412156)
        assert pc == 0x412156
        want = (wait - 1) if (changed and wait > 0) else wait
        assert ri(b + 0x24) == want, (changed, wait, ri(b + 0x24))
print('PASS: TH16 bullet behaviour wait counter ticks once per frame')

# 0x412440: bullet tail wait [esi+0x24]-- and collision countdown [esi+0xc58]--.
for changed in (0, 1):
    for wait, col in ((0, 0), (4, 3), (0, -1)):
        reset()
        b = u.reg_read(UC_X86_REG_ESI)
        wi(b + 0x144c, 7); wi(b + 0x1450, 8 if changed else 7)
        wi(b + 0x24, wait); wi(b + 0xc58, col)
        pc = run(0x412440, 0x41245c)
        assert pc == 0x41245c
        want_w = (wait - 1) if (changed and wait > 0) else wait
        want_c = (col - 1) if (changed and col > 0) else col
        assert ri(b + 0x24) == (want_w & 0xffffffff), (changed, wait, ri(b + 0x24))
        assert ri(b + 0xc58) == (want_c & 0xffffffff), (changed, col, ri(b + 0xc58))
print('PASS: TH16 bullet tail wait and collision countdown tick once per frame')

# 0x4121f9: bullet state 5 cancel effect spawns only when outer timer == 3 AND changed.
for prev, cur, want in (
    (1, 2, 0x412326),   # < 3 -> jl 0x412326
    (2, 3, 0x41220e),   # == 3 and changed -> spawn cancel effect
    (3, 3, 0x4122bf),   # == 3 and unchanged -> motion only
    (3, 4, 0x4122bf),   # > 3 -> motion only
):
    reset()
    b = u.reg_read(UC_X86_REG_ESI)
    wi(b + 0x144c, prev); wi(b + 0x1450, cur)
    pc = run(0x4121f9, 0x41220e, 0x4122bf, 0x412326)
    assert pc == want, (prev, cur, hex(pc), hex(want))
print('PASS: TH16 bullet state 5 cancel spawns once on frame 3')

# 0x412008: bullet state 2 -> 1 promotion, boundary tick only.
for major in (0, 1):
    reset(major)
    b = u.reg_read(UC_X86_REG_ESI)
    u.mem_write(b + 0xc72, struct.pack('<H', 2))
    pc = run(0x412008, 0x412014, 0x412326)
    assert pc == (0x412014 if major else 0x412326), (major, hex(pc))
    state = struct.unpack('<H', u.mem_read(b + 0xc72, 2))[0]
    assert state == (1 if major else 2), (major, state)
print('PASS: TH16 bullet state 2 -> 1 promotion runs on boundary tick only')

# D5: Timer::dec scaled path (0x40d4db) + 6 inlined Bullet/Laser countdowns.
# At 60 Hz (g_factor == 1.0f), exact stock truncation; under sub-stepping, ceil(f - 0.001f)
# preserving xmm0 bit-for-bit.
D5_SITES = [
    (0x40d4db, 0x40d4e4, UC_X86_REG_ECX, 0x8),
    (0x41634b, 0x416357, UC_X86_REG_EBX, 0x12c0),
    (0x4330b6, 0x4330c2, UC_X86_REG_EBX, 0x1f4),
    (0x43330d, 0x433319, UC_X86_REG_EBX, 0x5a8),
    (0x43339c, 0x4333a8, UC_X86_REG_EBX, 0x5bc),
    (0x43795b, 0x437967, UC_X86_REG_ESI, 0x1f4),
    (0x437c10, 0x437c1c, UC_X86_REG_ESI, 0x5a8),
]
for addr, end, base_reg, f_off in D5_SITES:
    for factor, val, want_i in (
        (1.0,  0.8333333, 0),   # 60 Hz: stock trunc
        (1.0,  2.5,       2),
        (1.0, -0.2,       0),
        (0.25, 0.8333333, 1),   # sub-step: ceil(f - 0.001f)
        (0.25, 0.002,     1),
        (0.25, 0.0005,    0),   # zero-drift absorption <= 0.001f
        (0.25, 0.0,       0),
        (0.25,-0.25,      0),
        (0.25, 2.0005,    2),
        (0.25, 2.002,     3),
    ):
        reset(); wf(meta['factor'], factor)
        obj = u.reg_read(base_reg)
        set_xmm(UC_X86_REG_XMM0, val)
        in_bits = struct.unpack('<I', struct.pack('<f', val))[0]
        assert run(addr, end) == end, (hex(addr), factor, val)
        got_i = struct.unpack('<i', struct.pack('<I', u.reg_read(UC_X86_REG_EAX)))[0]
        assert got_i == want_i, (hex(addr), factor, val, got_i, want_i)
        assert ri(obj + f_off) == in_bits, f'{hex(addr)} stored float altered'
        assert struct.unpack('<I', struct.pack('<f', xmm(UC_X86_REG_XMM0)))[0] == in_bits
        assert u.reg_read(UC_X86_REG_ESP) == STACK
# Full 360 Hz 3-frame countdown must hit 0 on tick 18 (not tick 13).
reset(); wf(meta['factor'], 1.0 / 6.0)
fval = 3.0; hit = None
for tick in range(1, 25):
    fval -= 1.0 / 6.0
    set_xmm(UC_X86_REG_XMM0, fval)
    run(0x40d4db, 0x40d4e4)
    if u.reg_read(UC_X86_REG_EAX) == 0:
        hit = tick; break
assert hit == 18, f'3-frame countdown at 360 Hz hit 0 on tick {hit}, expected 18'
print('PASS: TH16 Timer::dec and all 6 inlined countdowns use exact sub-step ceiling (D5)')

# D2A/D2B: Bullet ex_moveto frame-0 start_pos capture (0x416019) & vel /= g_factor (0x4160a8).
for prev, cur, want in ((-1, 0, 0x416021), (0, 0, 0x416035)):
    reset()
    b = u.reg_read(UC_X86_REG_ESI)
    wi(b + 0x11e0, prev); wi(b + 0x11e4, cur)
    wf(b + 0xc20, 12.5); wf(b + 0xc24, -7.25)
    pc = run(0x416019, 0x416021, 0x416035)
    assert pc == want, (prev, cur, hex(pc))
for factor in (1.0, 0.25):
    reset(); wf(meta['factor'], factor)
    b = u.reg_read(UC_X86_REG_ESI)
    wf(b + 0xc2c, 2.0); wf(b + 0xc30, -4.0); wf(b + 0xc34, 1.0)
    set_xmm(UC_X86_REG_XMM1, 77.0); set_xmm(UC_X86_REG_XMM2, 88.0)
    assert run(0x4160a8, 0x4160b0) == 0x4160b0
    assert abs(rf(b + 0xc2c) - 2.0 / factor) < 1e-5
    assert abs(rf(b + 0xc30) - (-4.0) / factor) < 1e-5
    assert abs(rf(b + 0xc34) - 1.0 / factor) < 1e-5
    assert abs(xmm(UC_X86_REG_XMM3) - 2.0 / factor) < 1e-5
    assert xmm(UC_X86_REG_XMM1) == 77.0 and xmm(UC_X86_REG_XMM2) == 88.0
print('PASS: TH16 Bullet ex_moveto guards frame-0 start_pos and scales velocity (D2A/D2B)')

# D2C: Interp3::step (0x406f1b) & Interp1::step (0x41729d) modes 7, 0x11, and fallthrough 8.
for factor in (1.0, 0.25):
    # Interp3 mode 7: cur += vel * g_factor, out = cur
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 7)
    for i, (c, v) in enumerate(((10.0, 2.0), (20.0, -4.0), (30.0, 8.0))):
        wf(it + i * 4, c); wf(it + 0xc + i * 4, v)
    assert run(0x406f1b, 0x407181) == 0x407181
    for i, (c, v) in enumerate(((10.0, 2.0), (20.0, -4.0), (30.0, 8.0))):
        want = c + v * factor
        assert abs(rf(it + i * 4) - want) < 1e-5 and abs(rf(it + 0x30 + i * 4) - want) < 1e-5
    # Interp3 mode 0x11: cur += vel * g_factor; vel += accel * g_factor
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 0x11)
    for i, (c, v, a) in enumerate(((1.0, 4.0, 0.8), (2.0, -2.0, 0.4), (3.0, 0.0, -1.2))):
        wf(it + i * 4, c); wf(it + 0x24 + i * 4, v); wf(it + 0xc + i * 4, a)
    assert run(0x406f1b, 0x407181) == 0x407181
    for i, (c, v, a) in enumerate(((1.0, 4.0, 0.8), (2.0, -2.0, 0.4), (3.0, 0.0, -1.2))):
        wc, wv = c + v * factor, v + a * factor
        assert abs(rf(it + i * 4) - wc) < 1e-5 and abs(rf(it + 0x30 + i * 4) - wc) < 1e-5
        assert abs(rf(it + 0x24 + i * 4) - wv) < 1e-5
    # Interp3 fallthrough mode 8 -> 0x406feb
    reset(); u.reg_write(UC_X86_REG_ECX, 8); u.reg_write(UC_X86_REG_EAX, 0x55)
    assert run(0x406f1b, 0x406feb) == 0x406feb and u.reg_read(UC_X86_REG_EAX) == 0x55

    # Interp1 mode 7 & 0x11 & fallthrough 8
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 7)
    wf(it + 0, 5.0); wf(it + 4, 2.0)
    assert run(0x41729d, 0x4172b4) == 0x4172b4
    assert abs(rf(it + 0) - (5.0 + 2.0 * factor)) < 1e-5 and abs(rf(it + 0x10) - (5.0 + 2.0 * factor)) < 1e-5
    assert abs(xmm(UC_X86_REG_XMM0) - (5.0 + 2.0 * factor)) < 1e-5
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 0x11)
    wf(it + 0, 5.0); wf(it + 0xc, 4.0); wf(it + 4, -0.8)
    assert run(0x41729d, 0x4172b4) == 0x4172b4
    assert abs(rf(it + 0) - (5.0 + 4.0 * factor)) < 1e-5 and abs(rf(it + 0x10) - (5.0 + 4.0 * factor)) < 1e-5
    assert abs(rf(it + 0xc) - (4.0 - 0.8 * factor)) < 1e-5
    assert abs(xmm(UC_X86_REG_XMM0) - (5.0 + 4.0 * factor)) < 1e-5
    reset(); u.reg_write(UC_X86_REG_ECX, 8); u.reg_write(UC_X86_REG_EAX, 0x77); set_xmm(UC_X86_REG_XMM6, 9.5)
    assert run(0x41729d, 0x4172e3) == 0x4172e3
    assert u.reg_read(UC_X86_REG_EAX) == 0x77 and xmm(UC_X86_REG_XMM6) == 9.5
print('PASS: TH16 Interp3::step and Interp1::step modes 7 and 0x11 scale by g_factor (D2C)')

# D11: LaserManager deferred-deletion counter bitfield ([esi+0xc]&6) += 2, boundary tick only.
for major in (0, 1):
    reset(major)
    obj = u.reg_read(UC_X86_REG_ESI)
    wi(obj + 0xc, 0x12340001)   # bitfield bits 1..2 == 0, other bits set
    u.reg_write(UC_X86_REG_EAX, 0x12340001)
    assert run(0x43152d, 0x431539) == 0x431539
    want = 0x12340003 if major else 0x12340001
    assert ri(obj + 0xc) == want, (major, hex(ri(obj + 0xc)), hex(want))
print('PASS: TH16 LaserManager deferred-deletion counter increments on boundary tick only (D11)')

# D12: Bullet cancel/hit spark drift (0x412254, 0x4125d8) loads g_logical into xmm0.
for addr in (0x412254, 0x4125d8):
    for logical in (1.0, 0.5):
        reset(); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
        assert run(addr, addr + 8) == addr + 8
        assert xmm(UC_X86_REG_XMM0) == logical, (hex(addr), logical, xmm(UC_X86_REG_XMM0))
print('PASS: TH16 Bullet cancel/hit spark velocity uses g_logical (D12)')

# D13: Pause open (SPEED_PAUSE_SET) and close (SPEED_PAUSE_RESTORE) route to distinct shared
# stubs (separate from SPEED_ONE_PERM/TEMP) and preserve all GPRs, XMMs, EFLAGS, and ESP.
def call_target(addr, size):
    raw = bytes(u.mem_read(addr, size))
    assert raw[0] == 0xe8 and raw[5:] == b'\x90' * (size - 5), (hex(addr), raw.hex())
    return (addr + 5 + struct.unpack('<i', raw[1:5])[0]) & 0xffffffff

perm_stub = call_target(0x42cbfb, 10)
temp_stub = call_target(0x45f9b9, 10)
open_sites = (0x43f1cb, 0x43f325, 0x43f4d6, 0x43f662)
close_sites = (0x43f6da, 0x43f780, 0x43f7d0, 0x440b29)
open_stubs = {call_target(s, 10) for s in open_sites}
close_stubs = {call_target(s, 8) for s in close_sites}
assert len(open_stubs) == 1 and len(close_stubs) == 1
open_stub, close_stub = next(iter(open_stubs)), next(iter(close_stubs))
assert len({perm_stub, temp_stub, open_stub, close_stub}) == 4
open_fn = call_target(open_stub + 48, 5)
close_fn = call_target(close_stub + 48, 5)
assert open_fn != close_fn
for fn in (open_fn, close_fn):
    map_region(fn, 16); u.mem_write(fn, b'\xc3')
seen_calls = []
def on_speed_call(uc, address, size, unused):
    if address in (open_fn, close_fn): seen_calls.append(address)
h_speed = u.hook_add(UC_HOOK_CODE, on_speed_call)
for site, size, want_fn in [(s, 10, open_fn) for s in open_sites] + [(s, 8, close_fn) for s in close_sites]:
    reset(); seen_calls.clear()
    saved_regs = [u.reg_read(r) for r in regs]; saved_flags = u.reg_read(UC_X86_REG_EFLAGS)
    set_xmm(UC_X86_REG_XMM0, 3.25); set_xmm(UC_X86_REG_XMM1, -7.5)
    assert run(site, site + size) == site + size
    assert seen_calls == [want_fn], (hex(site), [hex(x) for x in seen_calls], hex(want_fn))
    assert [u.reg_read(r) for r in regs] == saved_regs
    assert u.reg_read(UC_X86_REG_ESP) == STACK and u.reg_read(UC_X86_REG_EFLAGS) == saved_flags
    assert abs(xmm(UC_X86_REG_XMM0) - 3.25) < 1e-6 and abs(xmm(UC_X86_REG_XMM1) + 7.5) < 1e-6
u.hook_del(h_speed)
print('PASS: TH16 all 8 pause speed sites route to distinct set/restore stubs preserving GPR/XMM/flags (D13)')

# 0x42f553: item state 6 despawn countdown [edi+0xc60]--, gated on timer +0xc28/+0xc2c.
for changed in (0, 1):
    for cnt in (5, 0):
        reset()
        it = u.reg_read(UC_X86_REG_EDI)
        wi(it + 0xc28, 2); wi(it + 0xc2c, 3 if changed else 2); wi(it + 0xc60, cnt)
        pc = run(0x42f553, 0x42f560, 0x43005f)
        if not changed:
            assert pc == 0x43005f and ri(it + 0xc60) == cnt
        elif cnt > 0:
            assert pc == 0x43005f and ri(it + 0xc60) == cnt - 1
        else:
            assert pc == 0x42f560 and ri(it + 0xc60) == 0xffffffff
print('PASS: TH16 item state 6 despawn countdown ticks once per frame')

# 0x42f981: item state 1 wait countdown [edi+0xc60], skipping to 0x430057 (reloads xmm5).
for changed in (0, 1):
    for cnt in (0, 1, 3):
        reset()
        it = u.reg_read(UC_X86_REG_EDI)
        wi(it + 0xc28, 4); wi(it + 0xc2c, 5 if changed else 4); wi(it + 0xc60, cnt)
        pc = run(0x42f981, 0x42f99a, 0x42f9a6, 0x430057)
        if cnt <= 0:
            assert pc == 0x42f9a6 and ri(it + 0xc60) == cnt
        elif not changed:
            assert pc == 0x430057 and ri(it + 0xc60) == cnt
        elif cnt == 1:
            assert pc == 0x42f99a and ri(it + 0xc60) == 0
        else:
            assert pc == 0x430057 and ri(it + 0xc60) == cnt - 1
print('PASS: TH16 item state 1 wait countdown ticks once per frame')

# 0x4300a3: item graze slow-down recovery ([ecx+0xe4b974] += [0x494438] * g_factor).
ITEMS = 0x21000000
map_region(ITEMS + 0xe4b974, 16)
step = rf(0x494438)
assert step > 0
for factor in (1.0, 0.25, 1.0 / 6.0):
    reset(); wf(meta['factor'], factor)
    u.reg_write(UC_X86_REG_ECX, ITEMS); set_xmm(UC_X86_REG_XMM0, 0.3)
    run(0x4300a3, 0x4300b3)
    got = rf(ITEMS + 0xe4b974)
    assert abs(got - (0.3 + step * factor)) < 1e-6, (factor, got)
print('PASS: TH16 item graze slow-down recovers per frame, not per tick')

# 0x42f723: TH16 season item state 3 scatter deceleration ([edi+0xc20] -= xmm5 * g_factor).
for factor in (1.0, 0.25, 1.0 / 6.0):
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_EDI)
    wf(it + 0xc20, 2.5); set_xmm(UC_X86_REG_XMM5, 0.03)
    pc = run(0x42f723, 0x42f72f)
    assert pc == 0x42f72f
    assert abs(xmm(UC_X86_REG_XMM0) - (2.5 - 0.03 * factor)) < 1e-6, (factor, xmm(UC_X86_REG_XMM0))
    assert abs(xmm(UC_X86_REG_XMM5) - 0.03) < 1e-6, 'xmm5 must be preserved'
print('PASS: TH16 season item state 3 scatter decelerates per frame, not per tick')

# C7: Item magnet pull acceleration (+0.2f * g_factor at 0x42f939 & 0x42fd05), preserving xmm1.
mag_step = rf(0x494458)
assert abs(mag_step - 0.2) < 1e-6
for addr in (0x42f939, 0x42fd05):
    for factor in (1.0, 0.25, 1.0 / 6.0):
        reset(); wf(meta['factor'], factor)
        set_xmm(UC_X86_REG_XMM0, 3.0); set_xmm(UC_X86_REG_XMM1, 42.5)
        assert run(addr, addr + 8) == addr + 8
        assert abs(xmm(UC_X86_REG_XMM0) - (3.0 + mag_step * factor)) < 1e-6
        assert xmm(UC_X86_REG_XMM1) == 42.5, 'xmm1 must be preserved'
        assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 item magnet pull acceleration scales by g_factor (C7)')

# 0x44259c: Player::update state dispatch (alive = 1 on every tick; others boundary only).
TABLE, TAIL = 0x443708, 0x442a20
targets = [ri(TABLE + 4 * i) for i in range(5)]
for major in (0, 1):
    for state in range(5):
        reset(major)
        u.reg_write(UC_X86_REG_EAX, state)
        want = targets[state] if (major or state == 1) else TAIL
        assert run(0x44259c, *set(targets) | {TAIL}) == want, (major, state)
        assert u.reg_read(UC_X86_REG_EAX) == state and u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 player states other than alive run on boundary tick only')

# 0x4420b5 / 0x4420bd: memory-operand cvttss2si movement truncations (y -> eax, x -> ecx).
reset(); wf(meta['factor'], 1.0)
pl = u.reg_read(UC_X86_REG_EDI)
wf(pl + 0x16664, -3.5); wf(pl + 0x16660, 2.75)
run(0x4420b5, 0x4420c5)
assert u.reg_read(UC_X86_REG_EAX) == (-3 & 0xffffffff) and u.reg_read(UC_X86_REG_ECX) == 2
assert rf(meta['residual']) == 0.0 and rf(meta['residual'] + 4) == 0.0, 'no residual at stock speed'
reset(); wf(meta['factor'], 0.25)
tx = ty = 0
for _ in range(4):
    pl = u.reg_read(UC_X86_REG_EDI)
    wf(pl + 0x16664, -7.0 * 0.25); wf(pl + 0x16660, 5.0 * 0.25)
    set_xmm(UC_X86_REG_XMM0, 123.0); set_xmm(UC_X86_REG_XMM1, 456.0)
    run(0x4420b5, 0x4420c5)
    ty += struct.unpack('<i', struct.pack('<I', u.reg_read(UC_X86_REG_EAX)))[0]
    tx += struct.unpack('<i', struct.pack('<I', u.reg_read(UC_X86_REG_ECX)))[0]
    assert xmm(UC_X86_REG_XMM0) == 123.0 and xmm(UC_X86_REG_XMM1) == 456.0
    assert u.reg_read(UC_X86_REG_ESP) == STACK
assert (tx, ty) == (5, -7), (tx, ty)
print('PASS: TH16 movement carries the truncation residual across ticks')

# C1/C6/C8/S6: Player life-state timer (0x443404) ticks ONLY on boundary ticks by g_logical,
# loading xmm1 = [0x4944d8] (1.0f) on minor skip; 0x442717 guards frame-3 drops on prev != cur;
# 0x4428c9 wraps lives < 0 Timer::tick with [SPEED] = g_logical; native 0x445a50 works cleanly.
for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
        pl = u.reg_read(UC_X86_REG_EDI)
        wi(pl + 0x624, 2); wi(pl + 0x628, 3); wf(pl + 0x62c, 3.0); wi(pl + 0x630, 0)
        u.reg_write(UC_X86_REG_EAX, 0)
        set_xmm(UC_X86_REG_XMM1, -99.0); set_xmm(UC_X86_REG_XMM2, rf(0x4944d4))
        assert run(0x443404, 0x443472) == 0x443472
        assert xmm(UC_X86_REG_XMM1) == rf(0x4944d8), 'xmm1 must be 1.0f for following timer'
        if not major:
            assert ri(pl + 0x624) == 2 and ri(pl + 0x628) == 3 and rf(pl + 0x62c) == 3.0
        else:
            assert ri(pl + 0x624) == 3
            assert abs(rf(pl + 0x62c) - (3.0 + logical)) < 1e-6
            assert ri(pl + 0x628) == int(3.0 + logical)
# Multi-rate sweep: deathbomb window (cur < 8) is exact 8 frames and frame 3 fires ONCE.
for rate, logical in ((60, 1.0), (75, 1.0), (144, 1.0), (160, 1.0), (160, 0.5), (165, 1.0), (360, 1.0)):
    reset(); wf(meta['logical'], logical)
    pl = u.reg_read(UC_X86_REG_EDI)
    wi(pl + 0x624, 0xffffffff); wi(pl + 0x628, 0); wf(pl + 0x62c, 0.0)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    frame3_hits = 0; db_frames = 0
    for i in range(len(starts) - 1):
        major = (i == 0) or (starts[i] // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        dt = (starts[i + 1] - starts[i]) / 256.0
        wf(meta['factor'], dt); wf(SPEED, logical * dt)
        if major:
            if ri(pl + 0x628) < 8: db_frames += 1
            if run(0x442717, 0x442724, 0x442895) == 0x442724: frame3_hits += 1
        u.reg_write(UC_X86_REG_EAX, 0); set_xmm(UC_X86_REG_XMM2, rf(0x4944d4))
        run(0x443404, 0x443472)
        if ri(pl + 0x628) >= 10: break
    assert frame3_hits == 1, (rate, logical, frame3_hits)
    assert db_frames == int(8 / logical), (rate, logical, db_frames)
# 0x4428c9: lives < 0 Timer::tick wrapper runs REAL 0x406190 (ret 4) with [SPEED] = g_logical.
for logical in (1.0, 0.5):
    reset(1); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
    t = u.reg_read(UC_X86_REG_ECX)
    wi(t + 0, 2); wi(t + 4, 3); wf(t + 8, 3.0); wi(t + 0xc, 0)
    u.reg_write(UC_X86_REG_ESP, STACK - 4); wi(STACK - 4, 0)
    assert run(0x4428c9, 0x4428ce) == 0x4428ce
    assert ri(t + 0) == 3 and abs(rf(t + 8) - (3.0 + logical)) < 1e-6 and ri(t + 4) == int(3.0 + logical)
    assert abs(rf(SPEED) - 0.25 * logical) < 1e-6 and u.reg_read(UC_X86_REG_ESP) == STACK
# Native unhooked 0x445a50: shot-vs-enemy guard reads native cur != prev cleanly.
for prev, cur, want in ((2, 3, 0x445a63), (3, 3, 0x445a58)):
    reset(1); pl = u.reg_read(UC_X86_REG_EBX)
    wi(pl + 0x624, prev); u.reg_write(UC_X86_REG_EAX, cur)
    assert run(0x445a50, 0x445a58, 0x445a63) == want
print('PASS: TH16 player state_timer, deathbomb window, frame-3 drops, and native hit guard (C1/C6/C8/S6)')

# 0x442bda: invincibility blink holds across minor ticks (-> 0x442d7f) and uses native cur != prev on major.
for major in (0, 1):
    for prev, cur in ((10, 11), (11, 11)):
        reset(major)
        pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x624, prev); wi(pl + 0x628, cur)
        pc = run(0x442bda, 0x442be8, 0x442c19, 0x442d7f)
        if not major:
            assert pc == 0x442d7f, (major, prev, cur, hex(pc))
        else:
            assert pc == (0x442be8 if cur != prev else 0x442c19), (major, prev, cur, hex(pc))
            if cur != prev: assert u.reg_read(UC_X86_REG_EAX) == cur
print('PASS: TH16 invincibility blink holds on minor ticks and uses native cur!=prev on major')

# 0x4421be: focus counter [edi+0x16684]++ on boundary ticks only.
for major in (0, 1):
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x16684, 9)
    run(0x4421be, 0x4421c4)
    assert ri(pl + 0x16684) == (10 if major else 9), (major, ri(pl + 0x16684))
print('PASS: TH16 focus counter increments on boundary ticks only')

# 0x442416: options exponential approach (main + sub-season), boundary tick only (counter in EAX).
for major in (0, 1):
    for count in (0x10, 0x1e):
        reset(major); u.reg_write(UC_X86_REG_EAX, count)
        pc = run(0x442416, 0x44241f, 0x4424c4)
        assert pc == (0x44241f if (major and count >= 0x1e) else 0x4424c4), (major, count, hex(pc))
print('PASS: TH16 option approach runs on boundary tick only')

# 0x442d7f: TH16 player speed modifier reset ([edi+0x16688] = 1.0f), boundary tick only.
for major in (0, 1):
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI); wf(pl + 0x16688, 1.5)
    pc = run(0x442d7f, 0x442d89)
    assert pc == 0x442d89
    assert rf(pl + 0x16688) == (1.0 if major else 1.5), (major, rf(pl + 0x16688))
print('PASS: TH16 player speed modifier reset runs on boundary tick only')

# S13: Damage-volume / shot-array loop head (0x442a20) skips to 0x442b48 on minor ticks;
# 0x442a40 swaps [SPEED] = g_logical and g_factor = 1.0f around 0x402ff0 and 0x403110.
for major in (0, 1):
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI)
    pc = run(0x442a20, 0x442a26, 0x442b48)
    assert pc == (0x442a26 if major else 0x442b48), (major, hex(pc))
    if major: assert u.reg_read(UC_X86_REG_EAX) == pl + 0xd114
SCR = BOOT + 0x300
# 0x402ff0 records [SPEED], [g_factor], ecx at SCR+0..+8; 0x403110 records at SCR+12..+20.
def make_rec(base):
    return (
        b'\xa1' + struct.pack('<I', SPEED) + b'\xa3' + struct.pack('<I', base) +
        b'\xa1' + struct.pack('<I', meta['factor']) + b'\xa3' + struct.pack('<I', base + 4) +
        b'\x89\x0d' + struct.pack('<I', base + 8) + b'\xc3'
    )
u.mem_write(0x402ff0, make_rec(SCR))
u.mem_write(0x403110, make_rec(SCR + 12))
for logical in (1.0, 0.5):
    reset(1); wf(meta['logical'], logical); wf(meta['factor'], 0.25); wf(SPEED, 0.25 * logical)
    edi = u.reg_read(UC_X86_REG_EDI); u.reg_write(UC_X86_REG_ECX, edi - 0x4c)
    assert run(0x442a40, 0x442a4d) == 0x442a4d
    assert rf(SCR) == logical and rf(SCR + 4) == 1.0 and ri(SCR + 8) == edi - 0x4c
    assert rf(SCR + 12) == logical and rf(SCR + 16) == 1.0 and ri(SCR + 20) == edi - 0x4c
    assert abs(rf(SPEED) - 0.25 * logical) < 1e-6 and rf(meta['factor']) == 0.25
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 damage-volume loop gates to boundary ticks with logical speed (S13)')

# 0x442ad4: shot hit-cadence timer ticks one whole frame on boundary tick only.
for major in (0, 1):
    reset(major); wf(SPEED, 0.25); wf(meta['logical'], 1.0)
    t = u.reg_read(UC_X86_REG_EDI)
    wi(t - 8, 9); wi(t - 4, 7); wf(t, 7.0); wi(t + 4, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x442ad4, 0x442b16)
    assert ri(t - 8) == 7, 'prev must be updated to integer on every tick'
    assert xmm(UC_X86_REG_XMM0) == (6.0 if major else 7.0), (major, xmm(UC_X86_REG_XMM0))
print('PASS: TH16 shot cadence counts down a whole frame on boundary tick only')

# 0x445759: weapon update callback dispatch (main + seasonal shots).
FAKE_CB = BOOT + 0x200
SCRATCH = BOOT + 0x280
cb_code = (
    b'\x8b\x15' + struct.pack('<I', SPEED) +
    b'\x89\x15' + struct.pack('<I', SCRATCH) +
    b'\x89\x0d' + struct.pack('<I', SCRATCH + 4) +
    b'\xb8' + struct.pack('<I', 0x42) +
    b'\xc3'
)
u.mem_write(FAKE_CB, cb_code)
for major in (0, 1):
    for present in (0, 1):
        for logical in (1.0, 0.5):
            reset(major)
            wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
            wi(SCRATCH, 0); wi(SCRATCH + 4, 0)
            w = u.reg_read(UC_X86_REG_EDI)
            wi(w + 0x2c, FAKE_CB if present else 0)
            ebp = STACK + 0x100
            u.reg_write(UC_X86_REG_EBP, ebp)
            wi(ebp - 0x38, 0x12345678)
            pc = run(0x445759, 0x445765, 0x44576d)
            if major and present:
                assert pc == 0x445765, (major, present, hex(pc))
                assert u.reg_read(UC_X86_REG_EAX) == 0x42
                assert rf(SCRATCH) == logical
                assert ri(SCRATCH + 4) == 0x12345678
                assert abs(rf(SPEED) - 0.25 * logical) < 1e-6
            else:
                assert pc == 0x44576d, (major, present, hex(pc))
                assert ri(SCRATCH) == 0
            assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 weapon callbacks run on boundary tick with logical speed')

# 0x4451eb: muzzle Motion::step (0x402ff0) at shot creation runs with logical speed.
u.mem_write(0x402ff0, b'\xa1' + struct.pack('<I', SPEED) + b'\xc3')
for factor, logical in ((0.25, 1.0), (0.5, 0.5), (1.0, 1.0)):
    reset(); wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
    run(0x4451eb, 0x4451f0)
    assert u.reg_read(UC_X86_REG_EAX) == struct.unpack('<I', struct.pack('<f', logical))[0], (factor, logical)
    assert abs(rf(SPEED) - factor * logical) < 1e-6
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 shot creation steps the muzzle by a whole frame')

# S5: Player::fire_bullets unique caller (0x4435ae -> 0x4455d0): skips on minor ticks;
# on major ticks swaps [SPEED] = g_logical and g_factor = 1.0f and restores both.
u.mem_write(0x4455d0, make_rec(SCR))
for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major); wf(meta['logical'], logical); wf(meta['factor'], 0.25); wf(SPEED, 0.25 * logical)
        wi(SCR, 0); wi(SCR + 4, 0); wi(SCR + 8, 0)
        u.reg_write(UC_X86_REG_ECX, 0x11223344)
        assert run(0x4435ae, 0x4435b3) == 0x4435b3
        if major:
            assert rf(SCR) == logical and rf(SCR + 4) == 1.0 and ri(SCR + 8) == 0x11223344
        else:
            assert ri(SCR) == 0 and ri(SCR + 4) == 0 and ri(SCR + 8) == 0
        assert abs(rf(SPEED) - 0.25 * logical) < 1e-6 and rf(meta['factor']) == 0.25
        assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 Player::fire_bullets runs on boundary ticks with logical speed (S5)')

# 0x4459b5: weapon timer (ESI = weapon+0x10; prev -4, int +0, float +4) ticks on boundary tick only.
for major in (0, 1):
    reset(major); wf(SPEED, 0.25); wf(meta['logical'], 1.0)
    t = u.reg_read(UC_X86_REG_ESI)
    wi(t - 4, 3); wi(t, 5); wf(t + 4, 5.0); wi(t + 8, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x4459b5, 0x4459f8)
    assert ri(t - 4) == 5, 'prev must be set to integer on every tick'
    assert ri(t) == (6 if major else 5) and rf(t + 4) == (6.0 if major else 5.0), (major, ri(t), rf(t + 4))
print('PASS: TH16 weapon timer advances a whole frame on boundary tick only')

# Frame calls, latency_cmp, runner entry/return, and R2 sprite_round_sites (frndint at scale=1).
for call_site in (0x459f79, 0x459f97, 0x459fa3):
    assert u.mem_read(call_site, 1) == b'\xe8', f'frame call {hex(call_site)} must remain a call'
assert bytes(u.mem_read(0x45af90, 7)) == bytes.fromhex('80 3d c9 12 4c 00 7f')
assert u.mem_read(0x401460, 1) == b'\xe9'
assert bytes(u.mem_read(0x40156f, 1)) == b'\xc3'
for rs in (0x465359, 0x465367, 0x465375, 0x465383):
    assert bytes(u.mem_read(rs, 2)) == b'\xd9\xfc', f'sprite round site {hex(rs)} expected frndint'
print('PASS: TH16 frame calls, latency_cmp, runner entry/return, and R2 round sites verified')

# Laser ex-wait [laser+0x5c8]-- (0x4330c8 LaserLine, 0x43532f LaserBeam, 0x43796d LaserCurve):
for addr, skip, reg in (
    (0x4330c8, 0x4330d9, UC_X86_REG_EBX),
    (0x43532f, 0x435340, UC_X86_REG_EBX),
    (0x43796d, 0x43797e, UC_X86_REG_ESI),
):
    for major in (0, 1):
        for init, want in ((5, 4 if major else 5), (0, 0)):
            reset(major)
            obj = u.reg_read(reg); map_region(obj, 0x1000)
            wi(obj + 0x5c8, init)
            assert run(addr, skip) == skip, (hex(addr), major, init)
            assert ri(obj + 0x5c8) == want, (hex(addr), major, init, ri(obj + 0x5c8))
print('PASS: TH16 laser ex-wait countdowns step on major ticks only')

# Laser graze % 3 checks (0x433671 LaserLine, 0x4356ff LaserBeam, 0x437e83 LaserCurve):
for addr, graze_enter, skip in (
    (0x433671, 0x433680, 0x4336f6),
    (0x4356ff, 0x43570e, 0x435784),
    (0x437e83, 0x437e96, 0x437df8),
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
print('PASS: TH16 laser graze % 3 checks require a timer integer advance')
