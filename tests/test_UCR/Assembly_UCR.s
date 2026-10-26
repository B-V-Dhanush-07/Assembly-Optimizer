# EXPECTED RESULT (21 blocks -> 11 kept)
#   removed: B1 B2 B3 B4 (dead fn) | B11 .L_dead_after_jump | B13 .L_skipped_by_jr
#            B16 .L_dead_after_exit | B17 B18 (dead cycle) | B20 (after final ret)
#   kept   : early_helper, main, write block, .L_after_write, .L_never_executed,
#            .L_loop_header/.L_loop_body, .L_loop_exit, .L_indirect_target,
#            exit block, late_helper
#
.text
.globl main

# =========================================================================
# UNREACHABLE CODE REMOVAL TEST PROGRAM
# -------------------------------------------------------------------------
# A block is unreachable when no path from the entry block (main) leads to
# it. The pass must delete exactly those blocks, unlink their edges, and
# leave every reachable block untouched.
#
# MUST BE REMOVED
#   1. a function that is never called (placed BEFORE main, so the first
#      block of the file is dead)
#   2. code after an unconditional jump           (.L_dead_after_jump)
#   3. code after a return                        (the block after `ret`)
#   4. code after an exit ecall                   (.L_dead_after_exit)
#   5. an unreachable cycle                       (.L_dead_cycle_a / _b)
#   6. code after an indirect jump                (.L_skipped_by_jr)
#   7. dead blocks that jump / fall INTO live code: the live block must lose
#      those predecessors (.L_loop_exit, .L_indirect_target)
#
# MUST BE KEPT
#   8. a live function placed before main         (early_helper)
#   9. code after a NON-exit ecall (a7 = 64, write): the ecall returns
#  10. the fall-through of a branch that is never taken at run time
#      (beq zero, zero): reachability is structural, not value-based
#  11. a loop, and a function reached through call / ret edges
#  12. the target of `la reg` + `jr reg` in the same block
# =========================================================================

early_helper:                           # live: called from main
    addi    a0, a0, 1
    ret

.L_dead_fn_before_main:                 # never called -> REMOVED
    beqz    a0, .L_dead_fn_zero
    addi    a0, a0, 100
    j       .L_dead_fn_end

.L_dead_fn_zero:
    li      a0, 0

.L_dead_fn_end:
    ret

main:
    li      a0, 3
    call    early_helper

    li      a7, 64                      # write: the ecall returns, so the next block is live
    ecall

.L_after_write:                         # KEPT
    li      t0, 0
    beq     zero, zero, .L_loop_header  # always taken at run time, but structurally 2 successors

.L_never_executed:                      # KEPT (fall-through of the branch above)
    li      t1, 1

.L_loop_header:
    bge     t0, a0, .L_loop_exit

.L_loop_body:
    addi    t0, t0, 1
    j       .L_loop_header

.L_dead_after_jump:                     # REMOVED, but it jumps INTO live code
    li      t2, 2
    j       .L_loop_exit

.L_loop_exit:                           # live: loses its dead predecessor
    la      t4, .L_indirect_target
    jr      t4                          # resolved to .L_indirect_target

.L_skipped_by_jr:                       # REMOVED (jr never falls through) but falls INTO live code
    li      t5, 5

.L_indirect_target:                     # live
    call    late_helper

    li      a7, 93                      # return site of late_helper
    ecall                               # exit

.L_dead_after_exit:                     # REMOVED
    li      t3, 3

.L_dead_cycle_a:                        # REMOVED (cycle with no way in)
    addi    t3, t3, 1
    j       .L_dead_cycle_b

.L_dead_cycle_b:                        # REMOVED
    j       .L_dead_cycle_a

late_helper:                            # live
    slli    a0, a0, 1
    ret

    li      a0, -1                      # REMOVED: instruction after ret (unlabeled block)
    ret
