# RISC-V simulator and debugger

The C++20 core implements 37 RV32I instructions, `.hex` and `.bin` loading, and simulator-specific `EBREAK` termination. The native debugger supports stepping, bounded runs, breakpoints, disassembly, and batch scripts. Linux validation, the live Spike proof and differential comparison, the browser demo, and deployment remain pending. [Debugger commands](docs/debugger.md) · [Core API and behavior](docs/core.md) · [Implementation plan](IMPLEMENTATION_PLAN.md) · [Linux verification](docs/linux-verification.md)

## Build and test on Windows

Use an x64 Visual Studio 2022 Developer Command Prompt with MSVC, CMake 3.25 or newer, and Ninja on `PATH`. Run these commands from the project directory.

```text
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug --output-on-failure

cmake --preset native-release
cmake --build --preset native-release
ctest --preset native-release --output-on-failure
```

CTest passes `7/7` in both Windows presets and under MSVC AddressSanitizer. The batch tests exercise all three samples, and the LLVM assembly check reproduced all three checked-in images on Windows. The separate GNU assembly check is pending. [Sample programs and assembly checks](samples/README.md)

## Try the debugger

In PowerShell, run the sum loop to `EBREAK` and inspect its result.

```powershell
@('run', 'regs x10', 'mem 0x80004000 8', 'quit') | .\build\native-debug\riscsim.exe --batch samples\sum_loop.hex
```

Start an interactive session without `--batch`. Enter `help` to see the available commands.
