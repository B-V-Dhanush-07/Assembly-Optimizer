# Contributing

Thanks for your interest in improving the RISC-V Assembly Optimizer (`asmopt`).
The project is developed by B.V. Dhanush and V Madhu Srujan Sarvajith, and contributions are welcome.

## Getting started

1. Fork the repository and create a branch: `git checkout -b feature/my-change`
2. Build the command-line tool from the project root: `make` (the GUI needs Qt: `make gui`).
3. Try your change on a real program, for example:
   `./dist/asmopt-cli examples/input/input1.s out.s all`
4. Build and run the tests for the pass you changed (see below).

## Tests

- Every pass has its own test folder, `tests/test_<PASS>/`, containing a driver `test_<PASS>.cpp` and an assembly input `Assembly_<PASS>.s`.
- `make tests` builds all the test drivers into `build/tests/`. It only builds them; run a driver from the project root so that its default input path is found.
- `make sched-test` builds and runs the scheduling test (both latency models).
- A test prints only the main changes and ends with an "All ... checks passed." line. A failing check prints `FAILED: ...` and the driver exits with code 1.
- When you add a pass or fix a bug, add a case for it to the matching `Assembly_<PASS>.s` and update the driver if needed. Missed optimizations are not failures; a change in the meaning of the code is.
- To check that the whole pipeline keeps a program's behaviour, run the optimizer with `--verify` or `--verify-each` (needs `kites-cli`, see `docs/KITES_CLI.md`).

## Guidelines

- Follow the existing C++ style and file naming in `src/` (the code builds with C++20).
- Keep each pass in its own `.h/.cpp` pair and register new passes in `src/PassManager.cpp` and `main.cpp`.
- Keep commits small, with clear messages that say what changed and why.
- Do not commit build output (`build/`, `dist/`, `*.o`, `*.zip`, `*.AppImage`) or anything from `private/`.
- Update `README.md` when you add a pass, an option or a file.

## Reporting bugs

Open an issue with:

- the input `.s` file (or the smallest part that shows the problem),
- the exact command you ran,
- the expected and the actual output.

## Pull requests

Describe what changed and why, list the tests you ran, and confirm they pass.

## License

By contributing you agree that your contributions are licensed under the MIT License (see [LICENSE](LICENSE)).
