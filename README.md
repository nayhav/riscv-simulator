# RISC-V simulator and debugger

`riscsim` is an instruction-by-instruction simulator for a 37-instruction subset of RV32I. A shared C++20 core powers a native CLI and a WebAssembly debugger that runs in a browser worker. Both expose the program counter, registers, disassembly, breakpoints, and memory so you can follow what each instruction changes.

## Try the browser debugger

The debugger starts with **Sum loop**. Select **Step** to see `x1` change and the PC advance to `0x80000004`. Select **Run** to reach `EBREAK`. At the halt, `x10` shows `0x00000037` (55). Select **Data** to see `37 00 00 00` at `0x80004000`.

Use **Byte lanes** to compare signed and unsigned loads or **Call and return** to follow a subroutine. Download any sample as a `.hex` file. You can also load a `.hex` or `.bin` file, paste hex words, or pause and resume a running program. Program input stays in the browser. [Sample walkthrough](docs/browser.md#walk-through-a-program) · [Sample source and expected results](samples/README.md)

To preview on Linux or WSL, activate Emscripten SDK 4.0.21 and have CMake 3.25+, Ninja, and Python 3 available. Run this from the repository root and open `http://127.0.0.1:8000/`. [Windows and Linux SDK setup, input formats, and browser tests](docs/browser.md)

```sh
emcmake cmake --preset wasm -G Ninja
cmake --build --preset wasm
python3 -m http.server --bind 127.0.0.1 --directory build/wasm/site 8000
```

## Build and test the native CLI

Use a C++20 compiler, CMake 3.25+, and Ninja. On Windows, run the build from an x64 Visual Studio 2022 Developer Command Prompt. On Ubuntu 24.04, install `build-essential`, `cmake`, and `ninja-build`.

```sh
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug --output-on-failure
```

Start the interactive debugger and enter `help` for the command list, or try `step`, `run`, `regs x10`, and `mem 0x80004000 8`. Use `--batch` to feed the same commands from standard input for scripted runs. The `native-release` preset builds and tests an optimized binary. [Native debugger commands and exit codes](docs/debugger.md)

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

The simulator uses the exact `EBREAK` encoding as a halt and leaves the PC on that word. Unsupported encodings such as `ECALL`, `FENCE`, CSR operations, and compressed instructions fault on fetch. Programs start at `0x80000000` with zeroed registers and RAM. The model covers a single hart's architectural state. Cycle timing, pipelines, devices, and privileged execution are outside its scope. [Encodings, program formats, memory map, and stop behavior](docs/core.md)

## Verification against Spike

The Linux workflow builds the Spike RISC-V reference simulator at pinned version v1.1.0 with a GCC 13 compatibility patch. A fixed fixture first checks Spike against expected values. The differential suite then compares the native simulator with Spike at entry and after each retired instruction through the checkpoint before `EBREAK`. Across four directed cases and four fixed-seed cases, the harness compares 410 checkpoints covering the PC, all 32 registers, and selected RAM windows. The directed cases exercise all 37 supported instructions and both outcomes of each conditional branch.

The comparison covers those inputs and observed state. It leaves untested inputs, unobserved memory, trap behavior, instruction timing, and full RV32I conformance outside its scope. Native CTest covers simulator-specific faults and stops. Playwright checks browser/CLI sample parity and debugger behavior on the staged site under a repository subpath. [Linux and CI setup](docs/linux-verification.md) · [Differential cases, coverage, and replay](tests/differential/README.md)

[Implementation plan](IMPLEMENTATION_PLAN.md) · [GitHub Pages deployment](docs/deployment.md)
