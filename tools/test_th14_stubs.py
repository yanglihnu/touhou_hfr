"""TH14 adapter machine-code regression tests. Requires Unicorn.
Usage: python tools/test_th14_stubs.py build/tests/th14.exe
"""
from x86_test_support import *

PLAYER = ARENA + 0x50000
WEAPON = PLAYER + 0x6c8
SHOT = PLAYER + 0xde18
ENEMY = ARENA + 0x20000
MANAGER = ARENA + 0x30000
WEAPON_TYPE = MANAGER + 0x1000
SPRITE = MANAGER + 0x2000
SPEED, INPUT, FIRE = 0x4d8f58, 0x4d6a90, 0x450ed0
DAMAGE = 0x451430
RETURN = BOOT + 128

# Use a live VM for a nonzero ID and an onscreen corner for the weapon bounds check.
u.mem_write(0x47f0a0, bytes.fromhex('837c240400 7408 b8') + struct.pack('<I', SPRITE)
            + bytes.fromhex('c20400 31c0 c20400'))
u.mem_write(0x479560, bytes.fromhex('8b442404 c70000000000 c7400400009643 c20400'))
map_region(meta['site_census'], 12 * 4)


def setup_player(logical):
    reset()
    u.mem_write(PLAYER, bytes(0x19000))
    u.mem_write(MANAGER, bytes(0x4000))
    u.mem_write(ENEMY, bytes(0x5250))
    wi(0x4db67c, PLAYER)
    wi(0x4db544, MANAGER)
    wi(0x4db52c, MANAGER)
    wi(0x4db550, MANAGER)
    wi(0x4db558, MANAGER)
    wi(MANAGER + 0x40, 0)                 # no bomb damage
    wi(MANAGER + 0xd8, 1)                 # stage allows shooting
    wi(MANAGER + 0xd0, MANAGER + 0x180)
    wi(MANAGER + 0x180, ENEMY)
    wi(ENEMY + 0x11e4, 7)
    wi(0x4f5858, 100)
    wi(0x4f5860, 100)
    wi(0x4f7a70, -192)
    wi(0x4f7a74, 0)
    wi(PLAYER + 0x684, 1)
    wi(PLAYER + 0x688, WEAPON_TYPE)
    wi(PLAYER + 0x698, SPEED)
    wi(PLAYER + 0x6b8, 20)
    wf(PLAYER + 0x6bc, 20)
    wi(PLAYER + 0x6c0, SPEED)
    wi(PLAYER + 0x1833c, -1)              # shooting cycle starts idle
    wi(WEAPON_TYPE + 0x28, 1000)          # maximum total damage to one target per frame
    wf(meta['logical'], logical)


