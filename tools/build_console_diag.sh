#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the two diagnostic programs for the console. Sends and runs nothing. docs/DIAGNOSTIC.md
#
# usage: build_console_diag.sh SDK_DIR OUTPUT_DIR
set -euo pipefail
usage='usage: build_console_diag.sh SDK_DIR OUTPUT_DIR'
sdk=$(realpath "${1:?$usage}")
out=$(realpath -m "${2:?$usage}")
root=$(realpath "$(dirname "$0")/..")
[[ -f $sdk/KBM_SDK ]] || { echo "Use an SDK from tools/prepare_ps5_sdk.sh: v0.50 as released does not start on firmware 14.40" >&2; exit 1; }
version=$(sed -n 's/^project(kbm_workbench VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
cd "$root"  # so that no path of this computer ends up in the programs
build() { "$sdk/bin/prospero-clang++" -std=c++20 -O2 -Wall -Wextra -Werror -ffile-prefix-map="$root"=. "-DKBM_VERSION=\"$version\"" \
    -Iinclude -Iplatform/usb -Iplatform/console -Iapps/console "$@"; }
pids=()
for source in src/*.cpp src/usb/*.cpp src/truekeys/*.cpp src/mnk/*.cpp src/gta6/*.cpp platform/usb/*.cpp platform/console/*.cpp apps/console/diagnostic.cpp; do
    build -c "$source" -o "$work/$(echo "${source%.cpp}" | tr / _).o" & pids+=($!)
done
for watch in 0 1; do build -DKBM_DIAG_WATCH=$watch -c apps/console/main.cpp -o "$work/main$watch.obj" & pids+=($!); done
for pid in "${pids[@]}"; do wait "$pid"; done
mkdir -p "$out"
for program in 0:kbm_diag_list 1:kbm_diag_watch; do
    build "$work/main${program%%:*}.obj" "$work"/*.o -o "$out/${program#*:}.elf"
    "$sdk/bin/prospero-strip" "$out/${program#*:}.elf"
done
cd "$out" && sha256sum kbm_diag_list.elf kbm_diag_watch.elf | tee SHA256SUMS
cp "$sdk/KBM_SDK" SDK
echo "built, not run; SDK: $(cat SDK)"
