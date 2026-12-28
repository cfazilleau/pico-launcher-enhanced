    .syntax unified

@ void StartSystemMenu9(u32 address, u32 size)
@ Runs from ITCM without a stack, so it can clear all main memory. The menu's
@ ARM9 code waits in VRAM A.
    .section .itcm, "ax", %progbits
    .arm
    .balign 4
    .global StartSystemMenu9
    .type StartSystemMenu9, %function
StartSystemMenu9:
    msr cpsr_c, #0xDF
    mov r12, #0x04000000
    mov r11, #0
    str r11, [r12, #0x208]          @ IME
    str r11, [r12, #0x210]          @ IE

    @ Caches and protection unit off, both TCMs on, vectors in the BIOS.
    mcr p15, 0, r11, c7, c10, 4
    ldr r3, =0x00052078
    mcr p15, 0, r3, c1, c0, 0
    mcr p15, 0, r11, c7, c5, 0
    mcr p15, 0, r11, c7, c6, 0
    @ Go on in the copy of this code near address 0, since the ITCM area
    @ shrinks to its power-on size.
    ldr r3, =1f
    ldr r4, =0x7FFF
    and r3, r3, r4
    bx r3
1:
    ldr r3, =0x0080000A
    mcr p15, 0, r3, c9, c1, 0
    mov r3, #0x0C
    mcr p15, 0, r3, c9, c1, 1
    ldr r3, =0x00800000             @ DTCM
    add r4, r3, #0x4000
1:  str r11, [r3], #4
    cmp r3, r4
    blo 1b

    strh r11, [r12, #0x004]         @ DISPSTAT
    add r3, r12, #0xB0              @ DMA
    mov r4, #16
1:  str r11, [r3], #4
    subs r4, r4, #1
    bne 1b
    add r3, r12, #0x100             @ timers
    mov r4, #4
1:  str r11, [r3], #4
    subs r4, r4, #1
    bne 1b

    add r5, r12, #0x180
    @ Wait until the ARM7 has left main memory: 1, or already 2. Until then
    @ it still shows the 7 from when the launcher started.
1:  ldrh r3, [r5]
    and r3, r3, #0xF
    cmp r3, #1
    cmpne r3, #2
    bne 1b
    ldr r3, =0xC008
    strh r3, [r5, #4]
    mov r4, #0x04100000
1:  ldrh r3, [r5, #4]
    tst r3, #0x100
    ldreq r3, [r4]
    beq 1b
    strh r11, [r5, #4]
    mvn r3, #0
    str r3, [r12, #0x214]           @ IF

    mov r3, #0x02000000
    ldr r4, =0x023FF800
1:  str r11, [r3], #4
    cmp r3, r4
    blo 1b

    @ What the BIOS notes when it finds no card. The last bytes of memory are
    @ left alone: the memory chip takes commands there.
    ldr r4, =0x023FFF80
1:  str r11, [r3], #4
    cmp r3, r4
    blo 1b
    ldr r3, =0x023FF800
    mvn r4, #0
    str r4, [r3]                    @ card ids
    str r4, [r3, #4]
    ldr r4, =0xFFFF
    strh r4, [r3, #0x08]
    strh r4, [r3, #0x0A]
    strh r4, [r3, #0x10]
    mov r4, #1
    strh r4, [r3, #0x0C]            @ card checksum missing
    strh r4, [r3, #0x0E]
    ldr r4, =0x5835
    strh r4, [r3, #0x50]            @ checksum of the ARM7 BIOS

    mov r3, #0x06800000
    mov r4, r0
    add r1, r1, r0
1:  ldr r6, [r3], #4
    str r6, [r4], #4
    cmp r4, r1
    blo 1b

1:  ldrh r3, [r5]
    and r3, r3, #0xF
    cmp r3, #2
    bne 1b
    mov r3, #0x200
    strh r3, [r5]
1:  ldrh r3, [r5]
    ands r3, r3, #0xF
    bne 1b
    mov r3, #0x1000                 @ the ARM7 still runs a few steps in VRAM
1:  subs r3, r3, #1
    bne 1b
    strh r11, [r5]

    add r3, r12, #0x240             @ VRAM off, all shared WRAM to the ARM7
    str r11, [r3]
    mov r4, #0x03000000
    str r4, [r3, #4]
    strh r11, [r3, #8]
    ldr r4, =0xE880                 @ both card slots to the ARM7
    add r3, r12, #0x200
    strh r4, [r3, #4]

    msr cpsr_c, #0xD3
    ldr sp, =0x00803FC0
    mov lr, #0
    msr spsr_cxsf, lr
    msr cpsr_c, #0xD2
    ldr sp, =0x00803FA0
    mov lr, #0
    msr spsr_cxsf, lr
    msr cpsr_c, #0xDF
    ldr sp, =0x00803EC0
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
