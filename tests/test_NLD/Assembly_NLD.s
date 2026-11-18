# =====================================================================
# Assembly_NLD.s  -  test input for Natural_Loopdetection
#
# test_NLD.cpp reads the EXPECT lines in this file:
#   # EXPECT_LOOP header=<label> blocks=<l1,l2,..> backedges=<src>><header>,..
#        exactly this natural loop must be reported
#   # EXPECT_NO_LOOP blocks=<l1,l2,..>
#        none of these blocks may belong to any loop
# A block is named by its (first) label. Every loop must be listed, so
# the number of reported loops has to equal the number of EXPECT_LOOP lines.
#
# Cases are chained (each exit jumps to the next case head). The program
# is meant to be analysed, not executed. It has no unreachable code: the
# optimizer removes that before loop detection runs.
# =====================================================================
    .text
    .globl main

main:
    li   t0, 0
    li   t1, 10
    li   t2, 0
    li   t3, 5
    j    n01_head

# N1: while loop (test at the top, body jumps back) -----------------
# EXPECT_LOOP header=n01_head blocks=n01_head,n01_body backedges=n01_body>n01_head
n01_head:
    bge  t0, t1, n01_exit
n01_body:
    addi t0, t0, 1
    j    n01_head
n01_exit:
    j    n02_loop

# N2: do-while, one block loops onto itself -------------------------
# EXPECT_LOOP header=n02_loop blocks=n02_loop backedges=n02_loop>n02_loop
n02_loop:
    addi t0, t0, -1
    bnez t0, n02_loop
n02_exit:
    j    n03_outer

# N3: nested loops (inner loop sits inside the outer one) -----------
# EXPECT_LOOP header=n03_inner blocks=n03_inner,n03_ibody backedges=n03_ibody>n03_inner
# EXPECT_LOOP header=n03_outer blocks=n03_outer,n03_inner,n03_ibody,n03_olatch backedges=n03_olatch>n03_outer
n03_outer:
    bge  t0, t1, n03_exit
n03_inner:
    bge  t2, t3, n03_olatch
n03_ibody:
    addi t2, t2, 1
    j    n03_inner
n03_olatch:
    addi t0, t0, 1
    j    n03_outer
n03_exit:
    j    n04_head

# N4: two back edges to one header (a "continue") -> ONE merged loop
# EXPECT_LOOP header=n04_head blocks=n04_head,n04_a,n04_b backedges=n04_a>n04_head,n04_b>n04_head
n04_head:
    beq  t0, t1, n04_exit
n04_a:
    addi t0, t0, 1
    beq  t2, zero, n04_head
n04_b:
    addi t0, t0, 2
    j    n04_head
n04_exit:
    j    n05_head

# N5: loop with an if/else diamond inside ---------------------------
# EXPECT_LOOP header=n05_head blocks=n05_head,n05_cond,n05_then,n05_else,n05_latch backedges=n05_latch>n05_head
n05_head:
    bge  t0, t1, n05_exit
n05_cond:
    beq  t2, zero, n05_else
n05_then:
    addi t3, t3, 1
    j    n05_latch
n05_else:
    addi t3, t3, 2
n05_latch:
    addi t0, t0, 1
    j    n05_head
n05_exit:
    j    n06_head

# N6: loop with a break out of the middle (exit block stays outside)
# EXPECT_LOOP header=n06_head blocks=n06_head,n06_body,n06_latch backedges=n06_latch>n06_head
n06_head:
    bge  t0, t1, n06_exit
n06_body:
    beq  t2, zero, n06_exit
n06_latch:
    addi t0, t0, 1
    j    n06_head
n06_exit:
    j    n07_entry

# N7: a cycle with two entry points (irreducible): no block dominates
#     the other, so there is NO back edge and NO natural loop --------
# EXPECT_NO_LOOP blocks=n07_a,n07_b
n07_entry:
    beq  t0, zero, n07_b
n07_a:
    addi t1, t1, 1
    beq  t1, t2, n07_exit
n07_b:
    addi t1, t1, 2
    bne  t1, t2, n07_a
n07_exit:
    j    n08_head

# N8: loop that calls a function. In the interprocedural CFG the
#      callee is entered from the loop and returns into it ---------
# EXPECT_LOOP header=n08_head blocks=n08_head,n08_call,n08_after,n08_func backedges=n08_after>n08_head
n08_head:
    bge  t0, t1, n08_exit
n08_call:
    call n08_func
n08_after:
    addi t0, t0, 1
    j    n08_head
n08_exit:
    j    n09_pre

# N9: infinite loop: a block that jumps to itself ------------------
# EXPECT_LOOP header=n09_spin blocks=n09_spin backedges=n09_spin>n09_spin
n09_pre:
    bnez t0, n09_spin
n09_next:
    j    n12_end
n09_spin:
    j    n09_spin

n12_end:
    ret

# callee used by N10 (only ever called from inside the N10 loop)
n08_func:
    addi a0, a0, 1
    ret
