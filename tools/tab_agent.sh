#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes tab_code.inc: the machine code of src/gfx/tab_agent.cpp, for the console's program and for the tests.
# usage: tab_agent.sh COMPILER LINKER OBJCOPY OUTPUT_DIR
set -euo pipefail
compiler=${1:?} linker=${2:?} objcopy=${3:?} out=$(realpath -m "${4:?}")
cd "$(dirname "$0")/.."
mkdir -p "$out"
"$compiler" -std=c++20 -Wall -Wextra -Werror -Iinclude "-ffile-prefix-map=$PWD=." -Os -fPIC -ffreestanding -fno-builtin -fno-stack-protector -fno-jump-tables \
    -mno-red-zone -mno-avx -fomit-frame-pointer -fno-exceptions -fno-rtti -fcf-protection=none -fno-asynchronous-unwind-tables -c src/gfx/tab_agent.cpp -o "$out/tab_agent.o"
"$linker" -m elf_x86_64 -static -T tools/tab_agent.ld -e kbm_tab_entry --no-undefined "$out/tab_agent.o" -o "$out/tab_agent.elf"
"$objcopy" -O binary -j .text "$out/tab_agent.elf" "$out/tab_agent.bin"
python3 -I - "$out/tab_agent.bin" "$out/tab_code.inc" <<'PY'
import sys
code = open(sys.argv[1], "rb").read()
# The ways in, as in TabEntry: mov rdi, r13; mov rdi, r12; mov r15, rcx; jmp; sub rdi, 0x60; jmp, jmp, jmp; push rdi, rsi, rsi; mov rdi, [rbp - 0x28]
for at, begin in ((0, "4c89ef"), (32, "4c89e7"), (80, "4989cf"), (144, "e9"), (160, "4883ef60"), (176, "e9"), (192, "e9"), (208, "e9"), (224, "575656"), (256, "488b7dd8")):
    if not code[at:].startswith(bytes.fromhex(begin)) or (at and code[at - 1] != 0xCC):
        sys.exit(f"The function for the game looks wrong at {at}: {code[at:at + 8].hex()}")
with open(sys.argv[2], "w") as f:
    f.write("#include <cstdint>\nstatic const std::uint8_t tab_code[] = {" + ",".join(map(str, code)) + "};\n")
print(f"function for the game: {len(code)} bytes of 3552")
PY
