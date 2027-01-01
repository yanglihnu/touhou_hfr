"""TH10 native clock/FPS regression. Requires Unicorn; uses the installed fixture.

Execute the game's real FPS calculation and both clock backends with deterministic
Win32 clock imports. Restore the original watchdog branch for the negative control.
No game is launched, and no device or Windows timer setting is changed.
"""
from x86_test_support import *
import math

check_player_dispatch(0x42574a, 0x426344, 0x425d72)

# TH10 gates player.state_timer (+0x474/+0x478/+0x47c) on frame boundaries across ALL states (0..4):
# - minor ticks skip the tick completely, leaving prev/cur/cur_f untouched;
# - boundary ticks record prev_frame and advance by g_logical.
speed_cell = ARENA + 0x800
for state in range(5):
    for major in (0, 1):
        reset(major)
        player = u.reg_read(UC_X86_REG_EBP)
        wi(player + 0x458, state)
        wi(player + 0x474, 10)
        wi(player + 0x478, 11)
        wf(player + 0x47c, 11.0)
        wi(player + 0x480, speed_cell)
        wf(speed_cell, 0.25)
        wi(meta['player_timer_prev_frame'], 99)
        run(0x42618e, 0x4261f2)
        if major:
            assert ri(player + 0x474) == 11 and ri(player + 0x478) == 12
            assert rf(player + 0x47c) == 12.0 and ri(meta['player_timer_prev_frame']) == 11
        else:
            assert ri(player + 0x474) == 10 and ri(player + 0x478) == 11
            assert rf(player + 0x47c) == 11.0 and ri(meta['player_timer_prev_frame']) == 99

# C6: State 4 deathbomb window must be exactly 8 logical frames at every refresh rate.
for rate in (60, 100, 144, 160, 170, 240, 360):
    reset()
    player = u.reg_read(UC_X86_REG_EBP)
    wi(player + 0x458, 4)
    wi(player + 0x474, 0xffffffff)
    wi(player + 0x478, 0)
    wf(player + 0x47c, 0.0)
    wi(player + 0x480, speed_cell)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    window_frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        wf(speed_cell, (starts[i + 1] - start) / 256.0)
        if major and ri(player + 0x478) < 8:
            window_frames += 1
        u.emu_start(BOOT, BOOT + 2)
        run(0x42618e, 0x4261f2)
        if ri(player + 0x478) >= 8 and major:
            break
    assert window_frames == 8 and ri(player + 0x478) == 8, (rate, window_frames, ri(player + 0x478))

# State 2 frame-three death effect fires exactly once across fractional rates and 0.5x slow-mo.
for rate, logical in ((60, 1), (144, 1), (160, 1), (160, 0.5), (360, 1)):
    reset()
    player = u.reg_read(UC_X86_REG_EBP)
    wi(player + 0x458, 2)
    wi(player + 0x480, speed_cell)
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
        if major and run(0x425aa9, 0x425ab6, 0x425b9d) == 0x425ab6:
            pulses.append(expected)
        wf(speed_cell, logical * (starts[i + 1] - start) / 256)
        u.emu_start(BOOT, BOOT + 2)
        run(0x42618e, 0x4261f2)
        if major:
            expected += logical
        assert rf(player + 0x47c) == expected and ri(player + 0x478) == int(expected)
        if expected == 5:
            break
    assert expected == 5 and pulses == [3], (rate, logical, pulses)
print('PASS: TH10 all-state boundary timer, 8-frame deathbomb (60..360 Hz), and single frame-3 drop')

