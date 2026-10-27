Input assembly: tests/test_EBB/Assembly_EBB.s

========== EBB TEST ==========
Basic blocks: 18
Leaders:      B0 B5 B6 B10 B15 B17 
EBBs:         6

------------------------------
EBB 0  leader = B0 (main)
Blocks:
  B0 (main)  [leader]
  B1 (.L_else)  (pred: B0)
  B2 (.L_else_nonzero)  (pred: B1)
  B3 (.L_else_zero)  (pred: B1)
  B4 (.L_then)  (pred: B0)
Instructions:
PseudoInstruction         : LineNumber-43      Line - "li      a0, 5"
PseudoInstruction         : LineNumber-44      Line - "li      a1, 3"
BTypeInstruction          : LineNumber-45      Line - "blt     a0, a1, .L_then             "
ITypeInstruction          : LineNumber-48      Line - "addi    a2, a0, 1"
PseudoInstruction         : LineNumber-49      Line - "beqz    a2, .L_else_zero            "
ITypeInstruction          : LineNumber-52      Line - "addi    a2, a2, 2"
PseudoInstruction         : LineNumber-53      Line - "j       .L_merge"
PseudoInstruction         : LineNumber-56      Line - "li      a2, 0"
PseudoInstruction         : LineNumber-57      Line - "j       .L_merge"
PseudoInstruction         : LineNumber-60      Line - "li      a2, 9"

------------------------------
EBB 1  leader = B5 (.L_merge)
Blocks:
  B5 (.L_merge)  [leader]
Instructions:
PseudoInstruction         : LineNumber-63      Line - "li      t0, 0"

------------------------------
EBB 2  leader = B6 (.L_loop_header)
Blocks:
  B6 (.L_loop_header)  [leader]
  B7 (.L_loop_body)  (pred: B6)
  B8 (.L_odd)  (pred: B7)
  B9 (.L_even)  (pred: B7)
  B11 (.L_loop_exit)  (pred: B6)
  B12  (pred: B16)
  B16 (single_fn)  (pred: B11)
Instructions:
BTypeInstruction          : LineNumber-66      Line - "bge     t0, a2, .L_loop_exit"
ITypeInstruction          : LineNumber-69      Line - "andi    t1, t0, 1"
PseudoInstruction         : LineNumber-70      Line - "beqz    t1, .L_even"
ITypeInstruction          : LineNumber-73      Line - "addi    a3, a3, 1"
PseudoInstruction         : LineNumber-74      Line - "j       .L_latch"
ITypeInstruction          : LineNumber-77      Line - "addi    a4, a4, 1"
PseudoInstruction         : LineNumber-84      Line - "call    single_fn                   "
PseudoInstruction         : LineNumber-86      Line - "mv      s0, a0                      "
PseudoInstruction         : LineNumber-87      Line - "call    shared_fn                   "
ITypeInstruction          : LineNumber-105     Line - "addi    a0, a0, 1"
PseudoInstruction         : LineNumber-106     Line - "ret"

------------------------------
EBB 3  leader = B10 (.L_latch)
Blocks:
  B10 (.L_latch)  [leader]
Instructions:
ITypeInstruction          : LineNumber-80      Line - "addi    t0, t0, 1"
PseudoInstruction         : LineNumber-81      Line - "j       .L_loop_header              "

------------------------------
EBB 4  leader = B15 (.L_dead)
Blocks:
  B15 (.L_dead)  [leader]
Instructions:
PseudoInstruction         : LineNumber-97      Line - "li      a0, -1"
PseudoInstruction         : LineNumber-98      Line - "li      a7, 93"
ITypeInstruction          : LineNumber-99      Line - "ecall"

------------------------------
EBB 5  leader = B17 (shared_fn)
Blocks:
  B13  (pred: B17)
  B14  (pred: B17)
  B17 (shared_fn)  [leader]
Instructions:
PseudoInstruction         : LineNumber-89      Line - "mv      s1, a0                      "
PseudoInstruction         : LineNumber-90      Line - "call    shared_fn                   "
PseudoInstruction         : LineNumber-92      Line - "mv      s2, a0                      "
PseudoInstruction         : LineNumber-93      Line - "li      a7, 93"
ITypeInstruction          : LineNumber-94      Line - "ecall                               "
ITypeInstruction          : LineNumber-112     Line - "slli    a0, a0, 1"
PseudoInstruction         : LineNumber-113     Line - "ret"

Partition check: every block is in exactly one EBB.

====== EBB TEST COMPLETED ======
