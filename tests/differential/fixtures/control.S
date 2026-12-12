    .option norvc
    .option norelax

    .macro test_branch op, taken_lhs, taken_rhs, untaken_lhs, untaken_rhs
    \op \taken_lhs, \taken_rhs, 1f
    addi x20, x20, 4
1:  \op \untaken_lhs, \untaken_rhs, 2f
    addi x20, x20, 1
2:
    .endm

    .text
    .globl fixture_start
fixture_start:
    addi x1, x0, -1
    addi x2, x0, 1
    addi x3, x0, 1
    test_branch beq,  x2, x3, x1, x2
    test_branch bne,  x1, x2, x2, x3
    test_branch blt,  x1, x2, x2, x1
    test_branch bge,  x2, x1, x1, x2
    test_branch bltu, x2, x1, x1, x2
    test_branch bgeu, x1, x2, x2, x1

    addi x4, x0, 2
1:  addi x4, x4, -1
    bne  x4, x0, 1b           # A taken backward branch, then fall-through

    jal  x6, .Lcallee
    jal  x0, .Lreturned
.Lcallee:
    addi x7, x6, 1
    jalr x0, 0(x7)            # Return through a pointer with bit zero set
.Lreturned:
    auipc x8, 0
    jalr  x8, 13(x8)          # Uses old x8, clears bit zero, writes link to x8
    addi  x20, x20, 4
    addi  x9, x8, 0
    jal   x0, .Lforward
.Lback:
    jal   x0, .Ldone
.Lforward:
    jal   x10, .Lback         # Negative JAL offset with a nonzero link register
.Ldone:
    ebreak

    .include "reference-entry.inc"
