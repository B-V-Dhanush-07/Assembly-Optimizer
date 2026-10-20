.data

.text
.globl main

main:

# ============================================================
# CASE 1: FULL UNROLLING
# Trip count = 4
#
# Expected:
#   Fully unrolled
#   Branch removed
# ============================================================

    li t0, 4

full_loop:
    add t1, t1, t2
    addi t0, t0, -1
    bnez t0, full_loop


# ============================================================
# CASE 2: PARTIAL UNROLLING
# Trip count = 20
#
# 20 > maxFullTripCount (16)
# 20 is divisible by 4
#
# Expected:
#   Partial unroll by factor 4
#   Branch kept
# ============================================================

    li t3, 20

partial_loop:
    add t4, t4, t5
    addi t3, t3, -1
    bnez t3, partial_loop


# ============================================================
# CASE 3: NOT POSSIBLE
# Counter is modified more than once in the loop.
#
# Expected:
#   Loop is left unchanged
# ============================================================

    li t6, 8

invalid_loop:
    add t1, t1, t2
    addi t6, t6, -1
    addi t6, t6, -1
    bnez t6, invalid_loop


# ============================================================
# END
# ============================================================

    ret