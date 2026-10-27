Input assembly: tests/test_UCR/Assembly_UCR.s

========== UNREACHABLE CODE REMOVAL TEST ==========
Basic blocks:        21
Entry block:         B5
Reachable blocks:    11
Unreachable blocks:  B1 B2 B3 B4 B11 B13 B16 B17 B18 B20 

---------- after the pass ----------
Removed blocks:      B1 B2 B3 B4 B11 B13 B16 B17 B18 B20 
Remaining blocks:    11

---------- written program ----------
Output file:         /tmp/ucr_test_output.s
Instructions:        19 (expected 19)
Basic blocks:        11
Unreachable blocks left in the output: 0

Expected removal list checked for the default input.

All unreachable-code-removal checks passed.

====== UNREACHABLE CODE REMOVAL TEST COMPLETED ======

--- what the pass printed ---
========== Unreachable Block ==========
Block ID: 1

Labels:
Label                     : LineNumber-42      Line - ".L_dead_fn_before_main:"

Instructions:
PseudoInstruction         : LineNumber-43      Line - "beqz    a0, .L_dead_fn_zero"

Predecessors:

Successors:
  Block 3
  Block 2

=======================================

========== Unreachable Block ==========
Block ID: 2

Labels:

Instructions:
ITypeInstruction          : LineNumber-44      Line - "addi    a0, a0, 100"
PseudoInstruction         : LineNumber-45      Line - "j       .L_dead_fn_end"

Predecessors:

Successors:
  Block 4

=======================================

========== Unreachable Block ==========
Block ID: 3

Labels:
Label                     : LineNumber-47      Line - ".L_dead_fn_zero:"

Instructions:
PseudoInstruction         : LineNumber-48      Line - "li      a0, 0"

Predecessors:

Successors:
  Block 4

=======================================

========== Unreachable Block ==========
Block ID: 4

Labels:
Label                     : LineNumber-50      Line - ".L_dead_fn_end:"

Instructions:
PseudoInstruction         : LineNumber-51      Line - "ret"

Predecessors:

Successors:

=======================================

========== Unreachable Block ==========
Block ID: 11

Labels:
Label                     : LineNumber-74      Line - ".L_dead_after_jump:"

Instructions:
PseudoInstruction         : LineNumber-75      Line - "li      t2, 2"
PseudoInstruction         : LineNumber-76      Line - "j       .L_loop_exit"

Predecessors:

Successors:
  Block 12

=======================================

========== Unreachable Block ==========
Block ID: 13

Labels:
Label                     : LineNumber-82      Line - ".L_skipped_by_jr:"

Instructions:
PseudoInstruction         : LineNumber-83      Line - "li      t5, 5"

Predecessors:

Successors:
  Block 14

=======================================

========== Unreachable Block ==========
Block ID: 16

Labels:
Label                     : LineNumber-91      Line - ".L_dead_after_exit:"

Instructions:
PseudoInstruction         : LineNumber-92      Line - "li      t3, 3"

Predecessors:

Successors:
  Block 17

=======================================

========== Unreachable Block ==========
Block ID: 17

Labels:
Label                     : LineNumber-94      Line - ".L_dead_cycle_a:"

Instructions:
ITypeInstruction          : LineNumber-95      Line - "addi    t3, t3, 1"
PseudoInstruction         : LineNumber-96      Line - "j       .L_dead_cycle_b"

Predecessors:
  Block 18

Successors:
  Block 18

=======================================

========== Unreachable Block ==========
Block ID: 18

Labels:
Label                     : LineNumber-98      Line - ".L_dead_cycle_b:"

Instructions:
PseudoInstruction         : LineNumber-99      Line - "j       .L_dead_cycle_a"

Predecessors:

Successors:

=======================================

========== Unreachable Block ==========
Block ID: 20

Labels:

Instructions:
PseudoInstruction         : LineNumber-105     Line - "li      a0, -1                      "
PseudoInstruction         : LineNumber-106     Line - "ret"

Predecessors:

Successors:

=======================================
