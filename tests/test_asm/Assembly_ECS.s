.text
.globl main

main:
    # First computation
    add x5, x6, x7

    # Same expression: should be redundant
    add x8, x6, x7

    # Same expression with operands reversed:
    # should be redundant if add is treated as commutative
    add x9, x7, x6

    # Different expression
    sub x10, x6, x7

    # Recompute after changing x6
    addi x6, x6, 1

    # This must not reuse the earlier add result
    add x11, x6, x7

    # Repeat the new expression
    add x12, x6, x7

    # Repeat a subtraction
    sub x13, x6, x7

    ret