"""Check a small RV32I fixture against Spike v1.1.0 and fixed expectations."""

import argparse
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent
TEXT = 0x80000000
DATA = 0x80004000
BOOT = 0x80010000
EXPECTED_WORDS = (0x800042B7, 0x80FF8337, 0xF0130313, 0x00630533, 0x0062A223, 0x00100073)
SPIKE_BANNER = "Spike RISC-V ISA Simulator 1.1.0"
HTIF_WARNING = "warning: tohost and fromhost symbols not in ELF; can't communicate with target"
BINUTILS = tuple(f"riscv64-unknown-elf-{name}" for name in ("as", "ld", "objcopy", "readelf"))
TIMEOUT_SECONDS = 10


def run_command(args, cwd, label):
    command = shlex.join(args)
    print(f"+ {command}", flush=True)
    with (cwd / "commands.txt").open("a", encoding="utf-8") as log:
        log.write(command + "\n")

    stdout_path = cwd / f"{label}.stdout"
    stderr_path = cwd / f"{label}.stderr"
    # Open the transcripts before launching so a failed or timed-out process leaves evidence.
    with stdout_path.open("wb") as stdout, stderr_path.open("wb") as stderr:
        result = subprocess.run(
            args, cwd=cwd, stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr,
            timeout=TIMEOUT_SECONDS, env={**os.environ, "LC_ALL": "C"},
        )
    stdout = stdout_path.read_text(encoding="utf-8", errors="replace")
    stderr = stderr_path.read_text(encoding="utf-8", errors="replace")
    if result.returncode:
        raise ValueError(f"{label} exited {result.returncode}\n{stdout}{stderr}")
    return stdout, stderr


def verify_layout(header, text_size):
    for field in (
        r"Class:\s+ELF32", r"Data:\s+.*little endian", r"Type:\s+EXEC\b.*",
        r"Machine:\s+RISC-V", rf"Entry point address:\s+0x{BOOT:x}",
    ):
        if not re.search(rf"^\s*{field}$", header, re.MULTILINE):
            raise ValueError(f"ELF header missing expected field {field!r}")

    loads = re.findall(r"^\s*LOAD\s+(0x[0-9a-f]+(?:\s+0x[0-9a-f]+){4})\s", header, re.MULTILINE)
    segments = sorted(tuple(int(value, 16) for value in load.split()[1:]) for load in loads)
    expected = [(TEXT, TEXT, text_size, text_size), (DATA, DATA, 0, BOOT - DATA), (BOOT, BOOT, 128, 128)]
    if segments != expected:
        raise ValueError(f"unexpected ELF LOAD segments (VMA, LMA, file size, memory size): {segments}")


def verify_fixture_bytes(text_bytes):
    expected_bytes = b"".join(word.to_bytes(4, "little") for word in EXPECTED_WORDS)
    if text_bytes != expected_bytes:
        raise ValueError(f"unexpected .text bytes: {text_bytes.hex(' ')}; expected {expected_bytes.hex(' ')}")


def debugger_case():
    commands = [f"until pc 0 {BOOT:x}", "pc 0", f"until pc 0 {TEXT:x}"]
    expected = [("boot stub PC", BOOT)]

    def checkpoint(name, pc, nonzero_regs, data_values):
        commands.append("pc 0")
        expected.append((f"{name} PC", pc))
        for reg in range(32):
            commands.append(f"reg 0 {reg}")
            expected.append((f"{name} x{reg}", nonzero_regs.get(reg, 0)))
        for offset in range(9):
            address = DATA + offset
            commands.append(f"mem 0 {address:x}")
            expected.append((f"{name} memory at 0x{address:x}", data_values.get(offset, 0)))

    checkpoint("entry", TEXT, {}, {})
    commands.append("rs 4")
    expected.append(("arithmetic step delimiter", None))
    registers = {5: DATA, 6: 0x80FF7F01, 10: 0x01FEFE02}
    checkpoint("before store", TEXT + 16, registers, {})
    commands.append("rs 1")
    expected.append(("store step delimiter", None))
    # At offset 0 the debugger reads eight bytes but prints the low 32 bits.
    checkpoint("before EBREAK", TEXT + 20, registers, {4: 0x80FF7F01, 5: 0x7F, 6: 0x80FF, 7: 0x80})
    commands.append("quit")
    return "\n".join(commands) + "\n", expected


