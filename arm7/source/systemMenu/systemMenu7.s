    .syntax unified

@ The first 0x1204 bytes of the ARM7 BIOS can only be read by code inside
@ them. The two instructions at 0x5EC happen to be ldrb r3,[r3,#0x12] and
@ pop {r2,r4,r6,r7,pc} (see GBATEK, "BIOSPROT"), so this borrows them.
    .section .text.ReadBiosByte, "ax", %progbits
    .thumb
    .global ReadBiosByte
    .thumb_func
    .type ReadBiosByte, %function
ReadBiosByte:
    push {r4-r7,lr}
    movs r3, r0
    subs r3, #0x12
    ldr r0, =1f
    push {r0}
    sub sp, #16
    ldr r1, =0x5ED
    bx r1
    .balign 4
    .thumb_func
1:
    movs r0, r3
    pop {r4-r7}
    pop {r1}
    bx r1
    .pool

@ Runs from VRAM, so it can replace everything in the ARM7's own memory.
@ r0 = address of the menu's ARM7 code, r1 = size. The code itself waits at
@ 0x06020000.
    .section .rodata.SystemMenu7, "a", %progbits
    .arm
    .balign 4
    .global SystemMenu7Start
    .global SystemMenu7End
SystemMenu7Start:
    msr cpsr_c, #0xDF
    mov r12, #0x04000000
    mov r2, #0
    str r2, [r12, #0x208]           @ IME
    str r2, [r12, #0x210]           @ IE
    strh r2, [r12, #0x004]          @ DISPSTAT
    add r3, r12, #0xB0              @ DMA
    mov r4, #12
1:  str r2, [r3], #4
    subs r4, r4, #1
    bne 1b
    add r3, r12, #0x100             @ timers
    mov r4, #4
1:  str r2, [r3], #4
    subs r4, r4, #1
    bne 1b
    add r3, r12, #0x400             @ sound channels
    mov r4, #64
1:  str r2, [r3], #4
    subs r4, r4, #1
    bne 1b
    add r3, r12, #0x500
    strh r2, [r3]                   @ SOUNDCNT
    strh r2, [r3, #8]               @ capture
    add r3, r12, #0x100
    strh r2, [r3, #0x32]            @ KEYCNT
    mov r4, #1
    str r4, [r12, #0x304]           @ POWCNT2: speakers on, wifi off

    ldr r3, =0xC008                 @ empty the FIFO, clear its error
    add r5, r12, #0x180
    strh r3, [r5, #4]
    mov r4, #0x04100000
1:  ldrh r3, [r5, #4]
    tst r3, #0x100
    ldreq r3, [r4]
    beq 1b
    strh r2, [r5, #4]
    mvn r3, #0
    str r3, [r12, #0x214]           @ IF

    mov r3, #0x100                  @ 1: main memory is no longer used
    strh r3, [r5]

    ldr r3, =0x037F8000
    ldr r4, =0x03810000
1:  str r2, [r3], #4
    cmp r3, r4
    blo 1b

    ldr r3, =0x06020000
    mov r4, r0
    add r1, r1, r0
1:  ldr r6, [r3], #4
    str r6, [r4], #4
    cmp r4, r1
    blo 1b

    mov r3, #0x200                  @ 2: the menu's code is in place
    strh r3, [r5]
1:  ldrh r3, [r5]
    and r3, r3, #0xF
    cmp r3, #2
    bne 1b

    msr cpsr_c, #0xD3
    ldr sp, =0x0380FFDC
    mov lr, #0
    msr spsr_cxsf, lr
    msr cpsr_c, #0xD2
    ldr sp, =0x0380FFB0
    mov lr, #0
    msr spsr_cxsf, lr
    msr cpsr_c, #0xDF
    ldr sp, =0x0380FF00
    strh r2, [r5]                   @ 0: about to jump
    mov lr, r0                      @ like the BIOS: r0-r11 zero
    mov r12, r0
    mov r0, #0
    mov r1, #0
    mov r2, #0
    mov r3, #0
    mov r4, #0
    mov r5, #0
    mov r6, #0
    mov r7, #0
    mov r8, #0
    mov r9, #0
    mov r10, #0
    mov r11, #0
    bx lr
    .pool
SystemMenu7End:
