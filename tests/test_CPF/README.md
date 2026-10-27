Input assembly: tests/test_CPF/Assembly_CPF.s

========== CONSTANT PROPAGATION / FOLDING TEST ==========
Basic blocks: 8   EBBs: 3
  EBB 0: leader B0 (main), blocks B0 B1 B2 B3 B7
  EBB 1: leader B4 (.L_join), blocks B4
  EBB 2: leader B5 (.L_loop), blocks B5 B6

Changed instructions:
  B0: add  t2, t0, t1   ->   li t2, 30
  B0: addi t3, t2, -5   ->   li t3, 25
  B0: slli t4, t3, 2   ->   li t4, 100
  B0: sub  t5, t0, t1   ->   li t5, -10
  B0: srai t6, t5, 1   ->   li t6, -5
  B0: lui  a0, 0x80000   ->   li a0, -2147483648
  B0: addiw a1, a0, -1   ->   li a1, 2147483647
  B0: slt  a2, t5, t0   ->   li a2, 1
  B0: sltu a3, t5, t0   ->   li a3, 0
  B0: addi a7, a6, 1   ->   li a7, -9223372036854775808
  B0: sll  s11, s9, s10   ->   li s11, 2
  B0: lui  s2, 0x12345   ->   li s2, 305418240
  B0: addi s2, s2, 0x678   ->   li s2, 305419896
  B0: add  s3, zero, zero   ->   li s3, 0
  B1: addi t2, t2, 1   ->   li t2, 31
  B2: add  s4, s7, s7   ->   li s4, 10
  B3: add  t3, t2, t2   ->   li t3, 198
  B4: add  t1, t0, t0   ->   li t1, 2
  B7: addi s7, s7, 1   ->   li s7, 5
WARNING: B0 (main): `mv   a4, t0` could be folded to `li a4, 10` (needs mv/mul/neg/not to be evaluated)
WARNING: B0 (main): `add  a5, a4, t1` could be folded to `li a5, 30` (needs mv/mul/neg/not to be evaluated)
WARNING: B1: `mul  s5, t2, t0` could be folded to `li s5, 310` (needs mv/mul/neg/not to be evaluated)

Execution paths compared before/after: 8
Expected fold table checked for the default input.

All constant-propagation checks passed (3 warning(s)).

====== CONSTANT PROPAGATION / FOLDING TEST COMPLETED ======
