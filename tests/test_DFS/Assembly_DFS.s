.text
.globl main

# =========================================================================
# DEPTH-FIRST SEARCH TEST PROGRAM
# -------------------------------------------------------------------------
# Covers tree, back and cross edges and every DFS entry point:
#   1. tree edges             (diamond: main -> .L_skip / .L_a -> .L_join)
#   2. cross edges            (.L_skip is taken first, so it reaches .L_join first)
#   3. back edges             (inner loop and outer loop)
#   4. nested loops           (inner header finishes before outer header)
#   5. call + return edges    (helper called from .L_done)
#   6. exit ecall             (leaf of the DFS tree)
#   7. UNREACHABLE code       (.L_dead1 jumps INTO reachable code,
#                              .L_dead2 / .L_dead3 form a dead cycle)
#      -> runOverCFG() must visit them AFTER all reachable blocks,
#         runReachability() must not visit them at all.
#   8. EBB DFS                (runOverEBB stays inside one EBB)
#
# Successor order of a conditional branch is: taken target first,
# then the fall-through block.
#
# EXPECTED RESULT (17 blocks: 14 reachable, 3 unreachable B13 B14 B15)
#
#   runOverCFG
#     Preorder          : B0 B10 B4 B5 B11 B16 B12 B6 B7 B9 B8 B1 B3 B2 B13 B14 B15
#     Postorder         : B12 B16 B11 B9 B8 B7 B6 B5 B4 B10 B3 B2 B1 B0 B13 B15 B14
#     Reverse postorder : B0 B1 B2 B3 B10 B4 B5 B6 B7 B8 B9 B11 B16 B12 B14 B15 B13
#                         (reachable blocks first, then the unreachable ones)
#   runReachability
#     Preorder          : B0 B10 B4 B5 B11 B16 B12 B6 B7 B9 B8 B1 B3 B2
#     Reverse postorder : B0 B1 B2 B3 B10 B4 B5 B6 B7 B8 B9 B11 B16 B12
#   Edge kinds
#     back  : B8 -> B7 (inner loop), B9 -> B5 (outer loop), B15 -> B14 (dead cycle)
#     cross : B2 -> B4, B3 -> B4 (.L_join was first reached through .L_skip),
#             B13 -> B11 (dead code jumping into reachable code)
#     all other edges are tree edges
#   runOverEBB
#     7 EBBs, e.g. EBB 0 (leader B0): preorder B0 B10 B1 B3 B2
# =========================================================================

main:
    li      a0, 10
    li      a1, 0
    beq     a0, a1, .L_skip             # taken -> .L_skip, fall-through -> .L_a

.L_a:
    addi    a1, a1, 1
    blt     a1, a0, .L_c                # taken -> .L_c, fall-through -> .L_b

.L_b:
    addi    a1, a1, 2
    j       .L_join

.L_c:
    addi    a1, a1, 3                   # falls through into .L_join

.L_join:                                # preds: .L_b, .L_c, .L_skip
    li      t0, 0

.L_outer_header:
    bge     t0, a0, .L_done             # taken -> .L_done, fall-through -> inner init

.L_inner_init:
    li      t1, 0

.L_inner_header:
    bge     t1, a0, .L_outer_latch      # taken -> outer latch, fall-through -> body

.L_inner_body:
    addi    t1, t1, 1
    j       .L_inner_header             # back edge (inner loop)

.L_outer_latch:
    addi    t0, t0, 1
    j       .L_outer_header             # back edge (outer loop)

.L_skip:
    li      a1, -1
    j       .L_join                     # edge into an already-discovered block

.L_done:
    call    helper                      # call edge

    li      a7, 93                      # return site of helper
    ecall                               # exit ecall: leaf

.L_dead1:                               # unreachable, but jumps into reachable code
    li      a2, 1
    j       .L_done

.L_dead2:                               # unreachable cycle: .L_dead2 <-> .L_dead3
    li      a2, 2
    j       .L_dead3

.L_dead3:
    li      a2, 3
    j       .L_dead2

# -------------------------------------------------------------------------
# helper: a0 = a0 + 1
# -------------------------------------------------------------------------
helper:
    addi    a0, a0, 1
    ret