#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Firefox and the unmodified live harness, each in a temporary directory."""

from contextlib import contextmanager
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
from urllib.parse import urlsplit

from browser_test import browser, root


@contextmanager
def server(tmp, port=0):
    program = subprocess.Popen(
        [sys.argv[1], "--config", str(tmp / "settings.cfg"), "--root", str(root), "--port", str(port)],
        env={**os.environ, "XDG_RUNTIME_DIR": str(tmp)}, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        text=True,
    )
    try:
        url = program.stdout.readline().strip()
        assert url.startswith("http://127.0.0.1:")
        yield program, url
    finally:
        program.stdin.close()
        try:
            assert program.wait(timeout=5) == 0
        finally:
            if program.poll() is None:
                program.kill()
                program.wait()
            program.stdout.close()


def exercise(send, tmp):
    def js(script, *args):
        return send("ExecuteScript", script=script, args=list(args), newSandbox=True)["value"]

    def prop(name, key="textContent"):
        return js("var el=document.getElementById(arguments[0]); return el && el[arguments[1]]", name, key)

    def wait(ready):
        until = time.monotonic() + 12
        while not ready():
            if time.monotonic() > until:
                raise TimeoutError([prop(name) for name in ("connection", "note", "status", "state", "issues")])
            time.sleep(.04)

    def click(name):
        wait(lambda: prop(name, "disabled") is False and prop(name, "offsetWidth"))
        js("document.getElementById(arguments[0]).click()", name)

    def change(name, value, event="change"):
        js("""var el = document.getElementById(arguments[0]);
              el.value = arguments[1]; el.dispatchEvent(new Event(arguments[2], {bubbles:true}));""",
           name, value, event)

    def line(command):
        host.stdin.write(command + "\n")
        host.stdin.flush()

    def sensitivity(value):
        change("value-sensitivity", str(value), "input")
        wait(lambda: prop("apply", "disabled") is False)

    with server(tmp) as (host, link):
        port = urlsplit(link).port
        send("Navigate", url=link)
        wait(lambda: prop("value-sensitivity", "value") == "1")
        assert js("return location.hash === '' && !!sessionStorage.getItem('kbm.live')")
        assert prop("demoBadge", "hidden") and prop("replay", "hidden")
        line("context boat\ndown W")
        wait(lambda: prop("liveContext") == "Boat" and prop("liveInput") == "Keyboard + mouse")
        assert prop("liveSource") == "Simulated" and not prop("liveSource", "hidden")
        assert prop("liveMode", "hidden") and prop("liveContextNote", "hidden")
        click("settingsToggle")
        wait(lambda: prop("context") == "Boat" and "Sharp turn" in prop("bindings"))
        line("controller")
        wait(lambda: prop("liveInput") == "Controller")
        click("settingsToggle")
        click("bindingsPage")
        change("profile", "gameplay")
        assert "Tab:short" in prop("pick_up-0", "title")
        assert "Tab:hold" in prop("inventory-0", "title")
        assert "Replace E" in prop("interact-0", "title")
        change("profile", "boat")
        assert "Tab:short" in prop("draw_weapon-0", "title")
        assert "Tab:hold" in prop("inventory-0", "title")
        assert "Space" in prop("sharp_turn-0", "title")
        line("blur")
        wait(lambda: prop("liveFocus") == "Input suspended")
        click("sharp_turn-0")
        click("remote")
        wait(lambda: "unfocused" in prop("status"))
        click("sharp_turn-0")
        change("keyChoice", "B")
        click("choose")
        wait(lambda: "Replace B" in prop("sharp_turn-0", "title"))
        click("reset-sharp_turn")
        wait(lambda: "Space" in prop("sharp_turn-0", "title"))
        click("stick_aimPage")
        wait(lambda: prop("value-turn_speed", "value") == "210")
        click("fps40")
        js("document.getElementById('calibration').open=true")
        change("turnCount", "3", "input")
        change("turnSeconds", "5", "input")
        click("useTurn")
        wait(lambda: prop("apply", "disabled") is False)
        assert prop("value-turn_speed", "value") == "216" and prop("value-smoothing_ms", "value") == "25"
        assert prop("value-aim_turn_speed", "value") == "214"
        click("mousePage")
        assert "8 ms" in js("return document.getElementById('value-smoothing_ms').labels[0].textContent")
        assert prop("value-backend", "value") == "auto"
        assert prop("aimStatus") == "Stick in use · Native unavailable"
        assert prop("value-native_smoothing_ms", "value") == prop("value-native_acceleration", "value") == "0"
        change("value-backend", "native")
        assert prop("aimStatus") == "Stick in use · Native unavailable"
        assert not prop("aimUnavailable", "hidden") and "cannot turn the camera" in prop("aimUnavailable")
        assert "older profiles" in prop("issues") and "camera stays still" in prop("issues")
        assert "Auto falls back to the stick" in js("return document.getElementById('aimUnavailable').parentNode.textContent")
        change("value-native_smoothing_ms", "12.5", "input")
        change("value-native_acceleration", "2.1", "input")
        wait(lambda: "native_aim.acceleration" in prop("issues"))
        assert prop("apply", "disabled") and prop("save", "disabled")
        change("value-native_acceleration", "0.5", "input")
        wait(lambda: prop("apply", "disabled") is False)
        # Read synchronously, before the restored page can receive a new hello or state.
        paused = js("""
            function transition(type) {
                window.dispatchEvent(new PageTransitionEvent(type, {persisted:true}));
                return [document.getElementById('connection').dataset.status,
                        document.getElementById('aimStatus').textContent,
                        document.getElementById('liveSource').hidden,
                        document.getElementById('settings').inert];
            }
            return [transition('pagehide'), transition('pageshow')];
        """)
        assert paused == [["waiting", "Native unavailable · No live status", True, True]] * 2, paused
        wait(lambda: prop("connection") == "Connected" and prop("aimStatus") == "Stick in use · Native unavailable"
             and not prop("reload", "disabled") and not prop("apply", "disabled"))
        assert prop("value-backend", "value") == "native" and prop("value-native_acceleration", "value") == "0.5"
        print("ok restored page waits for fresh aiming status and keeps the unsaved draft")
        assert prop("value-smoothing_ms", "value") == "25"
        # Edit each of the five controls without changing the others.
        values = {"sensitivity": "1", "ads_sensitivity": "1", "vehicle_sensitivity": "1",
                  "vertical_scale": "1", "smoothing_ms": "25"}
        assert "maximum turning speed" in js("return document.querySelector('.mouseHint').textContent")
        for (name, label, value) in [("sensitivity", "General", "1.75"), ("ads_sensitivity", "ADS", "0.8"),
                                    ("vehicle_sensitivity", "Vehicle", "1.3"), ("vertical_scale", "Vertical", "0.9"),
                                    ("smoothing_ms", "Smoothing", "16.7")]:
            assert js("return document.getElementById(arguments[0]).labels[0].textContent", "value-" + name).startswith(label)
            change("value-" + name, value, "input")
            values[name] = value
            assert all(prop("value-" + key, "value") == expected for key, expected in values.items())
        click("stick_aimPage")
        assert prop("value-smoothing_ms", "value") == "16.7" and prop("fps60", "ariaPressed") == "true"
        click("mousePage")
        click("save")
        wait(lambda: prop("state") == "Saved")
        saved = (tmp / "settings.cfg").read_text()
        assert "turn_speed = 216" in saved
        assert "[aim]\nbackend = native" in saved and "[native_aim]\nsmoothing_ms = 12.5\nacceleration = 0.5" in saved
        wait(lambda: prop("aimStatus") == "Camera idle · Native unavailable")
        click("reload")
        wait(lambda: prop("value-backend", "value") == "native" and not prop("reload", "disabled"))
        assert "camera stays still" in prop("issues")
        assert prop("value-native_smoothing_ms", "value") == "12.5" and prop("value-native_acceleration", "value") == "0.5"
        assert prop("value-smoothing_ms", "value") == "16.7"
        print("ok Native leaves the camera idle without an interface, filters validate and survive save and reload")
        assert all(f"{key} = {value}" in saved.splitlines() for key, value in values.items())
        print("ok live camera stick calibration and smoothing persist alongside mouse sensitivity")
        sensitivity(2.5)
        print("ok token removal, live monitor, vehicle defaults, capture, draft reset and save")

    wait(lambda: "Disconnected" in prop("connection"))
    with server(tmp, port) as (host, again):
        assert again == link
        wait(lambda: prop("connection") == "Connected" and prop("apply", "disabled") is False
             and prop("value-sensitivity", "value") == "2.5" and "kept" in prop("status"))
        assert "Applied settings changed" not in prop("issues")
        # A local writer changes the program while this draft is pending.
        cfg = tmp / "settings.cfg"
        cfg.write_text(cfg.read_text().replace("\nsensitivity = 1.75", "\nsensitivity = 3"))
        line("reload")
        wait(lambda: "another window" in prop("issues"))
        assert prop("apply", "disabled")
        click("reload")
        wait(lambda: "Applied settings changed" in prop("issues"))
        assert prop("value-sensitivity", "value") == "2.5"
        click("discard")
        assert prop("value-sensitivity", "value") == "3"
        sensitivity(4.5)
        print("ok reconnect and retained draft, stale warning, reload and discard")

    wait(lambda: "Disconnected" in prop("connection"))
    cfg.write_text(cfg.read_text().replace("\nsensitivity = 3", "\nsensitivity = 4"))
    with server(tmp, port):
        wait(lambda: prop("connection") == "Connected" and "Applied settings changed" in prop("issues"))
        assert prop("value-sensitivity", "value") == "4.5"
        send("SetWindowRect", width=414, height=800)
        assert js("return document.body.scrollWidth <= window.innerWidth")
        send("Navigate", url=link.split("#")[0] + "#token=invalid")
        wait(lambda: "out of date" in prop("connection"))
        assert js("return location.hash === ''")
        print("ok changed settings after restart, phone width and expired link")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as profile, tempfile.TemporaryDirectory() as tmp:
        with browser(Path(profile)) as send:
            exercise(send, Path(tmp))
