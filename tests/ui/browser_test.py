#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the browser regressions against a real kbm_probe and a temporary Firefox profile.

Requires Firefox with its built-in Marionette driver. No web server or Python
packages. The page and all recordings stay local.
"""

import argparse
import base64
import json
import os
import pathlib
import queue
import socket
import subprocess
import tempfile
import threading
import time
from contextlib import contextmanager

root = pathlib.Path(__file__).resolve().parents[2]
page = root / "ui/web/index.html"


@contextmanager
def browser(profile):
    # Ask the OS for an unused loopback port, so independent runs can coexist.
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        address = reservation.getsockname()
    (profile / "user.js").write_text(
        f'user_pref("marionette.port", {address[1]});\nuser_pref("network.offline", true);\n'
    )
    process = subprocess.Popen(
        ["firefox", "--headless", "--marionette", "--no-remote", "--profile", str(profile)],
        env={**os.environ, "HOME": str(profile)},
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        until = time.monotonic() + 15
        while True:
            try:
                connection = socket.create_connection(address, timeout=15)
                break
            except ConnectionRefusedError:
                if process.poll() is not None or time.monotonic() >= until:
                    raise RuntimeError("Firefox did not start its Marionette driver")
                time.sleep(0.08)
        with connection, connection.makefile("rb") as stream:

            def receive():
                length = b""
                while (char := stream.read(1)) != b":":
                    if not char:
                        raise EOFError("Firefox disconnected")
                    length += char
                return json.loads(stream.read(int(length)))

            def send(command, **params):
                body = json.dumps([0, 1, "WebDriver:" + command, params]).encode()
                connection.sendall(str(len(body)).encode() + b":" + body)
                _, _, error, result = receive()
                if error:
                    raise RuntimeError(error)
                return result

            assert receive()["applicationType"] == "gecko"
            send("NewSession", capabilities={})
            send("SetWindowRect", width=1366, height=950)
            yield send
            send("DeleteSession")
    finally:
        process.terminate()
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def exercise(send, profile, executable):
    def js(script, *args):
        return send("ExecuteScript", script=script, args=list(args), newSandbox=True)["value"]

    def wait_for(ready):
        until = time.monotonic() + 10
        while not ready():
            if time.monotonic() > until:
                raise TimeoutError("Timed out waiting for browser state")
            time.sleep(0.04)

    def capture(name):
        if not args.screenshots:
            return
        args.screenshots.mkdir(parents=True, exist_ok=True)
        wait_for(lambda: js("return Array.from(document.images).every(i => i.complete)"))
        target = args.screenshots / (name + ".png")
        target.write_bytes(base64.b64decode(send("TakeScreenshot", full=name != "trigger")["value"]))

    send("Navigate", url=page.as_uri())

    def click(name):
        js(
            """
            var b = document.getElementById(arguments[0]);
            if (!b || b.disabled || !b.offsetWidth) throw Error('Cannot click '+arguments[0]);
            b.click();
        """,
            name,
        )

    def prop(name, p="textContent"):
        return js("return document.getElementById(arguments[0])[arguments[1]]", name, p)

    def change(name, value, event="change"):
        js(
            """
            var b = document.getElementById(arguments[0]);
            b.value = arguments[1];
            b.dispatchEvent(new Event(arguments[2], {bubbles:true}));
        """,
            name,
            value,
            event,
        )

    def key(value):
        send(
            "PerformActions",
            actions=[
                {
                    "type": "key",
                    "id": "keys",
                    "actions": [
                        {"type": op, "value": value} for op in ("keyDown", "keyDown", "keyDown", "keyUp")
                    ],
                }
            ],
        )

    def checksize():
        size = js(
            "return [document.body.scrollWidth,window.innerWidth,document.documentElement.clientWidth]"
        )
        assert size[0] <= size[1], size

    # Replay seeks, controller handoff and file selection through the real DOM.
    def ring_offset():
        return float(
            js(
                "return document.querySelector('#prompts [stroke-dashoffset]').getAttribute('stroke-dashoffset')"
            )
        )

    change("seek", "25", "input")
    assert ring_offset() == 50
    click("next")
    assert ring_offset() < 50
    click("prev")
    assert ring_offset() == 50
    change("seek", "91", "input")
    assert js("return document.querySelectorAll('#wheel svg text').length") > 1
    change("seek", "110", "input")
    assert "Slot 3" in prop("feedback")
    change("seek", "120", "input")
    assert not prop("prompts") and prop("feedback", "hidden")
    change("seek", "150", "input")
    assert not prop("cursor", "hidden")
    change("seek", "200", "input")
    assert "Kp1" in prop("warnings")

    def recording(name, data):
        js(
            """
            const input = document.getElementById('file');
            const transfer = new DataTransfer();
            transfer.items.add(new File([arguments[1]], arguments[0]));
            input.files = transfer.files;
            input.dispatchEvent(new Event('change'));
        """,
            name,
            data,
        )
        wait_for(lambda: prop("filename") == name or not prop("error", "hidden"))

    cfg = profile / "hold.cfg"
    for binding in ["WheelUp, E", "WheelUp"]:
        cfg.write_text(
            "version = 2\n[bindings.gameplay]\nprevious_weapon = none\ninteract = " + binding + "\n"
        )
        data = subprocess.check_output(
            [executable, "--config", cfg, "--ui"],
            text=True,
            input="@0 down W\n@1 prompt interact 300\n@2 down E\n@152 frame\n",
        )
        name = binding + ".jsonl"
        recording(name, data)
        assert prop("filename") == name, prop("error")
        assert "Interact" in prop("prompts")
        if binding.endswith("E"):
            assert js("return document.querySelector('#prompts img').alt") == "E"
            assert ring_offset() == 50
        else:
            assert not js("return document.querySelector('#prompts .key')")
    recording("broken.jsonl", "{")
    assert "Line 1" in prop("error") and prop("filename") == name
    click("sample")
    print("ok Firefox replay, resolved hold, explicit null, rejected file and demo recovery")

    def prompt_keys():
        return js("return Array.from(document.querySelectorAll('#prompts img'), i=>i.alt)")

    def point(x, y):
        js("""
            const panel = document.querySelector('.scene'), box = panel.getBoundingClientRect();
            panel.dispatchEvent(new PointerEvent('pointermove', {
                clientX:box.left + box.width*arguments[0], clientY:box.top + box.height*arguments[1]
            }));
        """, x, y)

    before = prop("frame"), prop("prompts")
    scenes = js("return Array.from(document.querySelectorAll('#simulation option'), o=>o.value).slice(1)")
    assert len(scenes) == 17
    for scene in scenes:
        change("simulation", scene)
        assert "Simulated" in prop("previewType") and not prop("testControls", "hidden")
        wait_for(lambda: js("return Array.from(document.querySelectorAll('#prompts img')).every(i=>i.naturalWidth)"))
        assert len(prompt_keys()) == (2 if scene == "plane" else 3), (scene, prompt_keys())
        assert js("return document.querySelectorAll('#prompts .originalPad').length") == (scene == "plane")
        checksize()
    change("simulation", "plane")
    change("testAction", "landing_gear")
    assert prop("testKey", "value") == "G" and not prop("testGesture", "disabled")
    change("testKey", "")
    assert prop("testGesture", "disabled")
    change("testKey", "F8")
    change("testGesture", "toggle")
    assert prompt_keys()[1] == "F8" and "toggle" in prop("prompts")
    for mode in ["assumed", "unknown"]:
        change("testOrigin", mode)
        assert not prompt_keys() and js("return document.querySelectorAll('#prompts .originalPad').length") == 3
    change("testOrigin", "observed")
    assert prompt_keys()[1] == "F8"
    click("testReset")
    assert "F8" not in prompt_keys()
    change("simulation", "foot")
    assert "short" in prop("prompts") and "hold" in prop("prompts")
    change("testKey", "J")
    change("testModifier", "LCtrl")
    assert prompt_keys() == ["LCtrl", "J", "Tab", "E"]
    change("simulation", "radio")
    assert prompt_keys() == ["WheelUp", "LMB", "WheelDown"]
    assert "Handbrake" not in prop("prompts") and "Fire" not in prop("prompts")
    assert js("return Array.from(document.querySelectorAll('.binding.unavailable'), b=>b.innerText).some(s=>s.includes('Handbrake'))")
    change("simulation", "wheel")
    point(.5, .15)
    assert "Slot 0" in prop("sceneView")
    point(.5, .5)
    assert "No selection" in prop("sceneView")
    point(.75, .5)
    assert "Slot 2" in prop("sceneView")
    capture("simulated-wheel")
    change("simulation", "map")
    assert not prop("mapView", "hidden") and not prop("cursor", "hidden")
    point(.125, .75)
    assert js("return Math.abs(parseFloat(document.getElementById('cursor').style.left)-12.5)<.2")
    capture("simulated-map")
    send("SetWindowRect", width=360, height=800)
    change("simulation", "inventory")
    assert prop("mapView", "hidden") and "Inventory preview" in prop("sceneView")
    checksize()
    capture("simulated-inventory")
    send("SetWindowRect", width=1366, height=950)
    change("simulation", "")
    assert (prop("frame"), prop("prompts")) == before
    assert prop("testControls", "hidden") and not prop("sceneView", "textContent")
    print("ok Firefox simulated scenes, controller fallback, draft keys, wheel, inventory, map and recording restore")

    # One uninterrupted recording tests the real C++ bindings, path discovery,
    # layer changes, counters and handoff against the DOM the player sees.
    cfg.write_text("""version = 2
