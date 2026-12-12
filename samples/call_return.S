    .option norvc
    .option norelax
    .text
    .globl _start
_start:
    addi x10, x0, 40
    jal  x1, add_two
    ebreak
add_two:
    addi x10, x10, 2
    jalr x0, 0(x1)
