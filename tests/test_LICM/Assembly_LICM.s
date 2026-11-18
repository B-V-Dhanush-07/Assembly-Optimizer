# =====================================================================
# Assembly_LICM.s  -  test input for Loop_Invariant_Motion
#
# Unlike the analysis tests this program is EXECUTABLE: test_LICM.cpp
# runs it (before and after the pass) with a small RISC-V interpreter and
# compares memory and the return registers. It starts at "main" and stops
# at the exit ecall.
#
# Tags on instruction lines:
#   # [HOIST:<label>]      must leave its loop and end up in the block that
#                          flows into the loop whose header is <label>
#   # [STAY]               must not move
#   # [LOADHOIST:<label>]  a load: stays by default, hoisted when the pass
#                          runs with hoistLoads = true
#   (no tag)               must not move
# Other lines:
#   # EXPECT_NEW_PREHEADER <label>   loop <label> needs a NEW preheader block
#
# Conventions: a1=7, a2=3 (constants), t1=4 and t6=3 (loop bounds) are never
# written after main. Every case starts with its own "pro" block (it sets
# t0 and t3 and ends in "j <header>"), so the registers hoisted code writes
# (t2, t4, t5, a4) are always dead after a loop. a3 is an input (0 or 1).
# =====================================================================
    .text
    .globl main

main:
    li   sp, 4096
    li   a1, 7
    li   a2, 3
    li   t1, 4
    li   t6, 3
    li   t4, 7
    sw   t4, 40(sp)
    j    l01_pro

# L1: while loop. Constants and invariant ALU ops; their registers are
#     dead after the loop, so running them early is harmless ----------
l01_pro:
    li   t0, 0
    li   t3, 0
    j    l01_head
l01_head:
    bge  t0, t1, l01_exit
l01_body:
    mul  t2, a1, a2             # [HOIST:l01_head] invariant, t2 dead after the loop
    li   t4, 100                # [HOIST:l01_head] constant
    add  t5, zero, a1           # [HOIST:l01_head] the zero register is not a loop-defined source
    add  t3, t3, t2
    add  t3, t3, t4
    add  t3, t3, t5
    addi t0, t0, 1
    j    l01_head
l01_exit:
    sw   t3, 0(sp)
    j    l02_pro

# L2: the loop runs ZERO times and t2 is read after it, so the body must
#     not run early (stored t2 has to stay 99) -----------------------
l02_pro:
    li   t0, 4
    li   t3, 0
    li   t2, 99
    j    l02_head
l02_head:
    bge  t0, t1, l02_exit
l02_body:
    mul  t2, a1, a2             # [STAY] t2 is live after the loop
    add  t3, t3, t2
    addi t0, t0, 1
    j    l02_head
l02_exit:
    sw   t2, 4(sp)
    sw   t3, 8(sp)
    j    l03_pro

# L3: do-while: the body runs at least once, so it dominates the exit and
#     the value may be used after the loop -------------------------------
l03_pro:
    li   t0, 0
    li   t3, 0
    j    l03_loop
l03_loop:
    mul  t2, a1, a2             # [HOIST:l03_loop] leader of the header block: block must stay valid
    add  t3, t3, t2
    addi t0, t0, 1
    blt  t0, t1, l03_loop
l03_exit:
    sw   t2, 12(sp)
    sw   t3, 16(sp)
    j    l04_pro

# L4: instructions that depend on loop-varying registers ------------
l04_pro:
    li   t0, 0
    li   t3, 0
    li   t2, 0
    j    l04_head
l04_head:
    bge  t0, t1, l04_exit
l04_body:
    addi t2, t2, 3              # [STAY] reads its own previous value
    add  t4, t0, a1             # [STAY] t0 changes every iteration
    add  t3, t3, t2
    add  t3, t3, t4
    addi t0, t0, 1
    j    l04_head
l04_exit:
    sw   t3, 20(sp)
    j    l05_pro

# L5: chain of invariants: each one depends on the previous hoisted one
l05_pro:
    li   t0, 0
    li   t3, 0
    j    l05_head
l05_head:
    bge  t0, t1, l05_exit
l05_body:
    mul  t2, a1, a2             # [HOIST:l05_head] first link of the chain
    addi t4, t2, 5              # [HOIST:l05_head] uses the hoisted t2
    slli t5, t4, 1              # [HOIST:l05_head] uses the hoisted t4
    add  t3, t3, t5
    addi t0, t0, 1
    j    l05_head
l05_exit:
    sw   t3, 24(sp)
    j    l06_pro

# L6: a register written twice in the loop is never hoisted ----------
l06_pro:
    li   t0, 0
    li   t3, 0
    j    l06_head
l06_head:
    bge  t0, t1, l06_exit
l06_body:
    li   t2, 1                  # [STAY] t2 has two definitions in the loop
    add  t3, t3, t2
    li   t2, 2                  # [STAY] t2 has two definitions in the loop
    add  t3, t3, t2
    addi t0, t0, 1
    j    l06_head
