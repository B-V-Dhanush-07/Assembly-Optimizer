Input assembly: tests/test_DFS/Assembly_DFS.s

========== DFS TEST ==========
Basic blocks: 17
Entry block:  B0
Reachable:    14 blocks

---------- runOverCFG ----------
Preorder         : B0 B10 B4 B5 B11 B16 B12 B6 B7 B9 B8 B1 B3 B2 B13 B14 B15 
Postorder        : B12 B16 B11 B9 B8 B7 B6 B5 B4 B10 B3 B2 B1 B0 B13 B15 B14 
Reverse postorder: B0 B1 B2 B3 B10 B4 B5 B6 B7 B8 B9 B11 B16 B12 B14 B15 B13 

Block                              pre  post  reachable
B0 (main)                            0    13  yes
B1 (.L_a)                           11    12  yes
B2 (.L_b)                           13    11  yes
B3 (.L_c)                           12    10  yes
B4 (.L_join)                         2     8  yes
B5 (.L_outer_header)                 3     7  yes
B6 (.L_inner_init)                   7     6  yes
B7 (.L_inner_header)                 8     5  yes
B8 (.L_inner_body)                  10     4  yes
B9 (.L_outer_latch)                  9     3  yes
B10 (.L_skip)                        1     9  yes
B11 (.L_done)                        4     2  yes
B12                                  6     0  yes
B13 (.L_dead1)                      14    14  NO
B14 (.L_dead2)                      15    16  NO
B15 (.L_dead3)                      16    15  NO
B16 (helper)                         5     1  yes

Edges:
  B0 -> B10   tree/forward
  B0 -> B1   tree/forward
  B1 -> B3   tree/forward
  B1 -> B2   tree/forward
  B2 -> B4   cross
  B3 -> B4   cross
  B4 -> B5   tree/forward
  B5 -> B11   tree/forward
  B5 -> B6   tree/forward
  B6 -> B7   tree/forward
  B7 -> B9   tree/forward
  B7 -> B8   tree/forward
  B8 -> B7   back
  B9 -> B5   back
  B10 -> B4   tree/forward
  B11 -> B16   tree/forward
  B13 -> B11   cross
  B14 -> B15   tree/forward
  B15 -> B14   back
  B16 -> B12   tree/forward

------- runReachability --------
Preorder         : B0 B10 B4 B5 B11 B16 B12 B6 B7 B9 B8 B1 B3 B2 
Postorder        : B12 B16 B11 B9 B8 B7 B6 B5 B4 B10 B3 B2 B1 B0 
Reverse postorder: B0 B1 B2 B3 B10 B4 B5 B6 B7 B8 B9 B11 B16 B12 

---------- runOverEBB ----------
EBB 0 (leader B0 (main))
  Preorder         : B0 B10 B1 B3 B2 
  Postorder        : B10 B3 B2 B1 B0 
  Reverse postorder: B0 B1 B2 B3 B10 
EBB 1 (leader B4 (.L_join))
  Preorder         : B4 
  Postorder        : B4 
  Reverse postorder: B4 
EBB 2 (leader B5 (.L_outer_header))
  Preorder         : B5 B6 
  Postorder        : B6 B5 
  Reverse postorder: B5 B6 
EBB 3 (leader B7 (.L_inner_header))
  Preorder         : B7 B9 B8 
  Postorder        : B9 B8 B7 
  Reverse postorder: B7 B8 B9 
EBB 4 (leader B11 (.L_done))
  Preorder         : B11 B16 B12 
  Postorder        : B12 B16 B11 
  Reverse postorder: B11 B16 B12 
EBB 5 (leader B13 (.L_dead1))
  Preorder         : B13 
  Postorder        : B13 
  Reverse postorder: B13 
EBB 6 (leader B14 (.L_dead2))
  Preorder         : B14 B15 
  Postorder        : B15 B14 
  Reverse postorder: B14 B15 

All DFS checks passed.

====== DFS TEST COMPLETED ======
