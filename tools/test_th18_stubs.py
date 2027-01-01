"""TH18 adapter machine-code regression tests. Requires Unicorn.
Usage: python tools/test_th18_stubs.py build/tests/fix_th18

The emitted stubs, run on the harness's copy of the executable. The C-side hooks (the replay
wrappers, the catch-up tick) are exercised by the demo-trace runs in docs/games/TH18_DEVNOTES.md.
"""
from x86_test_support import *

SPEED, RATE_TABLE = 0x4ccbf0, 0x4b35c0
map_region(SPEED, 8)
assert ri(RATE_TABLE) == SPEED, 'rate table entry 0 must be the game speed'

def xmm(reg):
    return struct.unpack('<f', bytes(u.reg_read(reg).to_bytes(16, 'little')[:4]))[0]
def set_xmm(reg, value):
    u.reg_write(reg, int.from_bytes(struct.pack('<f', value) + bytes(12), 'little'))

def make_rec(base):
    return (
        b'\xa1' + struct.pack('<I', SPEED) + b'\xa3' + struct.pack('<I', base) +
        b'\xa1' + struct.pack('<I', meta['factor']) + b'\xa3' + struct.pack('<I', base + 4) +
        b'\x89\x0d' + struct.pack('<I', base + 8) + b'\xc3'
    )

