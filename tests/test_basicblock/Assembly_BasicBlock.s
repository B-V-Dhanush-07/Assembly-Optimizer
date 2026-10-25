.text
.globl main

# =========================================================================
# CFG TEST PROGRAM
# -------------------------------------------------------------------------
# Covers every kind of edge the control-flow graph builds:
#   1. conditional branch   (taken edge + fall-through edge)
#   2. unconditional jump   (single edge, no fall-through)
#   3. join block           (two predecessors)
#   4. loop                 (back edge)
#   5. function calls       (call edge + return edges to EACH call site)
#   6. function with two    "ret" instructions
#   7. non-exit ecall       (falls through to the next block)
#   8. indirect jump        (la + jr, resolved to one exact target)
#   9. unreachable blocks   (no predecessors)
#  10. exit ecall           (a7 = 93, no successor)
#
# EXPECTED RESULT (block ids are in program order, 16 blocks, 20 edges):
#   B0  main                 -> B1, B2
#   B1  .L_nonzero           -> B3
#   B2  .L_zero              -> B3
#   B3  .L_join              -> B4
#   B4  .L_loop_header       -> B5, B6
#   B5  .L_loop_body         -> B4              (back edge)
#   B6  .L_loop_exit         -> B13             (call helper)
#   B7  (return site 1)      -> B13             (second call helper)
#   B8  (return site 2)      -> B9              (write ecall falls through)
#   B9  .L_after_write       -> B11             (jr, resolved via la)
#   B10 .L_dead_fallthrough  -> B11             (unreachable)
#   B11 .L_indirect_target   -> none            (exit ecall)
#   B12 .L_unreachable_...   -> B12             (unreachable self-loop)
#   B13 helper               -> B14, B15
#   B14 (after beqz)         -> B7, B8          (ret to both call sites)
#   B15 .L_helper_zero       -> B7, B8          (ret to both call sites)
#   Unreachable blocks: B10, B12
# =========================================================================

main:
    li      a0, 5
    li      a1, 0
    beq     a0, a1, .L_zero             # conditional: taken -> .L_zero, fall-through -> .L_nonzero

.L_nonzero:
    addi    a1, a1, 1
    j       .L_join                     # unconditional: only edge is -> .L_join

.L_zero:
    li      a1, 100                     # falls through into .L_join

.L_join:                                # two predecessors: .L_nonzero and .L_zero
    li      t0, 0

.L_loop_header:
    bge     t0, a0, .L_loop_exit        # taken -> exit, fall-through -> body

.L_loop_body:
    addi    t0, t0, 1
    j       .L_loop_header              # back edge

.L_loop_exit:
    call    helper                      # call edge -> helper

    mv      s0, a0                      # return site 1 (reached by helper's ret edges)
    call    helper                      # second call to the same function

    mv      s1, a0                      # return site 2
    li      a7, 64                      # write syscall: ecall RETURNS, so it falls through
    ecall

.L_after_write:
    la      t1, .L_indirect_target
    jr      t1                          # indirect jump, resolved to .L_indirect_target only

.L_dead_fallthrough:                    # unreachable: nothing jumps here, jr never falls through
    li      a1, -1

.L_indirect_target:
    li      a0, 0
    li      a7, 93                      # exit syscall
    ecall                               # exit ecall: NO successor

.L_unreachable_after_exit:              # unreachable: follows an exit
    nop
    j       .L_unreachable_after_exit   # self-loop on dead code

# -------------------------------------------------------------------------
# helper: if (a0 == 0) return 0; else return a0 + 1;   (two ret instructions)
# -------------------------------------------------------------------------
helper:
    beqz    a0, .L_helper_zero          # taken -> .L_helper_zero, fall-through -> next block
    addi    a0, a0, 1
    ret                                 # return edges to BOTH call return sites

.L_helper_zero:
    li      a0, 0
    ret                                 # return edges to BOTH call return sites