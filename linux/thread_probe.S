// Regression: glibc's unwinder is lazy-loaded by the translator when its
// first emulated pthread returns. Fork alone does not exercise this path.
.text
.global _start
_start:
    mov x0, #0x0f00
    movk x0, #0x35, lsl #16   // THREAD, SYSVSEM, PARENT_SETTID, CHILD_CLEARTID
    adr x1, stack_end
    adr x2, tid
    mov x3, xzr
    mov x4, x2
    mov x8, #220
    svc #0
    cbz x0, child
    tbnz x0, #63, bad
1:  adr x0, tid
    ldar w2, [x0]
    cbz w2, 2f
    mov x1, #0
    mov x3, #0
    mov x8, #98
    svc #0
    b 1b
2:  adr x0, ran
    ldar w1, [x0]
    cmp w1, #1
    b.ne bad
    mov x0, #1
    adr x1, message
    mov x2, #length
    mov x8, #64
    svc #0
    mov x0, #0
    b finish
bad:
    mov x0, #50
finish:
    mov x8, #94
    svc #0
child:
    mov x8, #174
    svc #0
    cbnz x0, bad
    adr x0, ran
    mov w1, #1
    stlr w1, [x0]
    mov x0, #0
    mov x8, #93
    svc #0
message:
    .ascii "guest: clone thread and exit OK\n"
.set length, .-message
.bss
.balign 16
tid: .space 4
ran: .space 4
.balign 16
.space 65536
stack_end:
