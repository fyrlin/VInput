#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds kbm_icons.elf, which looks for the button pictures in the running game, and kbm_menus.elf, which
# lists the menus it has loaded, and kbm_code.elf, which copies its code to the PC, and
# kbm_snapshot.elf, which copies the memory behind the open menus. None changes anything in the game. Sends and runs nothing.
# usage: build_icon_finder.sh SDK_DIR OUTPUT_DIR
set -euo pipefail
usage='usage: build_icon_finder.sh SDK_DIR OUTPUT_DIR'
sdk=$(realpath "${1:?$usage}")
out=$(realpath -m "${2:?$usage}")
cd "$(dirname "$0")/.."
[[ -f $sdk/KBM_SDK ]] || { echo "Use an SDK from tools/prepare_ps5_sdk.sh" >&2; exit 1; }
version=$(sed -n 's/^project(kbm_workbench VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
sources=(platform/console/icons/game_memory.cpp src/gfx/{icon_movie,movie_search,search_report,menu_list,menu_snapshot}.cpp)
if grep -nE 'copyin|kernel_set|kernel_write|ptrace|mprotect' "${sources[@]}" apps/console/{icons,menus,code,snapshot}_main.cpp include/kbm/gfx/{icon_movie,movie_search,search_report,menu_list,menu_snapshot}.hpp platform/console/icons/*.hpp; then
    echo "The finder must not be able to change anything" >&2; exit 1
fi
mkdir -p "$out"
for name in icons menus code snapshot; do
"$sdk/bin/prospero-clang++" -std=c++20 -O2 -Wall -Wextra -Werror -ffile-prefix-map="$PWD"=. "-DKBM_VERSION=\"$version\"" \
    -Iinclude -Iplatform/console "apps/console/${name}_main.cpp" "${sources[@]}" -o "$out/kbm_$name.elf"
"$sdk/bin/prospero-strip" "$out/kbm_$name.elf"
sha256sum "$out/kbm_$name.elf"
done