l06_exit:
    sw   t3, 28(sp)
    j    l07_pro

# L7: the old value of t2 is read before the write: it is live on entry
l07_pro:
    li   t0, 0
    li   t3, 0
    li   t2, 5
    j    l07_head
l07_head:
    bge  t0, t1, l07_exit
l07_body:
    add  t3, t3, t2
    li   t2, 9                  # [STAY] an earlier read still needs the entry value of t2
    addi t0, t0, 1
    j    l07_head
l07_exit:
    sw   t3, 32(sp)
    j    l08_pro

# L8: a loop containing a call is skipped completely ----------------
l08_pro:
    li   t0, 0
    li   t3, 0
    j    l08_head
l08_head:
    bge  t0, t1, l08_exit
l08_body:
    mul  t2, a1, a2             # [STAY] the loop contains a call
    call l08_func
l08_after:
    add  t3, t3, t2
    addi t0, t0, 1
    j    l08_head
l08_exit:
    sw   t3, 36(sp)
    j    l09_pro

# L9: a load in a loop with no stores (moves only with hoistLoads) ---
l09_pro:
    li   t0, 0
    li   t3, 0
    j    l09_loop
l09_loop:
    lw   t2, 40(sp)             # [LOADHOIST:l09_loop] loads move only when hoistLoads is on
    add  t3, t3, t2
    addi t0, t0, 1
    blt  t0, t1, l09_loop
l09_exit:
    sw   t3, 48(sp)
    j    l10_pro

# L10: the same load, but the loop also stores: never hoisted --------
l10_pro:
    li   t0, 0
    li   t3, 0
    j    l10_loop
l10_loop:
    lw   t2, 40(sp)             # [STAY] a store in the loop may change memory
    add  t3, t3, t2
    sw   t3, 44(sp)
    addi t0, t0, 1
    blt  t0, t1, l10_loop
l10_exit:
    sw   t3, 52(sp)
    j    l11_pro

# L11: nested loops. t4 is invariant in both loops and leaves both;
#      t5 depends on t0 (changes in the outer loop) and leaves only
#      the inner loop ----------------------------------------------------
l11_pro:
    li   t0, 0
    li   t3, 0
    j    l11_outer
l11_outer:
    bge  t0, t1, l11_exit
l11_init:
    li   t2, 0                  # [STAY] t2 is also the inner counter: two definitions
l11_inner:
    mul  t4, a1, a2             # [HOIST:l11_outer] invariant in the inner AND the outer loop
    add  t5, t0, a1             # [HOIST:l11_inner] invariant in the inner loop only
    add  t3, t3, t4
    add  t3, t3, t5
    addi t2, t2, 1
    blt  t2, t6, l11_inner
l11_olatch:
    addi t0, t0, 1
    j    l11_outer
l11_exit:
    sw   t3, 60(sp)
    j    l12_pro

# L12: invariant code inside an if: it may not run on every iteration,
#      but its register is dead after the loop, so it can still move ---
l12_pro:
    li   t0, 0
    li   t3, 0
    j    l12_head
l12_head:
    bge  t0, t1, l12_exit
l12_chk:
    andi a4, t0, 1
    beqz a4, l12_skip
l12_then:
    mul  t4, a1, a2             # [HOIST:l12_head] conditional, but t4 is dead after the loop
    add  t3, t3, t4
l12_skip:
    addi t0, t0, 1
    j    l12_head
l12_exit:
    sw   t3, 64(sp)
    j    l13_pro

# L13: two different ways into the loop: a NEW preheader block is
#      needed and both jumps must be redirected to it. a3 chooses the way
# EXPECT_NEW_PREHEADER l13_loop
l13_pro:
    li   t0, 0
    li   t3, 0
    beq  a3, zero, l13_loop
l13_alt:
    li   t3, 1000
    j    l13_loop
l13_loop:
    mul  t2, a1, a2             # [HOIST:l13_loop] must run on both entry paths
    add  t3, t3, t2
    addi t0, t0, 1
    blt  t0, t1, l13_loop
l13_exit:
    sw   t3, 68(sp)
    j    l14_pro

# L14: loop tested at the bottom (typical compiler output), entered two
#      ways. The block before the header belongs to the loop, so the new
#      preheader cannot sit in between: it is placed at the end of the
#      program and jumps to the header
# EXPECT_NEW_PREHEADER l14_cond
l14_pro:
    li   t0, 0
    li   t3, 0
    beq  a3, zero, l14_cond
l14_alt:
    li   t0, 1
    j    l14_cond
l14_body:
    mul  t2, a1, a2             # [HOIST:l14_cond] moves to a block appended at the end
    add  t3, t3, t2
    addi t0, t0, 1
l14_cond:
    blt  t0, t1, l14_body
l14_exit:
    sw   t3, 72(sp)
    j    lend

lend:
    li   a7, 93
    li   a0, 0
    ecall

# callee for L8 (kept last so the program ends in a block that cannot fall through)
l08_func:
    addi t3, t3, 1
    ret
