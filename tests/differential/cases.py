"""Directed inputs and the fixed-seed assembly generator."""

from dataclasses import dataclass
from pathlib import Path
import random

from proof.run import BOOT, DATA


HERE = Path(__file__).resolve().parent
REGISTER_OPS = ("add", "sub", "sll", "slt", "sltu", "xor", "srl", "sra", "or", "and")
IMMEDIATE_OPS = ("addi", "slti", "sltiu", "xori", "ori", "andi")
SHIFT_OPS = ("slli", "srli", "srai")
MEMORY_WIDTHS = {"lb": 1, "lh": 2, "lw": 4, "lbu": 1, "lhu": 2, "sb": 1, "sh": 2, "sw": 4}
BRANCHES = ("beq", "bne", "blt", "bge", "bltu", "bgeu")
SUPPORTED = set((*REGISTER_OPS, *IMMEDIATE_OPS, *SHIFT_OPS, *MEMORY_WIDTHS, *BRANCHES,
                 "lui", "auipc", "jal", "jalr"))
SEEDS = (0x00000001, 0x13579BDF, 0x5EED5EED, 0xC0FFEE42)
MAX_STEPS = 128


@dataclass(frozen=True)
class Case:
    name: str
    windows: tuple[tuple[int, int], ...]
    seed: int | None = None

    def source(self):
        if self.seed is not None:
            return generate(self.seed)
        directory = HERE / ("proof" if self.name == "fixture" else "fixtures")
        return (directory / f"{self.name}.S").read_text(encoding="ascii")


CASES = (
    Case("fixture", ((DATA, 12),)),
    Case("arithmetic", ((DATA, 8),)),
    Case("control", ((DATA, 8),)),
    Case("memory", ((DATA, 16), (DATA + 0xFF8, 16), (BOOT - 8, 8))),
    *(Case(f"seed-{seed:08x}", ((DATA, 32),), seed) for seed in SEEDS),
)


def generate(seed):
    rng = random.Random(seed)
    lines = [
        f"# Seed: 0x{seed:08x}",
        ".option norvc", ".option norelax", ".text", ".globl fixture_start", "fixture_start:",
        "    lui x30, 0x80004",
        "    addi x30, x30, 4",
    ]
    for register in range(1, 13):
        lines.append(f"    lui x{register}, {rng.randrange(1 << 20)}")
        lines.append(f"    addi x{register}, x{register}, {rng.randrange(-2048, 2048)}")

    def register():
        return f"x{rng.randrange(13)}"

    for block in range(6):
        # Every branch moves forward across at most two operations. No generated
        # operation can change the data base register, including under aliasing.
        for slot in range(8):
            if slot == 4:
                branch = rng.choice(BRANCHES)
                lines.append(f"    {branch} {register()}, {register()}, .Lblock{block}")
            if slot == 6:
                lines.append(f".Lblock{block}:")
            rd, rs1 = register(), register()
            group = rng.randrange(4)
            if group == 0:
                instruction = f"{rng.choice(REGISTER_OPS)} {rd}, {rs1}, {register()}"
            elif group == 1:
                instruction = f"{rng.choice(IMMEDIATE_OPS)} {rd}, {rs1}, {rng.randrange(-2048, 2048)}"
            elif group == 2:
                instruction = f"{rng.choice(SHIFT_OPS)} {rd}, {rs1}, {rng.randrange(32)}"
            else:
                mnemonic = rng.choice(tuple(MEMORY_WIDTHS))
                width = MEMORY_WIDTHS[mnemonic]
                offset = rng.randrange(24 // width) * width
                instruction = f"{mnemonic} {rd}, {offset}(x30)"
            lines.append(f"    {instruction}")
    lines.extend(("    ebreak", '    .include "reference-entry.inc"'))
    return "\n".join(lines) + "\n"
