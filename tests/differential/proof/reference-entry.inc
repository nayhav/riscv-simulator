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
