/* Plain code for src/gfx/menu_agent.cpp: it starts with the two ways in, and nothing else is allowed in it. */
SECTIONS
{
    . = 0;
    .text : { *(.text.entry) *(.text*) }
    .rest : { *(.rodata*) *(.data*) *(.bss*) *(.got*) *(.plt*) }
    ASSERT(SIZEOF(.rest) == 0, "the function in the game must not have data")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}
