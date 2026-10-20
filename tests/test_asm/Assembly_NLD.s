.text
.globl main

# =========================================================================
# TEST CASE 1: Simple Loop
# -------------------------------------------------------------------------
# Expected Analysis Results:
#   Back Edges:
#     - Source: .L_simple_latch  ->  Header: .L_simple_header
#   Natural Loops:
#     - Header: .L_simple_header
#     - Blocks: {.L_simple_header, .L_simple_latch}
# =========================================================================
test_simple_loop:
    li      t0, 0
    li      t1, 10

.L_simple_header:
    bge     t0, t1, .L_simple_exit

.L_simple_latch:
    addi    t0, t0, 1
    j       .L_simple_header        # Back Edge: .L_simple_latch -> .L_simple_header

.L_simple_exit:
    ret


# =========================================================================
# TEST CASE 2: Nested Loops (Inner + Outer)
# -------------------------------------------------------------------------
# Expected Analysis Results:
#   Back Edges:
#     1. Source: .L_inner_latch  ->  Header: .L_inner_header
#     2. Source: .L_outer_latch  ->  Header: .L_outer_header
#   Natural Loops:
#     - Loop 1 (Inner):
#         * Header: .L_inner_header
#         * Blocks: {.L_inner_header, .L_inner_latch}
#     - Loop 2 (Outer):
#         * Header: .L_outer_header
#         * Blocks: {.L_outer_header, .L_inner_header, .L_inner_latch, 
#                    .L_inner_exit, .L_outer_latch}
# =========================================================================
test_nested_loops:
    li      t0, 0
    li      t1, 5

.L_outer_header:
    bge     t0, t1, .L_nested_exit
    li      t2, 0

.L_inner_header:
    bge     t2, t1, .L_inner_exit

.L_inner_latch:
    addi    t2, t2, 1
    j       .L_inner_header         # Back Edge 1: .L_inner_latch -> .L_inner_header

.L_inner_exit:
    nop

.L_outer_latch:
    addi    t0, t0, 1
    j       .L_outer_header         # Back Edge 2: .L_outer_latch -> .L_outer_header

.L_nested_exit:
    ret


# =========================================================================
# TEST CASE 3: Single Loop with Multiple Back Edges
# -------------------------------------------------------------------------
# Expected Analysis Results:
#   Back Edges:
#     1. Source: .L_multi_latch1 ->  Header: .L_multi_header
#     2. Source: .L_multi_latch2 ->  Header: .L_multi_header
#   Natural Loops:
#     - Single Natural Loop merged from both back edges sharing the same header:
#         * Header: .L_multi_header
#         * Blocks: {.L_multi_header, .L_multi_body, .L_multi_latch1, .L_multi_latch2}
#         * BackEdges: { (.L_multi_latch1 -> .L_multi_header), 
#                        (.L_multi_latch2 -> .L_multi_header) }
# =========================================================================
test_multi_backedge_loop:
    li      t0, 0

.L_multi_header:
    bge     t0, a0, .L_multi_exit

.L_multi_body:
    andi    t1, t0, 1
    beqz    t1, .L_multi_latch2

.L_multi_latch1:
    addi    t0, t0, 3
    j       .L_multi_header         # Back Edge 1: .L_multi_latch1 -> .L_multi_header

.L_multi_latch2:
    addi    t0, t0, 2
    j       .L_multi_header         # Back Edge 2: .L_multi_latch2 -> .L_multi_header

.L_multi_exit:
    ret


# =========================================================================
# TEST CASE 4: Diamond Control Flow (No Loops / Negative Control)
# -------------------------------------------------------------------------
# Expected Analysis Results:
#   Back Edges: None
#   Natural Loops: None
# =========================================================================
test_diamond_no_loop:
    beqz    a0, .L_then

.L_else:
    li      a0, 10
    j       .L_merge

.L_then:
    li      a0, 20

.L_merge:
    ret


# =========================================================================
# Driver Entry
# =========================================================================
main:
    call    test_simple_loop
    call    test_nested_loops
    li      a0, 10
    call    test_multi_backedge_loop
    call    test_diamond_no_loop
    li      a0, 0
    ret