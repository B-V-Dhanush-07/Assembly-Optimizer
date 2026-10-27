Input assembly: tests/test_DOM/Assembly_DOM.s

========== DOMINANCE TEST ==========
Basic blocks: 24
Entry block:  B0
Reachable:    21 blocks

Block                              idom   dominators
B0 (main)                             -   B0 
B1 (.L_if_then)                      B0   B0 B1 
B2 (.L_if_else)                      B0   B0 B2 
B3 (.L_if_join)                      B0   B0 B3 
B4 (.L_loop_header)                  B3   B0 B3 B4 
B5 (.L_loop_body)                    B4   B0 B3 B4 B5 
B6 (.L_loop_work)                    B5   B0 B3 B4 B5 B6 
B7 (.L_loop_latch)                   B6   B0 B3 B4 B5 B6 B7 
B8 (.L_loop_break)                   B5   B0 B3 B4 B5 B8 
B9 (.L_loop_exit)                    B4   B0 B3 B4 B9 
B10 (.L_after_loop)                  B4   B0 B3 B4 B10 
B11 (.L_irr_entry)                  B10   B0 B3 B4 B10 B11 
B12 (.L_irr_a)                      B11   B0 B3 B4 B10 B11 B12 
B13 (.L_irr_a_out)                  B12   B0 B3 B4 B10 B11 B12 B13 
B14 (.L_irr_b)                      B11   B0 B3 B4 B10 B11 B14 
B15 (.L_irr_done)                   B11   B0 B3 B4 B10 B11 B15 
B16                                 B21   B0 B3 B4 B10 B11 B15 B16 B21 
B17                                 B21   B0 B3 B4 B10 B11 B15 B17 B21 
B18 (.L_dead_a)                       -   - (unreachable)
B19 (.L_dead_b)                       -   - (unreachable)
B20 (.L_dead_c)                       -   - (unreachable)
B21 (helper)                        B15   B0 B3 B4 B10 B11 B15 B21 
B22 (.L_helper_pos)                 B21   B0 B3 B4 B10 B11 B15 B21 B22 
B23 (.L_helper_zero)                B21   B0 B3 B4 B10 B11 B15 B21 B23 

Dominator tree:
  B0 (main)
    B1 (.L_if_then)
    B2 (.L_if_else)
    B3 (.L_if_join)
      B4 (.L_loop_header)
        B5 (.L_loop_body)
          B6 (.L_loop_work)
            B7 (.L_loop_latch)
          B8 (.L_loop_break)
        B9 (.L_loop_exit)
        B10 (.L_after_loop)
          B11 (.L_irr_entry)
            B12 (.L_irr_a)
              B13 (.L_irr_a_out)
            B14 (.L_irr_b)
            B15 (.L_irr_done)
              B21 (helper)
                B16
                B17
                B22 (.L_helper_pos)
                B23 (.L_helper_zero)

Edges to a dominating block (back edges):
  B7 -> B4
  B16 -> B21
Back edges: 2
DFS retreating edges whose target does NOT dominate the source (irreducible control flow): 1

Expected idom table checked for the default input.

All dominance checks passed.

====== DOMINANCE TEST COMPLETED ======
