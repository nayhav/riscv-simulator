"""Compare riscsim and pinned Spike v1.1.0 at every RV32I retirement."""

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from cases import BRANCHES, CASES, HERE, MAX_STEPS, MEMORY_WIDTHS, SUPPORTED
from proof.run import BINUTILS, BOOT, DATA, TEXT, record_versions, resolve_tools, run_command
from proof.run import verify_fixture_bytes, verify_layout
from spike_debugger import open_debugger


PROOF = HERE / "proof"
EBREAK = 0x00100073
HEX_WORD = re.compile(r"[0-9a-f]{8}")


@dataclass(frozen=True)
class Instruction:
    word: int
    mnemonic: str
    operands: str


@dataclass(frozen=True)
class State:
    pc: int
    registers: list[int]
    memory: list[bytes]


def compare_bytes(expected, actual, address, label, expected_engine, actual_engine):
    if len(expected) != len(actual):
        raise ValueError(f"{label} size: {expected_engine}={len(expected)}, {actual_engine}={len(actual)}")
    for offset, (left, right) in enumerate(zip(expected, actual)):
        if left != right:
            raise ValueError(f"{label} byte at 0x{address + offset:08x}: "
                             f"{expected_engine}=0x{left:02x}, {actual_engine}=0x{right:02x}")


def verify_text(image, observed, engine):
    if len(image) != len(observed):
        raise ValueError(f".text size: extracted ELF={len(image)}, {engine}={len(observed)}")
    for offset in range(0, len(image), 4):
        expected = int.from_bytes(image[offset:offset + 4], "little")
        actual = int.from_bytes(observed[offset:offset + 4], "little")
        if expected != actual:
            raise ValueError(f".text word at 0x{TEXT + offset:08x}: "
                             f"extracted ELF=0x{expected:08x}, {engine}=0x{actual:08x}")


def read_instructions(work, tools, case):
    (work / "fixture.S").write_text(case.source(), encoding="ascii")
    for filename in ("fixture.ld", "reference-entry.inc"):
        shutil.copyfile(PROOF / filename, work / filename)
    run_command([tools["as"], "-march=rv32i", "-mabi=ilp32", "-mno-relax", "-mlittle-endian",
                 "-o", "fixture.o", "fixture.S"], work, "assemble")
    run_command([tools["ld"], "-m", "elf32lriscv", "--no-relax", "-T", "fixture.ld",
                 "-o", "fixture.elf", "fixture.o"], work, "link")
    run_command([tools["objcopy"], "-j", ".text", "-O", "binary", "fixture.elf", "fixture.bin"],
                work, "extract-text")
    image = (work / "fixture.bin").read_bytes()
    if not image or len(image) % 4 or len(image) > DATA - TEXT:
        raise ValueError(f"invalid instruction image length {len(image)}")
    if case.name == "fixture":
        verify_fixture_bytes(image)
    header, _ = run_command([tools["readelf"], "-h", "-l", "-S", "-W", "fixture.elf"], work, "layout")
    verify_layout(header, len(image))
    for name, kind, address, size in ((".text", "PROGBITS", TEXT, len(image)),
                                      (".bss", "NOBITS", DATA, BOOT - DATA),
                                      (".boot", "PROGBITS", BOOT, 128)):
        if not re.search(rf"\]\s+{re.escape(name)}\s+{kind}\s+{address:08x}\s+\S+\s+0*{size:x}\s", header):
            raise ValueError(f"unexpected ELF section {name}; see layout.stdout")

    disassembly, _ = run_command([tools["objdump"], "-d", "-j", ".text", "-M", "no-aliases,numeric",
                                  "fixture.elf"], work, "disassembly")
    instructions = {}
    for address, word, mnemonic, operands in re.findall(
        r"^[ \t]*([0-9a-f]+):[ \t]+([0-9a-f]{8})[ \t]+(\S+)[ \t]*([^\n]*)$", disassembly, re.MULTILINE
    ):
        pc = int(address, 16)
        instructions[pc] = Instruction(int(word, 16), mnemonic, operands)
        if mnemonic not in SUPPORTED and (mnemonic, int(word, 16)) != ("ebreak", EBREAK):
            raise ValueError(f"outside RV32I overlap at 0x{pc:08x}, word 0x{word}: {mnemonic}")
    if sorted(instructions) != list(range(TEXT, TEXT + len(image), 4)):
        raise ValueError("GNU disassembly does not cover each 32-bit instruction in .text")
    assembled = b"".join(instructions[pc].word.to_bytes(4, "little") for pc in sorted(instructions))
    verify_text(image, assembled, "GNU disassembly")
    if sum(instruction.word == EBREAK for instruction in instructions.values()) != 1:
        raise ValueError("expected exactly one EBREAK stop word")
    return image, instructions


