# Spike differential testing

The suite compares the native simulator with Spike v1.1.0 at commit
`530af85d83781a3dae31a4ace84a573ec255fefa`, built with the project's GCC 13 patch.
The original proof also runs against fixed expected values. [Linux setup](../../docs/linux-verification.md) · [Fixed proof](proof/README.md)

## Run the full suite

Use Ubuntu 24.04 or Ubuntu under WSL. Install Git, GCC/G++, Make,
device-tree-compiler, CMake 3.25 or newer, Ninja, Python 3.12, and GNU
`binutils-riscv64-unknown-elf`. The first Spike build needs access to GitHub.
From the repository root, run the same commands as the Linux verification job.

```bash
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  build-essential git cmake ninja-build device-tree-compiler \
  python3 binutils-riscv64-unknown-elf

cmake -S . -B build/spike-native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/spike-native --target riscsim_differential
bash tests/differential/proof/verify-linux.sh build/spike-native/riscsim_differential
```

The shell script verifies the commit and applies the patch before building
Spike. It uses that installation for both the proof and the differential suite.
Keep the installation to rerun the suite without rebuilding Spike.

```bash
SPIKE="$PWD/build/spike-proof/setup-XXXXXXXX/install/bin/spike"
RUNNER="$PWD/build/spike-native/riscsim_differential"
python3 tests/differential/run.py --spike "$SPIKE" --runner "$RUNNER"
```

Replace `setup-XXXXXXXX` with the directory printed by the setup script.
The replay runner checks the Spike banner and records binutils versions. The
setup script and its logs establish the executable's source commit and patch.

## Inputs and checkpoints

- `fixture` reuses the proven fixture and its fixed expected instruction words.
  `arithmetic`, `control`, and `memory` exercise signed and unsigned operands,
  immediate and shift boundaries, wraparound, branch paths, jumps and link
  registers, and all supported memory widths. The full run requires all 37
  mnemonics to retire in directed cases and requires both paths for each of the
  six branch mnemonics. Coverage comes from GNU disassembly and the compared PCs.
- The generated cases are `seed-00000001`, `seed-13579bdf`, `seed-5eed5eed`, and
  `seed-c0ffee42`. Each seed drives six blocks of arithmetic, comparisons,
  shifts, loads, stores, and forward-only branches. A dedicated base register
  keeps generated data accesses naturally aligned within a guarded window.
  A case may retire at most 128 instructions. Commands and Spike sessions
  have a 10-second wall-clock limit each.
- GNU binutils assemble and link RV32I with compression and relaxation
  disabled. The suite checks the ELF sections and load segments, and verifies
  the extracted bytes against GNU disassembly and the loaded text in both
  engines. The Spike-only boot stub clears registers and transfers control to
  `0x80000000`. Checkpoint zero checks that PC, all 32 registers, and selected
  zero-filled RAM agree at entry.
- The live Spike debugger uses one RV32I hart in machine mode. The harness
  issues one `rs 1` at a time so it can check the PC before sending the next
  step. The suite compares the PC, all 32 registers, and the little-endian data
  windows after every retirement, including the checkpoint on the `EBREAK`
  word. Both engines stop before executing it. Spike's debugger reads memory
  at four-byte-aligned addresses. For eight-byte reads, its RV32 output
  contains the low four bytes, and the following read supplies the next four.

## Replay a failure

Use the fixture name in the failure line. For example, to replay one of the
generated cases with the same pinned Spike binary, run the following.

```bash
python3 tests/differential/run.py --spike "$SPIKE" --runner "$RUNNER" --case seed-5eed5eed
```

Each run prints its artifact directory under `build/spike-differential/run-*`.
Each case retains its assembly source, seed and memory windows in `case.json`,
linker script and entry stub, ELF and raw bytes, disassembly, commands, and
subprocess output. `checkpoints.jsonl` contains the Spike observations.
`riscsim.stdout` contains the native observations. For a complete Spike
trace, run the recorded `--debug-cmd=debugger.txt` command from
`commands.txt` in the case directory with `< /dev/null` to replay the exact
ELF and commands.
The native command there uses the saved `fixture.bin`.

The diagnostic identifies the fixture and checkpoint and, for a state
mismatch, the preceding instruction address and word. It reports both
engines' values for the affected PC, register, or memory byte. At entry, the
instruction in the diagnostic is the one about to execute.

## Scope

The comparison covers the executed RV32I encodings and inputs, the PC and
general-purpose registers, and the sampled RAM windows. Guest data accesses
stay within naturally aligned simulator RAM and the sampled windows. The
boot ROM and stub are excluded. Untested inputs, unobserved memory, privileged
traps, timing, and complete RV32I conformance are outside this verification.
Native CTest separately checks the project's `EBREAK` halt, guest faults,
alignment and memory permissions, image parsing, and debugger behavior.
