# Linux verification

The [Linux verification workflow](../.github/workflows/linux-verification.yml) is prepared for GitHub-hosted `ubuntu-24.04` runners. It runs the native Debug and Release CTest presets, the GNU sample image check, and the live Spike proof in separate jobs. The workflow has no hosted run yet. [GitHub-hosted runner labels](https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax#choosing-github-hosted-runners)

In the current Windows workspace, `wsl --list --verbose` returned `Access is denied.` and `Wsl/E_ACCESSDENIED`. No usable Docker CLI or local Docker engine endpoint was found. LLVM rebuilt all three sample images byte-for-byte and produced a proof fixture ELF that passed the static layout and instruction-byte checks. GNU binutils verification, native Linux execution, and the live Spike proof still require a Linux host. [Windows LLVM assembly check](../samples/README.md#windows-llvm-assembly-check)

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

The Spike script fetches and checks the exact candidate commit, builds it in an isolated directory, and checks one RV32I fixture against fixed expectations up to the checkpoint immediately before `EBREAK`. The build log and host tool versions are saved under `build/spike-proof/setup-*`. ELF headers, instruction bytes, debugger input and transcripts, tool versions, and command logs are saved under `build/spike-proof/run-*`. Simulator-to-Spike differential testing remains a separate task. [Spike proof and expected checkpoints](../tests/differential/proof/README.md)

## Run on GitHub Actions

Once a GitHub repository contains the workflow on its default branch, open **Actions → Linux verification → Run workflow**. Pushes to `main` and pull requests also trigger it. Inspect each job separately. The live Spike job retains the available logs and fixture artifacts as `spike-proof-records`, including on failure. [Manual workflow runs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow)
