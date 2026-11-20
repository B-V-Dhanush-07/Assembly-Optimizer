# =====================================================================
# Assembly_SCHED.s  -  test input for Instruction_Scheduling
#
# The program is EXECUTABLE: test_SCHED.cpp runs it before and after the
# pass with a small RISC-V interpreter (inputs a3 = 0 and a3 = 1) and the
# results must be identical. It starts at "main" and stops at the exit ecall.
#
# The SAME file is scheduled twice: for a pipeline WITH forwarding and for one
# WITHOUT forwarding (a consumer waits for the producer's write-back).
#
# Block expectations (default options), written in front of the block:
#   # EXPECT_REORDER <label>         reordered in BOTH models
#   # EXPECT_REORDER_NOFWD <label>   reordered only WITHOUT forwarding
#   # EXPECT_SAME <label>            left alone in both models
#   (no line)                        any order is fine, but it must stay correct
#
# Tags on instruction lines (run with crossBranch = true):
#   # [HOISTX:<label>]         moves above the branch into block <label> (both models)
#   # [HOISTX_NOFWD:<label>]   the same, but only WITHOUT forwarding
#   (no tag)                   stays in its block
#
# Registers: a0 = data pointer (2048), a1 = 7, a2 = 3 and t6 = 5 are never
# written after main. Input a3 is stored at 16, 20, 24 and 28 (a0 + offset).
# =====================================================================
    .text
    .globl main

main:
    li   sp, 4096
    li   a0, 2048
    li   a1, 7
    li   a2, 3
    li   t6, 5
    sw   a1, 0(a0)
    sw   a2, 4(a0)
    sw   a3, 16(a0)
    sw   a3, 20(a0)
    sw   a3, 24(a0)
    sw   a3, 28(a0)
    j    s01_loaduse

# S1: a load result used by the very next instruction (load-use stall) ->
#     the second load moves up to fill the stall
# EXPECT_REORDER s01_loaduse
s01_loaduse:
    lw   t0, 0(a0)
    add  t1, t0, t0
    lw   t2, 4(a0)
    add  t3, t2, t2
    add  t4, t1, t3
    sw   t4, 32(a0)
    j    s02_mul

# S2: multiply latency: independent additions fill the wait ---------
# EXPECT_REORDER s02_mul
s02_mul:
    mul  t0, a1, a2
    add  t1, t0, a1
    addi t2, a2, 1
    addi t3, a2, 2
    add  t4, t2, t3
    add  t5, t1, t4
    sw   t5, 36(a0)
    j    s03_chain

# S3: a dependent chain has nothing to fill -> left alone -----------
# EXPECT_SAME s03_chain
s03_chain:
    add  t0, a1, a2
    add  t1, t0, a1
    add  t2, t1, a2
    sw   t2, 40(a0)
    j    s04_memory

# S4: a store and a load of the SAME address keep their order; the
#     load of another address may move ----------------------------------
s04_memory:
    sw   a1, 48(a0)
    lw   t0, 48(a0)
    add  t1, t0, t0
    lw   t2, 4(a0)
    add  t3, t2, t2
    add  t4, t1, t3
    sw   t4, 52(a0)
    j    s05_war

# S5: a register is read and then rewritten (WAR / WAW): the second
#     load may not pass the add that still needs the old t0 ----------
s05_war:
    lw   t0, 0(a0)
    add  t1, t0, t0
    lw   t0, 4(a0)
    add  t2, t0, t0
    sw   t1, 56(a0)
    sw   t2, 60(a0)
    j    s06_barrier

# S6: an atomic operation is a barrier: nothing moves across it -----
s06_barrier:
    addi t3, a0, 64
    lw   t0, 0(a0)
    add  t1, t0, t0
    amoadd.w t2, a1, (t3)
    lw   t4, 4(a0)
    add  t5, t4, t4
    sw   t1, 68(a0)
    sw   t5, 72(a0)
    sw   t2, 76(a0)
    j    s07_branch

# S7: the branch stays last; the load that feeds it moves up --------
# EXPECT_REORDER s07_branch
s07_branch:
    addi t1, a1, 1
    addi t2, a2, 1
    lw   t0, 16(a0)
    bne  t0, zero, s07_taken
