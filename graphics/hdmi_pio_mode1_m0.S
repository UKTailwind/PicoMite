/* Cortex-M0+ MODE 1 hot loop. No calls, no stack traffic in the loop.
 * r0 = 80 cached pair pointers; r1 = 80 mask offsets; r2 = output.
 * r3 carries a byte offset (128 * disparity state). r8 is the end pointer.
 * Each step contains two 20-bit lane words; bits 30:27 of the first word
 * carry the next state. Shifting by 20 yields the next byte offset. */
#if defined(PICO_RP2040) && PICO_RP2040
.syntax unified
.cpu cortex-m0plus
.thumb
#ifdef PM_PIO_HDMI
/* The integrated RP2040 image has an unused 4 KiB SCRATCH_X bank.
 * Separate instruction fetch from the striped main SRAM data/DMA bus.
 * Standalone tests keep their existing placement. */
.section .scratch_x.pm_hdmi_mode1_lane_m0,"ax",%progbits
#else
.section .time_critical.pm_hdmi_mode1_lane_m0,"ax",%progbits
#endif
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
    ldmia r1!, {r7}
    uxtb r4, r7                 /* low mask * sizeof(step) */
    lsrs r7, r7, #8             /* high mask * sizeof(step) */
    adds r4, r4, r5
    adds r7, r7, r5             /* second address before state dependence */
    adds r4, r4, r3
    ldmia r4, {r3, r4}          /* base in list: no writeback */
    lsrs r5, r3, #20
    adds r7, r7, r5
    ldmia r7!, {r5, r6}
    stmia r2!, {r3-r6}          /* one four-word burst, correct wire order */
    lsrs r3, r5, #20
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

#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
/* Fixed-cost eight-pixel red/blue encoder. No running disparity, mask
 * branches, or palette-dependent timing. Descriptor: signed byte stride,
 * base address. MULS is single-cycle on RP2040's Cortex-M0+. Each cell
 * performs a 16-byte LUT read followed by a 16-byte output burst. */
.align 2
.global pm_hdmi_mode1_rb_m0
.type pm_hdmi_mode1_rb_m0,%function
.thumb_func
pm_hdmi_mode1_rb_m0:
    push {r4-r7, lr}
    movs r3, #10