# D5: Timer::dec scaled path (0x40979c) + 6 inlined Bullet/Laser countdowns.
D5_SITES = [
    (0x40979c, 0x4097a5, UC_X86_REG_ECX, 0x8),
    (0x4244fa, 0x424506, UC_X86_REG_ESI, 0xc2c),
    (0x42457f, 0x42458b, UC_X86_REG_ESI, 0xe6c),
    (0x4289e9, 0x4289f5, UC_X86_REG_EBX, 0xddc),
    (0x44a643, 0x44a64f, UC_X86_REG_EBX, 0x1f4),
    (0x44f5b9, 0x44f5c5, UC_X86_REG_ESI, 0x1f4),
    (0x44f86a, 0x44f876, UC_X86_REG_ESI, 0x75c),
]
for addr, end, base_reg, f_off in D5_SITES:
    for factor, val, want_i in (
        (1.0,  0.8333333, 0),
        (1.0,  2.5,       2),
        (1.0, -0.2,       0),
        (0.25, 0.8333333, 1),
        (0.25, 0.002,     1),
        (0.25, 0.0005,    0),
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
        assert ri(obj + f_off) == in_bits
        assert struct.unpack('<I', struct.pack('<f', xmm(UC_X86_REG_XMM0)))[0] == in_bits
        assert u.reg_read(UC_X86_REG_ESP) == STACK
reset(); wf(meta['factor'], 1.0 / 6.0)
fval = 3.0; hit = None
for tick in range(1, 25):
    fval -= 1.0 / 6.0
    set_xmm(UC_X86_REG_XMM0, fval)
    run(0x40979c, 0x4097a5)
    if u.reg_read(UC_X86_REG_EAX) == 0:
        hit = tick; break
assert hit == 18, f'3-frame countdown at 360 Hz hit 0 on tick {hit}, expected 18'
print('PASS: TH18 Timer::dec and all 6 inlined countdowns use exact sub-step ceiling (D5)')

# D2A/D2B: Bullet ex_moveto frame-0 start_pos (0x428799) & vel /= g_factor (0x428828).
for prev, cur, want in ((-1, 0, 0x4287a1), (0, 0, 0x4287b5)):
    reset()
    b = u.reg_read(UC_X86_REG_ESI)
    wi(b + 0xcfc, prev); wi(b + 0xd00, cur)
    wf(b + 0x638, 12.5); wf(b + 0x63c, -7.25)
    assert run(0x428799, 0x4287a1, 0x4287b5) == want, (prev, cur)
for factor in (1.0, 0.25):
    reset(); wf(meta['factor'], factor)
    b = u.reg_read(UC_X86_REG_ESI)
    wf(b + 0x644, 2.0); wf(b + 0x648, -4.0); wf(b + 0x64c, 1.0)
    set_xmm(UC_X86_REG_XMM1, 77.0); set_xmm(UC_X86_REG_XMM2, 88.0)
    assert run(0x428828, 0x428830) == 0x428830
    assert abs(rf(b + 0x644) - 2.0 / factor) < 1e-5
    assert abs(rf(b + 0x648) - (-4.0) / factor) < 1e-5
    assert abs(rf(b + 0x64c) - 1.0 / factor) < 1e-5
    assert abs(xmm(UC_X86_REG_XMM3) - 2.0 / factor) < 1e-5
    assert xmm(UC_X86_REG_XMM1) == 77.0 and xmm(UC_X86_REG_XMM2) == 88.0
print('PASS: TH18 Bullet ex_moveto guards frame-0 start_pos and scales velocity (D2A/D2B)')

# D2C: Interp3::step (0x406846, join 0x406a6c expects eax = cur.z) & Interp1::step (0x41f72f).
for factor in (1.0, 0.25):
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 7)
    for i, (c, v) in enumerate(((10.0, 2.0), (20.0, -4.0), (30.0, 8.0))):
        wf(it + i * 4, c); wf(it + 0xc + i * 4, v)
    assert run(0x406846, 0x406a6c) == 0x406a6c
    for i, (c, v) in enumerate(((10.0, 2.0), (20.0, -4.0), (30.0, 8.0))):
        want = c + v * factor
        assert abs(rf(it + i * 4) - want) < 1e-5 and abs(rf(it + 0x30 + i * 4) - want) < 1e-5
    assert u.reg_read(UC_X86_REG_EAX) == ri(it + 8), 'TH18 Interp3 join expects eax == cur.z'

    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 0x11)
    for i, (c, v, a) in enumerate(((1.0, 4.0, 0.8), (2.0, -2.0, 0.4), (3.0, 0.0, -1.2))):
        wf(it + i * 4, c); wf(it + 0x24 + i * 4, v); wf(it + 0xc + i * 4, a)
    assert run(0x406846, 0x406a6c) == 0x406a6c
    for i, (c, v, a) in enumerate(((1.0, 4.0, 0.8), (2.0, -2.0, 0.4), (3.0, 0.0, -1.2))):
        wc, wv = c + v * factor, v + a * factor
        assert abs(rf(it + i * 4) - wc) < 1e-5 and abs(rf(it + 0x30 + i * 4) - wc) < 1e-5
        assert abs(rf(it + 0x24 + i * 4) - wv) < 1e-5
    assert u.reg_read(UC_X86_REG_EAX) == ri(it + 8)

    reset(); u.reg_write(UC_X86_REG_ECX, 8); u.reg_write(UC_X86_REG_EAX, 0x55)
    assert run(0x406846, 0x406918) == 0x406918 and u.reg_read(UC_X86_REG_EAX) == 0x55

    # Interp1 mode 7, 0x11, and fallthrough 8 (preserves xmm1, xmm6, eax)
    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 7)
    wf(it + 0, 5.0); wf(it + 4, 2.0)
    assert run(0x41f72f, 0x41f745) == 0x41f745
    assert abs(rf(it + 0) - (5.0 + 2.0 * factor)) < 1e-5 and abs(rf(it + 0x10) - (5.0 + 2.0 * factor)) < 1e-5
    assert abs(xmm(UC_X86_REG_XMM0) - (5.0 + 2.0 * factor)) < 1e-5

    reset(); wf(meta['factor'], factor)
    it = u.reg_read(UC_X86_REG_ESI); u.reg_write(UC_X86_REG_ECX, 0x11)
    wf(it + 0, 5.0); wf(it + 0xc, 4.0); wf(it + 4, -0.8)
    assert run(0x41f72f, 0x41f745) == 0x41f745
    assert abs(rf(it + 0) - (5.0 + 4.0 * factor)) < 1e-5 and abs(rf(it + 0x10) - (5.0 + 4.0 * factor)) < 1e-5
    assert abs(rf(it + 0xc) - (4.0 - 0.8 * factor)) < 1e-5
    assert abs(xmm(UC_X86_REG_XMM0) - (5.0 + 4.0 * factor)) < 1e-5

    reset(); u.reg_write(UC_X86_REG_ECX, 8); u.reg_write(UC_X86_REG_EAX, 0x77)
    set_xmm(UC_X86_REG_XMM1, 13.25); set_xmm(UC_X86_REG_XMM6, 9.5)
    assert run(0x41f72f, 0x41f776) == 0x41f776
    assert u.reg_read(UC_X86_REG_EAX) == 0x77
    assert xmm(UC_X86_REG_XMM1) == 13.25 and xmm(UC_X86_REG_XMM6) == 9.5
print('PASS: TH18 Interp3::step and Interp1::step modes 7 and 0x11 scale by g_factor (D2C)')

# D3: Bullet homing lerp EX-step 0x40000000 (0x428581) scales xmm3 by g_factor.
for factor in (1.0, 0.25, 1.0 / 6.0):
    reset(); wf(meta['factor'], factor)
    b = u.reg_read(UC_X86_REG_ESI); wf(b + 0xcdc, 0.12)
    assert run(0x428581, 0x428589) == 0x428589
    assert abs(xmm(UC_X86_REG_XMM3) - 0.12 * factor) < 1e-6
