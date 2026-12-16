    .text
    .set push
    .set noreorder
    .set noat

    .align 2
    .global n64psp_directional_light_snorm8_batch_vfpu
    .type n64psp_directional_light_snorm8_batch_vfpu, @function

/*
 * void n64psp_directional_light_snorm8_batch_vfpu(
 *     n64psp_vec4f* output_rgb,                 // a0
 *     const n64psp_mat4f* normal_matrix,        // a1
 *     const n64psp_snorm8x4* normals,           // a2
 *     const n64psp_directional_lightf* lights,  // a3
 *     const n64psp_vec4f* ambient,              // t0
 *     size_t light_count,                       // t1
 *     size_t count                              // t2
 * );
 *
 *
 * Input/output layout:
 *     normals advance by 4 bytes per packed n64psp_snorm8x4.
 *     lights advance by 32 bytes per n64psp_directional_lightf.
 *     output_rgb advances by 16 bytes per n64psp_vec4f.
 *
 * Alignment:
 *     normal_matrix, ambient, lights when light_count > 0, and output_rgb
 *     must be 16-byte aligned. normals is 16-byte aligned at the base but is
 *     consumed as packed four-byte records through GPR loads.
 *
 * count == 0:
 *     Returns before dereferencing any supplied pointer.
 *
 * light_count == 0:
 *     lights may be NULL and is not dereferenced.
 *
 * Overlap:
 *     Input and output ranges must not overlap.
 *
 * This is a leaf function and does not create a stack frame.
 *
 * VFPU clobbers:
 *     M000 rows R000/R001/R002 for the 3x3 matrix.
 *     R200/R201/R203, R300/R301/R302, R600 and R700.
 *     Scalars S500/S501/S503 and S702.
 *
 * GPR clobbers:
 *     t0-t9. Argument registers a0/a2 are advanced.
 *
 * Floating point:
 *     Uses VFPU vdot.t, vrsq.s and vscl.t. Results are expected to be
 *     semantically equivalent to scalar within the public tolerance, but not
 *     bit-identical.
 */
n64psp_directional_light_snorm8_batch_vfpu:
    /*
     * PSP EABI:
     *     a0 = output_rgb
     *     a1 = normal_matrix
     *     a2 = normals
     *     a3 = lights
     *     t0 = ambient
     *     t1 = light_count
     *     t2 = count
     */
    beqz        $t2, 1f
    nop

    move        $t4, $t0            /* ambient */

    /*
     * Load matrix columns once. vtfm3.t consumes R000/R001/R002 from M000
     * under n64psp's m[column][row] convention.
     */
    lv.q        R000, 0($a1)
    lv.q        R001, 16($a1)
    lv.q        R002, 32($a1)

    lv.q        R600, 0($t4)        /* ambient, reused for each vertex */
    vzero.q     R700                /* zero constant */

    lui         $t5, 0x3586
    ori         $t5, $t5, 0x37bd    /* 0.000001f */
    mtv         $t5, S702

    sll         $t9, $t1, 5
    addu        $t9, $a3, $t9      /* light_end */

    sll         $t1, $t2, 2
    addu        $t1, $a2, $t1      /* normal_end */

2:
    lw          $t5, 0($a2)

    /*
     * Decode little-endian packed signed bytes x/y/z. normal.w is ignored.
     */
    sll         $t6, $t5, 24
    sra         $t6, $t6, 24
    sll         $t7, $t5, 16
    sra         $t7, $t7, 24
    sll         $t8, $t5, 8
    sra         $t8, $t8, 24

    /*
     * R200 lanes are S200, S210 and S220.
     */
    mtv         $t6, S200
    mtv         $t7, S210
    mtv         $t8, S220
    vnop
    vnop
    vi2f.t      R200, R200, 0

    vtfm3.t     R201, M000, R200

    /*
     * Keep normalization temporaries away from R200 and R201.
     * R201 lanes are S201, S211 and S221.
     */
    vdot.t      S500, R201, R201

    vcmp.s      GT, S500, S702
    vnop
    bvf         0, 3f
    nop

    vrsq.s      S501, S500
    vscl.t      R201, R201, S501
