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

    .bss
    .balign 4
    .zero 0xc000

    .section .boot,"ax",@progbits
    .balign 4
    .globl reference_entry
reference_entry:
    # Spike's reset ROM supplies boot arguments. Start the fixture from zeros.
    .irp n,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    addi x\n, x0, 0
    .endr
    jal x0, fixture_start
