Input assembly: tests/test_DCE/Assembly_DCE.s

========== DEAD CODE ELIMINATION TEST ==========
Basic blocks: 6

Removed instructions:
  B0: li   t0, 5
  B0: addi t1, t0, 1
  B0: slli t2, t1, 2
  B0: li   t3, 1
  B1: li   t1, 3
  B3: mul  t6, t0, t0
  B5: li   t0, 1

Instructions: 22 -> 15
Instructions in the written file: 15
Expected removal list checked for the default input.

All dead-code-elimination checks passed.

====== DEAD CODE ELIMINATION TEST COMPLETED ======
