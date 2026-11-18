# =====================================================================
# Assembly_PO.s  -  test input for Peephole_Optimization (window = 5)
#
# Every instruction line is checked by test_PO.cpp:
#   # [REMOVE:<rule>]  the pass must delete this line, for that rule
#   # [KEEP]           the pass must NOT delete this line
#   # [OPTIONAL]       harmless either way: a missed optimization is not an error
#   (no tag)           support code, must NOT be deleted either
#
# <rule> is one of:
#   noop      single-instruction rule (also fires with window = 1)
#   deaddef   pure result overwritten before it is read
#   copy      redundant copy pair
#   dup       same computation repeated, inputs unchanged
#   reload    load of a value still held in its register
#   deadstore store overwritten before it is read
#
# Each case is its own basic block (own label), starts with a block
# leader (the pass never removes a leader) and ends with a jump.
# Registers hold no real data: the program is meant to be analysed,
# not executed.
# =====================================================================
    .text
    .globl main

main:
    li   a0, 1
    j    po01_noop

# C1: single-instruction no-ops -------------------------------------
po01_noop:
    li   t0, 5
    nop                         # [REMOVE:noop] C1 nop
    mv   t0, t0                 # [REMOVE:noop] C1 mv x,x
    addi t0, t0, 0              # [REMOVE:noop] C1 addi x,x,0
    add  t0, t0, zero           # [OPTIONAL] C1 add x,x,zero (a no-op; leaving it in is harmless)
    ori  t0, t0, 0              # [REMOVE:noop] C1 ori x,x,0
    xori t0, t0, 0              # [REMOVE:noop] C1 xori x,x,0
    slli t0, t0, 0              # [REMOVE:noop] C1 slli x,x,0
    andi t0, t0, -1             # [REMOVE:noop] C1 andi x,x,-1
    sw   t0, 0(sp)
    j    po02_zero_dest

# C2: result written to zero ----------------------------------------
po02_zero_dest:
    li   t1, 3
    add  zero, t1, t1           # [REMOVE:noop] C2 pure op into zero
    addi zero, t1, 8            # [REMOVE:noop] C2 pure op into zero
    lw   zero, 0(sp)            # [KEEP] C2 a load can fault, so it stays
    sw   t1, 4(sp)
    j    po03_dead_def

# C3: dead definition -----------------------------------------------
po03_dead_def:
    li   t0, 1
    addi t1, t0, 4              # [REMOVE:deaddef] C3 t1 overwritten before any read
    li   t1, 9
    sw   t1, 0(sp)
    addi t2, t0, 1              # [KEEP] C3 t2 is read by the add below
    add  t3, t2, t0
    li   t2, 0                  # [KEEP] C3 t2 is read by the final store
    sw   t3, 4(sp)
    sw   t2, 8(sp)
    j    po04_dead_def_branch

# C4: a branch lets the value escape --------------------------------
po04_dead_def_branch:
    li   t0, 1
    addi t1, t0, 7              # [KEEP] C4 branch next: value may escape
    beq  t0, zero, po05_load_kept

# C5: loads are never dead definitions ------------------------------
po05_load_kept:
    li   t0, 1
    lw   t1, 0(sp)              # [KEEP] C5 load may fault, not removed
    li   t1, 5
    sw   t1, 4(sp)
    sw   t0, 8(sp)
    j    po06_atomic_barrier

# C6: an atomic operation is a barrier ------------------------------
po06_atomic_barrier:
    li   t0, 1
    addi t1, t0, 3              # [KEEP] C6 atomic op in between: unsafe to reason across
    amoswap.w t3, t4, (t5)
    li   t1, 0
    sw   t1, 0(sp)
    sw   t3, 4(sp)
    j    po07_deaddef_in_window

# C7: dead definition, overwrite 4 instructions later (inside) ------
po07_deaddef_in_window:
    li   t0, 1
    addi t1, t0, 1              # [REMOVE:deaddef] C7 overwrite is inside the window
    sw   t0, 0(sp)
    sw   t0, 4(sp)
    sw   t0, 8(sp)
    li   t1, 2
    sw   t1, 12(sp)
    j    po08_deaddef_out_window

# C8: dead definition, overwrite 5 instructions later (outside) -----
po08_deaddef_out_window:
    li   t0, 1
    addi t1, t0, 1              # [KEEP] C8 overwrite is outside the window
    sw   t0, 0(sp)
    sw   t0, 4(sp)
    sw   t0, 8(sp)
    sw   t0, 12(sp)
    li   t1, 2
    sw   t1, 16(sp)
    j    po09_dup_in_window

# C9: duplicate computation at distance 4 (inside) ------------------
po09_dup_in_window:
    add  t3, t1, t2
    sw   t3, 0(sp)
    sw   t3, 4(sp)
    sw   t3, 8(sp)
    add  t3, t1, t2             # [REMOVE:dup] C9 distance 4: inside the window
    sw   t3, 12(sp)
    j    po10_dup_out_window

# C10: duplicate computation at distance 5 (outside) ----------------
po10_dup_out_window:
    add  t3, t1, t2
    sw   t3, 0(sp)
    sw   t3, 4(sp)
    sw   t3, 8(sp)
    sw   t3, 12(sp)
    add  t3, t1, t2             # [KEEP] C10 distance 5: outside the window
    sw   t3, 16(sp)
    j    po11_cascade