[bindings.gameplay]
interact = LCtrl+J
inventory = F8:hold
pick_up = F8:short
[bindings.weapon_wheel]
wheel_equip = Mouse5
[bindings.vehicle]
radio_menu = F9
[bindings.radio]
radio_category = Mouse4
[bindings.radio_categories]
category_up = PageUp
[bindings.menu]
select = Kp8
[bindings.map]
set_waypoint = RMB:click
back = Esc
""")
    trace = """viewport 800 600
down F12
up F12
prompt interact 300
frame
down LCtrl
down J
@150 frame
up J
up LCtrl
unprompt interact
prompt wheel_equip 0
frame
down F8
@450 radial 8
mouse 150 0
frame
radial confirm
radial cancel
up F8
unprompt wheel_equip
context vehicle
prompt category_up 0
frame
down F9
down Mouse4
frame
up Mouse4
up F9
unprompt category_up
context menu
prompt select 0
mouse 80 -25
frame
controller
frame
@760 down Kp8
frame
up Kp8
unprompt select
context map
prompt set_waypoint 0
mouse 40 60
frame
down RMB
up RMB
frame
controller
frame
@1090 mouse -50 10
frame
context gameplay
prompt interact 300
frame
"""
    recording("transitions.jsonl", subprocess.check_output(
        [executable, "--config", cfg, "--ui"], text=True, input=trace))
    assert prop("filename") == "transitions.jsonl", prop("error")

    def frame(index, names, cursor=False):
        change("seek", str(index), "input")
        actual = js("return Array.from(document.querySelectorAll('#prompts img'), i=>i.alt)")
        assert actual == names, (index, actual)
        assert prop("cursor", "hidden") is not cursor

    def cursor_xy():
        return js("const s=document.querySelector('#cursor').style; return [parseFloat(s.left), parseFloat(s.top)]")

    frame(0, ["LCtrl", "J"])
    frame(1, ["LCtrl", "J"])
    assert ring_offset() == 50 and js("return document.querySelectorAll('#prompts .pressed').length") == 2
    frame(2, ["F8", "Mouse5"])
    assert "Keep down" in prop("prompts")
    frame(3, ["Mouse5"])
    assert "Weapon wheel" in prop("layers")
    assert js("return document.querySelector('#wheel svg').getAttribute('aria-label')") == "Radial menu, slot 2"
    frame(4, ["F9", "Mouse4", "PageUp"])
    assert not js("return !!document.querySelector('#wheel svg')")
    frame(5, ["PageUp"])
    assert "Radio categories" in prop("layers")
    frame(6, ["Kp8"], cursor=True)
    assert js("return document.querySelector('#prompts img').src.endsWith('/numpad_8.svg')")
    x, y = cursor_xy()
    assert 55 < x < 56 and 47 < y < 48
    frame(7, [])
    assert prop("device") == "Controller"
    frame(8, ["Kp8"], cursor=True)
    assert cursor_xy() == [x, y]
    frame(9, ["RMB"], cursor=True)
    assert "click" in prop("prompts")
    mx, my = cursor_xy()
    assert mx > x and my > y
    frame(10, ["RMB"], cursor=True)
    assert js("return !!document.querySelector('#prompts .completed')")
    frame(11, [])
    frame(12, ["RMB"], cursor=True)
    assert cursor_xy()[0] < mx
    frame(13, ["LCtrl", "J"])
    assert prop("context") == "Gameplay"
    click("sample")
    print("ok Firefox real custom bindings across layers, wheel, menu, map, cursor and controller handoff")

    def session(name, commands):
        data = subprocess.check_output([executable, "--ui"], text=True, input=commands)
        recording(name, data)
        assert prop("filename") == name, prop("error")

    session("Radio controls.jsonl",
            "context vehicle\ndown D\ndown Grave\nprompt category_up 0\nframe\n"
            "@120 down Q\n@180 up Q\nframe\n@300 down Q\nprompt radio_power 0\n"
            "@570 frame\n@590 down RMB\nframe\n@650 up RMB\n@670 up Q\nframe\n")
    assert js("return document.querySelectorAll('#prompts img').length") == 3
    click("next")
    assert "Radio menu" not in prop("layers") and prop("sceneView", "hidden")
    click("next")
    assert "Radio preview" in prop("sceneView")
    assert "Radio menu" in prop("layers") and "35%" in prop("steering"), prop("steering")
    assert js("return document.querySelectorAll('.binding.unavailable').length") > 0
    assert "Toggled on" not in prop("bindings")
    assert "Keep down" in prop("prompts")
    capture("radio")
    click("next")
    assert "Radio categories" in prop("layers")
    click("next")
    assert "Radio" not in prop("layers") and prop("sceneView", "hidden")
    session("Trigger pressure.jsonl",
            "context vehicle\ndown LAlt\nmouse 0 250\nframe\n@300 up LAlt\ncontext minigame\n"
            "fact split_triggers yes\ndown LAlt\nmouse 300 -200\nframe\n")
    assert prop("leftValue") == "50%" and prop("rightLevel", "hidden")
    click("next")
    assert not prop("rightLevel", "hidden")
    assert prop("leftValue") == "40%" and prop("rightValue") == "60%"
    capture("pressure")
    click("sample")
    assert prop("telemetry", "hidden") and prop("meter", "hidden")
    print("ok Firefox layers, multi-step prompts, held radio, dimming, precise steering and pressure")

    click("settingsToggle")
    assert prop("value-sensitivity", "disabled") and prop("apply", "hidden")
    assert prop("value-backend", "disabled") and "Native unavailable" in prop("aimStatus")
    assert prop("value-native_smoothing_ms", "disabled") and prop("value-native_acceleration", "disabled")
    capture("aim-settings")
    assert prop("state") == "Saved", prop("state")
    click("stick_aimPage")
    assert prop("fps60", "disabled") and prop("value-turn_speed", "disabled")
    click("mousePage")

    def selected(layout):
        return js(
            "return document.getElementById('layout-'+arguments[0]).getAttribute('aria-pressed')==='true'",
            layout,
        )

    def glyph(action):
        return js("return document.getElementById(arguments[0]+'-0').querySelector('img').alt", action)

    assert selected("standard")
    click("layout-compact")
    assert selected("compact") and prop("state") == "Saved"
    assert prop("profile", "value") == "helicopter" and glyph("pitch_down") == "W"
    assert glyph("pitch_up") == "S" and glyph("roll_left") == "A" and glyph("roll_right") == "D"
    assert "Unbound" in prop("rows")
    if args.screenshots:
        send("SetWindowRect", width=1320, height=2510)
        js("window.scrollTo(0,0)")
        capture("compact")
        click("layout-standard")
        capture("standard")
        click("layout-compact")
        send("SetWindowRect", width=1366, height=950)
    js(
        """
        var f = document.createElement('iframe');
        f.id = 'narrowTest';
        f.width = '320';
        f.height = '650';
        document.body.appendChild(f);
        f.srcdoc = arguments[0];
    """,
        page.read_text(),
    )
    wait_for(
        lambda: js("""
        var d = document.getElementById('narrowTest').contentDocument;
        return !!(d && d.getElementById('layout-compact') && d.readyState === 'complete');
    """)
    )
    js("document.getElementById('narrowTest').contentDocument.getElementById('settingsToggle').click()")
    for w in [320, 360, 375, 414, 810]:
        result = js(
            """
            var f = document.getElementById('narrowTest');
            f.width = arguments[0];
            var d = f.contentDocument, b = d.getElementById('layout-compact');
            b.click();
            return [f.clientWidth, d.documentElement.scrollWidth,
                b.getBoundingClientRect().right, d.getElementById('layoutChoices').getBoundingClientRect().right];
        """,
            w,
        )
        assert result[1] <= result[0] and result[2] <= result[3] + 1
        sizes = js("""
            const d = document.getElementById('narrowTest').contentDocument;
            d.getElementById('stick_aimPage').click();
            d.getElementById('calibration').open = true;
            const width = d.documentElement.scrollWidth;
            d.getElementById('settingsToggle').click();
            const pick = d.getElementById('simulation');
            pick.value = 'wheel';
            pick.dispatchEvent(new Event('change'));
            const scene = d.documentElement.scrollWidth;
            d.getElementById('settingsToggle').click();
            return [width, scene];
        """)
        assert max(sizes) <= w, (w, sizes)
    js("document.getElementById('narrowTest').remove()")
    click("layout-standard")
    assert selected("standard") and prop("profile", "value") == "helicopter" and glyph("pitch_down") == "W"
    change("profile", "motorcycle")
    assert glyph("lean_forward") == "Kp8" and glyph("lean_back") == "Kp5"
    click("layout-compact")
    assert glyph("lean_forward") == "LShift" and glyph("lean_back") == "LCtrl"
    change("example", "unsaved")
    assert prop("value-sensitivity", "value") == "2"
    assert prop("state") == "Applied · not saved"
    change("example", "invalid")
    assert "between" in prop("issues"), prop("issues")
    change("example", "conflict")
    assert "drives" in prop("issues")
    assert prop("profile", "value") == "gameplay"
    for value, label in [("\ue006", "Enter"), ("\ue007", "KpEnter"), (" ", "Space")]:
        click("interact-0")
        assert prop("remote", "hidden")
        key(value)
        assert prop("capture", "hidden") and js("return document.activeElement.id") == "interact-0"
        assert label in prop("status")
    send("SetWindowRect", width=414, height=740)
    checksize()
    change("example", "invalid")
    checksize()
    send("SetWindowRect", width=1366, height=950)
    click("settingsToggle")
    assert not prop("replay", "hidden")
    print("ok Firefox file:// preview, all five examples and keyboard repeat")
    # Supply a transport in the temporary page, keeping the shipped page untouched.
    html = page.read_text().replace("<head>", f'<head><base href="{page.parent.as_uri()}/">')
    anchor = '<script src="settings.js"'
    assert anchor in html
    html = html.replace(anchor, f'<script src="{(profile / "host.js").as_uri()}"></script>' + anchor)
    (profile / "host.html").write_text(html)
    (profile / "host.js").write_text("""// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
