# Dead code elimination test input.
#
# MUST BE REMOVED (7):
#   li   t0, 5        only read by the dead mul in another block (needs a 2nd round)
#   addi t1, t0, 1    result only feeds the next dead instruction
#   slli t2, t1, 2    result never read
#   li   t3, 1        overwritten before any read
#   mul  t6, t0, t0   (in .L_join) result never read
#   li   t1, 3        (then-arm) t1 is not read after the join
#   li   t0, 1        (inside double) t0 is never read
#
# MUST BE KEPT:
#   li s1, 10         callee-saved register, live at the exit
#   li t3, 2          read by the branch
#   li t4 / sw        stored to memory
#   lw t5, 0(sp)      dead result, but loads are never removed
#   li t1, 8 / sw     else-arm value is stored
#   li a0 / call      call arguments and the call itself
#   li a7 / ecall     exit syscall
#   slli a0 / ret     return value
.text
.globl main

main:
    li   s1, 10
    li   t0, 5
    addi t1, t0, 1
    slli t2, t1, 2
    li   t3, 1
    li   t3, 2
    li   t4, 7
    sw   t4, 0(sp)
    lw   t5, 0(sp)
    beq  t3, zero, .L_else
    li   t1, 3
    j    .L_join
.L_else:
    li   t1, 8
    sw   t1, 4(sp)
.L_join:
    mul  t6, t0, t0
    li   a0, 3
    call double
    li   a7, 93
    ecall

double:
    slli a0, a0, 1
    li   t0, 1
    ret