s07_fall:
    sw   t1, 80(a0)
    sw   t2, 84(a0)
s07_taken:
    j    s08_div

# S8: divide latency: many independent instructions fill the wait ---
# EXPECT_REORDER s08_div
s08_div:
    div  t0, a1, a2
    add  t1, t0, a1
    addi t2, a2, 1
    addi t3, a2, 2
    addi t4, a2, 3
    add  t5, t2, t3
    add  t5, t5, t4
    add  t5, t5, t1
    sw   t5, 92(a0)
    j    s09_directive

# S9: a directive in the middle splits the block into two regions that
#     are scheduled separately; neither region has anything to gain ---
# EXPECT_SAME s09_directive
s09_directive:
    lw   t0, 0(a0)
    add  t1, t0, t0
    .option norvc
    lw   t2, 4(a0)
    add  t3, t2, t2
    add  t4, t1, t3
    sw   t4, 96(a0)
    j    s10_single

# S10: a one-instruction block --------------------------------------
# EXPECT_SAME s10_single
s10_single:
    j    s11_alu_chain

# S11: dependent ALU instructions. With forwarding the very next instruction
#      can use an ALU result, so there is no stall and nothing to gain. Without
#      forwarding every dependent pair stalls, and the independent additions
#      are moved in between ----------------------------------------------
# EXPECT_REORDER_NOFWD s11_alu_chain
s11_alu_chain:
    add  t0, a1, a2
    add  t1, t0, a1
    addi t2, a2, 1
    addi t3, a2, 2
    add  t4, t2, t3
    add  t5, t1, t4
    sw   t5, 44(a0)
    j    x01_parent

# ---------------------------------------------------------------------
# Cross-branch hoisting (only with crossBranch = true)
# ---------------------------------------------------------------------

# X1: addi t3 fits into the idle load-use slot before the branch and t3
#     is dead on the other path. The add that uses it must stay (both models) ---
x01_parent:
    lw   t0, 20(a0)
    beq  t0, zero, x01_other
x01_then:
    addi t3, a1, 10             # [HOISTX:x01_parent] fills the stall, result dead on the other path
    add  t2, t3, a2
    sw   t2, 100(a0)
    j    x02_parent
x01_other:
    sw   a1, 104(a0)
    j    x02_parent

# X2: t4 is read on the other path, so it may not be overwritten early
x02_parent:
    lw   t0, 24(a0)
    beq  t0, zero, x02_other
x02_then:
    addi t4, a1, 20
    sw   t4, 108(a0)
    j    x03_parent
x02_other:
    sw   t4, 112(a0)
    j    x03_parent

# X3: the branch reads t0: the new value would change the decision
x03_parent:
    lw   t0, 28(a0)
    beq  t0, zero, x03_other
x03_then:
    addi t0, a1, 5
    sw   t0, 116(a0)
    j    x04_parent
x03_other:
    sw   a1, 120(a0)
    j    x04_parent

# X4: a load may fault: never hoisted --------------------------------
x04_parent:
    lw   t0, 20(a0)
    beq  t0, zero, x04_other
x04_then:
    lw   t5, 0(a0)
    sw   t5, 124(a0)
    j    x05_parent
x04_other:
    sw   a1, 128(a0)
    j    x05_parent

# X5: two independent additions. A load takes 2 cycles with forwarding (one
#     idle slot before the branch) and 3 without (two idle slots): the first
#     addi fits in both, the second only without forwarding. The add that
#     uses both never fits --------------------------------------------------
x05_parent:
    lw   t0, 20(a0)
    beq  t0, zero, x05_other
x05_then:
    addi t1, a1, 1              # [HOISTX:x05_parent] fits the idle slot in both models
    addi t2, a2, 2              # [HOISTX_NOFWD:x05_parent] needs the second idle slot
    add  t3, t1, t2
    sw   t3, 132(a0)
    j    lend
x05_other:
    sw   a1, 136(a0)
    j    lend

lend:
    li   a7, 93
    ecall
