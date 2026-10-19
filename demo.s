.text
.global main

main:
    # constant folding: t0 = 10, t1 = 5, t2 = 15, t3 = 20
    li   t0, 10
    li   t1, 5
    add  t2, t0, t1
    addi t3, t2, 5

    # copy propagation: t4 is a copy of t3
    mv   t4, t3
    add  t5, t4, t1

    # common subexpression: same sum computed twice
    add  a2, t0, t1
    add  a3, t1, t0

    # peephole: no-ops
    nop
    mv   t6, t6
    addi t6, t6, 0

    # dead code: a6 is never used
    li   a6, 99

    # loop-invariant: s3 = a4 * a5 does not change inside the loop
    li   a4, 6
    li   a5, 7
    li   s0, 0
    li   s1, 4

loop:
    mul  s3, a4, a5
    add  s0, s0, s3
    addi s1, s1, -1
    bnez s1, loop

    # return value
    add  a0, s0, t5
    j    done

unreachable:
    li   a0, 123
    li   a1, 456

done:
    ret