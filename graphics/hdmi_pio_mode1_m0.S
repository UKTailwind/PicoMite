/* Cortex-M0+ MODE 1 hot loop. No calls, no stack traffic in the loop.
 * r0 = 80 cached pair pointers; r1 = 80 mask offsets; r2 = output.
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
    ldmia r0!, {r5}
    ldmia r1!, {r4}
    uxtb r6, r4                 /* low mask * sizeof(step) */
    adds r6, r5, r6
    adds r6, r6, r3
    ldmia r6!, {r3, r7}
    stmia r2!, {r3, r7}
    lsrs r3, r3, #20
    lsrs r6, r4, #8             /* upper byte is already the offset */                 /* high mask * sizeof(step) */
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

/* Merge four mask bytes at once when both layer rows are word aligned.
 * The unaligned path preserves the byte-array API. Both paths emit exactly
 * 80 words with two pre-scaled nibble offsets, no colour attributes. */
.align 2
.global pm_hdmi_mode1_prepare_m0
.type pm_hdmi_mode1_prepare_m0,%function
.thumb_func
pm_hdmi_mode1_prepare_m0:
    push {r4-r6, lr}
    mov r4, r0
    orrs r4, r1
    lsls r4, r4, #30
    bne 4f
    movs r6, #20
.macro packed_cell shift
    uxtb r5, r4
    lsls r5, r5, #1
    ldrh r5, [r3, r5]
    stmia r2!, {r5}
    .if \shift
    lsrs r4, r4, #8
    .endif
.endm
2:
    ldmia r0!, {r4}
    ldmia r1!, {r5}
    orrs r4, r5
    packed_cell 1
    packed_cell 1
    packed_cell 1
    packed_cell 0
    subs r6, #1
    bne 2b
    pop {r4-r6, pc}
4:
    movs r6, #20
.macro byte_cell off
    ldrb r4, [r0, #\off]
    ldrb r5, [r1, #\off]
    orrs r4, r5
    lsls r4, r4, #1
    ldrh r4, [r3, r4]
    stmia r2!, {r4}
.endm
5:
    byte_cell 0
    byte_cell 1
    byte_cell 2
    byte_cell 3
    adds r0, #4
    adds r1, #4
    subs r6, #1
    bne 5b
    pop {r4-r6, pc}
.size pm_hdmi_mode1_prepare_m0, .-pm_hdmi_mode1_prepare_m0
#endif
