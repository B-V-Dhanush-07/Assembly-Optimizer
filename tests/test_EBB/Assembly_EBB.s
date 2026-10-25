.text
.globl main

# =========================================================================
# EXTENDED BASIC BLOCK TEST PROGRAM
# -------------------------------------------------------------------------
# Rule used by ExtendedBasicBlockBuilder:
#   * A block is an EBB LEADER if it is the entry block OR it does not have
#     exactly one predecessor (0 = unreachable, 2+ = join point / loop header).
#   * An EBB is its leader plus every block reachable through blocks that
#     have exactly ONE predecessor (a tree that hangs below the leader).
#
# Covered cases:
#   1. branch tree            (entry -> then / else, nested branch in else)
#   2. join block             (3 predecessors  -> new leader)
#   3. loop header            (2 predecessors  -> new leader, back edge)
#   4. branch inside a loop   (odd / even arms, latch is a join -> leader)
#   5. loop exit              (1 predecessor   -> stays in header's EBB)
#   6. function called once   (callee entry has 1 predecessor -> member)
#   7. function called twice  (callee entry has 2 predecessors -> leader)
#   8. unreachable block      (0 predecessors  -> its own leader)
#   9. exit ecall             (a7 = 93, ends the program)
#
# EXPECTED RESULT (18 basic blocks, 6 leaders, 6 EBBs):
#   Leaders: B0 B5 B6 B10 B15 B17
#
#   EBB 0  leader B0  (main)
#       B0, B1 (.L_else), B2 (.L_else_nonzero), B3 (.L_else_zero), B4 (.L_then)
#   EBB 1  leader B5  (.L_merge)          3 predecessors
#       B5
#   EBB 2  leader B6  (.L_loop_header)    2 predecessors (merge + latch)
#       B6, B7 (.L_loop_body), B8 (.L_odd), B9 (.L_even),
#       B11 (.L_loop_exit), B16 (single_fn), B12 (return site of single_fn)
#   EBB 3  leader B10 (.L_latch)          2 predecessors (odd + even)
#       B10
#   EBB 4  leader B15 (.L_dead)           0 predecessors
#       B15
#   EBB 5  leader B17 (shared_fn)         2 call sites
#       B17, B13 (return site 1), B14 (return site 2)
# =========================================================================

main:
    li      a0, 5
    li      a1, 3
    blt     a0, a1, .L_then             # B0 -> .L_then / .L_else

.L_else:                                # 1 pred (main)
    addi    a2, a0, 1
    beqz    a2, .L_else_zero            # nested branch

.L_else_nonzero:                        # 1 pred (.L_else)
    addi    a2, a2, 2
    j       .L_merge

.L_else_zero:                           # 1 pred (.L_else)
    li      a2, 0
    j       .L_merge

.L_then:                                # 1 pred (main)
    li      a2, 9

.L_merge:                               # 3 preds -> LEADER
    li      t0, 0

.L_loop_header:                         # 2 preds (merge, latch) -> LEADER
    bge     t0, a2, .L_loop_exit

.L_loop_body:                           # 1 pred (header)
    andi    t1, t0, 1
    beqz    t1, .L_even

.L_odd:                                 # 1 pred (body)
    addi    a3, a3, 1
    j       .L_latch

.L_even:                                # 1 pred (body)
    addi    a4, a4, 1

.L_latch:                               # 2 preds (odd, even) -> LEADER
    addi    t0, t0, 1
    j       .L_loop_header              # back edge

.L_loop_exit:                           # 1 pred (header): stays in header's EBB
    call    single_fn                   # called ONCE

    mv      s0, a0                      # return site of single_fn
    call    shared_fn                   # shared_fn call site 1

    mv      s1, a0                      # return site 1 of shared_fn
    call    shared_fn                   # shared_fn call site 2

    mv      s2, a0                      # return site 2 of shared_fn
    li      a7, 93
    ecall                               # exit

.L_dead:                                # 0 preds -> its own LEADER
    li      a0, -1
    li      a7, 93
    ecall

# -------------------------------------------------------------------------
# single_fn: only one call site, so its entry has exactly one predecessor
# -------------------------------------------------------------------------
single_fn:
    addi    a0, a0, 1
    ret

# -------------------------------------------------------------------------
# shared_fn: two call sites, so its entry has two predecessors
# -------------------------------------------------------------------------
shared_fn:
    slli    a0, a0, 1
    ret