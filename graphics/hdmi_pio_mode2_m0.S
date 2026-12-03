/* MODE 2: one byte -> four pixels (A,A,B,B) -> two 20-bit words.
 * r0 = 256 pair-table pointers, r1 = 160 source bytes, r2 = dst.
 * The Stage 4 table has 128 bytes/state and eight bytes/mask. */
#if defined(PICO_RP2040) && PICO_RP2040
.syntax unified
.cpu cortex-m0plus
.thumb
.section .time_critical.pm_hdmi_mode2_lane_m0,"ax",%progbits
.align 2
.global pm_hdmi_mode2_lane_m0
.type pm_hdmi_mode2_lane_m0,%function
.thumb_func
pm_hdmi_mode2_lane_m0:
    push {r4-r7, lr}
    movs r3, #4
    lsls r3, r3, #7             /* initial state: zero disparity */
    movs r7, #20
.macro mode2_pair off
    ldrb r4, [r1, #\off]
    lsls r4, r4, #2
    ldr r5, [r0, r4]
    adds r5, #96                /* mask 12 * eight-byte step */
    adds r5, r5, r3
    ldmia r5!, {r3, r6}
    stmia r2!, {r3, r6}
    lsrs r3, r3, #20           /* scaled next-state offset */
.endm
1:
    mode2_pair 0
    mode2_pair 1
    mode2_pair 2
    mode2_pair 3
    mode2_pair 4
    mode2_pair 5
    mode2_pair 6
    mode2_pair 7
    adds r1, #8
    subs r7, #1
    bne 1b
    pop {r4-r7, pc}
.size pm_hdmi_mode2_lane_m0, .-pm_hdmi_mode2_lane_m0
#endif
