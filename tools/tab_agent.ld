/* Plain code for src/gfx/tab_agent.cpp, for one fixed place in GTA VI 01.002.001 (include/kbm/gfx/tab_agent.hpp).
   All numbers count from the start of the game's image. */
kbm_tab_box = 0x0E0E4000;
/* Where the game goes on after each of the five ways in */
kbm_game_tabs_go_on = 0x051D251A;
kbm_game_rows_go_on = 0x052BF08F;
kbm_game_text_go_on = 0x01F6B357;
kbm_game_text_found = 0x01F6B3E1;
kbm_game_after_tabs = 0x052BE1A0;
kbm_game_way_out_go_on = 0x08CFCAA6;
kbm_game_scheme_go_on = 0x052B3FFA;
/* Functions and tables of the game */
kbm_game_new = 0x0006B700;
kbm_game_make_tab = 0x00AB31A0;
kbm_game_add_tab = 0x021C6600;
kbm_game_more_groups = 0x0301F040;
kbm_game_more_rows = 0x05276980;
kbm_game_tell = 0x0241B340;
kbm_game_new_lines = 0x08C2CD50;
kbm_game_to_line = 0x08C2CED0;
kbm_game_fill_scheme = 0x052B3AC0;
kbm_game_ui_manager = 0x0E76F540;
kbm_game_tab_table = 0x0A0DD8C0;
kbm_game_tab_second = 0x0A0CCF00;
kbm_game_menu_table = 0x0A0C5038;
SECTIONS
{
    . = 0x0860FEA0;
    .text : { *(.text.entry) *(.text*) }
    .rest : { *(.rodata*) *(.data*) *(.bss*) *(.got*) *(.plt*) }
    ASSERT(SIZEOF(.rest) == 0, "the function in the game must not have data")
    ASSERT(SIZEOF(.text) <= 0x08610C80 - 0x0860FEA0, "the function in the game is too big for its place")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}
