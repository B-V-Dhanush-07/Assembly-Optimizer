# CFG test program: branches, fall-through edges, loop back edge,
# join point, return, and code that should be unreachable.

.text
.globl main

main:
    li      t0, 3           # loop counter
    li      t1, 0           # accumulated value

loop_header:
    beq     t0, zero, done  # branch to exit or fall through

    andi    t2, t0, 1
    beq     t2, zero, even_path

odd_path:
    addi    t1, t1, 1
    j       loop_continue

even_path:
    addi    t1, t1, 2

loop_continue:
    addi    t0, t0, -1
    j       loop_header     # loop back edge

done:
    mv      a0, t1
    ret

# This block is intentionally unreachable from main.
unreachable_block:
    li      s0, 123
    addi    s0, s0, 1
    ret
