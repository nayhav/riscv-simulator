    .option norvc
    .option norelax
    .text
    .globl fixture_start
fixture_start:
    lui   x1, 0x80000        # INT32_MIN
    addi  x2, x0, -1         # UINT32_MAX
    addi  x3, x0, 1
    addi  x4, x0, 31
    addi  x5, x0, 32
    addi  x6, x0, 63
    add   x7, x2, x3         # Wrap to zero
    sub   x8, x0, x3         # Wrap to UINT32_MAX
    addi  x9, x1, -1         # Wrap to INT32_MAX
    add   x0, x1, x3
    slt   x10, x1, x3
    sltu  x11, x1, x3
    slt   x12, x3, x2
    sltu  x13, x3, x2
    xor   x14, x1, x2
    or    x15, x1, x3
    and   x16, x1, x2
    sll   x17, x3, x4
    sll   x18, x3, x5         # Count masked to zero
    srl   x19, x1, x6         # Count masked to 31
    srl   x20, x1, x5
    sra   x21, x1, x6
    sra   x22, x1, x0
    addi  x23, x0, -2048
    addi  x24, x0, 2047
    slti  x25, x23, 2047
    slti  x26, x24, -2048
    sltiu x27, x24, -2048     # Sign extension precedes unsigned comparison
    sltiu x28, x2, -1
    xori  x29, x1, -2048
    ori   x30, x3, -2048
    andi  x31, x2, 2047
    slli  x7, x3, 31
    slli  x8, x2, 0
    srli  x9, x1, 31
    srli  x10, x1, 0
    srai  x11, x1, 31
    srai  x12, x1, 0
    lui   x13, 0xfffff
    auipc x14, 0x80000       # PC-relative addition wraps
    auipc x15, 0xfffff
    ebreak

    .include "reference-entry.inc"