print('PASS: TH18 Bullet homing lerp EX-step scales by g_factor (D3)')

# D4: LaserInfinite offset (0x44cc32) & D12: Bullet::cancel spark drift (0x424a5a) load g_logical.
for logical in (1.0, 0.5):
    reset(); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
    assert run(0x44cc32, 0x44cc3a) == 0x44cc3a
    assert xmm(UC_X86_REG_XMM0) == logical
    assert run(0x424a5a, 0x424a62) == 0x424a62
    assert xmm(UC_X86_REG_XMM2) == logical
print('PASS: TH18 LaserInfinite offset (D4) and Bullet::cancel spark velocity (D12) use g_logical')

# D11: LaserManager deferred-deletion bitfield (0x44877a), boundary tick only, minor sets ecx = eax.
for major in (0, 1):
    reset(major)
    obj = u.reg_read(UC_X86_REG_ESI)
    wi(obj + 0xc, 0x12340001); u.reg_write(UC_X86_REG_EAX, 0x12340001); u.reg_write(UC_X86_REG_ECX, 0)
    assert run(0x44877a, 0x448789) == 0x448789
    want = 0x12340003 if major else 0x12340001
    assert ri(obj + 0xc) == want and u.reg_read(UC_X86_REG_EAX) == want and u.reg_read(UC_X86_REG_ECX) == want
print('PASS: TH18 LaserManager deferred-deletion counter increments on boundary tick only (D11)')

# D13: Pause open (SPEED_PAUSE_SET) and close (SPEED_PAUSE_RESTORE) route to distinct shared
# stubs (separate from SPEED_ONE_PERM/TEMP) and preserve all GPRs, XMMs, EFLAGS, and ESP.
def call_target(addr, size):
    raw = bytes(u.mem_read(addr, size))
    assert raw[0] == 0xe8 and raw[5:] == b'\x90' * (size - 5), (hex(addr), raw.hex())
    return (addr + 5 + struct.unpack('<i', raw[1:5])[0]) & 0xffffffff

perm_stub = call_target(0x4425b6, 10)
temp_stub = call_target(0x4785b9, 10)
open_sites = (0x45876a, 0x4589d2, 0x458ba9, 0x458df9)
close_sites = (0x45a0e2, 0x45a186, 0x45a3ee)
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
print('PASS: TH18 all 7 pause speed sites route to distinct set/restore stubs preserving GPR/XMM/flags (D13)')

# 0x45bec3: Player::update's switch on the life state.
TABLE, TAIL = 0x45ca8c, 0x45c3d9
targets = [ri(TABLE + 4 * i) for i in range(5)]
for major in (0, 1):
    for state in range(5):
        reset(major)
        u.reg_write(UC_X86_REG_EAX, state)
        want = targets[state] if (major or state == 1) else TAIL
        assert run(0x45bec3, *set(targets) | {TAIL}) == want, (major, state)
        assert u.reg_read(UC_X86_REG_EAX) == state and u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 player states other than alive run on the boundary tick only')

# C3/S14: 0x45c0d1 ability card loop.
# On major tick: runs ALL cards with [SPEED] = g_logical and g_factor = 1.0f, restores both.
# On minor tick: runs ONLY passive bullet-eaters 0x40bc50 and 0x40bf30, skipping 0x40b9b0 & timed cards!
CARD_SCR = BOOT + 0x400
def make_card_cb(slot):
    # increments dword [CARD_SCR + slot*16], records [SPEED] at +4 and [g_factor] at +8
    b = CARD_SCR + slot * 16
    return (
        b'\xff\x05' + struct.pack('<I', b) +
        b'\xa1' + struct.pack('<I', SPEED) + b'\xa3' + struct.pack('<I', b + 4) +
        b'\xa1' + struct.pack('<I', meta['factor']) + b'\xa3' + struct.pack('<I', b + 8) +
        b'\xc3'
    )
