# Simulator core

`riscsim_core` is a C++20 static library with deterministic, single-instruction execution. Its public headers live under `include/riscsim/`. The native debugger calls the core through `DebugSession`. File I/O and display belong to callers. Simulator-to-Spike differential testing, the WebAssembly interface, and deployment are pending. [Native debugger](debugger.md) · [Implementation plan](../IMPLEMENTATION_PLAN.md) · [Linux verification](linux-verification.md)

## Public API

- `ProgramImage::from_hex(std::string_view)` and `ProgramImage::from_binary(std::span<const std::uint8_t>)` return an `ImageResult` containing a validated `ProgramImage` or `ImageError`. `ProgramImage::bytes()` is a read-only view valid for the lifetime of that image and until its next assignment.
- `Machine::load(image)` copies a validated image and resets the machine. `load_hex(source)` and `load_binary(source)` combine parsing and loading, returning an empty optional on success or an `ImageError` on failure. An error preserves the previous image, registers, PC, count, RAM, and terminal status. `reset()` clears the registers, writable RAM, count, and terminal status and restores the entry PC. It retains the current program bytes.
- `Machine::step()` attempts the instruction at the current PC and returns a `StepResult`. Its `pc` is the attempted instruction address. Use `snapshot().pc` for the current PC after the step. `terminal_result()` returns the latched halt or fault, if any. Callers can repeatedly invoke `step()` with their own instruction budget.
- `Machine::snapshot()` copies the 32 general-purpose registers, current PC, and 64-bit retired count. `program_size()` returns the number of loaded text bytes, or zero on a new machine. `read_memory(address, destination)` copies an entire mapped byte range into a caller-provided span. It allows unaligned addresses and crossing from text into data. It returns `false` and leaves the destination untouched on an invalid range. An empty read may start anywhere from the map's first address through its exclusive end.
- `Machine::inspect_instruction(address)` reads an aligned, loaded word and returns its raw word and optional decode without executing it. A missing view indicates an invalid inspection address. A present view with a missing decode indicates an unsupported encoding at a valid address. `decode(word)` exposes the same pure decoder used by execution. `DecodedInstruction` identifies the operation and R/I/S/B/U/J format, with register fields set to zero when unused. Its `immediate` is the RV32 bit pattern after sign extension or scaling, or the five-bit shift count for shift-immediate instructions.
- `memory_map.hpp` publishes the region bases, capacities, and exclusive end. Link `riscsim_core` and include `riscsim/machine.hpp` for the machine API. The core does not open paths, read a terminal, schedule work, or keep a wall-clock timer.

## Instructions

