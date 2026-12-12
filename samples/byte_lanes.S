    .option norvc
    .option norelax
    .text
    .globl _start
_start:
    lui  x5, 0x80004
    lui  x6, 0x80ff8
    addi x6, x6, -255
    sw   x6, 0(x5)
    lb   x10, 2(x5)
    lbu  x11, 2(x5)
    lh   x12, 2(x5)
    lhu  x13, 2(x5)
    lw   x14, 0(x5)
    ebreak
