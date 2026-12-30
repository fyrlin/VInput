#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds what players get, from the commit that is checked out: the program, the guide and the web page in one archive, and the source
# in another, as the GPL asks for. The source has no history, because that has mail addresses. Sends, uploads and runs nothing.
# usage: build_release.sh SDK_DIR OUTPUT_DIR     (OUTPUT_DIR: new)
set -euo pipefail
usage='usage: build_release.sh SDK_DIR OUTPUT_DIR'
sdk=$(realpath "${1:?$usage}")
out=$(realpath -m "${2:?$usage}")
cd "$(dirname "$0")/.."
[[ ! -e $out ]] || { echo "$out is there already" >&2; exit 1; }
[[ -z $(git status --porcelain) ]] || { echo "Commit first: the source archive is made from the commit" >&2; exit 1; }
version=$(sed -n 's/^project(kbm_workbench VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
name=VInput-$version
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
tools/build_prompt_keys.sh "$sdk" "$work/prompts"
KBM_PROMPTS_ELF=$work/prompts/kbm_prompt_keys.elf tools/build_pad_test.sh "$sdk" "$work/elf"
into=$out/$name
mkdir -p "$into/tools" "$into/ui/web"
cp "$work/elf/vinput.elf" "$into/vinput-$version.elf"
cp LICENSE release/GUIDE.md release/CREDITS.md release/page.png release/tab.jpg release/weapon-wheel.jpg tools/start.py "$into"
cp tools/diag_view.py tools/prompt_keys.py "$into/tools"
python3 -I -c 'import re,sys; s=open("tools/diag_view.py").read(); print(*sorted(set(re.findall(r"\"([\w-]+\.(?:html|css|js))\"", s))), sep="\n")' | while read -r f; do cp "ui/web/$f" "$into/ui/web"; done
git archive --format=zip --prefix="$name-source/" -o "$out/$name-source.zip" HEAD
(cd "$into" && find . -type f ! -name SHA256SUMS -printf '%P\n' | LC_ALL=C sort | xargs sha256sum > SHA256SUMS)
python3 -I - "$out" "$name" <<'PY'
import pathlib, sys, zipfile
out, name = pathlib.Path(sys.argv[1]), sys.argv[2]
with zipfile.ZipFile(out / f"{name}.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for p in sorted((out / name).rglob("*")):
        if p.is_file():
            z.write(p, p.relative_to(out))
PY
(cd "$out" && sha256sum "$name.zip" "$name-source.zip" | tee SHA256SUMS)
echo "ready, from $(git rev-parse --short HEAD): $out"
