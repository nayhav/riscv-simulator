# Linux verification

The Linux verification workflow runs the native Debug and Release CTest presets, the GNU sample image check, and the live Spike proof in separate jobs on GitHub-hosted `ubuntu-24.04` runners. The first hosted Spike job failed during compilation with GCC 13.3.0, before reaching the fixture. [Linux verification workflow](../.github/workflows/linux-verification.yml)

On Ubuntu 24.04.5 under WSL 2, all seven native CTest tests passed in both Debug and Release with GCC 13.3.0. GNU binutils 2.42 reproduced all three sample images byte-for-byte. [Sample image checks](../samples/README.md#gnu-assembly-check)

The patched Spike build and live fixture also passed in that environment. The fixture used GNU binutils 2.42, device-tree-compiler 1.7.0, and Python 3.12.3. A hosted run with the patch is pending. [Spike reference proof](../tests/differential/proof/README.md)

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
bash tests/differential/proof/verify-linux.sh
```

The Spike script checks out v1.1.0 at `530af85d83781a3dae31a4ace84a573ec255fefa` and applies a local backport that adds `<cstdint>` to Spike's `fesvr/device.h`. GCC 13 requires this include for the fixed-width integer types used by that header. The script stops before configuring Spike if the patch fails to apply. [Compatibility patch](../tests/differential/proof/spike-v1.1.0-gcc13.patch) · [Upstream fix](https://github.com/riscv-software-src/riscv-isa-sim/commit/0a7bb5403d0290cea8b2356179d92e4c61ffd51d)

The script builds Spike in an isolated directory and checks one RV32I fixture against fixed expectations up to the checkpoint immediately before `EBREAK`. The build log, host tool versions, and applied patch name are saved under `build/spike-proof/setup-*`. ELF headers, instruction bytes, debugger input and transcripts, tool versions, and command logs are saved under `build/spike-proof/run-*`. Simulator-to-Spike differential testing remains a separate task. [Spike proof and expected checkpoints](../tests/differential/proof/README.md)

## Run on GitHub Actions

Open **Actions → Linux verification → Run workflow** on GitHub. Pushes to `main` and pull requests also trigger the workflow. The live Spike job retains the available logs and fixture artifacts as `spike-proof-records`, including on failure. [Manual workflow runs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow)
