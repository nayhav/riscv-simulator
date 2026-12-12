    .option norvc
    .option norelax

    .text
    .globl fixture_start
fixture_start:
    lui  t0, 0x80004        # t0 = data base
    lui  t1, 0x80ff8
    addi t1, t1, -255       # t1 = 0x80ff7f01
    add  a0, t1, t1         # a0 = 0x01fefe02 after RV32 wraparound
    sw   t1, 4(t0)          # bytes 01 7f ff 80 at data base + 4
    ebreak                 # final observation point

    .include "reference-entry.inc"
