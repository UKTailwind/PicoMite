#if defined(__ARM_ARCH_8M_MAIN__) && defined(__thumb__)
.syntax unified
.cpu cortex-m33
.thumb
/* Stage 11: exact planar SIO B/R + green LUT, one packed byte per pair.
 * r0=pixels, r1=expanded B/R LUT, r2=green LUT, r3=first active pair of B lane (400-word lane stride),
 * fifth argument is the SIO TMDS register base. C initializes CTRL.
 * Offsets are checked against tmds_encode_hw_t by the C wrapper.
 * PEEK L0 must precede POP L2; never read either twice per pair. */
.section .time_critical.pm_hdmi_sio_scanline_m33,"ax",%progbits
.align 2
.global pm_hdmi_sio_scanline_m33
.type pm_hdmi_sio_scanline_m33,%function
.thumb_func
pm_hdmi_sio_scanline_m33:
    push.w {r4-r8, lr}
    ldr.w r12, [sp, #24]
    add.w r8, r0, #320
    mov.w r6, #512              /* green disparity zero: 4 * 128 */
.macro sio_hybrid_pair n
    ldrb r4, [r0, #\n]
    ldr.w r5, [r1, r4, lsl #2]
    str.w r5, [r12, #4]         /* WDATA */
    and.w r4, r4, #0x66
    orrs r4, r6
    ldr.w r7, [r2, r4, lsl #2]
    ldr.w r5, [r12, #16]        /* PEEK_DOUBLE_L0 */
    ldr.w r4, [r12, #36]        /* POP_DOUBLE_L2 */
    str.w r7, [r3, #(1600 + 4 * \n)]
    lsrs r6, r7, #20
    str.w r4, [r3, #(3200 + 4 * \n)]
    str r5, [r3, #(4 * \n)]
.endm
1:
    sio_hybrid_pair 0
    sio_hybrid_pair 1
    sio_hybrid_pair 2
    sio_hybrid_pair 3
    sio_hybrid_pair 4
    sio_hybrid_pair 5
    sio_hybrid_pair 6
    sio_hybrid_pair 7
    adds r0, #8
    adds r3, #32
    cmp r0, r8
    bne.w 1b
    pop.w {r4-r8, pc}
.size pm_hdmi_sio_scanline_m33, .-pm_hdmi_sio_scanline_m33
#endif
