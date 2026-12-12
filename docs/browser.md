# Browser debugger

The browser debugger and native CLI share the C++20 `riscsim_core` library. The simulator executes a supported subset of 37 RV32I instructions and treats the exact word `0x00100073` (`EBREAK`) as a simulator-specific halt. The PC stays on the halt word and the instruction does not retire. [Core instruction and memory contract](core.md)

## Build and preview

Use Git, CMake 3.25 or newer, Ninja, Python 3, and Emscripten SDK **4.0.21**. Install the pinned SDK in the ignored `build` directory from the repository root. The SDK build is independent of the native CMake presets.

On a Unix shell, including WSL:

```sh
git clone --depth 1 --branch 4.0.21 https://github.com/emscripten-core/emsdk.git build/emsdk
build/emsdk/emsdk install 4.0.21
build/emsdk/emsdk activate 4.0.21
source build/emsdk/emsdk_env.sh
emcc --version
emcmake cmake --preset wasm -G Ninja
cmake --build --preset wasm
python3 -m http.server --bind 127.0.0.1 --directory build/wasm/site 8000
```

On Windows, in a Command Prompt with CMake and Ninja on `PATH` (such as the Visual Studio Developer Command Prompt):

```bat
git clone --depth 1 --branch 4.0.21 https://github.com/emscripten-core/emsdk.git build\emsdk
call build\emsdk\emsdk.bat install 4.0.21
call build\emsdk\emsdk.bat activate 4.0.21
call build\emsdk\emsdk_env.bat
emcc --version
emcmake cmake --preset wasm -G Ninja
cmake --build --preset wasm
"%EMSDK_PYTHON%" -m http.server --bind 127.0.0.1 --directory build/wasm/site 8000
```

Open `http://127.0.0.1:8000/`. **`build/wasm/site/`** contains the entire static site, including `index.html`, `styles.css`, the app and Worker modules, the generated `riscsim.mjs` and `riscsim.wasm`, and the three checked-in `.hex` samples. Each build stages the current source assets. Serve the folder over HTTP with `.mjs` served as JavaScript and `.wasm` as `application/wasm`. The page resolves all files relative to its own URL. The Playwright server verifies the build at `http://127.0.0.1:4179/riscsim/`. [Emscripten SDK installation](https://emscripten.org/docs/getting_started/downloads.html)

## Walk through a program

1. Start with the automatically loaded **Sum loop**. **Step** executes the highlighted instruction. After the first step, the PC shows `0x80000004`, `x1` is `0x0000000a`, and an asterisk marks the changed register.
2. Add a breakpoint at `0x80000008` and choose **Run** to stop before the first addition. **Run** again passes that breakpoint once and checks it on the next trip through the loop. **Step** also executes at a breakpoint. Remove the breakpoint to run to `EBREAK`.
3. At the halt, check `x10 = 0x00000037` and 34 retired instructions. **Data** opens the first RAM page. The first eight bytes are `37 00 00 00 00 00 00 00`. **Text** opens the instruction bytes. Enter a decimal or `0x` address to jump to it, or move by 64-byte pages.
4. **Reset** restores the current image's entry state and keeps its breakpoints. Select **Byte lanes** or **Call and return** and choose **Load sample** to start a fresh session for that image. A successful load clears breakpoints.

**Pause** suspends an active run. **Run** resumes after a pause, breakpoint, or exhausted budget. The budget is a positive decimal 64-bit limit per Run, defaulting to 1,000,000 retired instructions. A guest fault shows its cause, PC, and available word, address, and access width. Use Reset or load an image to execute again after an `EBREAK` halt or fault. Registers and memory remain inspectable at all stops. [Sample expected results and breakpoint addresses](../samples/README.md)

## Input formats

- **Upload or paste hex.** Use one eight-digit hex word per code line, with an optional `0x` prefix. The shared parser accepts ASCII with LF or CRLF endings, spaces and tabs around words, blank lines, and `#` comments. The source limit is 256 KiB. The loader stores each word as four little-endian bytes.
- **Upload binary.** Use raw little-endian instruction bytes, for example `73 00 10 00` for `EBREAK`. Binary has no header and its size must be a multiple of four.
- Both formats accept 1–4096 complete words starting at `0x80000000`. The site loads instruction images. It does not assemble source or load ELF files, address records, or initialized data sections. File uploads and pasted text stay in the browser. Invalid input preserves the active image, debugger state, and breakpoints. [Complete input format](core.md#program-formats)

## Session and browser limitations

Embind marshals the shared `DebugSession` into a module used only by the Worker. The UI receives copied snapshots, unsigned 32-bit values, and a decimal string for the full 64-bit retired count. The run budget crosses into Wasm as a JavaScript BigInt. The Worker runs at most 1,024 instruction attempts per task, schedules the next task through a timer, and sends periodic snapshots about every 100 ms plus immediate responses to commands and stops. The shared session checks breakpoints on every instruction attempt. A monotonic command ID prevents a delayed snapshot from overwriting an acknowledged Pause, Reset, or load.

Use a current browser with WebAssembly, BigInt, ES modules, and module Web Workers. A `file://` preview can block module loading. Timers and UI updates can be delayed by background-tab throttling, device load, or browser scheduling. Register markers compare the displayed state with the preceding visible execution snapshot, so intermediate changes during a run can be missed. The site runs without a backend or third-party runtime packages. [Embind](https://emscripten.org/docs/porting/connecting_cpp_and_javascript/embind.html) · [Emscripten compiler settings](https://emscripten.org/docs/tools_reference/settings_reference.html)

## Browser tests

Use Node.js 22.16.0 and its bundled npm after staging the Wasm site. Build a native CLI for sample parity using the matching host compiler, such as MSVC on Windows or GCC on Ubuntu.

```text
cmake --preset native-release
cmake --build --preset native-release --target riscsim
npm --prefix tests/web ci
node tests/web/node_modules/@playwright/test/cli.js install chromium firefox
npm --prefix tests/web test -- --project=chromium
npm --prefix tests/web test -- --project=firefox
```

On Linux, add `--with-deps` to the browser install command if the system libraries are missing. GitHub Actions runs the headless Chromium project on Ubuntu 24.04. The Firefox project can be run locally with the command above. Set `RISCSIM_NATIVE_CLI` to an absolute CLI path if using a different build directory. The tests start the staged HTTP server on localhost port 4179 and check all 32 registers, PC, retired count, and 64 bytes each of text and data at load, after one step, and at halt on each sample. They also cover input errors, faults, breakpoint behavior, memory navigation, keyboard use and register readability at 320 px, missing Wasm, bounded runs, and replayed live-run snapshots after Pause, Reset, and Load. [Playwright browser installation](https://playwright.dev/docs/browsers)

The Pause test brings the tab forward, checks that it is visible, and records eight intervals from a scripted Pause click to the page reporting Paused. To run just this test in a browser window:

```text
npm --prefix tests/web test -- --project=chromium --headed --grep "Pause stops an active"
```

On December 12, 2026, all 15 tests passed in headless Chromium 143.0.7499.4 and all 15 passed in headless Firefox 144.0.2 on a Lenovo IdeaPad Flex 5 with an AMD Ryzen 7 5700U and Windows 11 23H2. In headed Chromium on the same machine, Pause took 2.2, 0.6, 0.6, 0.7, 0.5, 0.6, 0.5, and 0.6 ms. All eight measurements were below the 100 ms target.
