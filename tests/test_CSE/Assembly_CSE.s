# Common subexpression elimination (value numbering) over extended basic blocks.
#
# When an instruction computes a value that a register already holds, it is replaced by
# `mv rd, holder`. Two computations match when they have the same operation and the same
# operand VALUES (not names). A commutative operation matches with its operands swapped. An entry
# dies when the register that holds it, or one of its operand registers, is overwritten.
# Loads die at every store, call and ecall. A leader (new EBB) starts with an empty table.
#
# The table of rewrites is at the end of the file.
.text
.globl main

main:
    add  t2, t0, t1              # first computation
    add  t3, t0, t1              # same expression
    add  t4, t1, t0              # operands swapped: add is commutative
    sub  t5, t0, t1
    sub  t6, t1, t0              # NOT a match: sub is not commutative
    sub  a2, t0, t1              # same as t5
    addi a3, t0, 5
    addi a4, t0, 5               # same as a3
    addi a5, t0, 0x5             # same value, different spelling: not recognised (missed chance)
    li   s2, 100
    li   s3, 100                 # a second register holding the same constant
    add  s4, s2, s2
    add  s5, s3, s3              # same VALUES as s2 + s2, although the register names differ
    lw   s6, 0(a0)
    lw   s7, 0(a0)               # same load
    lw   s8, 4(a0)               # different offset
    sw   s8, 8(a0)               # a store: every earlier load is forgotten
    lw   s9, 0(a0)               # NOT replaced
    addi t0, t0, 1               # t0 changes: expressions using the old t0 can no longer match
    add  t3, t1, t0              # a new computation (holder: t3)
    add  s10, t0, t1             # matches it
    mul  s11, t0, t1
    beq  s11, zero, .L_else

    add  a6, t0, t1              # then-arm inherits the table
    li   t3, 9                   # the holder is overwritten: the entry dies
    add  a7, t0, t1              # NOT replaced
    xor  a2, s2, s4
    add  s0, s2, s4
    or   t6, s2, s4              # held by a caller-saved register
    lw   s1, 16(s2)
    call helper

    add  a1, s2, s4              # held by s0, which survives the call
    or   a4, s2, s4              # NOT replaced: t6 was clobbered by the call
    lw   a2, 16(s2)              # NOT replaced: a call forgets loads
    j    .L_join

.L_else:
    add  a5, t0, t1              # else-arm inherits main's table
    xor  a3, s2, s4              # NOT replaced: the xor above belongs to the other arm
    j    .L_join

.L_join:                         # two predecessors -> new EBB, empty table
    add  a0, t0, t1              # NOT replaced
    sub  a1, t0, t1              # held by a1
    lw   a2, 0(sp)
    lw   a3, 0(sp)               # same load
    li   a7, 64
    ecall                        # a real syscall: forgets loads
.L_after:
    lw   a4, 0(sp)               # NOT replaced
    add  t6, t0, t1              # NOT replaced: the ecall may have overwritten a0, which held it
    sub  t4, t0, t1              # NOT replaced: the ecall may have overwritten a1, which held it
    li   a7, 93
    ecall

helper:
    li   t5, 1
    ret

# REWRITTEN (original -> replacement):
#   add  t3, t0, t1        -> mv t3, t2
#   add  t4, t1, t0        -> mv t4, t2
#   sub  a2, t0, t1        -> mv a2, t5
#   addi a4, t0, 5         -> mv a4, a3
#   li   s3, 100           -> mv s3, s2
#   add  s5, s3, s3        -> mv s5, s4
#   lw   s7, 0(a0)         -> mv s7, s6
#   add  s10, t0, t1       -> mv s10, t3
#   add  a6, t0, t1        -> mv a6, t3
#   add  a1, s2, s4        -> mv a1, s0
#   add  a5, t0, t1        -> mv a5, t3
#   lw   a3, 0(sp)         -> mv a3, a2
