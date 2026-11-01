# Copy propagation over extended basic blocks.
#
# A copy is  mv rd, rs  |  addi rd, rs, 0  |  add rd, rs, zero  |  add rd, zero, rs.
# While rd still holds that value, later reads of rd are replaced by rs. A copy dies when either
# register is overwritten, when a call clobbers it, or at the start of a new EBB (a leader).
#
# EBBs in this file:  main + then-arm + return site + else-arm + helper   .L_join   .L_loop(+ .L_done, .L_after)
# The table of rewrites is at the end of the file.
.text
.globl main

main:
    li   t0, 5
    mv   t1, t0                  # copy: t1 == t0
    add  t2, t1, t1              # both reads of t1 become t0
    mv   t3, t1                  # a chain: t3 is a copy of t0, not of t1
    add  t4, t3, t2              # t3 becomes t0
    addi t5, t1, 0               # a copy written as addi ..., 0 (its own source is rewritten too)
    add  t6, zero, t5            # a copy written as add zero, rs
    sw   t3, 0(t6)               # stores: the value AND the base register are rewritten
    lw   a6, 4(t5)              # loads: the base register is rewritten
    addi t1, t1, 1               # reads and writes t1: the pass leaves the read alone (missed chance)
    add  a2, t1, t3              # t1 is no longer a copy; t3 still is
    addi t0, t0, 1               # overwrites t0: every copy of t0 dies
    add  a3, t3, t5              # NOT rewritten: t3 and t5 were copies of the old t0
    mv   s1, s0
    mv   a4, a0
    bne  s1, a4, .L_else         # branch operands are rewritten

    add  a7, a4, s1              # then-arm inherits main's copies
    mv   s3, s4
    call helper

    add  s2, s1, s1              # callee-saved copies survive the call
    add  a5, a4, a4              # NOT rewritten: a call clobbers a4/a0
    add  s5, s3, s3              # s3 == s4 survives the call
    j    .L_join

.L_else:
    sub  a7, a4, s1              # else-arm inherits main's copies too
    add  s6, s3, s3              # NOT rewritten: s3 == s4 belongs to the other arm
    j    .L_join

.L_join:                         # two predecessors -> new EBB, nothing is known
    add  s7, s1, s1              # NOT rewritten
    mv   x28, x29
    add  x30, x28, x28           # x-names: the same register, the file's usual spelling is used
    or   s10, s8, zero           # a copy this pass does not recognise
    add  s11, s10, s10           # so this is not rewritten (missed chance)
.L_loop:                         # loop header -> new EBB
    mv   t0, t1
    add  t2, t0, t0              # becomes t1
    addi t1, t1, 1               # overwrites t1: the copy t0 == t1 dies
    add  t3, t0, t0              # NOT rewritten
    bnez t3, .L_loop
.L_done:
    mv   a1, s9
    add  t5, a1, a1              # becomes s9
    mv   a0, s9
    li   a7, 64
    ecall                        # a real syscall: it may overwrite a0 and a1
.L_after:
    add  t6, a0, a0              # NOT rewritten
    add  t4, a1, a1              # NOT rewritten
    li   a7, 93
    ecall

helper:
    li   t4, 9
    ret

# REWRITTEN (original -> replacement):
#   add  t2, t1, t1        -> add  t2, t0, t0
#   mv   t3, t1            -> mv   t3, t0
#   add  t4, t3, t2        -> add  t4, t0, t2
#   addi t5, t1, 0         -> addi t5, t0, 0
#   add  t6, zero, t5      -> add  t6, zero, t0
#   sw   t3, 0(t6)         -> sw   t0, 0(t0)
#   lw   a6, 4(t5)         -> lw   a6, 4(t0)
#   add  a2, t1, t3        -> add  a2, t1, t0
#   bne  s1, a4, .L_else   -> bne  s0, a0, .L_else
#   add  a7, a4, s1        -> add  a7, a0, s0
#   add  s2, s1, s1        -> add  s2, s0, s0
#   add  s5, s3, s3        -> add  s5, s4, s4
#   sub  a7, a4, s1        -> sub  a7, a0, s0
#   add  x30, x28, x28     -> add  x30, x29, x29   (spelled in the file's usual style)
#   add  t2, t0, t0        -> add  t2, t1, t1      (inside .L_loop)
#   add  t5, a1, a1        -> add  t5, s9, s9