CARD_OTHER = BOOT + 0x500
u.mem_write(0x40bc50, make_card_cb(0))   # passive shield 1 (allowed on minor)
u.mem_write(0x40bf30, make_card_cb(1))   # passive shield 2 (allowed on minor)
u.mem_write(0x40b9b0, make_card_cb(2))   # shot-spawning card (MUST NOT run on minor!)
u.mem_write(CARD_OTHER, make_card_cb(3)) # generic timed card (MUST NOT run on minor!)
card_cbs = (0x40bc50, 0x40bf30, 0x40b9b0, CARD_OTHER)
map_region(0x4cf298, 8)
for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major); wf(meta['logical'], logical); wf(meta['factor'], 0.25); wf(SPEED, 0.25 * logical)
        u.mem_write(CARD_SCR, bytes(64))
        mgr = ARENA + 0xa000; wi(0x4cf298, mgr)
        # Build 4-node linked list of (card*, next*) with vtables at +0x24
        nodes = ARENA + 0xa100; objs = ARENA + 0xa200; vts = ARENA + 0xa300
        wi(mgr + 0x1c, nodes)
        for i, cb in enumerate(card_cbs):
            n = nodes + i * 8; o = objs + i * 8; vt = vts + i * 0x40
            wi(n, o); wi(n + 4, (nodes + (i + 1) * 8) if i + 1 < len(card_cbs) else 0)
            wi(o, vt); wi(vt + 0x24, cb)
        assert run(0x45c0d1, 0x45c3d1) == 0x45c3d1
        if major:
            for i in range(4):
                assert ri(CARD_SCR + i * 16) == 1, (major, i)
                assert rf(CARD_SCR + i * 16 + 4) == logical and rf(CARD_SCR + i * 16 + 8) == 1.0
        else:
            assert ri(CARD_SCR + 0 * 16) == 1, '0x40bc50 passive shield must run on minor'
            assert ri(CARD_SCR + 1 * 16) == 1, '0x40bf30 passive shield must run on minor'
            assert ri(CARD_SCR + 2 * 16) == 0, '0x40b9b0 shot spawner MUST NOT run on minor'
            assert ri(CARD_SCR + 3 * 16) == 0, 'timed ability card MUST NOT run on minor'
        assert abs(rf(SPEED) - 0.25 * logical) < 1e-6 and rf(meta['factor']) == 0.25
        assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 ability card loop runs all cards at logical speed on major and passive shields only on minor (C3/S14)')

# S15: Yukari Gap / Screen-Wrap (0x45b1a5, 0x45b1e2, 0x45b6b6).
map_region(0x51f65c, 8)
wi(0x51f65c, 0x22334455)
for major in (0, 1):
    for flags, cur, want_pc, want_dx in (
        (0x80,  0, 0x45b824, 0),
        (0x100, 0, 0x45b824, 0),
        (0x80,  8, 0x45b824, 0),
        (0x100, 8, 0x45b824, 0),
        (0x80,  4, 0x45b2e5, -0x100),
        (0x100, 4, 0x45b2e5, 0x100),
    ):
        reset(major)
        pl = u.reg_read(UC_X86_REG_EDI)
        wi(pl + 0x4779c, flags); wi(pl + 0x477a4, cur)
        wi(STACK + 8, 0xdeadbeef); wi(STACK + 0xc, 0xfeedface)
        u.reg_write(UC_X86_REG_ESI, 0x11111111)
        pc = run(0x45b1a5, 0x45b1ac, 0x45b2e5, 0x45b824)
        if major:
            assert pc == 0x45b1ac
        else:
            assert pc == want_pc, (flags, cur, hex(pc), hex(want_pc))
            assert ri(STACK + 8) == (want_dx & 0xffffffff), (flags, cur, hex(ri(STACK + 8)), hex(want_dx & 0xffffffff))
            if want_pc == 0x45b824:
                assert ri(STACK + 0xc) == 0, (flags, cur, hex(ri(STACK + 0xc)))
                assert u.reg_read(UC_X86_REG_ESI) == 0x22334455, hex(u.reg_read(UC_X86_REG_ESI))
# 0x45b1e2: replaces SPEED rate pointer with &g_logical.
reset(1); u.reg_write(UC_X86_REG_EAX, 0)
assert run(0x45b1e2, 0x45b1e9) == 0x45b1e9
assert u.reg_read(UC_X86_REG_EDX) == meta['logical']
# 0x45b6b6: multiplies xmm1 by g_logical iff (flags & 0x180) && cur == 8, else [SPEED], preserving ZF!
for zf in (0, 1):
    for flags, cur, use_log in ((0x80, 8, True), (0x100, 8, True), (0x80, 4, False), (0x0, 8, False)):
        reset(1); wf(meta['logical'], 0.5); wf(SPEED, 0.125)
        pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x4779c, flags); wi(pl + 0x477a4, cur)
        efl = (u.reg_read(UC_X86_REG_EFLAGS) & ~0x40) | (0x40 if zf else 0)
        u.reg_write(UC_X86_REG_EFLAGS, efl)
        set_xmm(UC_X86_REG_XMM1, 100.0)
        assert run(0x45b6b6, 0x45b6be) == 0x45b6be
        want = 100.0 * (0.5 if use_log else 0.125)
        assert abs(xmm(UC_X86_REG_XMM1) - want) < 1e-5, (flags, cur, xmm(UC_X86_REG_XMM1), want)
        assert ((u.reg_read(UC_X86_REG_EFLAGS) >> 6) & 1) == zf, 'ZF MUST be preserved across 0x45b6b6!'
        assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 Yukari Gap screen-wrap gates warp events, uses g_logical on frame 8, and preserves ZF (S15)')

