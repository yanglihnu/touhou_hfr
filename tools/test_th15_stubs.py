"""TH15 adapter machine-code regression tests. Requires Unicorn.
Usage: python tools/test_th15_stubs.py build/tests/th15.exe
"""
from x86_test_support import *

SPEED, RATE_TABLE = 0x4e73e8, 0x4ca620
map_region(SPEED, 8)
assert ri(RATE_TABLE) == SPEED, 'rate table entry 0 must be the game speed'

# 0x44b88f, inside timer_rewind (0x44b870): the rate it looks up is replaced by &g_logical, so
# the shot cycle rewinds by a whole 14 at any sub-step factor. Its only callers are the two in
# the shot cycle driver.
for factor, logical in ((0.25, 1.0), (1.0, 1.0), (1.0 / 6.0, 1.0), (0.25, 0.5)):
    reset()
    wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor)
    timer = u.reg_read(UC_X86_REG_ESI)
    wi(timer + 0x00, 13); wi(timer + 0x04, 14); wf(timer + 0x08, 14.0); wi(timer + 0x0c, 0)
    u.reg_write(UC_X86_REG_ECX, timer)
    u.reg_write(UC_X86_REG_ESP, STACK - 8)
    wi(STACK - 8, BOOT + 128); wi(STACK - 4, 14)
    run(0x44b870, BOOT + 128)
    want = 14.0 - 14.0 * logical
    assert abs(rf(timer + 8) - want) < 1e-5, f'factor {factor}: rewound to {rf(timer + 8)}, wanted {want}'
    assert ri(timer + 4) == int(want)
    assert ri(timer + 0) == 14, 'the rewind must leave prev on the value it came from'
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH15 shot cycle rewinds by a whole cycle at any sub-step factor')

# 0x459156: the weapon timer advances one whole frame on the boundary tick and not at all on the
# others, with prev set to the integer either way. Stop after the integer is stored, before the
# stack-cookie check.
for major in (0, 1):
    reset(major)
    wf(SPEED, 0.25)
    obj = u.reg_read(UC_X86_REG_EDI)
    wi(obj + 0x0c, 3); wi(obj + 0x10, 5); wf(obj + 0x14, 5.0); wi(obj + 0x18, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x459156, 0x4591a3)
    assert ri(obj + 0x0c) == 5, 'prev must be set to the integer on every tick'
    assert ri(obj + 0x10) == (6 if major else 5), f'major={major}: integer {ri(obj + 0x10)}'
    assert rf(obj + 0x14) == (6.0 if major else 5.0)
print('PASS: TH15 weapon timer advances a whole frame on the boundary tick only')

# 0x454ec4: the shot cadence countdown, same shape, counting down. Timer at edi-8.
for major in (0, 1):
    reset(major)
    wf(SPEED, 0.25)
    t = u.reg_read(UC_X86_REG_EDI)
    wi(t - 8, 9); wi(t - 4, 7); wf(t, 7.0); wi(t + 4, 0)
    u.reg_write(UC_X86_REG_ECX, SPEED)
    run(0x454ec4, 0x454f09)
    assert ri(t - 8) == 7, 'prev must be set to the integer on every tick'
    got = struct.unpack('<f', bytes(u.reg_read(UC_X86_REG_XMM0).to_bytes(16, 'little')[:4]))[0]
    assert got == (6.0 if major else 7.0), f'major={major}: {got}'
print('PASS: TH15 shot cadence counts down a whole frame on the boundary tick only')

# 0x44017b: the graze slow-down factor recovers by a constant per pass with no speed multiply.
# Scaled by the sub-step factor it recovers at the same rate per frame.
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

# 0x419d0f: the grazed bullet's tint and shake, behind a switch. On, the game's own block runs;
# off, control reaches the end of the block with the bullet's colour mode untouched -- and the
# random generator exactly where the block would have left it, because a boss's drawn position
# follows that generator. Timer integer 10 is inside the 45-frame window; frame 45 itself runs
# once when the cumulative timer (+0x1450/+0x1454) crosses into 0x2d, and skips on minor ticks.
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
# counts once per logical frame (g_is_major) and skips on minor sub-ticks.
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
# award graze on int % 3 == 0 only when graze_timer (+0x2c/+0x30) changed since the last tick.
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

# 0x45484f: the player's graze glow. Off with no sprite alive: the timer is disarmed and the
# block skipped. Off with one alive: the timer is set to its last tick so that the game's own
# code deletes it. On: untouched.
PL = 0x22000000
map_region(PL + 0x16200, 0x100)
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