# C9: Invuln blink (0x425eb5) evaluates on boundary ticks and holds [ebp+0x370] across minor ticks.
reset(1)
player = u.reg_read(UC_X86_REG_EBP)
wi(player + 0x474, 2)
wi(player + 0x478, 3)
wi(player + 0x370, 0x1234)
wi(player + 0x314, 0)
run(0x425eb5, 0x425ef1)
assert u.reg_read(UC_X86_REG_EAX) == (0x1234 | 0x8000) and ri(player + 0x314) == 0xff0000ff
wi(player + 0x370, u.reg_read(UC_X86_REG_EAX))
# Minor tick after state_timer advanced to cur=4, prev=3 must hold the blink flag set.
wi(meta['major'], 0)
wi(player + 0x474, 3)
wi(player + 0x478, 4)
run(0x425eb5, 0x425ef1)
assert u.reg_read(UC_X86_REG_EAX) == (0x1234 | 0x8000)
# Next boundary tick (cur=4, prev=3, 4 % 3 != 0) clears the blink flag.
wi(meta['major'], 1)
run(0x425eb5, 0x425ef1)
assert u.reg_read(UC_X86_REG_EAX) == 0x1234
print('PASS: C9 invuln blink holds sprite tint across minor ticks and updates on boundary ticks')

# S6: Enemy hit-test guard at 0x42863e is left native and works at HFR + 0.5x ECL slow-motion.
assert bytes(u.mem_read(0x42863e, 6)) == b'\x3b\x85\x74\x04\x00\x00', '0x42863e must remain native'
for logical, expected_hits in ((1.0, 8), (0.5, 4)):
    reset()
    player = u.reg_read(UC_X86_REG_EBP)
    wi(player + 0x458, 1)
    wi(player + 0x474, 0xffffffff)
    wi(player + 0x478, 0)
    wf(player + 0x47c, 0.0)
    wi(player + 0x480, speed_cell)
    wf(speed_cell, 0.25 * logical)
    wf(meta['logical'], logical)
    hits = 0
    for tick in range(8 * 4):
        major = int(tick % 4 == 0)
        wi(meta['major'], major)
        u.emu_start(BOOT, BOOT + 2)
        run(0x42618e, 0x4261f2)
        if major:
            pc = run(0x428638, 0x428657, 0x42864e)
            if pc == 0x428657:
                hits += 1
    assert hits == expected_hits, (logical, hits, expected_hits)

# 0x426285 requires both boundary tick AND prev != cur.
for major, prev, cur, want in ((0, 59, 60, 0x4262b4), (1, 60, 60, 0x4262b4), (1, 59, 60, 0x42628a)):
    reset(major)
    player = u.reg_read(UC_X86_REG_EBP)
    wi(player + 0x474, prev)
    wi(player + 0x478, cur)
    assert run(0x426285, 0x42628a, 0x4262b4) == want
print('PASS: S6 native enemy hit-test guard (incl. 0.5x slow-mo) and 0x426285 boundary+timer gate')

