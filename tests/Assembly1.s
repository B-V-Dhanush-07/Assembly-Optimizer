.data
.align 3
scratch:    .word 0, 0, 0, 0
floats:     .float 1.5, 2.5, 3.5, 4.5
words:      .word 5, 6, 7, 8
counter:    .word 0

.text
.option arch, +c
.option norelax

main:
    # ---- Stack frame ----
    addi sp, sp, -64

    # ---- U-type and addresses ----
    lui t0, 0x12345
    auipc t1, 0
    la t2, words
    la t3, scratch

    # ---- Loads and stores ----
    lw a0, 0(t2)
    lw a1, 4(t2)
    lb a2, 8(t3)
    lbu a3, 0(t2)
    lh a4, 0(t2)
    lhu a5, 4(t2)
    sw a0, 0(t3)
    sh a1, 4(t3)
    sb a2, 8(t3)
    sw a1, 12(t3)
    lw a6, (t3)
    addi t4, t3, 16
    lw a7, -4(t4)

    # ---- R-type ----
    add s1, a0, a1
    sub s2, a1, a0
    sll s3, a0, a1
    slt s4, a0, a1
    sltu s5, a0, a1
    xor s6, a0, a1
    srl s7, s1, a0
    sra s8, s2, a0
    or s9, a0, a1
    and s10, a0, a1

    # ---- I-type ALU ----
    addi s1, s1, 1
    slti s2, s1, 100
    sltiu s3, s1, 100
    xori s4, s1, 255
    ori s5, s1, 15
    andi s6, s1, 7
    slli s7, s1, 2
    srli s8, s7, 1
    srai s9, s7, 1

    # ---- Branches (all six) ----
    addi t0, zero, 5
    addi t1, zero, 7
    beq t0, t0, b_eq
    nop
b_eq:
    bne t0, t1, b_ne
    nop
b_ne:
    blt t0, t1, b_lt
    nop
b_lt:
    bge t1, t0, b_ge
    nop
b_ge:
    bltu t0, t1, b_ltu
    nop
b_ltu:
    bgeu t1, t0, b_geu
    nop
b_geu:

    # ---- Pseudo instructions ----
    nop
    li t0, 5
    li t1, 7
    li t2, 0x12345678
    mv t3, t0
    not t4, t0
    neg t5, t0
    negw t6, t0
    sext.w s1, t0
    seqz s2, t0
    snez s3, t0
    sltz s4, t0
    sgtz s5, t0

    bgt t1, t0, p_bgt
    nop
p_bgt:
    ble t0, t1, p_ble
    nop
p_ble:
    bgtu t1, t0, p_bgtu
    nop
p_bgtu:
    bleu t0, t1, p_bleu
    nop
p_bleu:
    beqz zero, p_beqz
    nop
p_beqz:
    bnez t0, p_bnez
    nop
p_bnez:
    blez zero, p_blez
    nop
p_blez:
    bgez t0, p_bgez
    nop
p_bgez:
    bltz t0, p_bltz
    nop
p_bltz:
    bgtz t0, p_bgtz
    nop
p_bgtz:

    # ---- Loop with a pseudo branch ----
    li t0, 3
loop:
    addi t0, t0, -1
    bnez t0, loop

    # ---- Calls: call/ret, jal, jalr, tail, jr ----
    call func_a
    jal ra, func_b
    jal func_c
    la t0, func_d
    jalr ra, 0(t0)
    la t0, func_e
    jalr t0
    la t0, func_f
    jalr ra, t0, 0
    la t0, func_g
    jr t0
back_g:
    tail func_h
back_h:

    # ---- Multiply / divide (card lists mulsu/mulu; real mnemonics are mulhsu/mulhu) ----
    li a0, 12
    li a1, 5
    mul t0, a0, a1
    mulh t1, a0, a1
    mulhsu t2, a0, a1
    mulhu t3, a0, a1
    div t4, a0, a1
    divu t5, a0, a1
    rem t6, a0, a1
    remu s1, a0, a1

    # ---- Atomics ----
    la t4, counter
    li t2, 3
    lr.w t0, (t4)
    sc.w t1, t2, (t4)
    amoswap.w t0, t2, (t4)
    amoadd.w t0, t2, (t4)
    amoand.w t0, t2, (t4)
    amoor.w t0, t2, (t4)
    amoxor.w t0, t2, (t4)
    amomax.w t0, t2, (t4)
    amomin.w t0, t2, (t4)
    fence

    # ---- Floating point (single precision only) ----
    la t4, floats
    flw ft0, 0(t4)
    flw ft1, 4(t4)
    flw ft2, 8(t4)
    fadd.s ft3, ft0, ft1
    fsub.s ft4, ft0, ft1
    fmul.s ft5, ft0, ft1
    fdiv.s ft6, ft0, ft1
    fsqrt.s ft7, ft0
    fmadd.s fa0, ft0, ft1, ft2
    fmsub.s fa1, ft0, ft1, ft2
    fnmadd.s fa2, ft0, ft1, ft2
    fnmsub.s fa3, ft0, ft1, ft2
    fsgnj.s fa4, ft0, ft1
    fsgnjn.s fa5, ft0, ft1
    fsgnjx.s fa6, ft0, ft1
    fmin.s fa7, ft0, ft1
    fmax.s fs0, ft0, ft1
    fcvt.w.s a0, ft2
    fcvt.wu.s a1, ft2
    fcvt.s.w ft8, a0
    fcvt.s.wu ft9, a1
    fmv.x.w a2, ft0
    fmv.w.x ft10, a2
    feq.s a3, ft0, ft1
    flt.s a4, ft0, ft1
    fle.s a5, ft0, ft1
    fclass.s a6, ft0
    fmv.s ft11, ft0
    fabs.s fs1, ft0
    fneg.s fs2, ft0
    la t3, scratch
    fsw ft3, 0(t3)
    fsw ft4, 4(t3)

    # ---- Compressed ----
    la a5, scratch
    c.nop
    c.li a0, 5
    c.li a1, -3
    c.lui s1, 2
    c.addi a0, 4
    c.addi16sp sp, -16
    c.addi16sp sp, 16
    c.addi4spn a2, sp, 8
    c.mv a3, a0
    c.add a3, a1
    c.sub a2, a3
    c.and a2, a3
    c.or a2, a3
    c.xor a2, a3
    c.andi a2, 7
    c.slli a0, 2
    c.srli a2, 1
    c.srai a3, 1
    c.swsp a0, 8(sp)
    c.lwsp a1, 8(sp)
    c.sw a2, 0(a5)
    c.lw a3, 0(a5)
    c.beqz a5, c_skip0
c_skip0:
    c.bnez a3, c_skip1
c_skip1:
    c.beqz a4, c_skip2
c_skip2:
    c.j c_jump
c_jump:
    la t0, c_func
    c.jalr t0

    # ---- Done ----
    addi sp, sp, 64
    j exit


# ---- Functions ----
func_a:
    addi a0, a0, 1
    ret

func_b:
    addi a0, a0, 2
    jr ra

func_c:
    addi a0, a0, 3
    ret

func_d:
    addi a0, a0, 4
    ret

func_e:
    addi a0, a0, 5
    ret

func_f:
    addi a0, a0, 6
    ret

func_g:
    addi a0, a0, 7
    j back_g

func_h:
    addi a0, a0, 8
    j back_h

c_func:
    c.addi a0, 1
    c.jr ra


# ---- UNREACHABLE BLOCK (nothing jumps here) ----
unreachable1:
    addi x10, x0, 100
    c.ebreak


exit:
    addi x17, x0, 10
    ecall