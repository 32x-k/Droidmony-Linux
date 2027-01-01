// Additional entries in the existing Linux-user loader stub page.
// Original small-size branches and the initial 32-byte comparison stay intact.
// The caller's operands and x8 must survive a rejected request.
.text
.macro host operation
    mov x15, x0
    mov x17, x8
    mov x16, xzr
    movz x8, #\operation
    movk x8, #0x444d, lsl #16
    svc #0
    mov x8, x17
    mov x0, x15
.endm

.global dm_move
dm_move:
    cmp x2, #4096
    b.lo 1f
    host 0x104
    cbz x16, 1f
    ret
1:  sub x14, x0, x1
    b move_resume

.global dm_fill
dm_fill:
    cmp x2, #8192
    b.lo 1f
    host 0x105
    cbz x16, 1f
    ret
1:  and w1, w1, #0xff
    b fill_resume

.global dm_compare
dm_compare:
    cmp x2, #512
    b.lo 1f
    host 0x106
    cbz x16, 1f
    mov w0, wzr
    ret
1:  and x6, x1, #0xf
    b compare_resume
