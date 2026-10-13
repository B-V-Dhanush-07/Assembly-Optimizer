.text
.globl main

main:
    li   t0, 10
    li   t1, 20
    add  t2, t0, t1       # DEAD: t2 is never used
    li   t3, 5

    beq  t0, t1, BLOCK2   # Conditional branch

BLOCK1:
    addi t4, t0, 5        # DEAD: t4 is never used
    li   t5, 100           # DEAD: t5 is never used
    j    BLOCK3

BLOCK2:
    addi t6, t1, 7        # DEAD: t6 is never used
    add  a0, t0, t1       # Result used as return value
    j    BLOCK3

BLOCK3:
    addi t3, t3, 1        # t3 is used below
    mv   a0, t3            # Return value
    li   t4, 99            # DEAD: t4 is never used
    ret
