    .option norvc
    .option norelax
    .text
    .globl _start
_start:
    addi x1, x0, 10
    addi x10, x0, 0
loop:
    add  x10, x10, x1
    addi x1, x1, -1
    bne  x1, x0, loop
    lui  x5, 0x80004
    sw   x10, 0(x5)
    ebreak
