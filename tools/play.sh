#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Starts the mod and the key prompts of the folder this file is in, with a new log in the home folder.
# usage: play.sh CONSOLE_IP [code]     code: first copy the game's code to ~/gta-code-N.bin (it changes nothing)
set -euo pipefail
ip=${1:?usage: play.sh CONSOLE_IP [code]}
[[ $ip =~ ^[A-Za-z0-9.-]+$ ]] || { echo "That is not an address: $ip" >&2; exit 1; }
[[ ${2:-} == "" || ${2:-} == code ]] || { echo "usage: play.sh CONSOLE_IP [code]" >&2; exit 1; }
cd "$(dirname "$(realpath "$0")")/.."
sha256sum -c --quiet SHA256SUMS || { echo "The files of this version are damaged." >&2; exit 1; }
free() { local n=1; while compgen -G "$HOME/$1-$n.*" >/dev/null; do n=$((n + 1)); done; echo "$HOME/$1-$n"; }
command -v pgrep >/dev/null || { echo "pgrep is missing: cannot tell whether a viewer is still open." >&2; exit 1; }
if pgrep -f 'diag_view[.]py .*--send' >/dev/null; then
    echo "The viewer of an earlier session is still open. Press F10 in the game if the mod runs, then Ctrl+C in that terminal." >&2; exit 1
fi
echo "Version: $(basename "$PWD") ($(cat COMMIT))"
if [[ ${2:-} == code ]]; then
    file=$(free gta-code).bin
    python3 -B tools/copy_code.py "$ip:9021" kbm_code.elf "$file"
    [[ -s $file ]] || echo "Going on without the copy."
fi
log=$(free native-prompts).jsonl
echo "Log: $log"
exec python3 -B tools/diag_view.py --web --connect "$ip:9021" --send kbm_native.elf --prompts kbm_prompt_keys.elf --log "$log"
