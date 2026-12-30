#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the two virtual controller tests, the playable version, the same with mouse measurement and the one that changes the game for native aiming, for the console. Sends and runs nothing. docs/PAD-TEST.md
#
# usage: build_pad_test.sh SDK_DIR OUTPUT_DIR [PROFILE.cfg]   (the profile is built in)
# KBM_PROMPTS_ELF=FILE: also vinput.elf, the one file for players, which carries that program (tools/build_prompt_keys.sh)
set -euo pipefail
usage='usage: build_pad_test.sh SDK_DIR OUTPUT_DIR [PROFILE.cfg]'
sdk=$(realpath "${1:?$usage}")
out=$(realpath -m "${2:?$usage}")
profile=${3:+$(realpath "$3")}
root=$(realpath "$(dirname "$0")/..")
[[ -f $sdk/KBM_SDK ]] || { echo "Use an SDK from tools/prepare_ps5_sdk.sh: v0.50 as released does not start on firmware 14.40" >&2; exit 1; }
version=$(sed -n 's/^project(kbm_workbench VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
cd "$root"
{ echo 'R"KBM_PROFILE('; [[ -z $profile ]] || cat "$profile"; echo ')KBM_PROFILE"'; } > "$work/profile.inc"
[[ -n $profile ]] || echo '""' > "$work/profile.inc"
build() { "$sdk/bin/prospero-clang++" -std=c++20 -O2 -Wall -Wextra -Werror -ffile-prefix-map="$root"=. "-DKBM_VERSION=\"$version\"" \
    -Iinclude -Iplatform/usb -Iplatform/console -Iapps/console -I"$work" "$@"; }
prompts=${KBM_PROMPTS_ELF:+$(realpath "$KBM_PROMPTS_ELF")}
pids=()
for source in src/*.cpp src/usb/*.cpp src/truekeys/*.cpp src/mnk/*.cpp src/gta6/*.cpp platform/usb/*.cpp platform/console/*.cpp apps/console/diagnostic.cpp apps/console/pad_test.cpp; do
    build -c "$source" -o "$work/$(echo "${source%.cpp}" | tr / _).o" & pids+=($!)
done
for keys in 0 1 2 3 4; do build -DKBM_PAD_KEYS=$keys -c apps/console/pad_main.cpp -o "$work/main$keys.obj" & pids+=($!); done
[[ -z $prompts ]] || { cp "$prompts" "$work/prompts.elf"; build -DKBM_PAD_KEYS=4 "-DKBM_ALONE=\"$work/prompts.elf\"" -c apps/console/pad_main.cpp -o "$work/main5.obj" & pids+=($!); }
build -c platform/console/game/game_process.cpp -o "$work/game_process.obj" & pids+=($!)
for pid in "${pids[@]}"; do wait "$pid"; done
mkdir -p "$out"
programs=(0:kbm_pad_steps 1:kbm_pad_keys 2:kbm_play 3:kbm_aim 4:kbm_native ${prompts:+5:vinput})
for program in "${programs[@]}"; do
    extra=()
    [[ $program != [45]:* ]] || extra=("$work/game_process.obj")  # no other program can change the game
    build "$work/main${program%%:*}.obj" "${extra[@]}" "$work"/*.o -o "$out/${program#*:}.elf"
    "$sdk/bin/prospero-strip" "$out/${program#*:}.elf"
done
cd "$out" && sha256sum kbm_pad_steps.elf kbm_pad_keys.elf kbm_play.elf kbm_aim.elf kbm_native.elf ${prompts:+vinput.elf} | tee SHA256SUMS
cp "$sdk/KBM_SDK" SDK
echo "built, not run; SDK: $(cat SDK)"
