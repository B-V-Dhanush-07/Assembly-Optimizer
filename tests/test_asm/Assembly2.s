section .text
.global main

# -----------------------------------------------------------------------------
# Inner Function: g(x) = x * 2
# Input:  a0 = x
# Return: a0 = x * 2
# -----------------------------------------------------------------------------
g_function:
    slli a0, a0, 1      # Shift left logical by 1 (equivalent to x * 2)
    ret                 # Return to caller

# -----------------------------------------------------------------------------
# Outer Function: f(x) = x + 5
# Input:  a0 = x
# Return: a0 = x + 5
# -----------------------------------------------------------------------------
f_function:
    addi a0, a0, 5      # a0 = a0 + 5
    ret                 # Return to caller

# -----------------------------------------------------------------------------
# Composite Function: composite(x) -> f(g(x))
# Input:  a0 = x
# Return: a0 = f(g(x))
# -----------------------------------------------------------------------------
composite_function:
    # Prologue: Allocate stack space and save the return address (ra)
    addi sp, sp, -16    # Move stack pointer down 16 bytes (must be 16-byte aligned)
    sd   ra, 8(sp)      # Save return address to the stack (using 64-bit 'sd')

    # Step 1: Call g(x). Input a0 already holds 'x'
    jal  ra, g_function # Call g_function. Result g(x) is now in a0

    # Step 2: Call f(x). The input needed for f(x) is already in a0
    jal  ra, f_function # Call f_function. Final result f(g(x)) is now in a0

    # Epilogue: Restore return address and clean up stack
    ld   ra, 8(sp)      # Restore original return address
    addi sp, sp, 16     # Restore stack pointer
    ret                 # Return to main

# -----------------------------------------------------------------------------
# Main Entry Point
# -----------------------------------------------------------------------------
main:
    # Prologue
    addi sp, sp, -16
    sd   ra, 8(sp)

    # Test with x = 10
    li   a0, 10         # Load immediate value 10 into a0
    jal  ra, composite_function # Call composite_function. a0 will hold 25

    # Epilogue
    ld   ra, 8(sp)
    addi sp, sp, 16
    ret                 # Exit program (a0 holds 25 as exit status)