3:
    vmov.t      R203, R600
    move        $t3, $a3

    beq         $t3, $t9, 5f
    nop

4:
    lv.q        R300, 0($t3)        /* light direction */
    lv.q        R301, 16($t3)       /* light color */

    /*
     * Keep the dot scalar separate from destination R302.
     */
    vdot.t      S503, R201, R300
    vmax.s      S503, S503, S700
    vscl.t      R302, R301, S503
    vadd.t      R203, R203, R302

    addiu       $t3, $t3, 32
    bne         $t3, $t9, 4b
    nop

5:
    vzero.s     S233
    sv.q        R203, 0($a0)

    addiu       $a2, $a2, 4
    bne         $a2, $t1, 2b
    addiu       $a0, $a0, 16

1:
    jr          $ra
    nop

    .size n64psp_directional_light_snorm8_batch_vfpu, \
        .-n64psp_directional_light_snorm8_batch_vfpu

    .section .text.n64psp_modelspace_light_stream_opaque_vfpu,"ax",@progbits
    .align 2
    .global n64psp_modelspace_light_stream_opaque_vfpu
    .type n64psp_modelspace_light_stream_opaque_vfpu, @function

n64psp_modelspace_light_stream_opaque_vfpu:
    beqz        $t3, 9f
    nop

    lv.q        R600, 0($a3)
    vzero.q     R700
    vmax.t      R600, R600, R700
    lui         $t4, 0x437f
    mtv         $t4, S701
    mtv         $t4, S711
    mtv         $t4, S721

    addiu       $t4, $zero, 1
    bne         $t2, $t4, 4f
    nop

    lv.q        R300, 0($a2)
    lv.q        R301, 16($a2)
    vmax.t      R301, R301, R700

    sltiu       $t4, $t3, 2
    bnez        $t4, 2f
    nop

1:
    lv.q        R201, 16($a1)
    lv.q        R202, 48($a1)
    lw          $t4, 0($a1)
    lw          $t5, 4($a1)
    vdot.t      S500, R201, R300
    vdot.t      S530, R202, R300
    lw          $t6, 8($a1)
    lw          $t7, 12($a1)
    lw          $t8, 28($a1)
    vmax.s      S500, S500, S700
    vmax.s      S530, S530, S700
    sw          $t4, 0($a0)
    sw          $t5, 4($a0)
    vscl.t      R501, R301, S500
    vscl.t      R502, R301, S530
    lw          $a2, 32($a1)
    lw          $a3, 36($a1)
    vadd.t      R501, R501, R600
    vadd.t      R502, R502, R600
    lw          $t2, 40($a1)
    vmin.t      R501, R501, R701
    vmin.t      R502, R502, R701
    vf2iz.t     R501, R501, 0
    vf2iz.t     R502, R502, 0
    mfv         $t9, S501
    mfv         $v0, S511
    mfv         $v1, S521
    addu        $t9, $t0, $t9
    lbu         $t9, 0($t9)
    addu        $v0, $t0, $v0
    lbu         $v0, 0($v0)
    addu        $v1, $t0, $v1
    lbu         $v1, 0($v1)
    sll         $v0, $v0, 8
    or          $t9, $t9, $v0
    sll         $v1, $v1, 16
    or          $t9, $t9, $v1
    or          $t9, $t9, $t1
    sw          $t9, 8($a0)
    sw          $t6, 12($a0)
    sw          $t7, 16($a0)
    sw          $t8, 20($a0)
    lw          $t4, 44($a1)
    lw          $t5, 60($a1)
    mfv         $t9, S502
    mfv         $v0, S512
    mfv         $v1, S522
    sw          $a2, 24($a0)
    sw          $a3, 28($a0)
    addu        $t9, $t0, $t9
    lbu         $t9, 0($t9)
    addu        $v0, $t0, $v0
    lbu         $v0, 0($v0)
    addu        $v1, $t0, $v1
    lbu         $v1, 0($v1)
    sll         $v0, $v0, 8
    or          $t9, $t9, $v0
    sll         $v1, $v1, 16
    or          $t9, $t9, $v1
    or          $t9, $t9, $t1
    sw          $t9, 32($a0)
    sw          $t2, 36($a0)
    sw          $t4, 40($a0)
    sw          $t5, 44($a0)
    addiu       $a1, $a1, 64
    addiu       $t3, $t3, -2
    sltiu       $t4, $t3, 2
    beqz        $t4, 1b
    addiu       $a0, $a0, 48