# C11: removing a nop pulls a duplicate into the window -------------
po11_cascade:
    add  t3, t1, t2
    sw   t3, 0(sp)
    sw   t3, 4(sp)
    sw   t3, 8(sp)
    nop                         # [REMOVE:noop] C11 removal shrinks the distance to 4
    add  t3, t1, t2             # [REMOVE:dup] C11 now inside the window (cascade)
    sw   t3, 12(sp)
    j    po12_copy_reverse

# C12: reverse copy pair --------------------------------------------
po12_copy_reverse:
    mv   t1, t2
    mv   t2, t1                 # [REMOVE:copy] C12 t1 and t2 already equal
    sw   t1, 0(sp)
    sw   t2, 4(sp)
    j    po13_copy_forms

# C13: copy spelled other ways (addi/add/ori with 0 or zero) --------
po13_copy_forms:
    addi t1, t2, 0
    mv   t2, t1                 # [REMOVE:copy] C13 reverse of an addi-copy
    add  t3, t4, zero
    sw   t3, 0(sp)
    ori  t3, t4, 0              # [OPTIONAL] C13 same copy as add t3,t4,zero (leaving it in is harmless)
    sw   t3, 4(sp)
    sw   t1, 8(sp)
    j    po14_copy_broken

# C14: reverse copy, but a register changed in between --------------
po14_copy_broken:
    mv   t1, t2
    li   t2, 5
    sw   t2, 0(sp)
    mv   t2, t1                 # [KEEP] C14 t2 changed: the copy is not redundant
    sw   t2, 4(sp)
    j    po15_copy_repeat_broken

# C15: repeated copy, but the destination changed in between --------
po15_copy_repeat_broken:
    mv   t1, t2
    addi t1, t1, 1
    sw   t1, 0(sp)
    mv   t1, t2                 # [KEEP] C15 t1 was modified in between
    sw   t1, 4(sp)
    j    po16_dup_input_changed

# C16: same expression, but an input changed ------------------------
po16_dup_input_changed:
    add  t3, t1, t2
    sw   t3, 0(sp)
    li   t1, 7
    add  t3, t1, t2             # [KEEP] C16 t1 changed: different value
    sw   t3, 4(sp)
    j    po17_dup_self_dependent

# C17: destination is also a source ---------------------------------
po17_dup_self_dependent:
    addi t3, t3, 1
    sw   t3, 0(sp)
    addi t3, t3, 1              # [KEEP] C17 t3 = t3+1 twice is NOT redundant
    sw   t3, 4(sp)
    j    po18_dup_plain

# C18: plain duplicate ----------------------------------------------
po18_dup_plain:
    add  t3, t1, t2
    sw   t3, 0(sp)
    add  t3, t1, t2             # [REMOVE:dup] C18 same inputs, same result
    sw   t3, 4(sp)
    j    po19_reload

# C19: store then reload --------------------------------------------
po19_reload:
    sw   t1, 0(sp)
    lw   t1, 0(sp)              # [REMOVE:reload] C19 t1 already holds the value
    sw   t1, 4(sp)
    j    po20_reload_float

# C20: float store then reload --------------------------------------
po20_reload_float:
    fsw  ft0, 0(sp)
    flw  ft0, 0(sp)             # [REMOVE:reload] C20 ft0 already holds the value
    fsw  ft0, 4(sp)
    j    po21_reload_store_between

# C21: reload blocked by another store ------------------------------
po21_reload_store_between:
    sw   t1, 0(sp)
    sw   t3, 4(sp)
    lw   t1, 0(sp)              # [KEEP] C21 a store in between may alias
    sw   t1, 8(sp)
    j    po22_reload_base_changed

# C22: reload blocked because the base register changed -------------
po22_reload_base_changed:
    sw   t1, 0(t2)
    addi t2, t2, 4
    lw   t1, 0(t2)              # [KEEP] C22 base register changed: other address
    sw   t1, 8(sp)
    j    po23_dead_store

# C23: dead store ---------------------------------------------------
po23_dead_store:
    li   t0, 1
    sw   t0, 0(sp)              # [REMOVE:deadstore] C23 overwritten by the next store
    sw   t1, 0(sp)
    sw   t1, 4(sp)
    j    po24_dead_store_load

# C24: store observed by a load before it is overwritten ------------
po24_dead_store_load:
    li   t0, 1
    sw   t0, 0(sp)              # [KEEP] C24 the load below reads it
    lw   t2, 0(sp)
    sw   t1, 0(sp)
    sw   t2, 4(sp)
    j    po25_dead_store_base

# C25: base register changes between the two stores -----------------
po25_dead_store_base:
    li   t0, 1
    sw   t0, 0(t2)              # [KEEP] C25 base changes: not the same address
    addi t2, t2, 4
    sw   t1, 0(t2)
    sw   t1, 8(sp)
    j    po26_compressed

# C26: compressed instructions --------------------------------------
po26_compressed:
    li   t0, 1
    c.nop                       # [REMOVE:noop] C26 compressed nop
    c.addi t0, 0                # [REMOVE:noop] C26 compressed identity
    c.addi t0, 4                # [KEEP] C26 read implicitly by c.add below
    c.add  t0, t1
    sw   t0, 0(sp)
    j    po27_leader_noop

# C27: a block leader is never removed, even if it is a nop ---------
po27_leader_noop:
    nop                         # [KEEP] C27 block leader is protected
    nop                         # [REMOVE:noop] C27 not a leader: removed
    sw   t0, 0(sp)
    j    po28_end

po28_end:
    li   a0, 0
    ret
