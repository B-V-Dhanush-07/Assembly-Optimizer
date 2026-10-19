# Optimized by Assembly-Optimizer
.text
.global main

main:
    # constant folding: t0 = 10, t1 = 5, t2 = 15, t3 = 20
    li   t1, 5
    li t3, 20

    # copy propagation: t4 is a copy of t3
    add  t5, t3, t1

    # common subexpression: same sum computed twice

    # peephole: no-ops

    # dead code: a6 is never used

    # loop-invariant: s3 = a4 * a5 does not change inside the loop
    li   a4, 6
    li   a5, 7
    li   s0, 0
    li   s1, 4
    mul  s3, a4, a5

loop:
    add  s0, s0, s3
    addi s1, s1, -1
    add  s0, s0, s3
    addi s1, s1, -1
    add  s0, s0, s3
    addi s1, s1, -1
    add  s0, s0, s3
    addi s1, s1, -1

    # return value
    add  a0, s0, t5
    j    done


done:
    ret
