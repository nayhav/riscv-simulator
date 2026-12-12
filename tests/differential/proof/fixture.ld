OUTPUT_ARCH(riscv)
ENTRY(reference_entry)

PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    boot PT_LOAD FLAGS(5);
}

SECTIONS
{
    .text 0x80000000 : { *(.text) } :text
    .bss 0x80004000 (NOLOAD) : { *(.bss) } :data
    .boot 0x80010000 : { *(.boot) } :boot
}