# 0x45b6f7: movement truncations, xmm1 -> ecx (x) and xmm2 -> edx (y).
reset(); wf(meta['factor'], 1.0)
set_xmm(UC_X86_REG_XMM1, 2.75); set_xmm(UC_X86_REG_XMM2, -3.5)
run(0x45b6f7, 0x45b6ff)
assert u.reg_read(UC_X86_REG_ECX) == 2 and u.reg_read(UC_X86_REG_EDX) == (-3 & 0xffffffff)
assert rf(meta['residual']) == 0.0 and rf(meta['residual'] + 4) == 0.0
reset(); wf(meta['factor'], 0.25)
tx = ty = 0
for _ in range(4):
    set_xmm(UC_X86_REG_XMM1, 5.0 * 0.25); set_xmm(UC_X86_REG_XMM2, -7.0 * 0.25)
    set_xmm(UC_X86_REG_XMM0, 123.0); set_xmm(UC_X86_REG_XMM4, 456.0)
    run(0x45b6f7, 0x45b6ff)
    tx += struct.unpack('<i', struct.pack('<I', u.reg_read(UC_X86_REG_ECX)))[0]
    ty += struct.unpack('<i', struct.pack('<I', u.reg_read(UC_X86_REG_EDX)))[0]
    assert xmm(UC_X86_REG_XMM0) == 123.0 and xmm(UC_X86_REG_XMM4) == 456.0
    assert xmm(UC_X86_REG_XMM1) == 1.25 and xmm(UC_X86_REG_XMM2) == -1.75
    assert u.reg_read(UC_X86_REG_ESP) == STACK
assert (tx, ty) == (5, -7), (tx, ty)
print('PASS: TH18 movement carries the truncation residual across the ticks')

# 0x45b8e4 / 0x45b89d: focus counter & position history shift, boundary ticks only.
for major in (0, 1):
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x477e8, 9)
    run(0x45b8e4, 0x45b8ea)
    assert ri(pl + 0x477e8) == (10 if major else 9), (major, ri(pl + 0x477e8))
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI)
    pc = run(0x45b89d, 0x45b8a8, 0x45b8c3)
    assert pc == (0x45b8a8 if major else 0x45b8c3), (major, hex(pc))
    if major: assert u.reg_read(UC_X86_REG_EDX) == 0x20 and u.reg_read(UC_X86_REG_ECX) == pl + 0x47904
print('PASS: TH18 focus counter and position history move on boundary ticks only')

# 0x45c63a: invincibility blink holds across minor ticks (-> 0x45c702) and uses native cur != prev on major.
for major in (0, 1):
    for prev, cur in ((10, 11), (11, 11)):
        reset(major)
        pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x634, prev); wi(pl + 0x638, cur)
        pc = run(0x45c63a, 0x45c648, 0x45c674, 0x45c702)
        if not major:
            assert pc == 0x45c702, (major, prev, cur, hex(pc))
        else:
            assert pc == (0x45c648 if cur != prev else 0x45c674), (major, prev, cur, hex(pc))
            if cur != prev: assert u.reg_read(UC_X86_REG_EAX) == cur
print('PASS: TH18 invincibility blink holds on minor ticks and uses native cur!=prev on major')

# S12: 0x45c702 speed_mod = 1.0f reset runs on boundary ticks only.
for major in (0, 1):
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI); wf(pl + 0x477ec, 1.5)
    assert run(0x45c702, 0x45c70c) == 0x45c70c
    assert rf(pl + 0x477ec) == (1.0 if major else 1.5), (major, rf(pl + 0x477ec))
print('PASS: TH18 speed_mod reset runs on boundary ticks only (S12)')

# C1/C6/C8/S6: Player life-state timer (0x45c7d2), state-2 frame-3 drops (0x45c140),
# lives < 0 Timer::tick wrapper (0x45c29f), and native unhooked hit guard (0x45f144).
for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
        pl = u.reg_read(UC_X86_REG_EDI)
        wi(pl + 0x634, 2); wi(pl + 0x638, 3); wf(pl + 0x63c, 3.0); wi(pl + 0x640, 0)
        u.reg_write(UC_X86_REG_EAX, 0)
        set_xmm(UC_X86_REG_XMM3, -99.0); set_xmm(UC_X86_REG_XMM2, rf(0x4b9178))
        assert run(0x45c7d2, 0x45c834) == 0x45c834
        assert xmm(UC_X86_REG_XMM3) == rf(0x4b9174), 'xmm3 must be loaded for following timer'
        if not major:
            assert ri(pl + 0x634) == 2 and ri(pl + 0x638) == 3 and rf(pl + 0x63c) == 3.0
        else:
            assert ri(pl + 0x634) == 3
            assert abs(rf(pl + 0x63c) - (3.0 + logical)) < 1e-6
            assert ri(pl + 0x638) == int(3.0 + logical)
