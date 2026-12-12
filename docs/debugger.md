# Native debugger

After building the Windows Debug preset, start the interactive debugger or give it commands on standard input with `--batch`.

```powershell
.\build\native-debug\riscsim.exe samples\sum_loop.hex
@('run', 'regs x10', 'mem 0x80004000 8', 'quit') | .\build\native-debug\riscsim.exe --batch samples\sum_loop.hex
```

The batch example reports `Halted (EBREAK) pc=0x8000001c retired=34`, then `x10=0x00000037` and the corresponding little-endian memory bytes.

## Commands

- `load <file>` loads `.hex` or `.bin` (extension matching is case-insensitive). Wrap a path that contains spaces in single or double quotes. Backslashes in commands are literal. Paths are relative to the current working directory. The optional startup image uses the same loader.
- `step` attempts the instruction at the current PC even if it has a breakpoint. `run [limit]` executes up to the given positive number of retirements, defaulting to 1,000,000. Both commands report the stop and current PC and retired count.
- `reset` restores the program's initial registers, RAM and PC. It keeps the loaded image and its breakpoints.
- `break add <addr>`, `break remove <addr>`, and `break list` manage address breakpoints. Breakpoint addresses must be aligned and in loaded text. The list is sorted. Adding a duplicate or removing an absent breakpoint reports its status.
- `regs [xN]` displays all 32 registers or one register from `x0` through `x31`. `pc` displays the current PC and retired count.
- `disasm [addr] [count]` defaults to eight instructions from the current PC and accepts up to 64 per request. It requires an aligned start in loaded text and ends at the last loaded word. Rows show addresses, raw words and canonical operands, with `>` marking the current PC. Branches and direct jumps display their computed target addresses. Invalid encodings display `.word` with the raw value.
- `mem <addr> <bytes>` shows 1–256 mapped bytes, including reads at unaligned addresses. A request extending outside memory is rejected as a whole. Addresses and counts accept either decimal or `0x`-prefixed hex.
- `help [command]` displays usage and `quit` ends the session. The executable accepts `--help` for startup usage.

## Stops and batch status

`run` stops before executing an instruction at a breakpoint. After a hit, the next run bypasses that address for one instruction attempt and can stop there again on the next visit. This applies to a jump to the same address. A breakpoint can stop in front of `EBREAK`. Stepping or resuming from that stop reaches the distinct `Halted (EBREAK)` result. If the run consumes its final retirement exactly at an address with a breakpoint, it reports `Budget exhausted` first. The next run considers the breakpoint at the current PC before executing it.

`Halted (EBREAK)` and `Fault` are terminal until reset or successful load. Fault output includes the cause and PC and shows the instruction word, bad address, and access width when available. Bypassing breakpoints applies only to the current attempt. Inspections remain available after halt or fault. A successful load clears breakpoints. A failed load preserves the current program and debugger state.

Batch mode reads the same commands until `quit` or end of input and omits the interactive prompt. A session exits `0` if it had no command or input errors or guest faults, `1` if it encountered a guest fault, or `2` if it encountered a command or input error. Status `2` takes precedence. Commands continue after guest faults and command errors so scripts can inspect state. An invalid startup image exits with `2` before reading commands.

## Shared C++ API

Include `riscsim/debug_session.hpp` and link `riscsim_core`. `DebugSession` owns a `Machine` and accepts validated `ProgramImage` objects, hex text, or binary bytes. It exposes register snapshots, copied breakpoint lists and bounded inspection data. `riscsim/disassembly.hpp` formats the existing decoder's `InstructionView`. Neither the session nor the formatter reads or writes files or uses terminal or browser APIs.

`step()` returns a `DebugResult` with the current PC and the cumulative retired count. Its optional `StepResult` describes the instruction attempt when applicable. `begin_run(budget)` starts a bounded run. `run_slice(max_instructions)` executes at most that many attempts and returns `Running` while the run can continue. The retirement budget spans slices. A zero-size slice does not advance the machine. `pause()` ends the active run at a slice boundary, and a later `begin_run` supplies a new budget. Starting a second run while one is active leaves its budget intact, and a zero run budget returns `InvalidBudget` without modifying the session. Commands are serialized by the caller.
