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

# 0x442bda: invincibility blink guard follows g_ptf_prev / g_ptf_cur.
for moved in (0, 1):
    reset()
    wf(meta['ptf_prev'], 10.0); wf(meta['ptf_cur'], 10.5 if moved else 10.0)
    pl = u.reg_read(UC_X86_REG_EDI); wi(pl + 0x628, 12); wi(pl + 0x624, 11)
    pc = run(0x442bda, 0x442be8, 0x442c19)
    assert pc == (0x442be8 if moved else 0x442c19), (moved, hex(pc))
    if moved: assert u.reg_read(UC_X86_REG_EAX) == 12
print('PASS: TH16 invincibility blink follows the state timer float')

# 0x4421be: focus counter [edi+0x16684]++ once per frame (timer +0x624/+0x628).
for changed in (0, 1):
    reset()
    pl = u.reg_read(UC_X86_REG_EDI)
    wi(pl + 0x624, 4); wi(pl + 0x628, 5 if changed else 4); wi(pl + 0x16684, 9)
    run(0x4421be, 0x4421c4)
    assert ri(pl + 0x16684) == (10 if changed else 9), (changed, ri(pl + 0x16684))
print('PASS: TH16 focus counter increments once per frame')

# 0x442416: options exponential approach (main + sub-season), boundary tick only (counter in EAX).
for major in (0, 1):
    for count in (0x10, 0x1e):
        reset(major); u.reg_write(UC_X86_REG_EAX, count)
        pc = run(0x442416, 0x44241f, 0x4424c4)
        assert pc == (0x44241f if (major and count >= 0x1e) else 0x4424c4), (major, count, hex(pc))
print('PASS: TH16 option approach runs on boundary tick only')

# 0x442d7f: TH16 player speed modifier reset ([edi+0x16688] = 1.0f), boundary tick only so
# Bomb's 1.5f / 0.2f buff persists across minor ticks.
for major in (0, 1):
    reset(major)
    pl = u.reg_read(UC_X86_REG_EDI); wf(pl + 0x16688, 1.5)
    pc = run(0x442d7f, 0x442d89)
    assert pc == 0x442d89
    assert rf(pl + 0x16688) == (1.0 if major else 1.5), (major, rf(pl + 0x16688))
print('PASS: TH16 player speed modifier reset runs on boundary tick only')

# 0x442a4d / 0x442a6e: shot array per-frame rates scaled by g_factor.
for factor in (1.0, 0.25):
    reset(); wf(meta['factor'], factor)
    t = u.reg_read(UC_X86_REG_EDI)
    wf(t - 0x60, 0.5); wf(t - 0x64, 3.0); wf(t - 0x58, -0.25); wf(t - 0x5c, 1.0)
    run(0x442a4d, 0x442a59)
    assert abs(xmm(UC_X86_REG_XMM0) - (3.0 + 0.5 * factor)) < 1e-6 and u.reg_read(UC_X86_REG_ECX) == 0
    run(0x442a6e, 0x442a78)
    assert abs(xmm(UC_X86_REG_XMM0) - (1.0 - 0.25 * factor)) < 1e-6
print('PASS: TH16 shot array rates are per frame, not per tick')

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
# Boundary tick only; when present, swaps [SPEED] to g_logical around call eax, passes [ebp-0x38]
# in ECX, preserves return value EAX, and restores [SPEED] and ESP.
FAKE_CB = BOOT + 0x200
# mov edx, [SPEED]; mov [SCRATCH], edx; mov [SCRATCH+4], ecx; mov eax, 0x42; ret
SCRATCH = SCRATCH_OUT = BOOT + 0x280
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
            w = u.reg_read(UC_X86_REG_EDI)
            wi(w + 0x2c, FAKE_CB if present else 0)
            ebp = STACK + 0x100
            u.reg_write(UC_X86_REG_EBP, ebp)
            wi(ebp - 0x38, 0x12345678)
            pc = run(0x445759, 0x445765, 0x44576d)
            if major and present:
                assert pc == 0x445765, (major, present, hex(pc))
                assert u.reg_read(UC_X86_REG_EAX) == 0x42
                assert rf(SCRATCH) == logical, f'cb saw speed {rf(SCRATCH)}, expected {logical}'
                assert ri(SCRATCH + 4) == 0x12345678, 'cb must receive [ebp-0x38] in ECX'
                assert abs(rf(SPEED) - 0.25 * logical) < 1e-6, 'sub-step speed must be restored'
            else:
                assert pc == 0x44576d, (major, present, hex(pc))
                assert ri(SCRATCH) == 0
            assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 weapon callbacks run on boundary tick with logical speed')

# 0x4451eb: muzzle Motion::step (0x402ff0) at shot creation runs with logical speed.
u.mem_write(0x402ff0, b'\xa1' + struct.pack('<I', SPEED) + b'\xc3')   # mov eax,[speed]; ret
for factor, logical in ((0.25, 1.0), (0.5, 0.5), (1.0, 1.0)):
    reset(); wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor * logical)
    run(0x4451eb, 0x4451f0)
    assert u.reg_read(UC_X86_REG_EAX) == struct.unpack('<I', struct.pack('<f', logical))[0], (factor, logical)
    assert abs(rf(SPEED) - factor * logical) < 1e-6, 'sub-step speed must be restored'
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 shot creation steps the muzzle by a whole frame')

# 0x445a50: player shots against enemies state-timer guard.
for moved in (0, 1):
    reset(); wf(meta['ptf_prev'], 3.0); wf(meta['ptf_cur'], 3.25 if moved else 3.0)
    pc = run(0x445a50, 0x445a58, 0x445a63)
    assert pc == (0x445a63 if moved else 0x445a58), (moved, hex(pc))
print('PASS: TH16 shot-versus-enemy guard follows the state timer float')

# 0x43ac9f inside timer_rewind (0x43ac80): rewinds by full logical amount at any sub-step factor.
for factor, logical in ((0.25, 1.0), (1.0, 1.0), (1.0 / 6.0, 1.0), (0.25, 0.5)):
    reset()
    wf(meta['factor'], factor); wf(meta['logical'], logical); wf(SPEED, factor)
    timer = u.reg_read(UC_X86_REG_ESI)
    wi(timer + 0x00, 13); wi(timer + 0x04, 14); wf(timer + 0x08, 14.0); wi(timer + 0x0c, 0)
    u.reg_write(UC_X86_REG_ECX, timer)
    u.reg_write(UC_X86_REG_ESP, STACK - 8)
    wi(STACK - 8, BOOT + 128); wi(STACK - 4, 14)
    run(0x43ac80, BOOT + 128)
    want = 14.0 - 14.0 * logical
    assert abs(rf(timer + 8) - want) < 1e-5, f'factor {factor}: rewound to {rf(timer + 8)}, wanted {want}'
    assert ri(timer + 4) == int(want)
    assert ri(timer + 0) == 14
    assert u.reg_read(UC_X86_REG_ESP) == STACK
print('PASS: TH16 shot cycle rewinds by a whole cycle at any sub-step factor')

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

# Frame calls, latency_cmp, runner entry and epilogue checks.
for call_site in (0x459f79, 0x459f97, 0x459fa3):
    assert u.mem_read(call_site, 1) == b'\xe8', f'frame call {hex(call_site)} must remain a call'
assert bytes(u.mem_read(0x45af90, 7)) == bytes.fromhex('80 3d c9 12 4c 00 7f')
assert u.mem_read(0x401460, 1) == b'\xe9'
assert bytes(u.mem_read(0x40156f, 1)) == b'\xc3'
print('PASS: TH16 frame calls, latency_cmp, and runner entry/return verified')
