.text
.globl main

# =========================================================================
# DOMINANCE TEST PROGRAM
# -------------------------------------------------------------------------
# Block A DOMINATES block B when every path from the entry to B goes
# through A. The immediate dominator (idom) of B is the closest strict
# dominator of B.
#
# Covered cases:
#   1. diamond / join        (neither arm dominates the join; idom = branch)
#   2. dead code into live   (.L_dead_a jumps to .L_if_join: an unreachable
#                             predecessor must NOT weaken any dominator set)
#   3. natural loop          (header dominates body, latch and exit)
#   4. loop with a break     (.L_after_loop has two predecessors from
#                             different depths: idom = loop header)
#   5. IRREDUCIBLE region    (.L_irr_a <-> .L_irr_b can each be entered from
#                             .L_irr_entry: neither dominates the other)
#   6. function called twice (callee entry has 2 predecessors; the second
#                             call site is only reachable THROUGH the callee)
#   7. function with two ret (return site has 2 predecessors in the callee)
#   8. unreachable blocks    (no dominators, no idom) incl. a dead cycle
#   9. exit ecall
#
# EXPECTED RESULT (24 blocks: 21 reachable, 3 unreachable B18 B19 B20)
#   idom (immediate dominator) of every reachable block:
#     B0 main              -        B12 .L_irr_a          B11
#     B1 .L_if_then        B0       B13 .L_irr_a_out      B12
#     B2 .L_if_else        B0       B14 .L_irr_b          B11   (not B12: B14 can be entered directly)
#     B3 .L_if_join        B0       B15 .L_irr_done       B11
#     B4 .L_loop_header    B3       B16 return site 1     B21
#     B5 .L_loop_body      B4       B17 return site 2     B21
#     B6 .L_loop_work      B5       B21 helper            B15
#     B7 .L_loop_latch     B6       B22 .L_helper_pos     B21
#     B8 .L_loop_break     B5       B23 .L_helper_zero    B21
#     B9 .L_loop_exit      B4
#     B10 .L_after_loop    B4       (B3 keeps idom B0 although the dead block
#     B11 .L_irr_entry     B10       B18 also jumps to it: unreachable
#                                    predecessors are ignored)
#   Unreachable blocks have no dominators and no idom.
#   Back edges (target dominates source): B7 -> B4 (loop) and B16 -> B21
#     (the second call site is only reachable through helper).
#   Retreating DFS edge that is NOT a back edge: B12 -> B14 (irreducible).
# =========================================================================

main:
    li      a0, 10
    li      a1, 0
    beq     a0, a1, .L_if_else          # taken -> .L_if_else, fall-through -> .L_if_then

.L_if_then:
    addi    a1, a1, 1
    j       .L_if_join

.L_if_else:
    li      a1, 7                       # falls through into .L_if_join

.L_if_join:                             # preds: then, else, (dead) .L_dead_a
    li      t0, 0

.L_loop_header:                         # preds: if_join, latch
    bge     t0, a0, .L_loop_exit

.L_loop_body:
    andi    t1, t0, 3
    beqz    t1, .L_loop_break           # break out when t0 % 4 == 0

.L_loop_work:
    addi    a2, a2, 1

.L_loop_latch:
    addi    t0, t0, 1
    j       .L_loop_header              # back edge

.L_loop_break:
    addi    a3, a3, 1
    j       .L_after_loop

.L_loop_exit:
    li      a4, 0                       # falls through into .L_after_loop

.L_after_loop:                          # preds: loop_break, loop_exit
    li      a5, 1

.L_irr_entry:
    beq     a0, a5, .L_irr_b            # taken -> B, fall-through -> A

.L_irr_a:
    addi    a6, a6, 1
    blt     a6, a0, .L_irr_b            # A -> B (taken), A -> out (fall-through)

.L_irr_a_out:
    j       .L_irr_done

.L_irr_b:
    addi    s2, s2, 1
    blt     s2, a0, .L_irr_a            # B -> A (taken), B -> done (fall-through)

.L_irr_done:                            # preds: irr_a_out, irr_b
    call    helper                      # call site 1

    mv      s3, a0                      # return site 1
    call    helper                      # call site 2: reachable only through helper

    mv      s4, a0                      # return site 2
    li      a7, 93
    ecall                               # exit

.L_dead_a:                              # unreachable, jumps INTO live code
    li      t5, 1
    j       .L_if_join

.L_dead_b:                              # unreachable cycle
    li      t5, 2
    j       .L_dead_c

.L_dead_c:
    li      t5, 3
    j       .L_dead_b

# -------------------------------------------------------------------------
# helper: if (a0 == 0) return 0; else return a0 + 1;   (two ret instructions)
# -------------------------------------------------------------------------
helper:
    beqz    a0, .L_helper_zero

.L_helper_pos:
    addi    a0, a0, 1
    ret

.L_helper_zero:
    li      a0, 0
    ret
