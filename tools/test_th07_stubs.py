"""Check the emitted TH07 bridges against the original executable's calling conventions."""
from x86_test_support import (
    ARENA, STACK, map_region, regs, reset, ri, run, u, wi,
)
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_ECX, UC_X86_REG_EDX,
    UC_X86_REG_EFLAGS, UC_X86_REG_ESP,
)


def branch_target(address, opcode):
    data = bytes(u.mem_read(address, 5))
    assert data[0] == opcode, f"{address:#x} does not hold {opcode:#x}"
    return address + 5 + int.from_bytes(data[1:], "little", signed=True)


def observe_call(address, body):
    seen = []
    map_region(address, len(body))
    u.mem_write(address, body)

    def on_call(uc, pc, size, unused):
        sp = uc.reg_read(UC_X86_REG_ESP)
        seen.append((uc.reg_read(UC_X86_REG_ECX), uc.reg_read(UC_X86_REG_EDX), ri(sp + 4)))

    u.hook_add(UC_HOOK_CODE, on_call, begin=address, end=address)
    return seen


# The new scheduler owns frame skipping and pacing. Neither bypass changes the
# stack, flags, or registers used by the game's Present tail.
reset()
assert bytes(u.mem_read(0x434718, 2)) == b"\x90\x90"
before = [u.reg_read(reg) for reg in (*regs, UC_X86_REG_ESP, UC_X86_REG_EFLAGS)]
run(0x434820, 0x434A18)
assert [u.reg_read(reg) for reg in (*regs, UC_X86_REG_ESP, UC_X86_REG_EFLAGS)] == before

# The native runner supplies ECX = callback argument and EDX = chain node.
# The adapter returns the native callback result to the game's switch.
reset()
node, argument = ARENA + 0x2200, ARENA + 0x2400
wi(u.reg_read(UC_X86_REG_EBP) - 4, node)
wi(node + 0x1C, argument)
draw_stub = branch_target(0x42FE48, 0xE9)
draw_calls = observe_call(branch_target(draw_stub + 9, 0xE8), b"\xB8\x03\x00\x00\x00\xC3")
run(0x42FE48, 0x42FE54)
assert [(arg, ptr) for arg, ptr, _ in draw_calls] == [(argument, node)]
assert u.reg_read(UC_X86_REG_EAX) == 3
assert u.reg_read(UC_X86_REG_ESP) == STACK

# PushSprite is a thiscall with one stack argument. The bridge also forwards
# the VM from DrawInner's frame without shifting that argument or its cleanup.
reset()
manager, vm, vertices = ARENA + 0x2800, ARENA + 0x3000, ARENA + 0x4000
u.reg_write(UC_X86_REG_ECX, manager)
u.reg_write(UC_X86_REG_ESP, STACK - 4)
wi(u.reg_read(UC_X86_REG_EBP) + 8, vm)
wi(STACK - 4, vertices)
quad_stub = branch_target(0x44F56C, 0xE8)
quad_calls = observe_call(branch_target(quad_stub + 3, 0xE9), b"\x31\xC0\xC2\x04\x00")
run(0x44F56C, 0x44F571)
assert quad_calls == [(manager, vm, vertices)]
assert u.reg_read(UC_X86_REG_ESP) == STACK

# The recorder stores the logic FPS in its seven-bit field. The original EAX
# and neighbouring game state remain available to the native FPS renderer.
reset()
wi(0x575AD8, 0x31415926)
eax = u.reg_read(UC_X86_REG_EAX)
run(0x439274, 0x43927A)
assert ri(0x575AD8) == 0x3141003C
assert u.reg_read(UC_X86_REG_EAX) == eax
print("PASS: TH07 limiter, draw/quad calling conventions, and replay FPS sample")

# DrawInner skips the pixel-snapping block for game sprites handled by the
# subpixel helper, and skips both snapping and the subpixel half-pixel shift
# whenever drawFlags & 1 is clear (e.g. rotated bullets).
reset()
vm = ARENA + 0x4500
snap_stub = branch_target(0x44F049, 0xE9)
helper = branch_target(snap_stub + 18, 0xE8)
calls = observe_call(helper, b"\x31\xc0\x81\xf9" + vm.to_bytes(4, "little") + b"\x0f\x94\xc0\xc3")
for arg, flags, expected in ((vm, 1, 0x44F0BB), (vm + 4, 1, 0x44F053), (vm, 0, 0x44F0BB), (vm + 4, 0, 0x44F0BB)):
    reset()
    frame = u.reg_read(UC_X86_REG_EBP)
    wi(frame + 8, arg)
    wi(frame + 12, flags)
    run(0x44F049, expected)
    assert u.reg_read(UC_X86_REG_ESP) == STACK
assert [call[0] for call in calls] == [vm, vm + 4]
print("PASS: TH07 subpixel sprites bypass native snapping while drawFlags==0 skips half-pixel shift")