# S2: Shot timer (0x428577) ticks on boundary ticks only so Marisa B laser modulo-4 hits (0x427c70) land.
mod4_entry = BOOT + 0x600
u.mem_write(mod4_entry, b'\x6a\x04\xe8' + struct.pack('<i', 0x427c70 - (mod4_entry + 7)))
for rate, logical, expected_hits in ((60, 1.0, 4), (144, 1.0, 4), (240, 1.0, 4), (360, 1.0, 4), (240, 0.5, 2)):
    reset()
    shot = ARENA + 0x3000
    wi(shot + 0x00, 0xffffffff)
    wi(shot + 0x04, 0)
    wf(shot + 0x08, 0.0)
    wi(shot + 0x0c, speed_cell)
    wf(meta['logical'], logical)
    starts = [i * 60 * 256 // rate for i in range(rate + 1)]
    hits = 0
    frames = 0
    for i, start in enumerate(starts[:-1]):
        major = (i == 0) or (start // 256 != starts[i - 1] // 256)
        wi(meta['major'], int(major))
        wf(speed_cell, logical * (starts[i + 1] - start) / 256.0)
        u.reg_write(UC_X86_REG_ESP, STACK)
        wi(STACK + 0x10, shot)
        u.reg_write(UC_X86_REG_EDI, shot + 0x20)
        u.emu_start(BOOT, BOOT + 2)
        run(0x428577, 0x4285c3)
        assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
        if major:
            u.reg_write(UC_X86_REG_ECX, shot)
            u.reg_write(UC_X86_REG_ESP, STACK)
            run(mod4_entry, mod4_entry + 7)
            assert u.reg_read(UC_X86_REG_ESP) == STACK
            if u.reg_read(UC_X86_REG_EAX) != 0:
                hits += 1
            frames += 1
            if frames == 16:
                break
    assert frames == 16 and hits == expected_hits, (rate, logical, frames, hits, expected_hits)
print('PASS: S2 shot timer boundary tick restores exact Marisa B modulo-4 laser DPS at 60..360 Hz')

# S4: Dmgvol countdown (0x425dde) ticks on boundary ticks only, keeping 1-frame and 13-frame durations exact.
for rate in (60, 240, 360):
    sub = rate // 60
    for dur in (1, 13):
        reset()
        vol = ARENA + 0x3400
        wi(vol + 0x20, dur + 1)
        wi(vol + 0x24, dur)
        wf(vol + 0x28, float(dur))
        wi(vol + 0x2c, speed_cell)
        wf(speed_cell, 1.0 / sub)
        wi(vol + 0x44, 1)
        alive_boundaries = 0
        for tick in range((dur + 2) * sub):
            major = int(tick % sub == 0)
            wi(meta['major'], major)
            u.reg_write(UC_X86_REG_EDI, vol)
            u.emu_start(BOOT, BOOT + 2)
            run(0x425dde, 0x425e31)
            assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
            if ri(vol + 0x44) & 1:
                if major:
                    alive_boundaries += 1
            else:
                assert major and alive_boundaries == dur - 1, (rate, dur, tick, alive_boundaries)
                break
        assert (ri(vol + 0x44) & 1) == 0 and alive_boundaries == dur - 1
print('PASS: S4 dmgvol 1-frame and 13-frame lifetimes remain exact at 60/240/360 Hz')

# S5: Firing driver (0x4262c7) skips minor ticks and swaps [0x476f78]=g_logical on boundary ticks.
assert bytes(u.mem_read(0x428243, 5)) == b'\xe8\xf8\x3c\x02\x00', '0x428243 must remain native'
orig_428160 = bytes(u.mem_read(0x428160, 4))
fired_frames = []
def on_fire_shot_frame(uc, address, size, unused):
    fired_frames.append(u.reg_read(UC_X86_REG_EBX))
fire_hook = u.hook_add(UC_HOOK_CODE, on_fire_shot_frame, begin=0x428160, end=0x428160)
try:
    u.mem_write(0x428160, b'\x31\xc0\xc3\x90')
    u.ctl_remove_cache(0x428160, 0x428164)
    reset()
    player = u.reg_read(UC_X86_REG_EBP)
    wi(player + 0x458, 1)
    wi(player + 0x460, 0xfffffffe)
    wi(player + 0x464, 0xffffffff)
    wf(player + 0x468, -1.0)
    wi(player + 0x46c, 0x476f78)
    wi(player + 0x470, 1)
    wi(0x474e5c, 1)  # Z shot key held
    wf(0x476f78, 0.25)
    wf(meta['logical'], 1.0)
    for tick in range(32 * 4):
        major = int(tick % 4 == 0)
        wi(meta['major'], major)
        u.reg_write(UC_X86_REG_ESP, STACK)
        u.reg_write(UC_X86_REG_EBP, player)
        u.emu_start(BOOT, BOOT + 2)
        run(0x4262c5, 0x4262cc)
        assert u.reg_read(UC_X86_REG_ESP) == STACK
        assert rf(0x476f78) == 0.25, 'fire_wrap must restore [0x476f78]'
    assert fired_frames == list(range(16)) * 2, fired_frames
finally:
    u.hook_del(fire_hook)
    u.mem_write(0x428160, orig_428160)
    u.ctl_remove_cache(0x428160, 0x428164)
print('PASS: S5 fire_bullets runs on boundary ticks with exact 16-frame cycle (0..15) and restores [0x476f78]')

# S7: Reimu homing callback (0x428b10) runs only on boundary ticks with shot timer changed.
homing_entry = BOOT + 0x640
u.mem_write(homing_entry, b'\xe8' + struct.pack('<i', 0x428b10 - (homing_entry + 5)))
homing_accel = rf(0x470c18)
assert math.isclose(homing_accel, 0.1, abs_tol=1e-6), homing_accel
for major, prev, cur, delta in ((0, 0, 1, 0.0), (1, 1, 1, 0.0), (1, 0, 1, homing_accel)):
    reset(major)
    shot = ARENA + 0x3800
    wi(shot + 0x00, prev)
    wi(shot + 0x04, cur)
    wi(shot + 0x40, 1)
    wi(shot + 0x4c, 0)
    wf(shot + 0x2c, 1.0)
    u.reg_write(UC_X86_REG_EDX, shot)
    u.reg_write(UC_X86_REG_ESP, STACK)
    run(homing_entry, homing_entry + 5)
    assert u.reg_read(UC_X86_REG_ESP) == STACK
    assert math.isclose(rf(shot + 0x2c), 1.0 + delta, abs_tol=1e-5), (major, prev, cur, rf(shot + 0x2c))
print('PASS: S7 Reimu homing callback gated to boundary ticks with changed shot timer')

# D1: Bullet ex_wrap_x (0x407e02) & ex_wrap_y (0x407eba) subtract full 1.0 wrap count at HFR.
for start_addr, end_addr in ((0x407dfd, 0x407e07), (0x407eb5, 0x407ebf)):
    reset(0)
    timer = ARENA + 0x3c00
    wi(timer + 0x00, 3)
    wi(timer + 0x04, 2)
    wf(timer + 0x08, 2.0)
    wi(timer + 0x0c, speed_cell)
    wf(speed_cell, 0.25)
    wf(meta['logical'], 1.0)
    u.reg_write(UC_X86_REG_ESI, timer)
    u.reg_write(UC_X86_REG_ESP, STACK)
    run(start_addr, end_addr)
    assert u.reg_read(UC_X86_REG_ESP) == STACK
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
    assert ri(timer + 0x00) == 2 and ri(timer + 0x04) == 1 and rf(timer + 0x08) == 1.0
print('PASS: D1 bullet ex_wrap_x/ex_wrap_y decrement wrap count by full 1.0 at HFR')

# D5: Timer::add (0x44bf8d) ceils negative countdowns when sub-stepped, keeps positive adds
# truncated, absorbs +5e-7 float drift near 0, and keeps stock 60 Hz bit-exact.
for factor, ticks_expected in ((1.0, 3), (1.0 / 6.0, 18)):
    reset(0)
    bullet = u.reg_read(UC_X86_REG_EBP)
    wi(bullet + 0x43c, 0x8000)
    wi(bullet + 0x718, 4)
    wi(bullet + 0x71c, 3)
    wf(bullet + 0x720, 3.0)
    wi(bullet + 0x724, speed_cell)
    wf(speed_cell, factor)
    wf(meta['factor'], factor)
    active_ticks = 0
    for _ in range(30):
        u.reg_write(UC_X86_REG_ESP, STACK)
        u.emu_start(BOOT, BOOT + 2)
        run(0x40640d, 0x40643e)
        if ri(bullet + 0x43c) & 0x8000:
            active_ticks += 1
        else:
            break
    assert (ri(bullet + 0x43c) & 0x8000) == 0 and active_ticks == ticks_expected, (factor, active_ticks)

# Positive Timer::add(+1.0f) stays truncated (0.0 + 0.25 -> int 0, not 1); tiny +0.0005f countdown drift -> 0.
timer_add_entry = BOOT + 0x680
for delta_bits, start_f, speed_v, want_int in (
    (0x3f800000, 0.0, 0.25, 0),          # +1.0f * 0.25 -> 0.25 -> trunc 0
    (0xbf800000, 0.2505, 0.25, 0),       # -1.0f * 0.25 -> +0.0005f <= 0.001f -> 0
    (0xbf800000, 1.0, 0.25, 1),          # -1.0f * 0.25 -> 0.75f > 0.001f -> ceil 1
    (0xbf800000, 1.25, 0.25, 1),         # -1.0f * 0.25 -> exact 1.0f -> (int)(1.0-0.001)+1 = 1 (not 2!)
):
    reset(0)
    t = ARENA + 0x3e00
    wi(t + 0x00, 0)
    wi(t + 0x04, int(start_f))
    wf(t + 0x08, start_f)
    wi(t + 0x0c, speed_cell)
    wf(speed_cell, speed_v)
    wf(meta['factor'], speed_v)
    u.mem_write(timer_add_entry, b'\x68' + struct.pack('<I', delta_bits) +
                b'\xe8' + struct.pack('<i', 0x44bf40 - (timer_add_entry + 10)))
    u.ctl_remove_cache(timer_add_entry, timer_add_entry + 10)
    u.reg_write(UC_X86_REG_ESI, t)
    u.reg_write(UC_X86_REG_ESP, STACK)
    run(timer_add_entry, timer_add_entry + 10)
    assert u.reg_read(UC_X86_REG_ESP) == STACK and u.reg_read(UC_X86_REG_FPTAG) == 0xffff
    assert ri(t + 0x04) == want_int, (hex(delta_bits), start_f, ri(t + 0x04), want_int)
print('PASS: D5 Timer::add countdown ceil (3.0f at 60/360 Hz, drift absorption, positive trunc)')

# D6: Bullet state 2->1 spawn promotion (0x40636c) skips on minor ticks and promotes on major ticks.
for major, want_pc, want_state in ((0, 0x40651b, 2), (1, 0x406373, 1)):
    reset(major)
    bullet = u.reg_read(UC_X86_REG_EBP)
    u.reg_write(UC_X86_REG_EBX, 1)
    u.mem_write(bullet + 0x446, struct.pack('<H', 2))
    assert run(0x40636c, 0x406373, 0x40651b) == want_pc
    assert struct.unpack('<H', u.mem_read(bullet + 0x446, 2))[0] == want_state
print('PASS: D6 bullet state 2->1 spawn promotion gated to frame boundaries')

FPS = ARENA + 0x8000
CTX = 0x4924f0
FREQUENCY = 10_000_000
QPC_ORIGIN = 100_000_000
UPTIME_SECONDS = 3600
CLOCK_RESULT = BOOT + 0x200
SHIMS = BOOT + 0x400


def wd(addr, value):
    u.mem_write(addr, struct.pack('<d', value))


def rd(addr):
    return struct.unpack('<d', u.mem_read(addr, 8))[0]


# Native clock imports: critical sections, QPC, multimedia timer APIs.
imports = {
    0x4660b0: 'enter', 0x4660b4: 'leave', 0x4660fc: 'qpc',
    0x466278: 'begin', 0x466274: 'end', 0x466270: 'time',
}
shims = {}
for index, (iat, name) in enumerate(imports.items()):
    address = SHIMS + index * 16
    wi(iat, address)
    shims[address] = name
    u.mem_write(address, b'\xc3' if name == 'time' else b'\xc2\x04\x00')

wall = 0.0


def clock_import(uc, address, size, unused):
    name = shims.get(address)
    if name == 'qpc':
        out = ri(u.reg_read(UC_X86_REG_ESP) + 4)
        u.mem_write(out, struct.pack('<Q', QPC_ORIGIN + round(wall * FREQUENCY)))
        u.reg_write(UC_X86_REG_EAX, 1)
    elif name == 'time':
        u.reg_write(UC_X86_REG_EAX, round((UPTIME_SECONDS + wall) * 1000))


u.hook_add(UC_HOOK_CODE, clock_import, begin=SHIMS, end=SHIMS + 0x100)


# Separate fixed entry points avoid self-modifying code in the per-frame loop.
entries = {}
for index, address in enumerate((0x439540, 0x4134b0)):
    entry = BOOT + 0x500 + index * 0x20
    code = b'\xe8' + struct.pack('<i', address - (entry + 5))
    if index == 0:
        code += b'\xdd\x1d' + struct.pack('<I', CLOCK_RESULT)
    u.mem_write(entry, code)
    entries[address] = (entry, entry + len(code))


def native_call(address, clock=False):
    # A real CALL is necessary: the FPS function realigns ESP before saving EBP.
    u.reg_write(UC_X86_REG_ESP, STACK)
    u.reg_write(UC_X86_REG_ESI, FPS)
    run(entries[address][0], entries[address][1])
    assert u.reg_read(UC_X86_REG_ESP) == STACK
    assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff, (hex(address), wall, hex(u.reg_read(UC_X86_REG_FPTAG)))
    return rd(CLOCK_RESULT) if clock else None


installed_branch = bytes(u.mem_read(0x413508, 2))
assert installed_branch == b'\xeb\x5b', 'installed patch must bypass the clock watchdog'


def simulate(rate, patched, seconds=8):
    global wall
    reset()
    u.mem_write(0x413508, installed_branch if patched else b'\x75\x5b')
    # Unicorn caches translated code, so invalidate it when changing the branch.
    u.ctl_remove_cache(0x4134b0, 0x4135c8)
    u.mem_write(0x492508, struct.pack('<Q', FREQUENCY))
    u.mem_write(0x492510, struct.pack('<Q', QPC_ORIGIN))
    for addr in (0x492540, CTX + 0x38, CTX + 0x40, CTX + 0x48):
        wd(addr, 0)
    wi(0x477810, ARENA + 0x9000)
    wd(FPS + 0x14, 0)
    zero_fps = 0
    backwards = 0
    largest_jump = 0
    previous = 0
    for frame in range(1, rate * seconds + 1):
        wall = frame / rate
        now = native_call(0x439540, clock=True)
        if now < previous - 0.001:
            backwards += 1
        largest_jump = max(largest_jump, now - previous)
        previous = now
        native_call(0x4134b0)
        # The real draw callback increments this after calculating/displaying FPS.
        wi(FPS + 0x20, ri(FPS + 0x20) + 1)
        if wall > 3 and 0 <= rf(FPS + 0x34) < 0.05:
            zero_fps += 1
    return {
        'qpc_enabled': ri(0x492508) == FREQUENCY,
        'backwards': backwards,
        'largest_jump_s': largest_jump,
        'zero_fps_frames': zero_fps,
        'fps': rf(FPS + 0x34),
        'watchdog_count': ri(FPS + 0x1c),
        'accounting': (rd(FPS + 0x24), rd(FPS + 0x2c)),
    }


baseline = simulate(360, False)
assert not baseline['qpc_enabled'], baseline
assert baseline['backwards'] > 0, baseline
assert baseline['largest_jump_s'] > UPTIME_SECONDS - 60, baseline
assert baseline['zero_fps_frames'] > 0, baseline
print('PASS: unpatched 360 FPS reproduces clock fallback, jumps and 0.0 FPS:', baseline, flush=True)

for rate in (60, 64, 65, 66, 120, 144, 240, 360, 1000):
    result = simulate(rate, True)
    assert result['qpc_enabled'] and result['watchdog_count'] == 0, (rate, result)
    assert result['backwards'] == 0 and result['zero_fps_frames'] == 0, (rate, result)
    assert result['largest_jump_s'] < 1.01 / rate, (rate, result)
    assert math.isclose(result['fps'], rate, rel_tol=0.035), (rate, result)
    if rate == 60:
        original = simulate(rate, False)
        assert original == result, (original, result)
print('PASS: 60..1000 FPS keeps QPC and monotonic time; stock FPS/slowdown accounting unchanged')

# Execute the retained native deadline loop, without running the game's renderer.
# A watchdog clock jump asks it to add 1/60 second once per missed frame. One hour
# of machine uptime produces 216,000 iterations before any update or draw can run.
reset()
wd(CTX + 0x48, 2.0)
wd(CTX + 0x38, 2.0 + UPTIME_SECONDS)
u.reg_write(UC_X86_REG_EBP, CTX)
loop_iterations = 0


def count_loop(uc, address, size, unused):
    global loop_iterations
    loop_iterations += 1


counter = u.hook_add(UC_HOOK_CODE, count_loop, begin=0x4393d0, end=0x4393d0)
u.emu_start(0x4393d0, 0x4393e9, count=3_000_000)
u.hook_del(counter)
assert u.reg_read(UC_X86_REG_EIP) == 0x4393e9
assert abs(loop_iterations - 60 * UPTIME_SECONDS) <= 1, loop_iterations
assert u.reg_read(UC_X86_REG_FPTAG) == 0xffff
print(f'PASS: native pre-draw loop executes {loop_iterations:,} iterations for the clock jump')

# Stage transitions leave Supervisor+0x39c ([0x491fc4]) == 0 and GameManager::on_registration
# preserves ZF across the patched SPEED_ONE_PERM write to 0x476f78 before branching at 0x4178c7.
# GameManager::dtor likewise relies on ZF across the patched write at 0x417ca9 before 0x417cb8.
OP_SHIM = (
    b'\x31\xc0'                      # xor eax, eax
    b'\x83\xc0\x01'                  # add eax, 1 (force ZF=0 inside ops[s->op])
    b'\xba\x00\x00\x80\x3e'          # mov edx, 0x3e800000 (0.25f)
    b'\x89\x15\x78\x6f\x47\x00'      # mov dword ptr [0x476f78], edx
    b'\xc3'                          # ret
)
SAVED_OPS = []
for site in (0x4178b1, 0x417ca9):
    assert bytes(u.mem_read(site, 1)) == b'\xe8', f'expected patched call at {site:#x}'
    stub_addr = site + 5 + struct.unpack('<i', u.mem_read(site + 1, 4))[0]
    stub_bytes = bytes(u.mem_read(stub_addr, 128))
    call_off = stub_bytes.index(b'\x0f\x11\x7c\x24\x70\xe8') + 5
    op_addr = stub_addr + call_off + 5 + struct.unpack('<i', stub_bytes[call_off + 1:call_off + 5])[0]
    if all(addr != op_addr for addr, _ in SAVED_OPS):
        map_region(op_addr, len(OP_SHIM))
        SAVED_OPS.append((op_addr, bytes(u.mem_read(op_addr, len(OP_SHIM)))))
        u.mem_write(op_addr, OP_SHIM)
        u.ctl_remove_cache(op_addr, op_addr + len(OP_SHIM))

try:
    for reset_stats, expected_pc in ((0, 0x4179e9), (1, 0x4178cd)):
        reset()
        wi(0x476f78, 0)
        wi(0x491fc4, reset_stats)
        u.reg_write(UC_X86_REG_EDI, 0)
        pc = run(0x4178ab, 0x4179e9, 0x4178cd)
        assert pc == expected_pc, f'reset_stats={reset_stats}: stopped at {pc:#x}, wanted {expected_pc:#x}'
        assert rf(0x476f78) == 0.25 and ri(0x474c88) == 0 and ri(0x474c8c) == 0
        assert u.reg_read(UC_X86_REG_ESP) == STACK

    for next_scene, expected_pc in ((0xa, 0x417cba), (0x7, 0x417d26)):
        reset()
        wi(0x476f78, 0)
        wi(0x491fb8, next_scene)
        pc = run(0x417c98, 0x417cba, 0x417d26)
        assert pc == expected_pc, f'next_scene={next_scene}: stopped at {pc:#x}, wanted {expected_pc:#x}'
        assert rf(0x476f78) == 0.25 and u.reg_read(UC_X86_REG_EBX) == 2
        assert u.reg_read(UC_X86_REG_ESP) == STACK
finally:
    for op_addr, orig in SAVED_OPS:
        u.mem_write(op_addr, orig)
        u.ctl_remove_cache(op_addr, op_addr + len(orig))
print('PASS: TH10 speed stubs preserve EFLAGS across GameManager stage-transition and dtor branches')
