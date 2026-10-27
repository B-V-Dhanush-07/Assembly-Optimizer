Input assembly: tests/test_LA/Assembly_LA.s

========== LIVENESS TEST ==========
Basic blocks: 9   reachable: 8

B0 (main)
  USE {}
  DEF { s1, t0, t1, t2, t3 }
  IN  { a3, a4, a5, a6 }
  OUT { a3, a4, a5, a6, s1, t0, t1, t3 }

B1 (.L_loop)
  USE { t0, t1 }
  DEF { t0, t1 }
  IN  { a3, a4, a5, a6, s1, t0, t1, t3 }
  OUT { a3, a4, a5, a6, s1, t0, t1, t3 }

B2
  USE { t0 }
  DEF { a0, ra }
  IN  { a3, a4, a5, a6, s1, t0, t3 }
  OUT { a0, a3, a4, a5, a6, ra, s1, t3 }

B3
  USE { a0 }
  DEF {}
  IN  { a0, a3, a4, a5, a6, s1, t3 }
  OUT { a0, a3, a4, a5, a6, s1, t3 }

B4
  USE {}
  DEF { a1, t3 }
  IN  { a0, a3, a4, a5, a6, s1 }
  OUT { a0, a1, a3, a4, a5, a6, s1, t3 }

B5 (.L_zero)
  USE {}
  DEF { a1 }
  IN  { a0, a3, a4, a5, a6, s1, t3 }
  OUT { a0, a1, a3, a4, a5, a6, s1, t3 }

B6 (.L_join)
  USE { a0, a1, a3, a4, a5, a6, t3 }
  DEF { a0, a2, a7, t4 }
  IN  { a0, a1, a3, a4, a5, a6, s1, t3 }
  OUT { a0, a1, s1 }

B7 (.L_dead)   (unreachable)
  USE { s2, t6 }
  DEF { t5 }
  IN  { a0, a1, a3, a4, a5, a6, s1, s2, t3, t6 }
  OUT { a0, a1, a3, a4, a5, a6, s1, t3 }

B8 (square)
  USE { a0, ra }
  DEF { a0 }
  IN  { a0, a3, a4, a5, a6, ra, s1, t3 }
  OUT { a0, a3, a4, a5, a6, s1, t3 }

Dead definitions:
  B0: li   t2, 99
  B6: li   t4, 1
  B7: add  t5, t6, s2

Hand-derived table checked for the default input.

All liveness checks passed.

====== LIVENESS TEST COMPLETED ======
