# RISC-V simulator and debugger

The C++20 core implements 37 RV32I instructions, `.hex` and `.bin` loading, and simulator-specific `EBREAK` termination. The native debugger supports stepping, bounded runs, breakpoints, disassembly, and batch scripts. The Linux differential suite compares the native simulator with pinned Spike. The browser demo and deployment remain planned. [Debugger commands](docs/debugger.md) · [Core API and behavior](docs/core.md) · [Spike differential testing](tests/differential/README.md) · [Implementation plan](IMPLEMENTATION_PLAN.md)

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

CTest passes `7/7` in Debug and Release on Windows and Ubuntu 24.04 under WSL 2, and under MSVC AddressSanitizer on Windows. The batch tests exercise all three samples. LLVM on Windows and GNU binutils on Ubuntu both reproduced the three checked-in images. [Sample programs and assembly checks](samples/README.md)

## Try the debugger

In PowerShell, run the sum loop to `EBREAK` and inspect its result.

```powershell
@('run', 'regs x10', 'mem 0x80004000 8', 'quit') | .\build\native-debug\riscsim.exe --batch samples\sum_loop.hex
```

Start an interactive session without `--batch`. Enter `help` to see the available commands.
