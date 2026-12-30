#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Firefox test for the live loopback viewer and offline log inspection."""
import argparse
import base64
from pathlib import Path
import subprocess
import tempfile
import time

from browser_test import browser, root
from diagnostic_test import (ERROR, INPUT, START, STATUS, GONE, END, SAMPLE, SAMPLES,
                             DRIVER_SAMPLE, device, event, viewer, with_unknown_drivers)


def exercise(send, tmp, screenshots, simulator):
    def js(code, *args):
        return send("ExecuteScript", script=code, args=list(args), newSandbox=True)["value"]

    def text(selector):
        return js("return document.querySelector(arguments[0])?.textContent.trim()", selector)

    def wait(predicate):
        until = time.monotonic() + 6
        while not predicate():
            if time.monotonic() > until:
                raise TimeoutError(js("return document.body.innerText.slice(0,800)"))
            time.sleep(.04)

    def capture(name):
        if screenshots:
            screenshots.mkdir(exist_ok=True, parents=True)
            data = send("TakeScreenshot", full=True)["value"]
            (screenshots / (name + ".png")).write_bytes(base64.b64decode(data))

    def load(name, data):
        js("""
            let file=document.querySelector('#file'), transfer=new DataTransfer();
            transfer.items.add(new File([arguments[1]],arguments[0]));
            file.files=transfer.files;
            file.dispatchEvent(new Event('change'));
        """, name, data.decode(errors="replace"))

    def seek(index):
        js("""
            let slider=document.querySelector('#seek');
            slider.value=arguments[0];
            slider.dispatchEvent(new Event('input'));
        """, str(index))

    with viewer(tmp) as (proc, link):
        send("Navigate", url=link)
        wait(lambda: text("#source") == "Live")
        assert js("return !location.hash && !!sessionStorage.getItem('kbm.diag')")
        proc.stdin.write(with_unknown_drivers(START + INPUT + STATUS, "device", "taken", "status"))
        proc.stdin.flush()
        wait(lambda: text(".rate") == "750 Hz")
        assert text("h3") == "fffe:000c" and "8 B" in text("tbody")
        assert text(".keys") == "W" and text(".buttons") == "Mouse4"
        assert text("tbody td:last-child") == "Unknown" and "System driver unknown" in text(".path")
        assert "Refused interfaces 1" in text(".path")
        assert text("#lost") == "1" and text(".motion b") == "-120"
        assert text(".motion div:last-child b") == "-2"
        proc.stdin.write(ERROR)
        proc.stdin.flush()
        wait(lambda: "oops()" in text("#errors"))
        assert not js("return !!document.querySelector('#errors script, .path device')")
        proc.stdin.write(GONE + device(2, 7) + event("taken", 8, id=2, ok=True, system_driver=False))
        proc.stdin.flush()
        wait(lambda: text("#count") == "2")
        assert text(".status") == "Unplugged or unreadable" and text(".buttons") == "None" and text(".keys") == "None"
        assert text("#active") == "1" and text("article:last-child .loss") == "—"
        capture("diag-live")
        load("history.jsonl", SAMPLE)
        wait(lambda: text("#source") == "Recording")
        assert text(".keys") == "W" and text("#count") == "1"
        js("document.querySelector('#live').click()")
        wait(lambda: text("#source") == "Live" and text("#count") == "2")
        proc.stdin.write(event("returned", 8, id=1, ok=True, system_driver=True))
        proc.stdin.write(event("returned", 9, id=2, ok=False, system_driver=None) + END)
        proc.stdin.close()
        wait(lambda: text("#source") == "Finished")
        assert text(".status") == "Restart accepted" and "unplugged or unreadable" in text(".path")
        assert "Prior drivers restored yes" in text(".path")
        assert text("article:last-child .status") == "Restart request failed"
        assert "unknown" in text("article:last-child .path")
        send("Navigate", url=link.split("#")[0] + "diagnostic.html#token=wrong")
        wait(lambda: text("#source") == "Expired link")
        print("ok live input, inert error, loss, replug, history, return and expired link")

    for data, message in [(b"", "without a single line"), (START + INPUT, "without an end record")]:
        with viewer(tmp) as (proc, link):
            proc.stdin.write(data)
            proc.stdin.close()
            send("Navigate", url=link)
            wait(lambda: text("#source") == "Incomplete")
            assert message in text("#problem")
            assert text("#active") == "0"
            if data:
                assert text(".keys") == text(".buttons") == "None"
    print("ok empty connection and truncated stream with held keys")

    if simulator:
        with viewer(tmp) as (proc, link):
            send("Navigate", url=link)
            wait(lambda: text("#source") == "Live")
            with subprocess.Popen([simulator, "watch", "4"], stdout=proc.stdin) as simulated:
                proc.stdin.close()
                wait(lambda: "Hz" in (text(".rate") or ""))
                assert text("#active") == "2" and text("h3") == "1532:00ab"
                assert text(".motion b") != "—" and text(".reports") != "—"
                capture("diag-simulated")
                assert simulated.wait(timeout=6) == 0
            wait(lambda: text("#source") == "Finished" and text(".status") == "Restart accepted")
            assert text("#active") == "0" and "Ended / time" in text("#clock")
            assert text("article:last-child .keys") == "None"
        print("ok simulator to live stream to Firefox")

    send("Navigate", url=(root / "ui/web/diagnostic.html").as_uri())
    assert text("#source") == "Offline"
    for kind in ("device", "taken", "status", "returned"):
        name = kind + "-unknown.jsonl"
        load(name, with_unknown_drivers(DRIVER_SAMPLE, kind))
        wait(lambda: name in text("#subtitle"))
        assert text("tbody td:last-child") == ("Unknown" if kind == "device" else "Yes")
        assert text(".keys") == "W" and text(".buttons") == "Mouse4"
        assert ("System driver unknown" if kind == "taken" else "System driver no") in text(".path")
        seek(4)
        assert text(".rate") == "750 Hz"
        assert ("System driver unknown" if kind == "status" else "System driver no") in text(".path")
        seek(5)
        assert text(".status") == "Restart accepted"
        restored = "unknown" if kind == "returned" else "yes"
        assert "Prior drivers restored " + restored in text(".path")
    print("ok unknown system driver at listing, take, status and return")

    load("sample.jsonl", SAMPLE)
    wait(lambda: text(".keys") == "W")
    assert text(".buttons") == "Mouse4"
    js("document.querySelector('#next').click()")
    assert text(".rate") == "750 Hz"
    js("document.querySelector('#play').click()")
    wait(lambda: "signal" in text("#clock"))
    assert text(".keys") == "None" and text(".buttons") == "None"
    seek(3)
    assert text(".keys") == "W" and text(".buttons") == "Mouse4"
    load("invalid.jsonl", b"no diagnostic data\n")
    wait(lambda: "No diagnostic" in text("#problem"))
    assert text(".keys") == "W"
    print("ok offline playback, backward seek and malformed log recovery")

    if SAMPLES.is_dir():
        load("good.jsonl", (SAMPLES / "good.jsonl").read_bytes())
        wait(lambda: "good.jsonl" in text("#subtitle"))
        seek(19)
        assert js("return document.querySelectorAll('article').length") == 3
        assert text(".rate") == "950 Hz" and text(".buttons") == "Mouse5"
        capture("diag-watch")
        seek(10)
        assert js("return document.querySelectorAll('article:last-child .keys kbd').length") == 10
        assert text("article:last-child .motion b") == "3"
        seek(24)
        assert text(".status") == "Unplugged or unreadable" and text(".buttons") == "None"
        assert text("article:last-child .motion b") == "-512"
        send("SetWindowRect", width=390, height=820)
        assert js("return document.body.scrollWidth <= window.innerWidth")
        capture("diag-narrow")
        load("broken.jsonl", (SAMPLES / "broken.jsonl").read_bytes())
        wait(lambda: "broken.jsonl" in text("#subtitle"))
        assert text(".keys") == "W"
        seek(999)
        assert text(".keys") == "None" and not js("return !!document.querySelector('#errors sample')")
        load("list.jsonl", (SAMPLES / "list.jsonl").read_bytes())
        wait(lambda: "list.jsonl" in text("#subtitle"))
        assert text("#count") == "5" and text("#active") == "0"
        assert text("article:last-child .status") == "Unavailable"
        assert "Reason unclear" in text("article:last-child .path")
        assert js("return document.querySelector('.input').hidden")
        print("ok synthetic watch, broken, list and narrow device layout")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--screenshots", type=Path)
    parser.add_argument("--simulator", type=Path, help="host kbm_diag_simulated executable")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        with browser(Path(folder)) as session:
            exercise(session, Path(folder), args.screenshots, args.simulator)