2:
    beqz        $t3, 9f
    nop

    lv.q        R201, 16($a1)
    lw          $t4, 0($a1)
    lw          $t5, 4($a1)
    vdot.t      S500, R201, R300
    lw          $t6, 8($a1)
    lw          $t7, 12($a1)
    lw          $t8, 28($a1)
    vmax.s      S500, S500, S700
    sw          $t4, 0($a0)
    sw          $t5, 4($a0)
    vscl.t      R501, R301, S500
    vadd.t      R501, R501, R600
    vmin.t      R501, R501, R701
    vf2iz.t     R501, R501, 0
    mfv         $t9, S501
    mfv         $v0, S511
    mfv         $v1, S521
    addu        $t9, $t0, $t9
    lbu         $t9, 0($t9)
    addu        $v0, $t0, $v0
    lbu         $v0, 0($v0)
    addu        $v1, $t0, $v1
    lbu         $v1, 0($v1)
    sll         $v0, $v0, 8
    or          $t9, $t9, $v0
    sll         $v1, $v1, 16
    or          $t9, $t9, $v1
    or          $t9, $t9, $t1
    sw          $t9, 8($a0)
    sw          $t6, 12($a0)
    sw          $t7, 16($a0)
    sw          $t8, 20($a0)

    jr          $ra
    nop

4:
    sll         $t2, $t2, 5
    addu        $t2, $a2, $t2

5:
    lv.q        R201, 16($a1)
    vmov.t      R501, R600
    move        $t4, $a2
    beq         $t4, $t2, 7f
    nop

6:
    lv.q        R300, 0($t4)
    lv.q        R301, 16($t4)
    vdot.t      S500, R201, R300
    vmax.s      S500, S500, S700
    vscl.t      R502, R301, S500
    vadd.t      R501, R501, R502
    addiu       $t4, $t4, 32
    bne         $t4, $t2, 6b
    nop

7:
    vmax.t      R501, R501, R700
    vmin.t      R501, R501, R701
    vf2iz.t     R501, R501, 0
    lw          $t4, 0($a1)
    lw          $t5, 4($a1)
    lw          $t6, 8($a1)
    lw          $t7, 12($a1)
    lw          $t8, 28($a1)
    mfv         $t9, S501
    mfv         $v0, S511
    mfv         $v1, S521
    addu        $t9, $t0, $t9
    lbu         $t9, 0($t9)
    addu        $v0, $t0, $v0
    lbu         $v0, 0($v0)
    addu        $v1, $t0, $v1
    lbu         $v1, 0($v1)
    sll         $v0, $v0, 8
    or          $t9, $t9, $v0
    sll         $v1, $v1, 16
    or          $t9, $t9, $v1
    or          $t9, $t9, $t1
    sw          $t4, 0($a0)
    sw          $t5, 4($a0)
    sw          $t9, 8($a0)
    sw          $t6, 12($a0)
    sw          $t7, 16($a0)
    sw          $t8, 20($a0)
    addiu       $a1, $a1, 32
    addiu       $t3, $t3, -1
    bnez        $t3, 5b
    addiu       $a0, $a0, 24

9:
    jr          $ra
    nop

    .size n64psp_modelspace_light_stream_opaque_vfpu, \
        .-n64psp_modelspace_light_stream_opaque_vfpu

    .set pop
