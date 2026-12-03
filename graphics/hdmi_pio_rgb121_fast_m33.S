/* Exact raw RGB121 pair renderer, Cortex-M33 / Thumb-2.
 * The serializer sees the same 30-bit words as the portable reference.
 * ABI: r0 single encoder, r1 palette, r2 pair tables, r3 packed pixels,
 * fifth argument (stack) is the beginning of the raw scanline.
 * Offsets below are guarded by static assertions in the C header. */
#if defined(__ARM_ARCH_8M_MAIN__) && defined(__thumb__)
.syntax unified
.cpu cortex-m33
.thumb
.section .time_critical.pm_hdmi_rgb121_raw_encode_pairs_m33,"ax",%progbits
.align 2
.global pm_hdmi_rgb121_raw_encode_pairs_m33
.type pm_hdmi_rgb121_raw_encode_pairs_m33,%function
.thumb_func
pm_hdmi_rgb121_raw_encode_pairs_m33:
    push.w {r4-r11, lr}
    ldr r4, [sp, #36]
    add.w r4, r4, #1152         /* first active pixel, 144 * 8 */
    movw r5, #364              /* zero running disparity in all lanes */
    add.w r6, r0, #512          /* single-pixel sign selector */
    add.w r7, r2, #4096         /* pair class selector */
    movw r8, #5556
    add r8, r2                 /* four-word pair dictionary */
    add.w r9, r3, #320          /* end of packed input */
1:
    ldrb r10, [r3], #1
    and r11, r10, #15
    cmp.w r11, r10, lsr #4
    bne 2f
    ldrh.w r12, [r7, r5, lsl #1]
    orr r11, r12
    ldr.w r12, [r2, r11, lsl #2]
    add.w r5, r5, r12, asr #16
    uxth r12, r12
    add.w r12, r8, r12, lsl #4
    ldmia.w r12, {r10-r12, lr}
    stmia.w r4!, {r10-r12, lr}
3:
    cmp r3, r9
    bne 1b
    pop.w {r4-r11, pc}
2:
    /* Different colours: preserve the exact two sequential transitions.
     * r10 still contains the input byte during the first transition. */
    ldrb.w r12, [r6, r5]
    orr r11, r12
    ldr.w r12, [r0, r11, lsl #2]
    add r5, r12
    add.w r11, r1, r11, lsl #3
    ldrd r11, lr, [r11]
    strd r11, lr, [r4], #8
    ldrb.w r12, [r6, r5]
    orr.w r10, r12, r10, lsr #4
    ldr.w r12, [r0, r10, lsl #2]
    add r5, r12
    add.w r10, r1, r10, lsl #3
    ldrd r10, r11, [r10]
    strd r10, r11, [r4], #8
    b 3b
.size pm_hdmi_rgb121_raw_encode_pairs_m33, .-pm_hdmi_rgb121_raw_encode_pairs_m33

/* Stage 7: pointers select combined delta/word records. Unroll four
 * packed bytes so loop control is paid once per eight physical pixels. */
.align 2
.global pm_hdmi_rgb121_steps_encode_m33
.type pm_hdmi_rgb121_steps_encode_m33,%function
.thumb_func
pm_hdmi_rgb121_steps_encode_m33:
    push.w {r4-r11, lr}
    add.w r4, r3, #1152
    movw r5, #364
    add.w r6, r0, #2048
    movw r7, #3508
    add r7, r0
    add.w r8, r2, #320
.macro step_pair
    ldrb r9, [r2], #1
    and r10, r9, #15
    cmp.w r10, r9, lsr #4
    bne 1f
    ldrh.w r11, [r6, r5, lsl #1]
    orr r10, r11
    ldr.w r11, [r7, r10, lsl #2]
    ldmia.w r11, {r9-r12, lr}
    add r5, r9
    stmia.w r4!, {r10-r12, lr}
    b 2f
1:
    ldrb.w r11, [r1, r5]
    orr r10, r11
    add.w r10, r0, r10, lsl #4
    ldmia.w r10, {r10-r12}
    add r5, r10
    stmia.w r4!, {r11-r12}
    ldrb.w r10, [r1, r5]
    orr.w r10, r10, r9, lsr #4
    add.w r10, r0, r10, lsl #4
    ldmia.w r10, {r10-r12}
    add r5, r10
    stmia.w r4!, {r11-r12}
2:
.endm
3:
    .rept 4
    step_pair
    .endr
    cmp r2, r8
    bne 3b
    pop.w {r4-r11, pc}
.size pm_hdmi_rgb121_steps_encode_m33, .-pm_hdmi_rgb121_steps_encode_m33
#endif