def ticks(rate, frames):
    last = -1
    for tick in range((frames * rate + 59) // 60):
        start = tick * 60 * 256 // rate
        frame = start // 256
        major = frame != last
        last = frame
        dt = ((tick + 1) * 60 * 256 // rate - start) / 256
        yield frame, major, dt


def player_block(start, end, logical, major, dt):
    wi(meta['major'], int(major))
    wf(meta['factor'], dt)
    wf(SPEED, dt * logical)
    u.reg_write(UC_X86_REG_ESP, STACK)
    u.reg_write(UC_X86_REG_EDI, PLAYER)
    u.reg_write(UC_X86_REG_XMM1, 0x3f800000)  # the native life-state timer leaves 1.0 here
    u.reg_write(UC_X86_REG_XMM3, 0)
    u.emu_start(start, end, count=8000)
    assert u.reg_read(UC_X86_REG_EIP) == end
    assert u.reg_read(UC_X86_REG_ESP) == STACK
    assert rf(SPEED) == dt * logical and rf(meta['factor']) == dt


# Count steps from the real firing cycle. The native function that constructs a volley is
# replaced with a no-op, since its sprite creation is unrelated to firing cadence.
u.mem_write(FIRE, bytes.fromhex('c20400'))
fired = []
simulation_frame = 0


def count_fire(uc, address, size, unused):
    fired.append((simulation_frame, ri(uc.reg_read(UC_X86_REG_ESP) + 4)))


u.hook_add(UC_HOOK_CODE, count_fire, begin=FIRE, end=FIRE)


def firing_pattern(rate, frames, holds_shoot, logical=1.0):
    global simulation_frame
    setup_player(logical)
    fired.clear()
    for frame, major, dt in ticks(rate, frames):
        simulation_frame = frame
        wi(INPUT, int(holds_shoot(frame)))
        player_block(0x44e99f, 0x44ebda, logical, major, dt)
    return list(fired)


def always_held(frame):
    return True


def release_and_repress(frame):
    return not 22 <= frame < 31


native_fire = firing_pattern(60, 600, always_held)
assert native_fire == [(frame, frame % 15) for frame in range(600)]
for rate in (320, 144, 160, 360):
    actual = firing_pattern(rate, 600, always_held)
    assert actual == native_fire, f'{rate} Hz: firing cycle called {len(actual)} times vs 600 at 60 Hz'
assert firing_pattern(320, 90, release_and_repress) == firing_pattern(60, 90, release_and_repress)
assert firing_pattern(320, 90, always_held, 0.5) == firing_pattern(60, 90, always_held, 0.5)
print('PASS: TH14 fires exactly the native steps on the same frames, including release and slow motion')


def weapon_damage(rate, callback, logical=1.0, life_timer=0.0):
    setup_player(logical)
    gohei = callback == 0x451cd0
    wi(PLAYER + 0x1834c, 1)
    wi(PLAYER + 0x184b0, 1)
    wi(INPUT, 1)
    wf(PLAYER + 0x694, life_timer)
    wi(WEAPON_TYPE + 0x2c, callback or 0)
    u.mem_write(WEAPON_TYPE + 0x21, b'\x02')
    wi(SHOT + 0x10, 3)
    wi(SHOT + 0x74, 10000000)
    wf(SHOT + 0x78, 10000000)
    wi(SHOT + 0x7c, SPEED)
    wi(SHOT + 0x84, 46)
    wi(SHOT + 0x8c, 10000000)
    wi(SHOT + 0x90, 1 if callback else 2)
    wf(SHOT + 0x14, 38)
    if callback:
        # A live weapon and its linked damage volume. The gohei begins with a locked target.
        for offset, value in ((0x10, 1), (0x14, 1), (0x1c, 32), (0x24, SPEED), (0x38, SPEED),
                              (0x3c, 1), (0x44, 10), (0x4c, SPEED), (0x98, 1), (0x9c, ENEMY),
                              (0xa0, 7), (0xac, 46), (0xbc, WEAPON_TYPE), (0xc0, SHOT)):
            wi(WEAPON + offset, value)
        for offset, value in ((0x20, 32), (0x48, 10), (0x54, -65 if gohei else 5),
                              (0x58, 350), (0x6c, 3), (0x70, -1.57079632679), (0xb8, 3)):
            wf(WEAPON + offset, value)
    else:
        # An independent damage volume moving on its own MotionState and growing each frame.
        wf(SHOT + 0x18, 0.2)
        wf(SHOT + 0x2c, 5)
        wf(SHOT + 0x30, 350)
        wf(SHOT + 0x44, 4)
        wf(SHOT + 0x48, -1.57079632679)
    wf(ENEMY + 0x1238, 155)

    damage = []
    for frame, major, dt in ticks(rate, 150):
        if major:
            wf(ENEMY + 0x1234, 5 if frame < 60 else 150)
        player_block(0x44dff6, 0x44e0fa, logical, major, dt)
        player_block(0x44e8d5, 0x44e942, logical, major, dt)
        player_block(0x44e99f, 0x44ebda, logical, major, dt)
        if major:
            # The enemy callback runs after the player and reads the resulting hitboxes.
            wf(SPEED, logical)
            u.reg_write(UC_X86_REG_ESP, STACK - 36)
            u.mem_write(STACK - 36, struct.pack('<9I', RETURN, ENEMY + 0x1234, 0, 0, 0, 0, 0, 0, 7))
            u.reg_write(UC_X86_REG_XMM3, 0)
            u.emu_start(DAMAGE, RETURN, count=6000)
            assert u.reg_read(UC_X86_REG_EIP) == RETURN
            damage.append(u.reg_read(UC_X86_REG_EAX))
    return damage


for name, callback in (('gohei', 0x451cd0), ('homing weapon', 0x4518d0),
                       ('accelerating weapon', 0x452e00), ('independent hitbox', None)):
    native = weapon_damage(60, callback)
    assert set(native) == {0, 46}, (name, native)
    if name == 'gohei':
        assert sum(native) == 3036
    for rate in (320, 144, 160, 360):
        actual = weapon_damage(rate, callback)
        assert actual == native, f'{name} at {rate} Hz: {sum(actual)} damage vs {sum(native)} at 60 Hz'
    for timer_phase in (0.0, 0.5):
        assert weapon_damage(320, callback, 0.5, timer_phase) == weapon_damage(60, callback, 0.5, timer_phase)
    print(f'PASS: TH14 {name} matches native hit frames and damage at 60/144/160/320/360 Hz')

# Laser ex-wait [esi+0x5b4]-- (0x43bf5f LaserLine, 0x43e07d LaserBeam, 0x440a64 LaserCurve):
# counts once per logical frame (g_major) and skips on minor sub-ticks.
for addr, skip in ((0x43bf5f, 0x43bf70), (0x43e07d, 0x43e08e), (0x440a64, 0x440a75)):
    for major in (0, 1):
        for init, want in ((5, 4 if major else 5), (0, 0)):
            reset(major)
            obj = u.reg_read(UC_X86_REG_ESI); map_region(obj, 0x1000)
            wi(obj + 0x5b4, init)
            assert run(addr, skip) == skip, (hex(addr), major, init)
            assert ri(obj + 0x5b4) == want, (hex(addr), major, init, ri(obj + 0x5b4))
print('PASS: TH14 laser ex-wait countdowns step on major ticks only')

# Laser graze % 3 checks (0x43c389 LaserLine, 0x43e3eb LaserBeam, 0x440efa LaserCurve):
# award graze on int % 3 == 0 only when graze_timer (+0x2c/+0x30) changed since the last tick.
for addr, graze_enter, skip in (
    (0x43c389, 0x43c398, 0x43c3a1),
    (0x43e3eb, 0x43e3fa, 0x43e403),
    (0x440efa, 0x440f0d, 0x440e88),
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
print('PASS: TH14 laser graze % 3 checks require a timer integer advance')

# S12: Player speed_mod = 1.0f reset (0x44dfd1) runs on major ticks only.
for major in (0, 1):
    reset(major)
    pl = ARENA + 0x60000; map_region(pl + 0xd000, 0x1000)
    u.reg_write(UC_X86_REG_EDI, pl)
    wf(pl + 0xd6dc, 0.2)
    assert run(0x44dfd1, 0x44dfdb) == 0x44dfdb
    assert abs(rf(pl + 0xd6dc) - (1.0 if major else 0.2)) < 1e-6, (major, rf(pl + 0xd6dc))
print('PASS: TH14 S12 preserves bomb movement slowdown across minor ticks')

# C7: ItemManager magnet +0.2f acceleration (0x43892f, 0x438a93) scaled by g_factor, xmm1 preserved.
def get_xmm(reg):
    return struct.unpack('<f', bytes(u.reg_read(reg).to_bytes(16, 'little')[:4]))[0]
def set_xmm(reg, val):
    u.reg_write(reg, struct.unpack('<I', struct.pack('<f', val))[0])

for site in (0x43892f, 0x438a93):
    for factor in (1.0, 0.25, 1.0 / 6.0):
        reset(); wf(meta['factor'], factor)
        set_xmm(UC_X86_REG_XMM0, 3.5); set_xmm(UC_X86_REG_XMM1, 12.0)
        assert run(site, site + 8) == site + 8
        assert abs(get_xmm(UC_X86_REG_XMM0) - (3.5 + 0.2 * factor)) < 1e-5, (hex(site), factor, get_xmm(UC_X86_REG_XMM0))
        assert get_xmm(UC_X86_REG_XMM1) == 12.0
print('PASS: TH14 C7 item magnet acceleration scales by g_factor and preserves xmm1')

# D2A: ex_moveto frame-0 start_pos capture (0x41a579) runs only when ex_timer (+0x1180/+0x1184) changed.
for prev, cur, want_copy in ((0xffffffff, 0, True), (0, 0, False)):
    reset()
    b = ARENA + 0x70000; map_region(b, 0x2000)
    u.reg_write(UC_X86_REG_ESI, b)
    wi(b + 0x1180, prev); wi(b + 0x1184, cur)
    wf(b + 0xbc0, 11.0); wf(b + 0xbc4, 22.0); wf(b + 0xbc8, 33.0)
    wf(b + 0x1334, 99.0); wf(b + 0x1338, 88.0); wf(b + 0x133c, 77.0)
    assert run(0x41a579, 0x41a595) == 0x41a595
    if want_copy:
        assert (rf(b + 0x1334), rf(b + 0x1338), rf(b + 0x133c)) == (11.0, 22.0, 33.0)
    else:
        assert (rf(b + 0x1334), rf(b + 0x1338), rf(b + 0x133c)) == (99.0, 88.0, 77.0)
print('PASS: TH14 D2A ex_moveto start_pos captures once on frame 0')

# D2B: ex_moveto velocity division (0x41a617) divides vel by g_factor and preserves xmm1/xmm2.
for factor in (1.0, 0.25):
    reset(); wf(meta['factor'], factor)
    b = ARENA + 0x70000; map_region(b, 0x2000)
    u.reg_write(UC_X86_REG_ESI, b)
    wf(b + 0xbcc, 2.0); wf(b + 0xbd0, -4.0); wf(b + 0xbd4, 1.5)
    u.reg_write(UC_X86_REG_XMM1, 0x7fffffffffffffff)
    set_xmm(UC_X86_REG_XMM2, 0.0001)
    assert run(0x41a617, 0x41a61f) == 0x41a61f
    assert abs(rf(b + 0xbcc) - 2.0 / factor) < 1e-5
    assert abs(rf(b + 0xbd0) - (-4.0) / factor) < 1e-5
    assert abs(rf(b + 0xbd4) - 1.5 / factor) < 1e-5
    assert abs(get_xmm(UC_X86_REG_XMM3) - 2.0 / factor) < 1e-5
    assert u.reg_read(UC_X86_REG_XMM1) == 0x7fffffffffffffff
    assert abs(get_xmm(UC_X86_REG_XMM2) - 0.0001) < 1e-7
print('PASS: TH14 D2B ex_moveto divides velocity by g_factor while preserving live xmm1/xmm2')

# D2C: Interp3::step (0x409cc4) and Interp1::step (0x414205) scale modes 7 & 0x11 by g_factor.
for mode in (7, 0x11, 8):
    for factor in (1.0, 0.25):
        reset(); wf(meta['factor'], factor)
        obj = ARENA + 0x72000; map_region(obj, 0x1000)
        u.reg_write(UC_X86_REG_ESI, obj); u.reg_write(UC_X86_REG_ECX, mode)
        for i in range(3):
            wf(obj + 4 * i, 10.0 + i)
            wf(obj + 0x0c + 4 * i, 2.0 + i)
            wf(obj + 0x24 + 4 * i, 4.0 + i)
        pc = run(0x409cc4, 0x409f57, 0x409db7)
        if mode == 8:
            assert pc == 0x409db7 and u.reg_read(UC_X86_REG_ECX) == 8 and u.reg_read(UC_X86_REG_ESI) == obj
        elif mode == 7:
            assert pc == 0x409f57
            for i in range(3):
                want = (10.0 + i) + (2.0 + i) * factor
                assert abs(rf(obj + 4 * i) - want) < 1e-5 and abs(rf(obj + 0x30 + 4 * i) - want) < 1e-5
        else:
            assert pc == 0x409f57
            for i in range(3):
                want_p = (10.0 + i) + (4.0 + i) * factor
                want_v = (4.0 + i) + (2.0 + i) * factor
                assert abs(rf(obj + 4 * i) - want_p) < 1e-5 and abs(rf(obj + 0x30 + 4 * i) - want_p) < 1e-5
                assert abs(rf(obj + 0x24 + 4 * i) - want_v) < 1e-5

for mode in (7, 0x11, 8):
    for factor in (1.0, 0.25):
        reset(); wf(meta['factor'], factor)
        obj = ARENA + 0x72000; map_region(obj, 0x1000)
        u.reg_write(UC_X86_REG_ESI, obj); u.reg_write(UC_X86_REG_ECX, mode)
        wf(obj + 0x00, 10.0); wf(obj + 0x04, 2.0); wf(obj + 0x0c, 4.0)
        pc = run(0x414205, 0x41421c, 0x41424b)
        if mode == 8:
            assert pc == 0x41424b and u.reg_read(UC_X86_REG_ECX) == 8
        elif mode == 7:
            assert pc == 0x41421c and abs(rf(obj) - (10.0 + 2.0 * factor)) < 1e-5
            assert abs(get_xmm(UC_X86_REG_XMM0) - (10.0 + 2.0 * factor)) < 1e-5
        else:
            assert pc == 0x41421c and abs(rf(obj) - (10.0 + 4.0 * factor)) < 1e-5
            assert abs(rf(obj + 0x0c) - (4.0 + 2.0 * factor)) < 1e-5
            assert abs(get_xmm(UC_X86_REG_XMM0) - (10.0 + 4.0 * factor)) < 1e-5
print('PASS: TH14 D2C Interp3 and Interp1 modes 7 and 0x11 scale cleanly by g_factor')

# D5: Timer::dec (0x4115d7) and all 7 inlined countdown sites use ceiling rounding under sub-stepping.
d5_cases = [
    (0x4115d7, 9, UC_X86_REG_ECX, 0x8),
    (0x4169ca, 12, UC_X86_REG_ESI, 0x10b0),
    (0x416a68, 12, UC_X86_REG_ESI, 0x12f0),
    (0x41a890, 12, UC_X86_REG_EDI, 0x1260),
    (0x43bf4d, 12, UC_X86_REG_ESI, 0x1f4),
    (0x43c167, 12, UC_X86_REG_ESI, 0x5a8),
    (0x440a52, 12, UC_X86_REG_ESI, 0x1f4),
    (0x440ce6, 12, UC_X86_REG_ESI, 0x5a8),
]
for site, size, reg, foff in d5_cases:
    for factor, val, want in (
        (1.0, 2.75, 2), (1.0, 0.5, 0),
        (0.25, 2.75, 3), (0.25, 2.0, 2), (0.25, 1.0005, 1), (0.25, 0.0005, 0), (0.25, 0.0, 0), (0.25, -0.5, 0),
    ):
        reset(); wf(meta['factor'], factor)
        obj = ARENA + 0x74000; map_region(obj, 0x2000)
        u.reg_write(reg, obj); set_xmm(UC_X86_REG_XMM0, val)
        assert run(site, site + size) == site + size
        eax = u.reg_read(UC_X86_REG_EAX)
        if eax & 0x80000000: eax -= 1 << 32
        assert eax == want, (hex(site), factor, val, eax, want)
        assert abs(rf(obj + foff) - val) < 1e-6, 'stored float must remain unperturbed'
print('PASS: TH14 D5 Timer::dec and all 7 inlined countdown sites ceil under sub-stepping and truncate at 60 Hz')

# D11: LaserManager deferred-deletion counter (0x43a590) increments on major ticks only.
for major in (0, 1):
    reset(major)
    obj = ARENA + 0x76000; map_region(obj, 0x1000)
    u.reg_write(UC_X86_REG_ESI, obj)
    wi(obj + 0x0c, 0x101)
    u.reg_write(UC_X86_REG_ECX, 0x101); u.reg_write(UC_X86_REG_EAX, 0x100)
    assert run(0x43a590, 0x43a59d) == 0x43a59d
    want = 0x103 if major else 0x101
    assert ri(obj + 0x0c) == want, (major, hex(ri(obj + 0x0c)), hex(want))
    assert (u.reg_read(UC_X86_REG_EAX) & 6) == (2 if major else 0)
print('PASS: TH14 D11 LaserManager deferred-deletion counter steps on major ticks only')

# D12: Bullet cancel/hit spark drift loads g_logical instead of game_speed.
for site in (0x416b67, 0x416e8d):
    reset(); wf(meta['logical'], 0.5); wf(SPEED, 0.125)
    assert run(site, site + 8) == site + 8
    assert abs(get_xmm(UC_X86_REG_XMM0) - 0.5) < 1e-6, (hex(site), get_xmm(UC_X86_REG_XMM0))
print('PASS: TH14 D12 bullet cancel spark drift reads g_logical at both sites')

# D13: Pause open (SPEED_PAUSE_SET) and pause close (SPEED_PAUSE_RESTORE) route to distinct
# shared stubs (separate from SPEED_ONE_PERM/TEMP) and preserve all GPRs/EFLAGS/XMMs.
def call_target(addr, size):
    raw = bytes(u.mem_read(addr, size))
    assert raw[0] == 0xe8 and raw[5:] == b'\x90' * (size - 5), (hex(addr), raw.hex())
    return (addr + 5 + struct.unpack('<i', raw[1:5])[0]) & 0xffffffff

perm_stub = call_target(0x40747a, 10)
temp_stub = call_target(0x40da9a, 10)
open_sites = (0x448eb6, 0x448ff8, 0x449eff, 0x44a0b5)
close_sites = (0x449097, 0x44a165, 0x44af39, 0x44b0e5)
open_stubs = {call_target(s, 10) for s in open_sites}
close_stubs = {call_target(s, 8) for s in close_sites}
assert len(open_stubs) == 1 and len(close_stubs) == 1
open_stub = next(iter(open_stubs))
close_stub = next(iter(close_stubs))
assert len({perm_stub, temp_stub, open_stub, close_stub}) == 4
# Stub layout for SPEED_SRC_NONE: pushfd(1)+pushad(1)+sub esp,0x80(6)+8*movups(40) = 48 bytes before call rel32.
open_fn = call_target(open_stub + 48, 5)
close_fn = call_target(close_stub + 48, 5)
assert open_fn != close_fn
for fn in (open_fn, close_fn):
    map_region(fn, 16)
    u.mem_write(fn, b'\xc3')
seen_calls = []
def on_speed_call(uc, address, size, unused):
    if address in (open_fn, close_fn):
        seen_calls.append(address)
h_speed = u.hook_add(UC_HOOK_CODE, on_speed_call)
for site, size, want_fn in [(s, 10, open_fn) for s in open_sites] + [(s, 8, close_fn) for s in close_sites]:
    reset(); seen_calls.clear()
    saved_regs = [u.reg_read(r) for r in regs]
    saved_flags = u.reg_read(UC_X86_REG_EFLAGS)
    set_xmm(UC_X86_REG_XMM0, 3.25); set_xmm(UC_X86_REG_XMM1, -7.5)
    assert run(site, site + size) == site + size
    assert seen_calls == [want_fn], (hex(site), [hex(x) for x in seen_calls], hex(want_fn))
    assert [u.reg_read(r) for r in regs] == saved_regs
    assert u.reg_read(UC_X86_REG_ESP) == STACK
    assert u.reg_read(UC_X86_REG_EFLAGS) == saved_flags
    assert abs(get_xmm(UC_X86_REG_XMM0) - 3.25) < 1e-6 and abs(get_xmm(UC_X86_REG_XMM1) + 7.5) < 1e-6
u.hook_del(h_speed)
print('PASS: TH14 D13 pause speed sites route to distinct pause set/restore stubs preserving GPR/XMM/flags')
