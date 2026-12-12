# Linux verification

The Linux verification workflow runs native Debug and Release CTest, the GNU sample image check, the Spike proof and differential suite, and the Wasm browser tests on GitHub-hosted `ubuntu-24.04` runners. The Spike job builds one pinned reference executable and uses it for both checks. The browser job builds the static site with Emscripten 4.0.21 and runs the headless Chromium project against it under `/riscsim/`. [Linux verification workflow](../.github/workflows/linux-verification.yml) · [Browser build and tests](browser.md)

On Ubuntu 24.04.5 under WSL 2, all seven native CTest tests passed in both Debug and Release with GCC 13.3.0. GNU binutils 2.42 reproduced all three sample images byte-for-byte. [Sample image checks](../samples/README.md#gnu-assembly-check)

The patched Spike build, fixed-state proof, and all eight differential cases passed in that environment. The suite compared 410 checkpoints with GNU binutils 2.42, device-tree-compiler 1.7.0, and Python 3.12.3. [Spike reference proof](../tests/differential/proof/README.md) · [Differential cases and replay](../tests/differential/README.md)

## Run on Ubuntu 24.04

Install these packages on a Linux host with access to the Ubuntu package repositories and the upstream Spike repository. Run the remaining commands from the project root. The native build directories below are separate from the Windows presets so they can also be used on a shared checkout.

```bash
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  build-essential git cmake ninja-build device-tree-compiler \
  python3 binutils-riscv64-unknown-elf

cmake -S . -B build/ubuntu-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/ubuntu-debug
ctest --test-dir build/ubuntu-debug --output-on-failure

cmake -S . -B build/ubuntu-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/ubuntu-release
ctest --test-dir build/ubuntu-release --output-on-failure

cmake -P samples/images.cmake
cmake --build build/ubuntu-release --target riscsim_differential
bash tests/differential/proof/verify-linux.sh build/ubuntu-release/riscsim_differential
```

The Spike script checks out v1.1.0 at `530af85d83781a3dae31a4ace84a573ec255fefa` and applies a local backport that adds `<cstdint>` to Spike's `fesvr/device.h`. GCC 13 requires this include for the fixed-width integer types used by that header. The script stops before configuring Spike if the patch fails to apply. [Compatibility patch](../tests/differential/proof/spike-v1.1.0-gcc13.patch) · [Upstream fix](https://github.com/riscv-software-src/riscv-isa-sim/commit/0a7bb5403d0290cea8b2356179d92e4c61ffd51d)

The build log, host tool versions, and applied patch name are saved under `build/spike-proof/setup-*`. The proof saves its fixed-fixture observations under `build/spike-proof/run-*`. The differential suite saves the assembled inputs, seed, debugger commands, and both traces under `build/spike-differential/run-*`. [Spike proof and expected checkpoints](../tests/differential/proof/README.md) · [Differential cases and replay](../tests/differential/README.md)

## Run on GitHub Actions

Open **Actions → Linux verification → Run workflow** on GitHub. Leave **Publish the verified browser build to GitHub Pages from main** unchecked for a verification-only run. Pushes to `main` and pull requests also run verification. The Spike job uploads available build, proof, and differential artifacts as `spike-proof-records`, including on failure. [Manual workflow runs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow) · [Publishing a verified browser build](deployment.md)
