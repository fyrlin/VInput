#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts VInput on the PS5 and opens its web page on this computer.

usage: python start.py [PS5 ADDRESS]      for example: python start.py 192.168.1.50
"""
import ipaddress
import os
from pathlib import Path
import re
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "tools"))
LOADER = 9021


def address(argv):
    """From the command, or asked for. The last one is kept beside this file."""
    kept = HERE / "ps5-address.txt"
    try:
        last = kept.read_text().strip()
    except OSError:
        last = ""
    if len(argv) > 1:
        host = argv[1]
    else:
        host = input(f"Address of your PS5{f' [{last}]' if last else ''}: ").strip() or last
    try:
        ipaddress.IPv4Address(host)
    except ValueError:
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9.-]{0,250}", host) or re.fullmatch(r"[0-9.]+", host):
            sys.exit(f"That is not an address: {host!r}. On the PS5: Settings > Network > View Connection Status.")
    try:
        kept.write_text(host + "\n")
    except OSError:
        pass
    return host


def main():
    if len(sys.argv) > 2 or sys.argv[1:] in (["-h"], ["--help"]):
        sys.exit(__doc__.strip())
    if sys.version_info < (3, 10):
        sys.exit("This needs Python 3.10 or newer: https://www.python.org/downloads/")
    # The version is in the name. Unpacked over an older one, both are there: the newer counts.
    found = {tuple(map(int, m[1].split("."))): p for p in HERE.glob("vinput-*.elf") if (m := re.fullmatch(r"vinput-(\d+(?:\.\d+)*)\.elf", p.name))}
    if not found:
        sys.exit("vinput-VERSION.elf is missing. Unpack the whole archive, and leave the files where they are.")
    program = found[max(found)]
    host = address(sys.argv)
    logs = HERE / "logs"
    logs.mkdir(exist_ok=True)
    name = time.strftime("vinput-%Y-%m-%d-%H%M%S")
    log = next(p for n in range(1000) if not (p := logs / f"{name}{f'-{n}' if n else ''}.jsonl").exists())
    import diag_view
    sys.argv = ["start.py", "--web", "--open", "--connect", f"{host}:{LOADER}", "--send", str(program), "--log", str(log)]
    return diag_view.main()


if __name__ == "__main__":
    try:
        code = main()
    except (KeyboardInterrupt, EOFError):
        code = 0
    except (ConnectionError, TimeoutError) as error:
        print(f"The PS5 does not answer ({error}). Is it on, is the address right, and does the ELF loader run (port {LOADER})?", file=sys.stderr)
        code = 1
    except (OSError, ValueError) as error:
        print(f"VInput: {error}", file=sys.stderr)
        code = 1
    except SystemExit as end:
        if isinstance(end.code, str):
            print(end.code, file=sys.stderr)
        code = 1
    if code and os.name == "nt" and len(sys.argv) == 1:
        input("Press Enter to close.")  # started with a double click: the window would be gone
    sys.exit(code)
