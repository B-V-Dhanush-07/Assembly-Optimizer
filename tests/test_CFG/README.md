Input assembly: tests/test_CFG/Assembly_CFG.s

========== CFG TEST ==========
Basic blocks: 8
Entry block:  B0

------------------------------
Block B0
Labels: main 
Instructions:
PseudoInstruction         : LineNumber-8       Line - "li      t0, 3           "
PseudoInstruction         : LineNumber-9       Line - "li      t1, 0           "
Predecessors: -
Successors:   B1 

------------------------------
Block B1
Labels: loop_header 
Instructions:
BTypeInstruction          : LineNumber-12      Line - "beq     t0, zero, done  "
Predecessors: B0 B5 
Successors:   B6 B2 

------------------------------
Block B2
Labels: -
Instructions:
ITypeInstruction          : LineNumber-14      Line - "andi    t2, t0, 1"
BTypeInstruction          : LineNumber-15      Line - "beq     t2, zero, even_path"
Predecessors: B1 
Successors:   B4 B3 

------------------------------
Block B3
Labels: odd_path 
Instructions:
ITypeInstruction          : LineNumber-18      Line - "addi    t1, t1, 1"
PseudoInstruction         : LineNumber-19      Line - "j       loop_continue"
Predecessors: B2 
Successors:   B5 

------------------------------
Block B4
Labels: even_path 
Instructions:
ITypeInstruction          : LineNumber-22      Line - "addi    t1, t1, 2"
Predecessors: B2 
Successors:   B5 

------------------------------
Block B5
Labels: loop_continue 
Instructions:
ITypeInstruction          : LineNumber-25      Line - "addi    t0, t0, -1"
PseudoInstruction         : LineNumber-26      Line - "j       loop_header     "
Predecessors: B3 B4 
Successors:   B1 

------------------------------
Block B6
Labels: done 
Instructions:
PseudoInstruction         : LineNumber-29      Line - "mv      a0, t1"
PseudoInstruction         : LineNumber-30      Line - "ret"
Predecessors: B1 
Successors:   -

------------------------------
Block B7
Labels: unreachable_block 
Instructions:
PseudoInstruction         : LineNumber-34      Line - "li      s0, 123"
ITypeInstruction          : LineNumber-35      Line - "addi    s0, s0, 1"
PseudoInstruction         : LineNumber-36      Line - "ret"
Predecessors: -
Successors:   -

------------------------------
Total edges: 8
Unreachable blocks: B7 

====== CFG TEST COMPLETED ======
