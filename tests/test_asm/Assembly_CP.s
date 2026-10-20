    .text
    .globl main

main:
    # Basic Block 0: entry
    li   x5, 10
    mv   x6, x5
    add  x7, x6, x8
    mv   x9, x7
    addi x10, x9, 1

    # Conditional branch splits the CFG
    beq  x11, x0, LEFT

RIGHT:
    # Basic Block 1: right path
    mv   x12, x10
    add  x13, x12, x5
    addi x12, x14, 3
    add  x15, x12, x13
    j    JOIN

LEFT:
    # Basic Block 2: left path
    mv   x16, x10
    add  x17, x16, x6
    mv   x18, x17
    addi x19, x18, 2
    j    JOIN

JOIN:
    # Basic Block 3: join point
    mv   x20, x5
    add  x21, x20, x6
    addi x5, x22, 4
    add  x23, x5, x21

    # Transfer to another region
    j    EXTRA

EXTRA:
    # Basic Block 4: another EBB region
    mv   x24, x21
    add  x25, x24, x6
    mv   x26, x25
    addi x25, x27, 7
    add  x28, x26, x25

    ret
