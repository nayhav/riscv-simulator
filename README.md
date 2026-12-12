# RISC-V simulator and debugger

`riscsim` is an instruction-by-instruction simulator for a 37-instruction subset of RV32I. Its C++20 core powers both the native CLI debugger and the browser debugger, which runs WebAssembly in a Web Worker.

## Try the browser debugger

**[Open the live demo](https://nayhav.github.io/riscv-simulator/)**

Step through a built-in sample, set breakpoints, and inspect registers, disassembly, and memory directly in your browser. You can also load your own `.hex` or `.bin` instruction image or paste hex words. Program input stays in the browser.

The debugger starts with **Sum loop**. Select **Step** to see `x1` change and the PC advance to `0x80000004`. Select **Run** to reach `EBREAK`. At the halt, `x10` shows `0x00000037` (55). Select **Data** to see `37 00 00 00` at `0x80004000`.

Use **Byte lanes** to compare signed and unsigned loads or **Call and return** to follow a subroutine. You can pause and resume execution and download each sample as a `.hex` file. [Sample walkthrough](docs/browser.md#walk-through-a-program) · [Sample source and expected results](samples/README.md)

### Build a local browser preview

To preview on Linux or WSL, activate Emscripten SDK 4.0.21 and have CMake 3.25+, Ninja, and Python 3 available. Run this from the repository root and open `http://127.0.0.1:8000/`. [Windows and Linux SDK setup, input formats, and browser tests](docs/browser.md)

```sh
emcmake cmake --preset wasm -G Ninja
cmake --build --preset wasm
python3 -m http.server --bind 127.0.0.1 --directory build/wasm/site 8000
```

## Build and test the native CLI

Use a C++20 compiler and standard library, CMake 3.25+, and Ninja. On Windows, run the build from an x64 Visual Studio 2022 Developer Command Prompt. On Ubuntu 24.04, install `build-essential`, `cmake`, and `ninja-build`. Run the commands from the repository root.

```sh
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug --output-on-failure
```

The native debugger accepts `.hex` and `.bin` images. Start it with the sample below and enter `help` for the command list, or try `step`, `run`, `regs x10`, and `mem 0x80004000 8`. Use `--batch` to feed the same commands from standard input for scripted runs. For an optimized build, substitute `native-release` in the commands and executable paths. [Native debugger commands and exit codes](docs/debugger.md)

### Windows

```powershell
.\build\native-debug\riscsim.exe samples\sum_loop.hex
```

### Linux

```sh
./build/native-debug/riscsim samples/sum_loop.hex
```

## Supported instructions

| Group | Instructions |
| --- | --- |
| Register arithmetic and logic | `ADD`, `SUB`, `SLL`, `SLT`, `SLTU`, `XOR`, `SRL`, `SRA`, `OR`, `AND` |
| Immediate arithmetic and logic | `ADDI`, `SLTI`, `SLTIU`, `XORI`, `ORI`, `ANDI`, `SLLI`, `SRLI`, `SRAI` |
| Upper immediate | `LUI`, `AUIPC` |
| Loads | `LB`, `LH`, `LW`, `LBU`, `LHU` |
| Stores | `SB`, `SH`, `SW` |
| Conditional branches | `BEQ`, `BNE`, `BLT`, `BGE`, `BLTU`, `BGEU` |
| Jumps | `JAL`, `JALR` |

The simulator also recognizes the exact `EBREAK` encoding (`0x00100073`) as a halt. The PC stays on that word and the instruction does not retire. Unsupported encodings such as `ECALL`, `FENCE`, CSR operations, and compressed instructions fault on fetch. Programs start at `0x80000000` with zeroed registers and RAM. The model covers a single hart's architectural state. Cycle timing, pipelines, devices, and privileged execution are outside its scope. [Encodings, program formats, memory map, and stop behavior](docs/core.md)

## Verification against Spike

The Linux workflow builds the Spike RISC-V reference simulator at pinned version v1.1.0 with a GCC 13 compatibility patch. A fixed fixture first checks Spike against expected values. The differential suite compares the native simulator with Spike at entry and after each retired instruction. The last checkpoint is on the `EBREAK` word, before either engine executes it. Across four directed cases and four fixed-seed cases, the harness compares 410 checkpoints covering the PC, all 32 registers, and selected RAM windows. The directed cases exercise all 37 supported instructions and both outcomes of each conditional branch.

This comparison is limited to those cases and observed state. Trap behavior, instruction timing, and full RV32I conformance are outside its scope. Native CTest separately checks simulator-specific faults and stops. Playwright checks browser/CLI sample parity and debugger behavior on the staged site under a repository subpath. [Linux and CI setup](docs/linux-verification.md) · [Differential cases, coverage, and replay](tests/differential/README.md)

[Implementation plan](IMPLEMENTATION_PLAN.md) · [GitHub Pages deployment](docs/deployment.md)
