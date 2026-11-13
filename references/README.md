# References and Learning Materials

The development of this project was guided by the following books and online resources. These materials were consulted to understand compiler optimization techniques, control-flow analysis, data-flow analysis, and RISC-V instruction behavior.

## Books

1. **Computer Architecture: A Quantitative Approach, Sixth Edition**  
   John L. Hennessy and David A. Patterson  
   Used as a reference for processor architecture, instruction execution, pipeline behavior, and instruction scheduling.

2. **Advanced Compiler Design and Implementation**  
   Steven S. Muchnick  
   Used as the primary reference for compiler optimization concepts, including:
   - Control-flow analysis and basic blocks
   - Dominators and natural loops
   - Data-flow analysis
   - Constant propagation and copy propagation
   - Common subexpression elimination
   - Dead-code elimination
   - Loop-invariant code motion
   - Instruction scheduling

## Online Resources

3. **Instruction Scheduling – Cornell University**  
   https://www.cs.cornell.edu/courses/cs6120/2019fa/blog/instruction-scheduling/  
   Consulted for understanding instruction scheduling and dependency constraints.

4. **Optimizing Compilers – Lecture 14, University of Cambridge**  
   https://www.cl.cam.ac.uk/teaching/1718/OptComp/slides/lecture14.pdf  
   Consulted for additional explanations of compiler optimization techniques.

## Additional Reference

5. **RISC-V Reference Card**  
   A quick reference for RISC-V instructions, registers, and instruction formats. It was used during the implementation and testing of the assembly parser and optimization passes.

## Repository Contents

This repository includes my own implementation roadmap and the RISC-V reference card used during development.

The books and online lecture materials listed above are acknowledged as learning and reference resources; their full copies are not included in this repository.
