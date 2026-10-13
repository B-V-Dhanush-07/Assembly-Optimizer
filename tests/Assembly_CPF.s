.text
.globl _start

_start:
    # ==========================================
    # TEST 1: Entry block - constant propagation
    # ==========================================
    li x5, 10
    li x6, 5
    add x7, x5, x6       # Expected: li x7, 15
    addi x8, x7, 5       # Expected: li x8, 20

    # Conditional branch: creates multiple CFG paths
    beq x8, x0, path_b

path_a:
    # ==========================================
    # TEST 2: First branch path
    # ==========================================
    li x9, 100
    add x10, x9, x5      # Expected: li x10, 110
    j join_block

path_b:
    # ==========================================
    # TEST 3: Second branch path
    # ==========================================
    li x9, 200
    add x11, x9, x6      # Expected: li x11, 205

join_block:
    # ==========================================
    # TEST 4: Join point
    # ==========================================
    li x12, 7
    add x13, x12, x5     # Expected: li x13, 17

    # Start a loop
    li x14, 3

loop:
    addi x14, x14, -1
    bne x14, x0, loop

after_loop:
    # ==========================================
    # TEST 5: Memory load - unknown value
    # ==========================================
    la x19, input_value
    lw x20, 0(x19)
    add x21, x20, x5     # Must NOT fold to a fixed number

    # ==========================================
    # TEST 6: Function call
    # ==========================================
    call helper_function

    # End program
    j program_end

helper_function:
    # ==========================================
    # TEST 7: Separate function
    # ==========================================
    li x22, 40
    li x23, 2
    add x24, x22, x23    # Expected: li x24, 42
    ret

program_end:
    # Infinite loop avoids falling into data
    j program_end

.data
input_value:
    .word 42
