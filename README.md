# RISC-V simulator and debugger

The C++20 core executes a supported subset of 37 RV32I instructions and uses `EBREAK` as a simulator-specific halt. The native CLI and browser debugger share the same simulator, debugger session, decoder, and image parsers. The Linux differential suite compares registers, PC, and sampled memory with pinned Spike across the exercised cases. [Core API and behavior](docs/core.md) · [Spike differential testing](tests/differential/README.md) · [Implementation plan](IMPLEMENTATION_PLAN.md)

## Try the browser debugger

With Emscripten SDK 4.0.21 active, CMake 3.25 or newer, Ninja, and Python 3 on `PATH`, run these commands from the repository root.

```text
emcmake cmake --preset wasm -G Ninja
cmake --build --preset wasm
python -m http.server --bind 127.0.0.1 --directory build/wasm/site 8000
```

Open `http://127.0.0.1:8000/`. The debugger starts with **Sum loop**. Select **Step** to see `x1` change and the PC advance, then select **Run**. The simulator halts on `EBREAK` with `x10 = 55` and byte `37` (hex) at data address `0x80004000`. Choose **Byte lanes** or **Call and return** and select **Load sample** to try another program, or open **Load your own program** to upload `.hex` or `.bin` bytes or paste hex instructions. The site is staged in `build/wasm/site/` for local preview. [SDK setup, browser usage, and Playwright tests](docs/browser.md) · [Sample programs](samples/README.md)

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

## Try the native debugger

In PowerShell, run the sum loop to `EBREAK` and inspect its result.

```powershell
@('run', 'regs x10', 'mem 0x80004000 8', 'quit') | .\build\native-debug\riscsim.exe --batch samples\sum_loop.hex
```

Start an interactive session without `--batch`. Enter `help` to see the available commands. [Native debugger commands](docs/debugger.md)