window.kbmSettingsTransport = {
    listen:function (reply, close) {
        document.body.dataset.requests = "[]";
        document.addEventListener("reply", function () { reply(JSON.parse(document.body.dataset.answer)); });
        document.addEventListener("closeTransport", close);
    },
    send:function (request) {
        var b = document.body.dataset, requests = JSON.parse(b.requests);
        requests.push(request);
        b.requests = JSON.stringify(requests);
    }
};
window.confirm = function (message) {
    document.body.dataset.prompt = message;
    return document.body.dataset.accept === "yes";
};
""")
    cfg = profile / "settings.cfg"
    cfg.write_text("broken file")

    def connected(probe):
        send("Navigate", url=(profile / "host.html").as_uri())

        def sendline(cmd):
            probe.stdin.write(cmd + "\n")
            probe.stdin.flush()

        # Cancellation can deliver two replies in a single pipe read.
        replies = queue.Queue()

        def read_replies():
            for line in probe.stdout:
                replies.put(line)

        threading.Thread(target=read_replies, daemon=True).start()

        def response():
            try:
                return json.loads(replies.get(timeout=3))
            except queue.Empty as error:
                raise TimeoutError("No reply from settings probe") from error

        def deliver(reply):
            js(
                "document.body.dataset.answer=JSON.stringify(arguments[0]);document.dispatchEvent(new Event('reply'))",
                reply,
            )

        def pop():
            return js("var d=document.body.dataset;var a=JSON.parse(d.requests);d.requests='[]';return a")

        def pump():
            sent = []
            for _ in range(10):
                requests = pop()
                if not requests:
                    return sent
                for request in requests:
                    sent.append(request["op"])
                    sendline(json.dumps(request))
                    reply = response()
                    deliver(reply)
                    if request["op"] == "capture_cancel" and reply.get("cancelled"):
                        deliver(response())
            raise AssertionError("runaway")

        click("settingsToggle")
        assert pump() == ["read", "describe", "validate"]
        assert prop("demoBadge", "hidden") and not prop("value-sensitivity", "disabled")
        assert "invalid" in prop("issues") and prop("restore", "disabled")
        click("save")
        assert pump() == ["save"]
        assert "Replace" in js("return document.body.dataset.prompt") and cfg.read_text() == "broken file"
        js("document.body.dataset.accept='yes'")
        click("save")
        assert pump() == ["save", "save"]
        assert cfg.read_text() != "broken file" and prop("state") == "Saved"
        click("stick_aimPage")
        assert "unverified" in prop("stickTools") and prop("value-curve", "disabled")
        assert "Standard and Linear on the baseline" in prop("stickTools")
        assert "one report interval" in prop("stickTools")
        assert js("return document.querySelectorAll('#rows input').length") == 12
        assert prop("value-undo_snapping", "checked") and prop("value-speed_ramp", "value") == "8.4"

        def stick_fields():
            return js("""return Object.fromEntries(Array.from(document.querySelectorAll('#rows input'),
                i=>[i.id,i.type==='checkbox'?i.checked:i.value]))""")

        original = stick_fields()
        assert original["value-smoothing_ms"] == "33.4"
        for fps, ms in [(40, "25"), (60, "16.7"), (30, "33.4")]:
            button = "fps" + str(fps)
            assert prop(button).endswith(ms + " ms")
            click(button)
            assert pump() == ["validate"]
            assert stick_fields() == {**original, "value-smoothing_ms":ms}
            assert js("return document.querySelector('#framePresets [aria-pressed=true]').id") == button
        assert prop("state") == "Saved"
        click("value-game_curve")
        assert pump() == ["validate"] and not prop("value-curve", "disabled")
        before_curve = js("return document.getElementById('lookLine').getAttribute('d')")
        change("value-curve", "2.5", "input")
        assert pump() == ["validate"]
        assert js("return document.getElementById('lookLine').getAttribute('d')") != before_curve
        change("value-deadzone", "0.51", "input")
        assert pump() == ["validate"] and prop("apply", "disabled")
        assert js("return !document.getElementById('lookLine').getAttribute('d')")
        click("discard")
        assert pump() == ["validate"]
        js("document.getElementById('calibration').open=true")
        change("turnCount", "3", "input")
        for seconds in ("", "0", "0.1", "70"):
            change("turnSeconds", seconds, "input")
            assert prop("useTurn", "disabled")
        assert pump() == [] and prop("state") == "Saved"
        change("turnSeconds", "5", "input")
        assert "216°/s" in prop("turnResult")
        change("turnView", "aim_turn_speed")
        click("useTurn")
        assert pump() == ["validate"]
        assert stick_fields() == {**original, "value-aim_turn_speed":"216"}
        change("turnView", "turn_speed")
        click("useTurn")
        click("fps60")
        assert pump() == ["validate", "validate"] and prop("state") == "Draft"
        assert "turn_speed = 210" in cfg.read_text()
        if args.screenshots:
            send("SetWindowRect", width=1366, height=2100)
            capture("stick")
        send("SetWindowRect", width=414, height=740)
        checksize()
        if args.screenshots:
            send("SetWindowRect", width=414, height=3200)
            capture("stick-phone")
        send("SetWindowRect", width=1366, height=950)
        click("apply")
        assert pump() == ["apply"] and prop("state") == "Applied · not saved"
        assert "turn_speed = 210" in cfg.read_text()
        click("save")
        assert pump() == ["save"] and "smoothing_ms = 16.7" in cfg.read_text().splitlines()
        click("reload")
        assert pump() == ["read", "describe", "validate"]
        assert stick_fields() == {**original, "value-turn_speed":"216", "value-aim_turn_speed":"216",
                                  "value-smoothing_ms":"16.7"}
        print("ok Firefox smoothing presets, custom curves, calibration, Apply, Save and reload")
        click("gesturesPage")
        assert prop("value-hold_ms", "value") == "220"
        click("analogPage")
        assert prop("value-pressure_counts", "value") == "500"
        click("layersPage")
        change("profile", "radio")
        click("radio_power-0")
        change("keyChoice", "R")
        change("trigger", "hold")
        change("withKey", "LCtrl")
        capture("trigger")
        click("choose")
        assert pump() == ["rebind"]
        assert "LCtrl+R:hold" in prop("radio_power-0", "title")
        assert "Custom" in prop("rows")
        click("settingsToggle")
        change("simulation", "radio")
        assert prompt_keys() == ["WheelUp", "LCtrl", "R", "WheelDown"]
        assert "hold" in prop("prompts")
        click("settingsToggle")
        click("radio_power-0")
        assert prop("trigger","value") == "hold" and prop("withKey","value") == "LCtrl"
        click("cancel")
        click("reset-radio_power")
        assert pump() == ["reset"] and "Custom" not in prop("rows")
        click("settingsToggle")
        assert prompt_keys() == ["WheelUp", "LMB", "WheelDown"]
        change("simulation", "")
        click("settingsToggle")
        click("radio_power-0")
        change("trigger", "toggle")
        click("choose")
        assert pump() == ["rebind"]
        click("resetScope")
        assert pump() == ["reset"] and prop("state") == "Saved"
        click("bindingsPage")
        click("jump-0")
        change("keyChoice", "WheelUp")
        change("trigger", "hold")
        click("choose")
        assert pump() == ["rebind"] and prop("captureError")
        change("trigger", "press")
        change("keyChoice", "J")
        click("choose")
        assert pump() == ["rebind"]
        click("resetAll")
        assert pump() == ["reset"] and prop("state") == "Saved"
        change("profile", "map")
        for action, trigger in [("drag_map","drag"), ("set_waypoint","click")]:
            click(action+"-0")
            assert prop("trigger","value") == trigger
            click("cancel")
        change("profile", "gameplay")
        click("mousePage")
        print("ok Firefox trigger, modifier, scopes, page, action and all resets")

        change("value-sensitivity", "0", "input")
        change("value-sensitivity", "2", "input")
        assert prop("save", "disabled")
        validation_requests = pop()
        assert len(validation_requests) == 2
        for request in reversed(validation_requests):
            sendline(json.dumps(request))
            deliver(response())
        assert not prop("issues") and not prop("apply", "disabled")
        click("apply")
        assert prop("value-sensitivity", "disabled")
        assert pump() == ["apply"]
        assert prop("state") == "Applied · not saved"
        click("restore")
        assert pump() == ["validate"] and prop("value-sensitivity", "value") == "1"
        click("discard")
        assert pump() == ["validate"] and prop("value-sensitivity", "value") == "2"
        cfg.write_text("version = 1\n[bindings.gameplay]\njump = J\n")
        js("document.body.dataset.accept='no'")
        click("save")
        assert pump() == ["save"]
        assert "outside" in js("return document.body.dataset.prompt") and "jump = J" in cfg.read_text()
        assert prop("restore", "disabled")
        assert "changed" in prop("issues") and prop("state") == "Applied · not saved"
        js("document.body.dataset.accept='yes'")
        click("save")
        assert pump() == ["save", "save"] and "jump = J" not in cfg.read_text()
        assert prop("state") == "Saved" and not prop("issues")
        print("ok Firefox valid external file overwrite refusal and approval")
        change("value-sensitivity", "", "input")
        assert pump() == [] and prop("save", "disabled") and "number" in prop("issues")
        click("layout-compact")
        assert pump() == [] and selected("standard") and "empty" in prop("status")
        change("value-sensitivity", "0", "input")
        assert pump() == ["validate"] and "between" in prop("issues")
        click("bindingsPage")
        click("interact-0")
        change("keyChoice", "R")
        click("choose")
        assert pump() == ["rebind"]
        assert "between" in prop("issues") and "drives" in prop("issues") and prop("apply", "disabled")
        click("mousePage")
        change("value-sensitivity", "3", "input")
        assert pump() == ["validate"] and not prop("apply", "disabled")
        click("save")
        assert pump() == ["apply", "save"] and prop("state") == "Saved"
        assert "drives" in prop("issues")
        click("bindingsPage")
        click("pause-1")
        click("remove")
        assert pump() == ["rebind"]
        click("pause-0")
        assert prop("keyChoice", "value") == "Esc"
        click("remove")
        assert pump() == ["rebind"] and "keep" in prop("captureError")
        click("cancel")
        print(
            "ok Firefox with real probe, save prompt, delayed validation, restore, picker, warnings and errors"
        )
        click("discard")
        assert pump() == ["validate"]
        change("profile", "helicopter")
        assert selected("standard") and glyph("pitch_down") == "W"
        click("layout-compact")
        assert prop("layout-compact", "disabled") and prop("save", "disabled")
        assert pump() == ["set_layout"]
        assert selected("compact") and prop("state") == "Draft" and "Standard" in prop("layoutHint")
        assert "drives" in prop("issues"), prop("issues")
        assert glyph("landing_gear") == "G" and prop("flight_mode-0") == "Unbound +"
        assert [glyph(a) for a in ("pitch_down", "pitch_up", "roll_left", "roll_right")] == [
            "W",
            "S",
            "A",
            "D",
        ]
        send("SetWindowRect", width=414, height=740)
        checksize()
        send("SetWindowRect", width=1366, height=950)
        click("apply")
        assert pump() == ["apply"] and prop("state") == "Applied · not saved" and selected("compact")
        click("restore")
        assert pump() == ["validate"] and selected("standard") and glyph("pitch_down") == "W"
        click("discard")
        assert pump() == ["validate"] and selected("compact") and glyph("pitch_down") == "W"
        click("save")
        assert pump() == ["save"] and "layout = compact" in cfg.read_text()
        click("reload")
        assert (
            pump() == ["read", "describe", "validate"] and selected("compact") and prop("state") == "Saved"
        )
        change("profile", "motorcycle")
        assert glyph("lean_forward") == "LShift" and glyph("lean_back") == "LCtrl"
        click("layout-standard")
        assert pump() == ["set_layout"] and glyph("lean_forward") == "Kp8"
        change("profile", "helicopter")
        click("roll_left-0")
        change("keyChoice", "Kp1")
        click("choose")
        assert pump() == ["rebind"]
        click("layout-compact")
        assert pump() == ["set_layout"] and "no key outside it" in prop("issues"), prop("issues")
        click("discard")
        assert pump() == ["validate"] and glyph("roll_left") == "A"
        click("layout-standard")
        assert pump() == ["set_layout"] and selected("standard")
        click("save")
        assert pump() == ["apply", "save"] and "layout = standard" in cfg.read_text()
        change("profile", "gameplay")
        print("ok Firefox both layouts, warnings, apply, restore, discard, save, reload, actual glyphs")
        # Let the service apply an edit but withhold its reply. The UI cannot
        # infer whether the change reached the service until it reads again.
        click("mousePage")
        change("value-sensitivity", "4", "input")
        assert pump() == ["validate"]
        click("save")
        first = pop()[0]
        assert first["op"] == "apply"
        sendline(json.dumps(first))
        late = response()
        assert late["ok"]
        wait_for(lambda: not prop("reload", "disabled"))
        assert "Reload" in prop("issues") and prop("save", "disabled"), prop("issues")
        change("value-sensitivity", "5", "input")
        assert pump() == ["validate"] and prop("save", "disabled")
        js("document.body.dataset.accept='no'")
        click("reload")
        assert pump() == ["read", "describe", "validate"]
        assert prop("value-sensitivity", "value") == "5" and prop("state") == "Draft"
        deliver(late)
        assert not pump() and prop("value-sensitivity", "value") == "5"
        click("discard")
        assert pump() == ["validate"] and prop("value-sensitivity", "value") == "4"
        js("document.body.dataset.accept='yes'")
        click("bindingsPage")
        print("ok Firefox timed out save, recovery with draft intact and ignored late success")
        for value, label in [("\ue006", "Enter"), ("\ue007", "KpEnter"), (" ", "Space")]:
            click("interact-0")
            key(value)
            assert pump() == ["rebind"]
            assert prop("capture", "hidden") and js("return document.activeElement.id") == "interact-0"
            assert label in prop("interact-0", "title")
        change("profile", "helicopter")
        assert prop("landing_gear-0", "title")
        change("profile", "vehicle")
        assert prop("horn-0", "title")
        change("profile", "gameplay")
        click("interact-0")
        click("remote")
        assert pump() == ["capture_start"]
        assert prop("target", "hidden") and prop("picker", "hidden")
        sendline("down Mouse4")
        deliver(response())
        sendline("up Mouse4")
        assert pump() == ["rebind"] and "Mouse4" in prop("interact-0", "title")
        click("interact-0")
        click("remote")
        assert pump() == ["capture_start"]
        click("cancel")
        assert pump() == ["capture_cancel"]
        assert prop("capture", "hidden") and "Mouse4" in prop("interact-0", "title")
        click("interact-0")
        click("remote")
        assert pump() == ["capture_start"]
        sendline("wait 15000")
        deliver(response())
        assert "timed out" in prop("status") and prop("capture", "hidden")
        click("interact-0")
        click("remote")
        assert pump() == ["capture_start"]
        sendline("down Mouse5")
        won = response()
        click("cancel")
        deliver(won)
        assert pump() == ["capture_cancel"] and "Mouse4" in prop("interact-0", "title")
        click("interact-0")
        change("keyChoice", "T")
        click("choose")
        click("cancel")
        assert pump() == ["rebind"] and "Mouse4" in prop("interact-0", "title")
        print("ok Firefox local keys, service key, timeout, cancellation and reply races")
        click("settingsToggle")
        click("settingsToggle")
        assert "Mouse4" in prop("interact-0", "title")
        change("profile", "vehicle")
        send("SetWindowRect", width=414, height=740)
        checksize()
        click("horn-0")
        checksize()
        click("cancel")
        send("SetWindowRect", width=1366, height=950)
        click("apply")
        request = pop()[0]
        assert request["op"] == "apply"
        sendline(json.dumps(dict(request, id=5252)))
        assert response()["ok"]
        sendline(json.dumps(request))
        deliver(response())
        assert "Reload" in prop("status"), prop("status")
        js("document.body.dataset.accept='no'")
        click("reload")
        assert not pump()
        js("document.body.dataset.accept='yes'")
        click("reload")
        assert pump() == ["read", "describe", "validate"]
        assert "Mouse4" in prop("interact-0", "title")
        click("mousePage")
        click("bindingsPage")
        click("interact-0")
        click("remote")
        assert pump() == ["capture_start"]
        js("document.dispatchEvent(new Event('closeTransport'))")
        assert "disconnected" in prop("status") and prop("capture", "hidden")
        print("ok Firefox narrow connected layout, reload, stale revision, disconnect")

    with subprocess.Popen(
        [executable, "--settings", cfg], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1
    ) as probe:
        try:
            connected(probe)
            probe.stdin.close()
            probe.wait(timeout=5)
        finally:
            if probe.poll() is None:
                probe.kill()
    assert probe.returncode == 0


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O so regression assertions are enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=pathlib.Path)
    parser.add_argument("--screenshots", type=pathlib.Path, help="write UI screenshots")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="kbm-ui-") as directory:
        profile = pathlib.Path(directory)
        with browser(profile) as send:
            exercise(send, profile, args.probe.resolve(strict=True))
