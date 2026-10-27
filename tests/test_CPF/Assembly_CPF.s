# Constant propagation + folding over extended basic blocks.
#
# Extended basic block = a leader (entry, or a block with 0 or 2+ predecessors) plus every
# block below it that has exactly one predecessor. Constants flow down an EBB and are
# forgotten at every leader.
#
# EBBs in this file:   main(+then, else)   retsite chain (helper, return site)   .L_join   .L_loop(+.L_done)
#
# FOLDED (original -> replacement) is listed in the table at the end of the file.
# NOT FOLDED on purpose: see the comments next to each line.
.text
.globl main

main:
    li   t0, 10
    li   t1, 20
    add  t2, t0, t1              # 30
    addi t3, t2, -5              # 25
    slli t4, t3, 2               # 100
    sub  t5, t0, t1              # -10
    srai t6, t5, 1               # -5   (arithmetic shift keeps the sign)
    lui  a0, 0x80000             # -2147483648 (lui sign-extends bit 31)
    addiw a1, a0, -1             # 2147483647  (32-bit wrap-around)
    slt  a2, t5, t0              # 1   signed:   -10 < 10
    sltu a3, t5, t0              # 0   unsigned: huge > 10
    li   a6, 9223372036854775807
    addi a7, a6, 1               # -9223372036854775808 (64-bit wrap-around)
    li   s9, 1
    li   s10, 65
    sll  s11, s9, s10            # 2   shift amount is masked to 6 bits
    lui  s2, 0x12345             # 305418240
    addi s2, s2, 0x678           # 305419896
    add  s3, zero, zero          # 0   x0 is a known constant
    addi zero, t0, 5             # writes x0: must be left alone
    mv   a4, t0                  # NOT folded: mv is not evaluated by the pass
    add  a5, a4, t1              # NOT folded (a4 became unknown)
    beq  t2, zero, .L_else

    addi t2, t2, 1               # 31  (then-arm inherits main's constants)
    mul  s5, t2, t0              # NOT folded: mul is not evaluated
    li   s7, 4
    call helper

    add  s4, s7, s7              # 10  helper is entered only from this call, so s7 == 5 here
    add  s6, t0, t1              # NOT folded: a call destroys t0/t1
    j    .L_join

.L_else:
    li   t2, 99
    add  t3, t2, t2              # 198
    j    .L_join

.L_join:                         # two predecessors -> new EBB, nothing is known
    add  t4, t0, t1              # NOT folded: constants of the other EBB must not leak in
    li   t0, 1
    add  t1, t0, t0              # 2
    li   t2, 0
.L_loop:                         # loop header -> new EBB
    addi t2, t2, 2               # NOT folded: t2 is 0 only on the first iteration
    blt  t2, t0, .L_loop
.L_done:
    addi t3, t2, 5               # NOT folded: t2 is unknown after the loop
    li   a7, 93
    ecall

helper:
    addi s7, s7, 1               # 5   (single caller)
    ret

# FOLDED:
#   add  t2, t0, t1        -> li t2, 30
#   addi t3, t2, -5        -> li t3, 25
#   slli t4, t3, 2         -> li t4, 100
#   sub  t5, t0, t1        -> li t5, -10
#   srai t6, t5, 1         -> li t6, -5
#   lui  a0, 0x80000       -> li a0, -2147483648
#   addiw a1, a0, -1       -> li a1, 2147483647
#   slt  a2, t5, t0        -> li a2, 1
#   sltu a3, t5, t0        -> li a3, 0
#   addi a7, a6, 1         -> li a7, -9223372036854775808
#   sll  s11, s9, s10      -> li s11, 2
#   lui  s2, 0x12345       -> li s2, 305418240
#   addi s2, s2, 0x678     -> li s2, 305419896
#   add  s3, zero, zero    -> li s3, 0
#   addi t2, t2, 1         -> li t2, 31
#   add  s4, s7, s7        -> li s4, 10
#   add  t3, t2, t2        -> li t3, 198
#   add  t1, t0, t0        -> li t1, 2
#   addi s7, s7, 1         -> li s7, 5