.macro rb_cell off
    ldmia r0!, {r5, r6}
    ldrb r4, [r1, #\off]
    muls r4, r5, r4
    adds r4, r4, r6
    ldmia r4, {r4-r7}
    stmia r2!, {r4-r7}
.endm
.Lrb_loop:
    rb_cell 0
    rb_cell 1
    rb_cell 2
    rb_cell 3
    rb_cell 4
    rb_cell 5
    rb_cell 6
    rb_cell 7
    adds r1, #8
    subs r3, #1
    bne .Lrb_loop
    pop {r4-r7, pc}
.size pm_hdmi_mode1_rb_m0, .-pm_hdmi_mode1_rb_m0
#endif

/* Four consecutive empty bitmap cells: 32 background pixels, possibly
 * with DIFFERENT background colours per cell. Use one 16-byte lookup
 * per cell instead of two dependent 8-byte lookups. Nonempty groups use
 * the original unrolled cell macro. r9 tracks the background table stream;
 * r10 temporarily saves the normal table stream while emitting a group.
 * FAST_RB: r9 tracks background byte offsets, r12 holds zero base. */
.align 2
.global pm_hdmi_mode1_sparse_m0
.type pm_hdmi_mode1_sparse_m0,%function
.thumb_func
pm_hdmi_mode1_sparse_m0:
    push {r4-r7, lr}
    mov r4, r8
    mov r5, r9
    mov r6, r10
    push {r4-r6}
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
    ldr r4, [sp, #32]            /* fifth argument, before 32-byte prologue */
    mov r12, r4
#endif
    mov r9, r3
    movs r3, #80
    lsls r3, r3, #2
    adds r3, r1, r3
    mov r8, r3
    movs r3, #4
    lsls r3, r3, #7
.Lgroup:
    ldmia r1!, {r4-r7}
    orrs r4, r5
    orrs r4, r6
    orrs r4, r7
    bne .Lmixed
    mov r10, r0
    mov r0, r9
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
    lsrs r3, r3, #1              /* 128*state -> 64*state for this group */
#endif
    .irp off,0,1,2,3
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
    ldrb r6, [r0, #\off]
    adds r6, r6, r3
    add r6, r12
#else
    ldmia r0!, {r6}
    lsrs r3, r3, #3              /* 128*state -> 16*state */
    adds r6, r6, r3
#endif
    ldmia r6!, {r3-r5, r7}
    stmia r2!, {r3-r5, r7}
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
    lsrs r3, r5, #21             /* third word: next 64*state */
#else
    lsrs r3, r5, #20             /* third word contains final state */
#endif
    .endr
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
    adds r0, #4
    lsls r3, r3, #1              /* restore 128*state for mixed groups */
#endif
    mov r9, r0
    mov r0, r10
    adds r0, #16
    b .Lgroup_done
.Lmixed:
    subs r1, #16
    mov r4, r9
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
    adds r4, #4
#else
    adds r4, #16
#endif
    mov r9, r4
    .rept 4
    encode_cell
    .endr
.Lgroup_done:
    cmp r1, r8
    beq .Lsparse_done
    b .Lgroup
.Lsparse_done:
    pop {r4-r6}
    mov r8, r4
    mov r9, r5
    mov r10, r6
    pop {r4-r7, pc}
.size pm_hdmi_mode1_sparse_m0, .-pm_hdmi_mode1_sparse_m0

/* Copy exactly 320 active words to one or two independent colour lanes.
 * r2 == 0 selects one destination. The two-destination loop loads each
 * word only once. Sync/blanking and high disparity metadata are preserved.
 * Four groups of five words per iteration; no stack traffic in the loop. */
#if defined(PM_PIO_HDMI) && defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
.section .scratch_x.pm_hdmi_mode1_copy_m0,"ax",%progbits
#endif
.align 2
.global pm_hdmi_mode1_copy_m0
.type pm_hdmi_mode1_copy_m0,%function
.thumb_func
pm_hdmi_mode1_copy_m0:
    push {r4-r7, lr}
    movs r3, #160
    lsls r3, r3, #3
    adds r3, r0, r3
    mov r12, r3
    cmp r2, #0
    beq .Lcopy_one
.Lcopy_two:
    .rept 4
    ldmia r0!, {r3-r7}
    stmia r1!, {r3-r7}
    stmia r2!, {r3-r7}
    .endr
    cmp r0, r12
    bne .Lcopy_two
    pop {r4-r7, pc}
.Lcopy_one:
    .rept 4
    ldmia r0!, {r3-r7}
    stmia r1!, {r3-r7}
    .endr
    cmp r0, r12
    bne .Lcopy_one
    pop {r4-r7, pc}
.size pm_hdmi_mode1_copy_m0, .-pm_hdmi_mode1_copy_m0

/* Merge four mask bytes at once when both layer rows are word aligned.
 * The unaligned path preserves the byte-array API. Both paths emit exactly
 * 80 words with two pre-scaled nibble offsets, no colour attributes.
 * Return number of fully zero four-cell groups on aligned paths; zero
 * on the unaligned path conservatively selects the dense encoder. */
#if defined(PM_PIO_HDMI) && defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
.section .scratch_x.pm_hdmi_mode1_lane_m0,"ax",%progbits
#endif
.align 2
.global pm_hdmi_mode1_prepare_m0
.type pm_hdmi_mode1_prepare_m0,%function
.thumb_func
pm_hdmi_mode1_prepare_m0:
    push {r4-r7, lr}
    movs r7, #0
    mov r4, r0
    orrs r4, r1
    lsls r4, r4, #30
    bne 4f
    movs r6, #20
    cmp r0, r1
    beq 6f                       /* already merged by the firmware */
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
    bne 7f
    adds r7, #1
    movs r5, #0
    stmia r2!, {r4,r5}
    stmia r2!, {r4,r5}
    b 9f
7:
    packed_cell 1
    packed_cell 1
    packed_cell 1
    packed_cell 0
9:
    subs r6, #1
    bne 2b
    mov r0, r7
    pop {r4-r7, pc}
6:
    ldmia r0!, {r4}
    cmp r4, #0
    bne 8f
    adds r7, #1
    movs r5, #0
    stmia r2!, {r4,r5}
    stmia r2!, {r4,r5}
    b 10f
8:
    packed_cell 1
    packed_cell 1
    packed_cell 1
    packed_cell 0
10:
    subs r6, #1
    bne 6b
    mov r0, r7
    pop {r4-r7, pc}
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
    mov r0, r7
    pop {r4-r7, pc}
.size pm_hdmi_mode1_prepare_m0, .-pm_hdmi_mode1_prepare_m0
#if defined(PM_HDMI_MODE1_FAST_RB) && PM_HDMI_MODE1_FAST_RB
/* Cacheless MODE 1. Read four bitmap/attribute bytes at once and form
 * four component masks in parallel. Multiplication by 255 expands each
 * isolated bit into its own byte, without carries into adjacent bytes.
 * No descriptor array, no per-tile preparation or disparity for R/B. */
#ifdef PM_PIO_HDMI
.section .scratch_x.pm_hdmi_mode1_direct,"ax",%progbits
#endif
.macro rb_direct name, shift
.align 2
.global \name
.type \name,%function
.thumb_func
\name:
    push {r4-r7, lr}
    mov r4, r8
    mov r5, r9
    mov r6, r10
    mov r7, r11
    push {r4-r7}
    mov r8, r3                  /* rb8 base */
    movs r4, #1
    lsls r5, r4, #8
    orrs r4, r5
    lsls r5, r4, #16
    orrs r4, r5
    mov r9, r4                  /* 0x01010101 */
    movs r4, #255
    mov r10, r4
    mov r4, r1
    adds r4, #80
    mov r11, r4
.Lrb_direct_loop\@:
    ldmia r0!, {r4}             /* attributes, four cells */
    ldmia r1!, {r5}             /* bitmap, four cells */
    .if \shift
    lsrs r4, r4, #\shift
    .endif
    lsrs r3, r4, #4
    eors r3, r4                 /* fg XOR bg */
    mov r7, r9
    ands r4, r7                 /* bg component bits */
    ands r3, r7                 /* varying component bits */
    mov r7, r10
    muls r4, r7, r4
    muls r3, r7, r3
    ands r3, r5
    eors r3, r4                 /* four independent 8-bit LUT indices */
    .rept 3
    uxtb r4, r3
    lsls r4, r4, #4
    add r4, r8
    ldmia r4, {r4-r7}
    stmia r2!, {r4-r7}
    lsrs r3, r3, #8
    .endr
    lsls r4, r3, #4
    add r4, r8
    ldmia r4, {r4-r7}
    stmia r2!, {r4-r7}
    cmp r1, r11
    bne .Lrb_direct_loop\@
    pop {r4-r7}
    mov r8, r4
    mov r9, r5
    mov r10, r6
    mov r11, r7
    pop {r4-r7, pc}
.size \name, .-\name
.endm
rb_direct pm_hdmi_mode1_rb_direct_b_m0, 0
rb_direct pm_hdmi_mode1_rb_direct_r_m0, 3

/* Exact G. Fuse raw bitmap offset calculation and the direct attribute
 * lookup into the old two-step loop. Empty groups still use the exact
 * eight-background-pixel transition, with the current disparity. */
.align 2
.global pm_hdmi_mode1_green_direct_m0
.type pm_hdmi_mode1_green_direct_m0,%function
.thumb_func
pm_hdmi_mode1_green_direct_m0:
    push {r4-r7, lr}
    mov r4, r8
    mov r5, r9
    mov r6, r10
    push {r4-r6}
    mov r8, r3                  /* e->attr[1] */
    ldr r4, [sp, #32]
    mov r9, r4                  /* e->zero */
    mov r4, r1
    adds r4, #80
    mov r10, r4
    movs r3, #4
    lsls r3, r3, #7              /* 128 * disparity state */
.Lg_direct_loop:
    ldr r4, [r1, #0]
    cmp r4, #0
    bne .Lg_direct_mixed
    lsrs r3, r3, #1              /* 64 * state */
    .irp off,0,1,2,3
    ldrb r4, [r0, #\off]
    lsls r4, r4, #29
    lsrs r4, r4, #30
    lsls r4, r4, #4              /* 16 * green background */
    adds r4, r4, r3
    add r4, r9
    ldmia r4, {r4-r7}
    stmia r2!, {r4-r7}
    lsrs r3, r6, #21             /* next 64 * state */
    .endr
    lsls r3, r3, #1
    b .Lg_direct_done
.Lg_direct_mixed:
    .irp off,0,1,2,3
    ldrb r5, [r0, #\off]
    lsls r5, r5, #2
    mov r4, r8
    ldr r5, [r4, r5]             /* exact pair table for live attribute */
    ldrb r7, [r1, #\off]
    lsls r4, r7, #28
    lsrs r4, r4, #25             /* low nibble * 8 */
    lsrs r7, r7, #4
    lsls r7, r7, #3              /* high nibble * 8 */
    adds r4, r4, r5
    adds r7, r7, r5
    adds r4, r4, r3
    ldmia r4, {r3, r4}
    lsrs r5, r3, #20
    adds r7, r7, r5
    ldmia r7!, {r5, r6}
    stmia r2!, {r3-r6}
    lsrs r3, r5, #20
    .endr
.Lg_direct_done:
    adds r0, #4
    adds r1, #4
    cmp r1, r10
    beq .Lg_direct_exit
    b .Lg_direct_loop
.Lg_direct_exit:
    pop {r4-r6}
    mov r8, r4
    mov r9, r5
    mov r10, r6
    pop {r4-r7, pc}
.size pm_hdmi_mode1_green_direct_m0, .-pm_hdmi_mode1_green_direct_m0

/* Pack a complete aligned MODE 1 input row. Each tile halfword only
 * contributes its low nibble; don't assume the other bits are replicated.
 * r0/r1 = bitmap/layer, r2/r3 = fg/bg halfwords, fifth argument = packed.
 * The alias path avoids a redundant read/OR when no separate layer exists. */
#ifdef PM_PIO_HDMI
.section .scratch_x.pm_hdmi_mode1_pack_m0,"ax",%progbits
#endif
.align 2
.global pm_hdmi_mode1_pack_m0
.type pm_hdmi_mode1_pack_m0,%function
.thumb_func
pm_hdmi_mode1_pack_m0:
    push {r4-r7, lr}
    mov r4, r8
    mov r5, r9
    mov r6, r10
    mov r7, r11
    push {r4-r7}
    ldr r4, [sp, #36]            /* fifth argument */
    mov r8, r4                  /* bitmap destination */
    adds r4, #80
    mov r9, r4                  /* attribute destination */
    movs r4, #15
    lsls r5, r4, #16
    orrs r4, r5
    mov r10, r4                 /* 0x000f000f */
    mov r4, r0
    adds r4, #80
    mov r11, r4
    cmp r0, r1
    beq .Lpack_alias
.macro pack_four separate
    ldmia r0!, {r4}
    .if \separate
    ldmia r1!, {r5}
    orrs r4, r5
    .endif
    mov r6, r8
    stmia r6!, {r4}
    mov r8, r6
    mov r7, r10
    ldmia r2!, {r4, r5}
    ands r4, r7
    ands r5, r7
    lsls r4, r4, #4
    lsls r5, r5, #4
    ldmia r3!, {r6}
    ands r6, r7
    orrs r4, r6
    ldmia r3!, {r6}
    ands r6, r7
    orrs r5, r6
    lsrs r6, r4, #8
    orrs r4, r6
    uxth r4, r4
    lsrs r6, r5, #8
    orrs r5, r6
    lsls r5, r5, #16
    orrs r4, r5
    mov r6, r9
    stmia r6!, {r4}
    mov r9, r6
.endm
.Lpack_separate:
    pack_four 1
    cmp r0, r11
    bne .Lpack_separate
    b .Lpack_exit
.Lpack_alias:
    pack_four 0
    cmp r0, r11
    bne .Lpack_alias
.Lpack_exit:
    pop {r4-r7}
    mov r8, r4
    mov r9, r5
    mov r10, r6
    mov r11, r7
    pop {r4-r7, pc}
.size pm_hdmi_mode1_pack_m0, .-pm_hdmi_mode1_pack_m0
#endif
#endif
