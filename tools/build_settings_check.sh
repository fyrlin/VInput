#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds kbm_settings_check.elf, which only writes a few small files of its own on the console. Sends and runs nothing.
# usage: build_settings_check.sh SDK_DIR OUTPUT_DIR
set -euo pipefail
usage='usage: build_settings_check.sh SDK_DIR OUTPUT_DIR'
sdk=$(realpath "${1:?$usage}")
out=$(realpath -m "${2:?$usage}")
cd "$(dirname "$0")/.."
[[ -f $sdk/KBM_SDK ]] || { echo "Use an SDK from tools/prepare_ps5_sdk.sh" >&2; exit 1; }
version=$(sed -n 's/^project(kbm_workbench VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
mkdir -p "$out"
"$sdk/bin/prospero-clang++" -std=c++20 -O2 -Wall -Wextra -Werror "-ffile-prefix-map=$PWD=." "-DKBM_VERSION=\"$version\"" -Iinclude -Iapps/console \
    apps/console/settings_check_main.cpp src/config.cpp src/config_file.cpp src/types.cpp -o "$out/kbm_settings_check.elf"
"$sdk/bin/prospero-strip" "$out/kbm_settings_check.elf"
sha256sum "$out/kbm_settings_check.elf"