def verify_transcript(transcript, expected):
    lines = transcript.splitlines()
    if lines and lines[0] == HTIF_WARNING:
        lines.pop(0)
    if len(lines) != len(expected):
        raise ValueError(f"expected {len(expected)} debugger lines, got {len(lines)}")
    for (label, value), line in zip(expected, lines):
        if value is None:
            if line != ":":
                raise ValueError(f"{label}: expected ':', got {line!r}")
            continue
        if not re.fullmatch(r"0x[0-9a-f]{8}", line) or int(line, 16) != value:
            raise ValueError(f"{label}: expected 0x{value:08x}, got {line!r}")


def resolve_tools(names):
    paths = [shutil.which(name) for name in names]
    missing = [name for name, path in zip(names, paths) if path is None]
    if missing:
        raise ValueError(f"missing tools: {', '.join(missing)}")
    return [str(Path(path).resolve()) for path in paths]


def record_versions(spike, binutils, work):
    _, help_text = run_command([spike, "--help"], work, "spike-help")
    banner = help_text.splitlines()
    if not banner or banner[0] != SPIKE_BANNER:
        raise ValueError(f"expected {SPIKE_BANNER!r} from spike --help")
    versions = [banner[0]]
    for label, tool in binutils.items():
        stdout, _ = run_command([tool, "--version"], work, f"{label}-version")
        version = stdout.splitlines()
        if not version or not version[0].startswith("GNU "):
            raise ValueError(f"expected a GNU binutils version from {tool} --version")
        versions.append(version[0])
    (work / "versions.txt").write_text("\n".join(versions) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spike", default="spike", help="Spike v1.1.0 executable or path")
    args = parser.parse_args()
    try:
        spike, assembler, linker, objcopy, readelf = resolve_tools((args.spike, *BINUTILS))

        output = HERE.parents[2] / "build" / "spike-proof"
        output.mkdir(parents=True, exist_ok=True)
        work = Path(tempfile.mkdtemp(prefix="run-", dir=output))
        print(f"Proof artifacts: {work}", flush=True)

        record_versions(spike, dict(zip(("as", "ld", "objcopy", "readelf"),
                                        (assembler, linker, objcopy, readelf))), work)

        run_command([assembler, "-march=rv32i", "-mabi=ilp32", "-mno-relax", "-mlittle-endian",
                     "-I", str(HERE), "-o", "fixture.o", str(HERE / "fixture.S")], work, "assemble")
        run_command([linker, "-m", "elf32lriscv", "--no-relax", "-T", str(HERE / "fixture.ld"),
                     "-o", "fixture.elf", "fixture.o"], work, "link")
        run_command([objcopy, "-j", ".text", "-O", "binary", "fixture.elf", "fixture.bin"], work, "extract-text")
        header, _ = run_command([readelf, "-h", "-l", "-W", "fixture.elf"], work, "layout")
        text_bytes = (work / "fixture.bin").read_bytes()
        verify_layout(header, len(text_bytes))
        verify_fixture_bytes(text_bytes)

        commands, expected = debugger_case()
        (work / "debugger.txt").write_bytes(commands.encode("ascii"))
        stdout, stderr = run_command([spike, "--isa=rv32i", "--priv=m", "-p1", "-m0x80000000:0x20000",
                                      "-d", "--debug-cmd=debugger.txt", "fixture.elf"], work, "spike")
        if stdout:
            raise ValueError(f"unexpected Spike stdout: {stdout!r}")
        verify_transcript(stderr, expected)
    except subprocess.TimeoutExpired as error:
        print(f"FAIL: {error.cmd[0]} timed out after {error.timeout:g} seconds", file=sys.stderr)
        return 1
    except (OSError, ValueError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1

    print("PASS: Spike ELF, entry, registers, PC, and memory matched fixed expectations before EBREAK.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
