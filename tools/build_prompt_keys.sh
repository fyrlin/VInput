#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds kbm_prompt_keys.elf, which CHANGES the memory of the running game while it runs. Sends and runs nothing.
# usage: build_prompt_keys.sh SDK_DIR OUTPUT_DIR
set -euo pipefail
usage='usage: build_prompt_keys.sh SDK_DIR OUTPUT_DIR'
sdk=$(realpath "${1:?$usage}")
out=$(realpath -m "${2:?$usage}")
cd "$(dirname "$0")/.."
[[ -f $sdk/KBM_SDK ]] || { echo "Use an SDK from tools/prepare_ps5_sdk.sh" >&2; exit 1; }
tools/tab_agent.sh "$sdk/bin/prospero-clang++" "$sdk/bin/ld.lld" "$sdk/bin/llvm-objcopy" "$out"
version=$(sed -n 's/^project(kbm_workbench VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
mkdir -p "$out"
flags=(-std=c++20 -Wall -Wextra -Werror -Iinclude "-ffile-prefix-map=$PWD=.")
"$sdk/bin/prospero-clang++" "${flags[@]}" -Oz -fPIC -ffreestanding -fno-builtin -fno-stack-protector -fno-jump-tables -mno-red-zone -mno-avx \
    -fomit-frame-pointer -mllvm -inline-threshold=0 \
    -fno-exceptions -fno-rtti -fcf-protection=none -fno-asynchronous-unwind-tables -c src/gfx/menu_agent.cpp -o "$out/menu_agent.o"
"$sdk/bin/ld.lld" -m elf_x86_64 -T tools/menu_agent.ld -e kbm_menu_entry --no-undefined "$out/menu_agent.o" -o "$out/menu_agent.elf"
"$sdk/bin/llvm-objcopy" -O binary -j .text "$out/menu_agent.elf" "$out/menu_agent.bin"
python3 -I - "$out/menu_agent.bin" "$out/agent_code.inc" <<'PY'
import sys
code = open(sys.argv[1], "rb").read()
marker = (0x4B424D5F424F5821).to_bytes(8, "little")
# The smaller of the two places in the game (agent_places in include/kbm/gfx/menu_agent.hpp). If both are taken, it still
# goes into the unused end of the code, in front of our camera code, as long as it has no more than 8416 bytes.
most = 0x0673D0B0 - 0x0673A970
if len(code) > most:
    sys.exit(f"The function for the game has {len(code)} bytes. Only {most} fit")
if code.count(marker) != 1 or len(code) < 100 or code[0] != 0xE9 or code[32:36] != bytes.fromhex("4889d9e9"):
    sys.exit(f"The function for the game looks wrong: {len(code)} bytes, {code.count(marker)} markers")
with open(sys.argv[2], "w") as f:
    f.write("#include <cstdint>\nstatic const std::uint8_t agent_code[] = {" + ",".join(map(str, code)) + "};\n")
print(f"function for the game: {len(code)} bytes of {most}")
PY
"$sdk/bin/prospero-clang++" "${flags[@]}" -O2 "-DKBM_VERSION=\"$version\"" -Iplatform/console -Iplatform/usb -Iapps/console -I"$out" \
    apps/console/prompt_keys_main.cpp platform/console/icons/game_memory.cpp src/gfx/prompt_keys.cpp src/gfx/key_shapes.cpp src/gfx/menu_list.cpp src/gfx/menu_rows.cpp src/gfx/settings_tab.cpp \
    src/config.cpp src/game.cpp src/input.cpp src/json.cpp src/layouts.cpp src/snapshot.cpp src/types.cpp src/ui.cpp src/truekeys/*.cpp -o "$out/kbm_prompt_keys.elf"
"$sdk/bin/prospero-strip" "$out/kbm_prompt_keys.elf"
sha256sum "$out/kbm_prompt_keys.elf"
