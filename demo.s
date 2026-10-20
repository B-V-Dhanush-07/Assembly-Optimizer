.data
arr:    .word 3, 5, 7, 9
res:    .word 0, 0, 0, 0

.text
.globl main

main:
    # ---- 1. constant folding, copy propagation, CSE, peephole, dead code ----
    li   t0, 10
    li   t1, 5
    add  t2, t0, t1          # 15 (folded)
    addi t3, t2, 5           # 20 (folded)
    mv   t4, t3              # copy of t3
    add  t5, t4, t1          # uses the copy: 25
    add  a2, t0, t1          # same sum ...
    add  a3, t1, t0          # ... and again, operands swapped (CSE)
    nop                      # peephole: no-op
    mv   t6, t6              # peephole: self copy
    addi t6, t6, 0           # peephole: adds zero
    li   a6, 99              # dead: never read

    # ---- 2. loop: invariant multiply (LICM) and fixed trip count (unrolling) ----
    li   a4, 6
    li   a5, 7
    li   s0, 0
    li   s1, 4
loop:
    mul  s3, a4, a5          # same every iteration: hoisted out
    add  s0, s0, s3
    addi s1, s1, -1
    bnez s1, loop

    # ---- 3. loads and multiply feeding the next instruction (scheduling) ----
    la   s2, arr
    la   s4, res
    lw   a0, 0(s2)
    add  a1, a0, a0          # uses a0 right after the load
    lw   a2, 4(s2)
    add  a3, a2, a2          # uses a2 right after the load
    lw   a6, 8(s2)
    add  a7, a6, a6          # uses a6 right after the load
    mul  s5, a1, a3
    add  s5, s5, a7
    sw   s5, 0(s4)

    # ---- result ----
    add  a0, s0, t5          # 168 + 25 = 193
    add  a0, a0, s5          # + 74 = 267
    j    done

unreachable:                 # nothing jumps here: removed
    li   a0, 123
    li   a1, 456

done:
    ret