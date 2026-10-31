# Optimized by Assembly-Optimizer
.data
arr:    .word 3, 5, 7, 9
res:    .word 0, 0, 0, 0

.text
.globl main

main:
    # ---- 1. constant folding, copy propagation, CSE, peephole, dead code ----
    li   t1, 5
    li t3, 20  # 20 (folded)
    add  t5, t3, t1  # uses the copy: 25

    # ---- 2. loop: invariant multiply (LICM) and fixed trip count (unrolling) ----
    li   a4, 6
    li   a5, 7
    li   s0, 0
    li   s1, 4
    mul  s3, a4, a5  # same every iteration: hoisted out
loop:
    add  s0, s0, s3
    addi s1, s1, -1
    add  s0, s0, s3
    addi s1, s1, -1
    add  s0, s0, s3
    addi s1, s1, -1
    add  s0, s0, s3
    addi s1, s1, -1

    # ---- 3. loads and multiply feeding the next instruction (scheduling) ----
    la   s2, arr
    lw   a0, 0(s2)
    lw   a2, 4(s2)
    add  a1, a0, a0  # uses a0 right after the load
    add  a3, a2, a2  # uses a2 right after the load
    mul  s5, a1, a3
    lw   a6, 8(s2)
    la   s4, res
    add  a7, a6, a6  # uses a6 right after the load
    add  s5, s5, a7

    # ---- result ----
    add  a0, s0, t5  # 168 + 25 = 193
    sw   s5, 0(s4)
    add  a0, a0, s5  # + 74 = 267
    j    done


done:
    ret
