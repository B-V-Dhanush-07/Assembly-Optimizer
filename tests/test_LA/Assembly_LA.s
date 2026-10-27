# Liveness analysis test input.   Expected results are in the table at the end.
#
# Covers:
#  - a loop (liveness must travel round the back edge)
#  - dead definitions (t2, t4, and t5 in the unreachable block)
#  - a diamond: a1 written on both arms, t3 killed on one arm and live across the other
#  - a resolved call (square): the callee's own USE of a0 reaches the caller,
#    the call itself does not read a0-a7
#  - the exit ecall: reads a0-a7; a0/a1/s1 stay live at the exit (callee-saved/return regs)
#  - x-register names (x28 == t3) and the zero register (never live)
#  - an unreachable block, which still gets USE/DEF/IN/OUT
.text
.globl main

main:                        # B0
    li   s1, 10              # s1 is callee-saved: live to the exit
    li   t0, 0
    li   t1, 5
    li   t2, 99              # dead: t2 is never read
    li   x28, 1              # x28 == t3
.L_loop:                     # B1
    add  t0, t0, t1
    addi t1, t1, -1
    bnez t1, .L_loop
    mv   a0, t0              # B2
    call square
    beq  a0, zero, .L_zero   # B3 (return site)
    li   a1, 7               # B4
    li   x28, 4              # kills the incoming t3
    j    .L_join
.L_zero:                     # B5
    li   a1, 8
.L_join:                     # B6
    add  a2, a1, x28         # reads t3
    li   t4, 1               # dead: t4 is never read
    add  a0, a0, zero        # zero is never live
    li   a7, 93
    ecall                    # exit: reads a0-a7

.L_dead:                     # B7 (unreachable)
    add  t5, t6, s2          # t5 is dead
    j    .L_join

square:                      # B8
    mul  a0, a0, a0
    ret

# Block   USE                      DEF               IN                                OUT
# B0      -                        s1 t0 t1 t2 t3    a3 a4 a5 a6                       a3-a6 s1 t0 t1 t3
# B1      t0 t1                    t0 t1             a3-a6 s1 t0 t1 t3                 a3-a6 s1 t0 t1 t3
# B2      t0                       a0 ra             a3-a6 s1 t0 t3                    a0 a3-a6 ra s1 t3
# B3      a0                       -                 a0 a3-a6 s1 t3                    a0 a3-a6 s1 t3
# B4      -                        a1 t3             a0 a3-a6 s1                       a0 a1 a3-a6 s1 t3
# B5      -                        a1                a0 a3-a6 s1 t3                    a0 a1 a3-a6 s1 t3
# B6      a0 a1 a3-a6 t3           a0 a2 a7 t4       a0 a1 a3-a6 s1 t3                 a0 a1 s1
# B7      s2 t6                    t5                a0 a1 a3-a6 s1 s2 t3 t6           a0 a1 a3-a6 s1 t3
# B8      a0 ra                    a0                a0 a3-a6 ra s1 t3                 a0 a3-a6 s1 t3
# (a3-a6 are read by the exit ecall and never written, so they are live all the way up to main's entry.)