def verify_memory_access(instruction, registers, windows):
    width = MEMORY_WIDTHS.get(instruction.mnemonic)
    if width is None:
        return
    operand = re.fullmatch(r"x\d+,(-?\d+)\(x(\d+)\)", instruction.operands.split("#", 1)[0].strip())
    if not operand:
        raise ValueError(f"unrecognized GNU memory operand: {instruction.operands!r}")
    offset, base = map(int, operand.groups())
    address = (registers[base] + offset) & 0xFFFFFFFF
    if address % width or not any(start <= address and address + width <= start + size
                                  for start, size in windows):
        raise ValueError(f"access outside aligned, sampled data: {width} byte(s) at 0x{address:08x}")


def spike_memory(words, address, size):
    # At addresses divisible by eight Spike reads eight bytes but RV32 prints
    # only the low four. At addresses congruent to four it reads four bytes.
    return b"".join(word.to_bytes(4, "little") for word in words(
        [f"mem 0 {at:x}" for at in range(address, address + size, 4)]
    ))


def instruction_context(pc, instructions):
    instruction = instructions.get(pc)
    if instruction is None:
        return f"PC 0x{pc:08x}, no loaded word"
    return f"PC 0x{pc:08x}, word 0x{instruction.word:08x} ({instruction.mnemonic})"


def compare_state(expected, actual, windows, expected_engine, actual_engine):
    def compare_value(left, right, label):
        if left != right:
            raise ValueError(f"{label}: {expected_engine}=0x{left:08x}, {actual_engine}=0x{right:08x}")

    compare_value(expected.pc, actual.pc, "PC")
    for index, (left, right) in enumerate(zip(expected.registers, actual.registers)):
        compare_value(left, right, f"x{index}")
    for (address, _), left, right in zip(windows, expected.memory, actual.memory):
        compare_bytes(left, right, address, "memory", expected_engine, actual_engine)


def trace_spike(spike, work, image, instructions, windows):
    states = []
    context = f"entry ({instruction_context(TEXT, instructions)})"
    try:
        with open_debugger(spike, work) as debugger, (work / "checkpoints.jsonl").open("w", encoding="utf-8") as log:
            debugger.expect(f"until pc 0 {BOOT:x}", b"")
            if debugger.words(["pc 0"]) != [BOOT]:
                raise ValueError(f"Spike did not reach the boot stub at 0x{BOOT:08x}")
            debugger.expect(f"until pc 0 {TEXT:x}", b"")
            spike_text = spike_memory(debugger.words, TEXT, len(image))
            verify_text(image, spike_text, "Spike")

            for checkpoint in range(MAX_STEPS + 1):
                pc, *registers = debugger.words(["pc 0", *(f"reg 0 {index}" for index in range(32))])
                state = State(pc, registers, [spike_memory(debugger.words, *window) for window in windows])
                log.write(json.dumps({
                    "checkpoint": checkpoint, "pc": f"0x{pc:08x}",
                    "word": f"0x{instructions[pc].word:08x}" if pc in instructions else None,
                    "registers": [f"0x{value:08x}" for value in registers],
                    "memory": {f"0x{address:08x}": data.hex(" ")
                               for (address, _), data in zip(windows, state.memory)},
                }) + "\n")
                if checkpoint == 0:
                    zero = State(TEXT, [0] * 32, [bytes(size) for _, size in windows])
                    compare_state(zero, state, windows, "expected entry", "Spike")
                instruction = instructions.get(pc)
                if instruction is None:
                    raise ValueError(f"Spike PC 0x{pc:08x} is outside the loaded instruction addresses")
                states.append(state)
                if instruction.word == EBREAK:
                    return states
                if checkpoint == MAX_STEPS:
                    raise ValueError(f"Spike did not reach EBREAK within {MAX_STEPS} steps")
                context = f"checkpoint {checkpoint + 1} after {instruction_context(pc, instructions)}"
                verify_memory_access(instruction, registers, windows)
                debugger.expect("rs 1", b":\n")
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        raise ValueError(f"{context}: {error}") from error