for rate, logical in ((60, 1.0), (75, 1.0), (144, 1.0), (160, 1.0), (160, 0.5), (165, 1.0), (360, 1.0)):
    reset(); wf(meta['logical'], logical)
    pl = u.reg_read(UC_X86_REG_EDI)
    wi(pl + 0x634, 0xffffffff); wi(pl + 0x638, 0); wf(pl + 0x63c, 0.0)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    frame3_hits = 0; db_frames = 0
    for i in range(len(starts) - 1):
        major = (i == 0) or (starts[i] // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        dt = (starts[i + 1] - starts[i]) / 256.0
        wf(meta['factor'], dt); wf(SPEED, logical * dt)
        if major:
            cur = ri(pl + 0x638)
            if cur < 8: db_frames += 1
            u.reg_write(UC_X86_REG_EAX, cur)
            if run(0x45c140, 0x45c149, 0x45c271) == 0x45c149: frame3_hits += 1
        u.reg_write(UC_X86_REG_EAX, 0); set_xmm(UC_X86_REG_XMM2, rf(0x4b9178))
        run(0x45c7d2, 0x45c834)
        if ri(pl + 0x638) >= 10: break
    assert frame3_hits == 1, (rate, logical, frame3_hits)
    assert db_frames == int(8 / logical), (rate, logical, db_frames)
# 0x45c29f: lives < 0 Timer::tick wrapper runs REAL 0x405990 (ret 4) with [SPEED] = g_logical.
for logical in (1.0, 0.5):
    reset(1); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
    t = u.reg_read(UC_X86_REG_ECX)
    wi(t + 0, 2); wi(t + 4, 3); wf(t + 8, 3.0); wi(t + 0xc, 0)
    u.reg_write(UC_X86_REG_ESP, STACK - 4); wi(STACK - 4, 0)
    assert run(0x45c29f, 0x45c2a4) == 0x45c2a4
    assert ri(t + 0) == 3 and abs(rf(t + 8) - (3.0 + logical)) < 1e-6 and ri(t + 4) == int(3.0 + logical)
    assert abs(rf(SPEED) - 0.25 * logical) < 1e-6 and u.reg_read(UC_X86_REG_ESP) == STACK
for prev, cur, want in ((2, 3, 0x45f153), (3, 3, 0x45f14c)):
    reset(1); pl = u.reg_read(UC_X86_REG_ECX)
    wi(pl + 0x634, prev); u.reg_write(UC_X86_REG_EAX, cur)
    assert run(0x45f144, 0x45f14c, 0x45f153) == want
print('PASS: TH18 player state_timer, deathbomb window, frame-3 drops, and native hit guard (C1/C6/C8/S6)')

# 0x45bd2f: options' approach runs on frame boundaries only; counter is EBX.
for major in (0, 1):
    for count in (0x10, 0x1e):
        reset(major); u.reg_write(UC_X86_REG_EBX, count)
        pc = run(0x45bd2f, 0x45bd38, 0x45bde1)
        assert pc == (0x45bd38 if (major and count >= 0x1e) else 0x45bde1), (major, count, hex(pc))
print('PASS: TH18 option approach on the boundary tick only')

# 0x45bd0b (option cb) & S10 0x45ee20 (weapon cb with [SPEED] = g_logical swap).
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
        reset(major); o = u.reg_read(UC_X86_REG_ESI); wi(o + 0x88, 0x11223344 if present else 0)
        pc = run(0x45bd0b, 0x45bd15, 0x45bd1f)
        assert pc == (0x45bd15 if (major and present) else 0x45bd1f)
        if pc == 0x45bd15: assert u.reg_read(UC_X86_REG_EAX) == 0x11223344
        for logical in (1.0, 0.5):
            reset(major); wf(meta['logical'], logical); wf(SPEED, 0.25 * logical)
            wi(SCRATCH, 0); wi(SCRATCH + 4, 0)
            w = u.reg_read(UC_X86_REG_EDI); wi(w + 0xd8, FAKE_CB if present else 0)
            ebp = STACK + 0x100; u.reg_write(UC_X86_REG_EBP, ebp); wi(ebp - 0x38, 0x12345678)
            pc = run(0x45ee20, 0x45ee2f, 0x45ee37)
            if major and present:
                assert pc == 0x45ee2f and u.reg_read(UC_X86_REG_EAX) == 0x42
                assert rf(SCRATCH) == logical and ri(SCRATCH + 4) == 0x12345678
                assert abs(rf(SPEED) - 0.25 * logical) < 1e-6
            else:
                assert pc == 0x45ee37 and ri(SCRATCH) == 0
            assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 option and weapon callbacks run on boundary tick with logical speed (S10)')

# 0x45c402: shot loop head skips inactive or fired-this-frame (age == 0) on minor ticks.
for major in (0, 1):
    for active, age in ((0, 0), (1, 0), (1, -3)):
        reset(major); e = u.reg_read(UC_X86_REG_ECX); wi(e, active); wi(e + 0x88, age)
        pc = run(0x45c402, 0x45c40b, 0x45c510)
        want = 0x45c40b if (active and (major or age != 0)) else 0x45c510
        assert pc == want, (major, active, age, hex(pc))
print('PASS: TH18 shots fired this frame wait for the next boundary tick')

# 0x45c41b / 0x45c43c: shot entry per-frame rates scaled by g_factor.
for factor in (1.0, 0.25):
    reset(); wf(meta['factor'], factor)
    t = u.reg_read(UC_X86_REG_EDI)
    wf(t - 0x60, 0.5); wf(t - 0x64, 3.0); wf(t - 0x58, -0.25); wf(t - 0x5c, 1.0)
    run(0x45c41b, 0x45c427)
    assert abs(xmm(UC_X86_REG_XMM0) - (3.0 + 0.5 * factor)) < 1e-6 and u.reg_read(UC_X86_REG_ECX) == 0
    run(0x45c43c, 0x45c446)
    assert abs(xmm(UC_X86_REG_XMM0) - (1.0 - 0.25 * factor)) < 1e-6
print('PASS: TH18 shot rates are per frame, not per tick')

# 0x45c4a5: shot hit-cadence timer counts down a whole frame on boundary tick only.
for major in (0, 1):
    reset(major); wf(SPEED, 0.25)
    t = u.reg_read(UC_X86_REG_EDI)
    wi(t - 8, 9); wi(t - 4, 7); wf(t, 7.0); wi(t + 4, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x45c4a5, 0x45c4f7)
    assert ri(t - 8) == 7
    assert xmm(UC_X86_REG_XMM0) == (6.0 if major else 7.0), (major, xmm(UC_X86_REG_XMM0))
    assert xmm(UC_X86_REG_XMM4) == rf(0x4b9174)
print('PASS: TH18 shot cadence counts down a whole frame on boundary tick only')

# 0x45c4ff: shot age counter once a frame.
for major in (0, 1):
    reset(major); t = u.reg_read(UC_X86_REG_EDI); wi(t + 0x20, -5); u.reg_write(UC_X86_REG_EAX, 7)
    run(0x45c4ff, 0x45c507)
    assert ri(t - 4) == 7 and ri(t + 0x20) == ((-6 if major else -5) & 0xffffffff)
    assert u.reg_read(UC_X86_REG_EFLAGS) & 0x40 == 0
print('PASS: TH18 shot age counts once a frame')

# S5 + S11: 0x45c921 preserves shooting bit 0x200 on minor ticks; 0x45c97c fire_bullets caller
# runs on boundary ticks only with [SPEED] = g_logical and g_factor = 1.0f.
for major in (0, 1):
    reset(major); u.reg_write(UC_X86_REG_ECX, 0x3ff)
    assert run(0x45c921, 0x45c927) == 0x45c927
    assert u.reg_read(UC_X86_REG_ECX) == (0x1ff if major else 0x3ff)
SCR = BOOT + 0x300
u.mem_write(0x45ea00, make_rec(SCR))
for major in (0, 1):
    for logical in (1.0, 0.5):
        reset(major); wf(meta['logical'], logical); wf(meta['factor'], 0.25); wf(SPEED, 0.25 * logical)
        wi(SCR, 0); wi(SCR + 4, 0); wi(SCR + 8, 0)
        u.reg_write(UC_X86_REG_ECX, 0x11223344)
        assert run(0x45c97c, 0x45c981) == 0x45c981
        if major:
            assert rf(SCR) == logical and rf(SCR + 4) == 1.0 and ri(SCR + 8) == 0x11223344
        else:
            assert ri(SCR) == 0 and ri(SCR + 4) == 0 and ri(SCR + 8) == 0
        assert abs(rf(SPEED) - 0.25 * logical) < 1e-6 and rf(meta['factor']) == 0.25
        assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 Player::fire_bullets (S5) and bit 0x200 preservation (S11)')

# 0x45f068: shot object timer advances a whole frame on boundary tick only.
for major in (0, 1):
    reset(major); wf(SPEED, 0.25)
    t = u.reg_read(UC_X86_REG_EDI)
    wi(t - 8, 3); wi(t - 4, 5); wf(t, 5.0); wi(t + 4, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x45f068, 0x45f0aa)
    assert ri(t - 8) == 5
    assert ri(t - 4) == (6 if major else 5) and rf(t) == (6.0 if major else 5.0)
print('PASS: TH18 shot object timer advances a whole frame on boundary tick only')

# 0x45e6c9: muzzle motion step at shot creation runs with logical speed.
u.mem_write(0x402bf0, b'\xa1' + struct.pack('<I', SPEED) + b'\xc3')
for factor, logical in ((0.25, 1.0), (0.5, 0.5), (1.0, 1.0)):
    reset(); wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
    run(0x45e6c9, 0x45e6ce)
    assert u.reg_read(UC_X86_REG_EAX) == struct.unpack('<I', struct.pack('<f', logical))[0]
    assert abs(rf(SPEED) - factor * logical) < 1e-6
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 shot creation steps the muzzle by a whole frame')

# 0x446819: graze slow-down recovery & C7 0x44611b item magnet pull acceleration.
ITEMS = 0x21000000
map_region(ITEMS + 0xe6bb14, 16)
step = rf(0x4b90d8)
assert step > 0
for factor in (1.0, 0.25, 1.0 / 6.0):
    reset(); wf(meta['factor'], factor)
    u.reg_write(UC_X86_REG_ECX, ITEMS); set_xmm(UC_X86_REG_XMM0, 0.3)
    run(0x446819, 0x446829)
    got = rf(ITEMS + 0xe6bb14)
    assert abs(got - (0.3 + step * factor)) < 1e-6
mag_step = rf(0x4b90f0)
assert abs(mag_step - 0.2) < 1e-6
for factor in (1.0, 0.25, 1.0 / 6.0):
    reset(); wf(meta['factor'], factor)
    set_xmm(UC_X86_REG_XMM0, 3.0); set_xmm(UC_X86_REG_XMM1, 42.5)
    assert run(0x44611b, 0x446123) == 0x446123
    assert abs(xmm(UC_X86_REG_XMM0) - (3.0 + mag_step * factor)) < 1e-6
    assert xmm(UC_X86_REG_XMM1) == 42.5 and u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH18 graze slow-down recovery and item magnet pull scale by g_factor (C7)')

# 0x471a9e: window loop frame path, latency_cmp, runner entry/return, and R2 sprite_round_sites.
reset(); before = [u.reg_read(r) for r in regs]; flags = u.reg_read(UC_X86_REG_EFLAGS)
run(0x471a9e, 0x471c37)
assert before == [u.reg_read(r) for r in regs] and u.reg_read(UC_X86_REG_EFLAGS) == flags
assert u.reg_read(UC_X86_REG_ESP) == STACK
assert bytes(u.mem_read(0x4730be, 7)) == bytes.fromhex('80 3d 11 d0 4c 00 7f')
assert u.mem_read(0x4012e0, 1) == b'\xe9'
assert bytes(u.mem_read(0x4013f5, 1)) == b'\xc3'
for rs in (0x47de49, 0x47de57, 0x47de65, 0x47de73):
    assert bytes(u.mem_read(rs, 2)) == b'\xd9\xfc', f'sprite round site {hex(rs)} expected frndint'
print('PASS: TH18 frame paths, runner entry/return, and R2 round sites verified')

# Laser ex-wait [laser+0x77c]-- (0x44a655 LaserLine, 0x44cb21 LaserBeam, 0x44f5cb LaserCurve):
for addr, skip, reg in (
    (0x44a655, 0x44a666, UC_X86_REG_EBX),
    (0x44cb21, 0x44cb32, UC_X86_REG_EBX),
    (0x44f5cb, 0x44f5dc, UC_X86_REG_ESI),
):
    for major in (0, 1):
        for init, want in ((5, 4 if major else 5), (0, 0)):
            reset(major)
            obj = u.reg_read(reg); map_region(obj, 0x1000)
            wi(obj + 0x77c, init)
            assert run(addr, skip) == skip, (hex(addr), major, init)
            assert ri(obj + 0x77c) == want, (hex(addr), major, init, ri(obj + 0x77c))
print('PASS: TH18 laser ex-wait countdowns step on major ticks only')

# Laser graze % 3 checks (0x44aab5 LaserLine, 0x44cf6f LaserBeam, 0x44fab3 LaserCurve):
for addr, graze_enter, skip in (
    (0x44aab5, 0x44aac4, 0x44ab3a),
    (0x44cf6f, 0x44cf7e, 0x44cff4),
    (0x44fab3, 0x44fac6, 0x44fa28),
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
print('PASS: TH18 laser graze % 3 checks require a timer integer advance')
