# Spike reference proof

The live run is pending. Windows `wsl --list --verbose` returned `Wsl/E_ACCESSDENIED`, and no usable local Linux container engine was found. On Windows, LLVM/LLD 21.1.8 built the fixture ELF, and the proof's checks passed for its entry point, load segments, and exact 24 `.text` bytes. Local checks also exercised missing-tool handling, subprocess logging on failure and timeout, and transcript parsing with synthetic inputs. The GNU fixture build, Spike boot sequence, and live debugger observations still require a Linux run. [Linux setup and CI](../../../docs/linux-verification.md)

## Reproduce on Ubuntu 24.04 or Ubuntu under WSL

After installing the documented Linux dependencies, run this command from the project root. The script fetches, verifies, builds, and runs Spike v1.1.0 at `530af85d83781a3dae31a4ace84a573ec255fefa`. [Pinned upstream commit](https://github.com/riscv-software-src/riscv-isa-sim/commit/530af85d83781a3dae31a4ace84a573ec255fefa) · [Upstream build instructions](https://github.com/riscv-software-src/riscv-isa-sim/tree/v1.1.0#build-steps)

```bash
bash tests/differential/proof/verify-linux.sh
```

The build trace prints the checked-out commit and build commands. It records host tool versions under `build/spike-proof/setup-*`. The Python runner writes the Spike banner and binutils versions, `layout.stdout` with the ELF headers, extracted text, debugger input, command log, and subprocess streams under `build/spike-proof/run-*`. It reports `PASS` only after all checks succeed. Missing tools, nonzero subprocess exits, timeouts, unexpected debugger output, or mismatches produce a nonzero exit with a diagnostic. Partial process output is retained on failure or timeout.

To rerun the fixture with an existing binary from the pinned source, use `python3 tests/differential/proof/run.py --spike /path/to/spike`. The Python runner checks the version banner. The Linux build script also verifies the full source commit.

## Expected observations

- The little-endian RV32 ELF has 24 text bytes at `0x80000000`, 48 KiB of zero-filled data at `0x80004000`, and a 128-byte reference-only entry stub at `0x80010000`. The script checks the entry point, load segment addresses and sizes, and exact extracted `.text` bytes against fixed instruction words.
- Spike reaches the ELF stub and then the fixture entry. At fixture entry, `x0`–`x31` and the observed data window are zero. Four instructions later the PC is `0x80000010`, `x5 = 0x80004000`, `x6 = 0x80ff7f01`, and `x10 = 0x01fefe02`. The aligned store then places `01 7f ff 80` at `0x80004004`–`0x80004007`. The last snapshot is at `0x80000014`, immediately before `EBREAK`, followed by `quit`.
- Spike v1.1.0's debugger source selects 8-, 4-, 2-, or 1-byte memory reads by address and prints an XLEN-wide value. At `0x80004000` the stored word is in the high half of the 8-byte read, so the printed low 32 bits should be zero. At `0x80004004`, `0x80004005`, `0x80004006`, and `0x80004007`, the expected printed values are `0x80ff7f01`, `0x0000007f`, `0x000080ff`, and `0x00000080`. Each is checked as an eight-digit hex token. [Spike v1.1.0 debugger source](https://github.com/riscv-software-src/riscv-isa-sim/blob/v1.1.0/riscv/interactive.cc)

This proof compares Spike with fixed fixture expectations. A simulator-to-Spike comparison still requires a live reference run and an automated runner that compares the two engines.