The core implements the following 37 RV32I instructions and recognizes the exact `0x00100073` encoding as simulator-specific `EBREAK` termination. [RV32I v2.1](https://docs.riscv.org/reference/isa/v20260120/unpriv/rv32.html) · [Instruction encoding listing](https://docs.riscv.org/reference/isa/v20260120/unpriv/rv-32-64g.html)

- Register arithmetic and logic — `ADD`, `SUB`, `SLL`, `SLT`, `SLTU`, `XOR`, `SRL`, `SRA`, `OR`, `AND`.
- Immediate arithmetic and logic — `ADDI`, `SLTI`, `SLTIU`, `XORI`, `ORI`, `ANDI`, `SLLI`, `SRLI`, `SRAI`.
- Upper immediate — `LUI`, `AUIPC`.
- Loads — `LB`, `LH`, `LW`, `LBU`, `LHU`.
- Stores — `SB`, `SH`, `SW`.
- Branches — `BEQ`, `BNE`, `BLT`, `BGE`, `BLTU`, `BGEU`.
- Jumps — `JAL`, `JALR`.

`x0` always reads zero and discards writes. Loads to `x0` still check the access and can fault. Integer arithmetic and effective addresses wrap modulo 2³². Register shift amounts use the low five bits. Signed comparisons and arithmetic shifts use the two's-complement interpretation. `SLTIU` sign-extends the immediate before comparing unsigned values. For `JALR`, the target uses the old `rs1` and clears target bit zero before checking four-byte alignment. Other encodings, including `ECALL`, `FENCE`, `FENCE.I`, CSR operations, and compressed or extension instructions, cause `IllegalInstruction` on fetch.

## Program formats

- `.hex` contains one eight-digit hexadecimal word per code line with an optional `0x` or `0X` prefix. Either letter case is accepted. Spaces and tabs may surround the word. `#` starts a comment. Use ASCII printable characters and tabs with LF or CRLF endings. The last line can omit its ending. Blank and comment-only lines are ignored. Each numeric word becomes four little-endian bytes. The source limit is 256 KiB, including comments and line endings.
- `.bin` contains raw little-endian instruction bytes. The length must be a multiple of four, with no header or address records. Both formats must contain 1 to 4096 words. The first word maps to `0x80000000`. Instruction legality is checked at fetch, so an image can contain words that would fault only if executed.
- `ImageError` contains an `ImageErrorCode`, the input byte count, and a one-based source line for line-specific hex errors. `image_error_message(code)` provides the error text. Callers can append the line or byte count and their own filename.

## Execution environment

- **Text** occupies `0x80000000`–`0x80003FFF`. A program's loaded bytes are executable and all 16 KiB are readable. The remaining bytes are zero-filled. Guest stores to text fault.
- **Data** occupies `0x80004000`–`0x8000FFFF`. Its 48 KiB are readable and writable, with execution disabled. Addresses outside these two regions are unmapped.
- Loading or resetting sets the PC to `0x80000000` and clears all registers, including `sp`, and all writable RAM. Programs set up any stack they use. The core provides no OS, MMIO, or privileged trap handling.
- Fetch uses four-byte alignment under RV32I. This environment requires natural alignment for guest data accesses. Bytes may use any address, halfwords need even addresses, and words need four-byte alignment. Alignment checks precede range and permission checks. Data accesses use little-endian byte order and validate the full access before changing state.
- An untaken branch does not check its target. A taken branch or jump to a misaligned target faults on the transfer and preserves the PC and link register. An aligned transfer outside executable text retires, including any link write, and the subsequent fetch faults at the new PC. Fall-through past the loaded image also faults at fetch.

## Step results

- `NoProgram` means no image has been loaded. The status is resumable by loading a program.
- `Retired` means one instruction committed successfully. The count increases by one and the snapshot shows the next PC.
- `Halted` means the core reached `EBREAK`. The PC stays on that word, and registers, memory, and the retired count are preserved. This status identifies the simulator's termination convention. `DebugSession` reports a user breakpoint with its separate `Breakpoint` status.
- `Fault` carries one of `IllegalInstruction`, `InstructionAddressMisaligned`, `InstructionAccessFault`, `LoadAddressMisaligned`, `LoadAccessFault`, `StoreAddressMisaligned`, or `StoreAccessFault`. The result includes the raw word when fetch succeeded. For alignment and access faults, the nested `Fault` includes the address and access width in bytes. A misaligned control transfer reports its target address and keeps the transfer instruction's PC. All architectural state is preserved when an instruction faults.

`Halted` and `Fault` return the same result on subsequent steps until reset or successful load. The public API follows the planned machine behavior. `NoProgram` and the inspection methods define host interactions before or between guest instructions.

## Verified example

The annotated [sum loop image](../samples/sum_loop.hex) sums the integers from 1 to 10 in `x10` and writes the result to the first data word. With the normal zero-initialized machine, the expected halt PC is `0x8000001C` after 34 retired instructions. At halt `x5 = 0x80004000`, `x10 = 55`, and every other register is zero. The eight bytes at `0x80004000` are `37 00 00 00 00 00 00 00`.

The `riscsim.sum_loop` CTest reads the checked-in image through the public API and compares the halt and final state with those fixed expectations. The batch CLI test also runs this image and the byte-lane and call/return samples. [Sample usage and assembly check](../samples/README.md)