def compare_native(runner, work, image, instructions, windows, reference):
    window_args = [str(value) for window in windows for value in window]
    stdout, stderr = run_command([runner, "fixture.bin", str(len(reference) - 1), *window_args],
                                 work, "riscsim")
    lines = stdout.splitlines()
    if not lines or not (match := re.fullmatch(r"text ([0-9a-f]+)", lines[0])) or len(match[1]) % 2:
        raise ValueError("missing or malformed loaded .text report from riscsim")
    verify_text(image, bytes.fromhex(match[1]), "riscsim")
    for checkpoint, expected in enumerate(reference):
        pc = reference[max(0, checkpoint - 1)].pc
        context = instruction_context(pc, instructions)
        try:
            if checkpoint + 1 >= len(lines):
                raise ValueError(f"missing riscsim checkpoint; {stderr.strip() or 'trace ended early'}")
            count, *fields = lines[checkpoint + 1].split()
            if count != str(checkpoint) or len(fields) != 33 + len(windows):
                raise ValueError(f"unexpected riscsim retirement count or field count: {lines[checkpoint + 1]!r}")
            words, memory = fields[:33], fields[33:]
            if not all(HEX_WORD.fullmatch(word) for word in words) or not all(
                re.fullmatch(rf"[0-9a-f]{{{2 * size}}}", data) for (_, size), data in zip(windows, memory)
            ):
                raise ValueError(f"malformed riscsim checkpoint: {lines[checkpoint + 1]!r}")
            native_pc, *registers = (int(word, 16) for word in words)
            actual = State(native_pc, registers, [bytes.fromhex(data) for data in memory])
            compare_state(expected, actual, windows, "Spike", "riscsim")
        except ValueError as error:
            label = "checkpoint 0 (entry at" if checkpoint == 0 else f"checkpoint {checkpoint} (after"
            raise ValueError(f"{label} {context}): {error}") from error
    if len(lines) != len(reference) + 1 or stderr:
        raise ValueError(f"unexpected extra riscsim output; see riscsim.stdout and riscsim.stderr: {stderr.strip()}")


def run_case(case, work, spike, runner, binutils):
    work.mkdir()
    for address, size in case.windows:
        if address % 4 or size % 4 or not (DATA <= address < address + size <= BOOT):
            raise ValueError(f"invalid sampled data window at 0x{address:08x}, size {size}")
    (work / "case.json").write_text(json.dumps({
        "name": case.name, "seed": f"0x{case.seed:08x}" if case.seed is not None else None,
        "max_steps": MAX_STEPS, "windows": {f"0x{address:08x}": size for address, size in case.windows},
    }, indent=2) + "\n", encoding="utf-8")
    image, instructions = read_instructions(work, binutils, case)
    states = trace_spike(spike, work, image, instructions, case.windows)
    compare_native(runner, work, image, instructions, case.windows, states)
    retired = [instructions[state.pc].mnemonic for state in states[:-1]]
    directions = {(mnemonic, after.pc != before.pc + 4)
                  for mnemonic, before, after in zip(retired, states, states[1:]) if mnemonic in BRANCHES}
    print(f"PASS {case.name}: {len(retired)} instructions, {len(states)} checkpoints, "
          f"EBREAK at 0x{states[-1].pc:08x}")
    return set(retired), directions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spike", default="spike", help="pinned, patched Spike v1.1.0 executable")
    parser.add_argument("--runner", required=True, help="path to built riscsim_differential executable")
    parser.add_argument("--case", choices=[case.name for case in CASES], help="replay a single case")
    args = parser.parse_args()
    case_name = "setup"
    try:
        if not sys.platform.startswith("linux"):
            raise ValueError("the Spike debugger comparison requires Linux (including WSL)")
        names = ("as", "ld", "objcopy", "readelf", "objdump")
        spike, runner, *paths = resolve_tools((args.spike, args.runner, *BINUTILS, "riscv64-unknown-elf-objdump"))
        binutils = dict(zip(names, paths))
        output = HERE.parents[1] / "build" / "spike-differential"
        output.mkdir(parents=True, exist_ok=True)
        work = Path(tempfile.mkdtemp(prefix="run-", dir=output))
        print(f"Differential artifacts: {work}", flush=True)
        record_versions(spike, binutils, work)

        directed, directions = set(), set()
        for case in CASES:
            if args.case and case.name != args.case:
                continue
            case_name = case.name
            mnemonics, branches = run_case(case, work / case.name, spike, runner, binutils)
            if case.seed is None:
                directed.update(mnemonics)
                directions.update(branches)
        if not args.case:
            case_name = "directed coverage"
            if missing := SUPPORTED - directed:
                raise ValueError(f"missing retired instructions: {', '.join(sorted(missing))}")
            if missing := {(branch, taken) for branch in BRANCHES for taken in (False, True)} - directions:
                raise ValueError(f"missing branch paths (mnemonic, taken): {sorted(missing)}")
            print(f"PASS directed coverage: {len(directed)}/37 instructions, "
                  f"taken and untaken for all {len(BRANCHES)} branches.")
            print("Retired mnemonics: " + " ".join(sorted(directed)))
    except subprocess.TimeoutExpired as error:
        print(f"FAIL {case_name}: {error.cmd[0]} timed out after {error.timeout:g} seconds", file=sys.stderr)
        return 1
    except (OSError, ValueError) as error:
        print(f"FAIL {case_name}: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
