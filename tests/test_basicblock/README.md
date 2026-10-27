Parsing file: tests/test_basicblock/Assembly_BasicBlock.s

========================================
       BASIC BLOCK BUILDER TEST
========================================
Total basic blocks: 10

----------------------------------------
Basic Block ID: B0
Instructions:
PseudoInstruction         : LineNumber-13      Line - "li      t0, 10"
PseudoInstruction         : LineNumber-14      Line - "li      t1, 0"
RTypeInstruction          : LineNumber-15      Line - "add     t2, t0, t1"
BTypeInstruction          : LineNumber-20      Line - "beq     t2, zero, else_block"
----------------------------------------
Basic Block ID: B1
Instructions:
ITypeInstruction          : LineNumber-24      Line - "addi    t1, t1, 1"
PseudoInstruction         : LineNumber-25      Line - "j       join_block"
----------------------------------------
Basic Block ID: B2
Instructions:
ITypeInstruction          : LineNumber-29      Line - "addi    t1, t1, 2"
----------------------------------------
Basic Block ID: B3
Instructions:
RTypeInstruction          : LineNumber-33      Line - "add     t3, t1, t2"
----------------------------------------
Basic Block ID: B4
Instructions:
ITypeInstruction          : LineNumber-39      Line - "addi    t0, t0, -1"
BTypeInstruction          : LineNumber-40      Line - "bne     t0, zero, loop_header"
----------------------------------------
Basic Block ID: B5
Instructions:
BTypeInstruction          : LineNumber-45      Line - "beq     t1, zero, path_a"
----------------------------------------
Basic Block ID: B6
Instructions:
ITypeInstruction          : LineNumber-48      Line - "addi    t4, t4, 1"
PseudoInstruction         : LineNumber-49      Line - "j       final_block"
----------------------------------------
Basic Block ID: B7
Instructions:
ITypeInstruction          : LineNumber-52      Line - "addi    t4, t4, 2"
----------------------------------------
Basic Block ID: B8
Instructions:
RTypeInstruction          : LineNumber-55      Line - "add     a0, t3, t4"
PseudoInstruction         : LineNumber-56      Line - "ret"
----------------------------------------
Basic Block ID: B9
Instructions:
PseudoInstruction         : LineNumber-64      Line - "li      s0, 123"
ITypeInstruction          : LineNumber-65      Line - "addi    s0, s0, 1"
PseudoInstruction         : LineNumber-66      Line - "ret"

========================================
  BASIC BLOCK BUILDER TEST COMPLETED
========================================
