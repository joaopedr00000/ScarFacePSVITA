#if defined(__arm__)
.syntax unified
.arm
.fpu neon
.text
.align 2
.global x86_fiber_switch
.type x86_fiber_switch, %function
x86_fiber_switch:
    .fnstart
    .cantunwind
    stmia r0, {r4-r11}
    str sp, [r0, #0x20]
    str lr, [r0, #0x24]
    vmrs r2, fpscr
    str r2, [r0, #0x28]
    add r2, r0, #0x30
    vstmia r2, {d8-d15}
    ldmia r1, {r4-r11}
    ldr sp, [r1, #0x20]
    ldr lr, [r1, #0x24]
    ldr r2, [r1, #0x28]
    vmsr fpscr, r2
    add r2, r1, #0x30
    vldmia r2, {d8-d15}
    bx lr
    .fnend
.size x86_fiber_switch, .-x86_fiber_switch

.align 2
.global x86_fiber_trampoline
.type x86_fiber_trampoline, %function
x86_fiber_trampoline:
    .fnstart
    .cantunwind
    mov r11, #0
    mov r0, r5
    blx r4
    udf #0
    .fnend
.size x86_fiber_trampoline, .-x86_fiber_trampoline
.section .note.GNU-stack,"",%progbits
#endif
