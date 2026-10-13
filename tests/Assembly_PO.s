.text
.globl main

# =========================================================================
# BASIC BLOCK 1: Single-Instruction Optimizations (No-Ops & Dead Definitions)
# =========================================================================
main:
    # ---------------------------------------------------------------------
    # Loophole Category: isNoOp
    # ---------------------------------------------------------------------
    nop                             # REMOVED: Explicit NOP instruction
    
    add     x0, a0, a1              # REMOVED: Pure computation targeting x0/zero register
    
    mv      t0, t0                  # REMOVED: Self-move (dest == src)
    addi    t1, t1, 0               # REMOVED: Immediate addition of 0 to self
    add     t2, t2, zero            # REMOVED: Register addition with zero
    andi    t3, t3, -1              # REMOVED: Bitwise AND with -1 (identity mask)

    # ---------------------------------------------------------------------
    # Loophole Category: isDeadDefinition
    # ---------------------------------------------------------------------
    sub     t4, a0, a1              # REMOVED: [isDeadDefinition] t4 is overwritten below
                                    #          before any instruction reads it.
    add     s0, a0, a1              # (Does not read t4)
    li      t4, 100                 # Overwrites t4 with immediate

    # Block 1 Control Flow Boundary
    beqz    a0, .L_block2
    j       .L_block3


# =========================================================================
# BASIC BLOCK 2: Multi-Instruction Window Rules (Copies & Computation)
# =========================================================================
.L_block2:
    # ---------------------------------------------------------------------
    # Loophole Category: isRedundantCopyPair (Repeat Pattern)
    # ---------------------------------------------------------------------
    mv      t0, t1                  # Initial copy: t0 = t1
    add     s0, a0, a1              # Intervening instruction (doesn't modify t0 or t1)
    mv      t0, t1                  # REMOVED: [isRedundantCopyPair] Repeat assignment 
                                    #          (t0 and t1 are already equal)

    # ---------------------------------------------------------------------
    # Loophole Category: isRedundantCopyPair (Reverse Pattern)
    # ---------------------------------------------------------------------
    mv      t2, t3                  # Initial copy: t2 = t3
    sub     s1, a0, a1              # Intervening instruction (doesn't modify t2 or t3)
    mv      t3, t2                  # REMOVED: [isRedundantCopyPair] Reverse assignment
                                    #          (t3 already holds value of t2)

    # ---------------------------------------------------------------------
    # Loophole Category: isDuplicateComputation
    # ---------------------------------------------------------------------
    mul     t4, a0, a1              # Initial pure calculation: t4 = a0 * a1
    xor     s2, s0, s1              # Intervening instruction (doesn't modify inputs/dest)
    mul     t4, a0, a1              # REMOVED: [isDuplicateComputation] Identical operation 
                                    #          and operands with unchanged inputs

    # Block 2 Control Flow Boundary
    bnez    a1, .L_block3


# =========================================================================
# BASIC BLOCK 3: Memory Optimizations (Redundant Reloads & Dead Stores)
# =========================================================================
.L_block3:
    # ---------------------------------------------------------------------
    # Loophole Category: isRedundantReload (Integer & Floating-Point)
    # ---------------------------------------------------------------------
    sw      t0, 0(sp)               # Store t0 to address 0(sp)
    add     s0, a0, a1              # Intervening instruction (no memory/reg changes)
    lw      t0, 0(sp)               # REMOVED: [isRedundantReload] Value 0(sp) is still 
                                    #          cached in register t0

    fsd     ft0, 16(sp)             # Floating-point store
    sub     s1, a0, a1              
    fld     ft0, 16(sp)             # REMOVED: [isRedundantReload] Double FP register reload

    # ---------------------------------------------------------------------
    # Loophole Category: isDeadStore
    # ---------------------------------------------------------------------
    sd      t1, 8(sp)               # REMOVED: [isDeadStore] First store is useless because 
                                    #          it gets overwritten before any load reads it
    or      s2, a0, a1              # Intervening instruction (no memory loads or sp shifts)
    sd      t2, 8(sp)               # Second store overwrites 8(sp)

    ret