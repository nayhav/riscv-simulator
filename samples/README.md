# Sample programs

All three programs use the normal entry at `0x80000000` and start with zeroed registers and data RAM. In the native debugger, load one of the `.hex` files, use `break add` with one of the addresses below if desired, then use `run`, `regs`, `pc`, and `mem 0x80004000 8` to inspect the result. The CTest batch checks compare all 32 registers and the relevant memory with fixed expected values. [Debugger usage](../docs/debugger.md)

- **Sum loop** (`sum_loop.hex`) adds the integers 1 through 10. Set a breakpoint at `0x80000008` to observe each loop iteration or at `0x80000018` to inspect the sum before it is stored. The program halts at `0x8000001c` after 34 retired instructions. `x5 = 0x80004000`, `x10 = 55`, and the first eight data bytes are `37 00 00 00 00 00 00 00`.
- **Byte lanes** (`byte_lanes.hex`) stores `0x80ff7f01` and reads it back with different widths and signedness. Set a breakpoint at `0x80000010` to inspect memory before the loads. The program halts at `0x80000024` after nine retirements. `x5 = 0x80004000`, `x6 = 0x80ff7f01`, `x10 = 0xffffffff`, `x11 = 0x000000ff`, `x12 = 0xffff80ff`, `x13 = 0x000080ff`, and `x14 = 0x80ff7f01`. The first eight data bytes are `01 7f ff 80 00 00 00 00`.
- **Call and return** (`call_return.hex`) uses `JAL` to call a subroutine that adds two and `JALR` to return. Set a breakpoint at `0x8000000c` to observe the subroutine entry with `x10 = 40` and the return address already in `x1`. The program halts at `0x80000008` after four retirements. `x1 = 0x80000008`, `x10 = 42`, and data RAM remains zero.

Unlisted registers remain zero at halt in each sample.

## GNU assembly check

On a host with CMake and GNU `riscv64-unknown-elf-as`, `riscv64-unknown-elf-ld`, and `riscv64-unknown-elf-objcopy` on `PATH`, run the following from the repository root to compare each checked-in image with its `.S` source.

```text
cmake -P samples/images.cmake
```

To regenerate the images after changing assembly, run `cmake -DGENERATE=ON -P samples/images.cmake` and then rerun the check. The script builds uncompressed RV32I with linker relaxation disabled, extracts `.text`, and compares the little-endian words with the checked-in images. Generation writes canonical words without comments. Intermediate build files are ignored under `build/sample-images/`.

The GNU assembly check is pending because `riscv64-unknown-elf-as` is unavailable in the Windows environment and WSL returns `Wsl/E_ACCESSDENIED`. [Linux setup and CI](../docs/linux-verification.md)

## Windows LLVM assembly check

With `rustc` on `PATH` and its toolchain's bundled `rust-lld`, run this from the project root.

```text
cmake -DUSE_RUST_LLVM=ON -P samples/images.cmake
```

This uses Rust's bundled LLVM assembler and LLD to rebuild the `.S` files and compare the resulting bytes with the checked-in images. The internal assembly wrapper needs no RV32 Rust standard library. The check passed on Windows with rustc `1.93.0` (`254b59607`) and LLVM/LLD `21.1.8` for `sum_loop.hex` (32 bytes), `byte_lanes.hex` (40 bytes), and `call_return.hex` (20 bytes).
