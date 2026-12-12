    .option norvc
    .option norelax
    .text
    .globl fixture_start
fixture_start:
    lui  x5, 0x80005
    addi x5, x5, -2048        # Data base + 0x800
    lui  x6, 0x80ff8
    addi x6, x6, -255         # 0x80ff7f01
    sw   x6, -2048(x5)
    lw   x7, -2048(x5)
    lb   x8, -2045(x5)
    lbu  x9, -2045(x5)
    lh   x10, -2046(x5)
    lhu  x11, -2046(x5)
    lb   x12, -2047(x5)
    lh   x13, -2048(x5)
    sb   x6, -2045(x5)        # Overwrite only the top byte
    sh   x6, -2048(x5)        # Overwrite only the bottom halfword
    lw   x14, -2048(x5)
    lw   x0, -2048(x5)

    sw   x6, 2044(x5)
    sh   x6, 2046(x5)
    sb   x6, 2047(x5)
    lw   x15, 2044(x5)
    lh   x16, 2046(x5)
    lb   x17, 2047(x5)

    lui  x18, 0x80010
    sw   x6, -4(x18)          # Last aligned word in simulator RAM
    lhu  x19, -2(x18)
    lbu  x20, -1(x18)
    ebreak

    .include "reference-entry.inc"
