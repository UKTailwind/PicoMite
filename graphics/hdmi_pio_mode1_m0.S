/* Cortex-M0+ MODE 1 hot loop. No calls, no stack traffic in the loop.
 * r0 = attribute -> direct pair table; r1 = 80 prepacked cells; r2 = output.
 * r3 carries a byte offset (128 * disparity state). r8 is the end pointer.
 * Each step contains two 20-bit lane words; bits 30:27 of the first word
 * carry the next state. Shifting by 20 yields the next byte offset. */
#if defined(PICO_RP2040) && PICO_RP2040
.syntax unified
.cpu cortex-m0plus
.thumb
.section .time_critical.pm_hdmi_mode1_lane_m0,"ax",%progbits
.align 2
.global pm_hdmi_mode1_lane_m0
.type pm_hdmi_mode1_lane_m0,%function
.thumb_func
pm_hdmi_mode1_lane_m0:
    push {r4-r7, lr}
    mov r12, r8
    movs r3, #80
    lsls r3, r3, #2
    adds r3, r1, r3
    mov r8, r3
    movs r3, #4                  /* state 4: disparity zero */
    lsls r3, r3, #7
.macro encode_cell
    ldmia r1!, {r4}
    lsrs r5, r4, #22            /* attribute * sizeof(pointer) */
    ldr r5, [r0, r5]
    uxtb r6, r4                 /* low mask * sizeof(step) */
    adds r6, r5, r6
    adds r6, r6, r3
    ldmia r6!, {r3, r7}
    stmia r2!, {r3, r7}
    lsrs r3, r3, #20
    lsrs r6, r4, #8
    uxtb r6, r6                 /* high mask * sizeof(step) */
    adds r6, r5, r6
    adds r6, r6, r3
    ldmia r6!, {r3, r7}
    stmia r2!, {r3, r7}
    lsrs r3, r3, #20
.endm
1:
    .rept 10
    encode_cell
    .endr
    cmp r1, r8
    beq 3f
    b 1b
3:
    mov r8, r12
    pop {r4-r7, pc}
.size pm_hdmi_mode1_lane_m0, .-pm_hdmi_mode1_lane_m0

/* Prepare four cells per iteration. Byte loads deliberately allow unaligned
 * layer and attribute rows. No compiler-generated spills or table in flash. */
.align 2
.global pm_hdmi_mode1_prepare_m0
.type pm_hdmi_mode1_prepare_m0,%function
.thumb_func
pm_hdmi_mode1_prepare_m0:
    push {r4-r7, lr}
    ldr r6, [sp, #20]           /* fifth argument: SRAM mask-offset table */
    movs r7, #20
.macro prepare_cell off
    ldrb r4, [r0, #\off]
    ldrb r5, [r1, #\off]
    orrs r4, r5
    lsls r4, r4, #1
    ldrh r4, [r6, r4]
    ldrb r5, [r2, #\off]
    lsls r5, r5, #24
    orrs r4, r5
    stmia r3!, {r4}
.endm
2:
    prepare_cell 0
    prepare_cell 1
    prepare_cell 2
    prepare_cell 3
    adds r0, #4
    adds r1, #4
    adds r2, #4
    subs r7, #1
    bne 2b
    pop {r4-r7, pc}
.size pm_hdmi_mode1_prepare_m0, .-pm_hdmi_mode1_prepare_m0
#endif
