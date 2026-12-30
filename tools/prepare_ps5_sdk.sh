#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Gets the PS5 Payload SDK this project builds with. Runs nothing on a console.
#
# Release v0.50 cannot start on firmware 14.40: its startup code knows versions up to 14.22 and
# ends the program before main() on any other. The commit below adds 14.23, 14.40 and 14.42 and
# changes nothing but startup code, so only that is replaced.
#
# usage: prepare_ps5_sdk.sh DIRECTORY     (new or empty; needs curl, git, unzip, make, clang, lld)
set -euo pipefail
release=2993a69e52fea04a32bf1753318fc60b3f918ab635bdf946870e7d1849557bb2
commit=dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0
into=$(realpath -m "${1:?usage: prepare_ps5_sdk.sh DIRECTORY}")
[[ ! -e $into || -z $(ls -A "$into") ]] || { echo "$into is not empty" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -fsSL -o "$work/sdk.zip" https://github.com/ps5-payload-dev/sdk/releases/download/v0.50/ps5-payload-sdk.zip
echo "$release  $work/sdk.zip" | sha256sum -c --quiet
unzip -q "$work/sdk.zip" -d "$work"
git clone -q https://github.com/ps5-payload-dev/sdk.git "$work/source"
git -C "$work/source" checkout -q "$commit"
# The SDK's own builds use clang 18. Its issue 96 suspects newer ones of breaking the startup
# code; that is not proven (the build that failed also lacked the firmware), but 18 is safer.
clang=$(command -v clang-18 || ls /usr/lib/llvm18/bin/clang 2>/dev/null || command -v clang)
make -s -C "$work/source/crt" install CC="$clang" DESTDIR="$work/ps5-payload-sdk" >/dev/null
echo "v0.50 with startup code from $commit, built with $("$clang" --version | head -1)" > "$work/ps5-payload-sdk/KBM_SDK"
mkdir -p "$into"
cp -a "$work/ps5-payload-sdk/." "$into"
echo "ready: $into ($(cat "$into/KBM_SDK"))"
