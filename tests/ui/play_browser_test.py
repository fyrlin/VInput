#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Firefox and the local loopback play viewer, with synthetic records only."""
import argparse
import base64
import json
from pathlib import Path
import socket
import tempfile
import time

from browser_test import browser
from diagnostic_test import device
from play_view_test import viewer, play_start, START, LIVE, HOTWIRE, END, DRIVING, REJECTED, NEUTRAL, AIM, MOVE, event, PROBE


def exercise(send, tmp, screenshots):
    def js(script):
        return send("ExecuteScript", script=script, args=[], newSandbox=True)["value"]

    def wait(expr):
        until = time.monotonic() + 6
        while not js("return " + expr):
            if time.monotonic() > until:
                raise TimeoutError(js("return document.body.innerText.slice(0,800)"))
            time.sleep(.04)

    def capture(name):
        if screenshots:
            screenshots.mkdir(exist_ok=True, parents=True)
            data = send("TakeScreenshot", full=True)["value"]
            (screenshots / (name + ".png")).write_bytes(base64.b64decode(data))

    with viewer(tmp) as (_, link, peer):
        send("Navigate", url=link.replace("/#", "/play.html#"))
        peer.sendall(play_start(0))
        wait("document.getElementById('clock')?.textContent === '0:00' && !document.getElementById('stop').disabled")
        assert js("return document.getElementById('clockLabel').textContent === ''")
        for at, shown in ((1_999_999, "0:01"), (60_000_000, "1:00"), (61_000_000, "1:01"), (3_601_000_000, "60:01")):
            peer.sendall(event("pad_status", at, confirmed=True, sent=10, failed=0, longest_gap_us=8000, longest_call_us=0))
            wait(f"document.getElementById('clock').textContent === '{shown}'")
            assert js("return document.getElementById('limit').hidden")
        peer.shutdown(socket.SHUT_WR)
        wait("document.getElementById('warning').innerText.includes('F10')")
        assert js("return document.getElementById('normalNumber').disabled && document.getElementById('keysState').textContent === 'Not connected'")
        assert js("return !document.body.innerText.toLowerCase().includes('restart the console')")
        print("ok unlimited play counts up without a last-minute warning and explains a disconnect")

    with viewer(tmp) as (_, link, peer):
        send("Navigate", url=link.replace("/#", "/play.html#"))
        peer.sendall(play_start(settings="console"))
        wait("document.getElementById('clock')?.textContent !== '—'")
        assert js("return document.getElementById('kept').hidden")  # nothing to report
        assert js("return document.getElementById('clockLabel').textContent === 'left'")
        peer.sendall(event("pad_sensitivity", 1, normal=1, aim=1) + event("pad_keys", 1, layout="standard", own={}))
        wait("!document.getElementById('keyEditor').hidden")
        assert js("return ['sensitivityState','keysState'].every(id => document.getElementById(id).textContent === '')")
        peer.sendall(event("pad_saved", 2, ok=False, text="disk full"))
        wait("document.getElementById('saveWarning').innerText.includes('disk full')")
        assert js("return document.body.innerText.includes('Changes work this session')")
        assert js("return ['sensitivityState','keysState'].every(id => document.getElementById(id).textContent.includes('Couldn’t save on PS5'))")
        send("Refresh")
        wait("document.getElementById('saveWarning')?.innerText.includes('disk full')")
        peer.sendall(event("pad_saved", 3, ok=True, text=""))
        wait("document.getElementById('saveWarning').hidden")
        assert js("return !document.body.innerText.includes('disk full')")
        assert js("return ['sensitivityState','keysState'].every(id => document.getElementById(id).textContent === 'Saved')")
        peer.sendall(END)
        wait("document.getElementById('connection').textContent === 'Finished'")
        print("ok console settings priority, save failure, refresh and successful retry")

    with viewer(tmp) as (_, link, peer):
        send("Navigate", url=link)
        wait("document.getElementById('source')?.textContent === 'Live'")
        peer.sendall(START)
        wait("location.pathname === '/play.html' && !document.getElementById('stop')?.disabled && !location.hash")
        peer.sendall(event("pad_config", 100, id=1, ok=True, text="") + LIVE)
        wait("document.getElementById('context')?.textContent === 'On foot'")
        assert js("return document.querySelector('#clock').textContent === '0:59' && !document.querySelector('#limit').hidden")
        assert js("return document.querySelector('#keys').textContent.includes('PrivateTestKey')")
        assert js("return document.querySelector('#full').textContent.startsWith('Full')")
        assert js("return document.querySelector('#leftDot').getAttribute('cy') === '-50'")
        assert js("return document.querySelector('#rightDot').getAttribute('cx') === '50'")
        assert js("return document.querySelector('#r2').value === 32 && document.querySelector('#l2').value === 255")
        assert js("return document.querySelector('#turned').textContent === '52.1° / -3.2°'")
        assert js("return document.querySelector('#profile').textContent === 'Profile #1 applied'")
        # Programs from before this never report it, so there is nothing to change.
        assert js("return document.getElementById('sensitivity').hidden")
        peer.sendall(event("pad_sensitivity", 541800000, normal=1, aim=1))
        wait("!document.getElementById('sensitivity').hidden && !document.getElementById('aimNumber').disabled")
        with peer.makefile("rb") as reader:
            js("const n = document.getElementById('aimRange'); n.value = 0.5; n.oninput({target: n}); n.onchange({target: n})")
            assert json.loads(reader.readline()) == dict(play=1, id=1, op="sensitivity", normal=1, aim=.5)
            assert js("return document.getElementById('sensitivityState').textContent === 'Sending'")
            peer.sendall(event("pad_config", 541810000, id=1, ok=True, text="sensitivity"))
            peer.sendall(event("pad_sensitivity", 541810000, normal=1, aim=.5))
            wait("document.getElementById('sensitivityState').textContent === 'In use'")
            assert js("return document.getElementById('aimNumber').value === '0.5' && document.getElementById('normalNumber').value === '1'")
            assert js("return document.querySelector('#profile').textContent === 'Profile #1 applied'")
            assert js("return getComputedStyle(document.getElementById('sensitivityReset')).visibility === 'visible'")
            peer.sendall(event("pad_saved", 541811000, ok=True, text=""))
            wait("document.getElementById('sensitivityState').textContent === 'Saved'")
            js("const n = document.getElementById('aimNumber'); n.value = 4; n.oninput(); n.value = 0.5")
            peer.sendall(event("pad_saved", 541812000, ok=True, text="") + event("pad_config", 541812000, id=1, ok=True, text=""))
            time.sleep(.1)
            assert js("return document.getElementById('sensitivityState').textContent === ''")  # not what is being typed
            capture("sensitivity")
            js("document.getElementById('sensitivityReset').click()")
            assert json.loads(reader.readline()) == dict(play=1, id=2, op="sensitivity", normal=1.7, aim=1.2)
            peer.sendall(event("pad_config", 541820000, id=2, ok=True, text="sensitivity"))
            peer.sendall(event("pad_sensitivity", 541820000, normal=1.7, aim=1.2))
            wait("document.getElementById('aimNumber').value === '1.2' && document.getElementById('normalNumber').value === '1.7' && document.getElementById('sensitivityState').textContent === 'In use'")
            assert js("return getComputedStyle(document.getElementById('sensitivityReset')).visibility === 'hidden'")
        # The keys: hidden for programs that do not report them.
        assert js("return document.getElementById('keyEditor').hidden")
        def keys_in_use(at, number, own):
            peer.sendall(event("pad_config", at, id=number, ok=True, text="keys") + event("pad_keys", at, layout="standard", own=own))
        peer.sendall(event("pad_keys", 541830000, layout="standard", own={}))
        wait("!document.getElementById('keyEditor').hidden && document.getElementById('keysState').textContent === ''")
        assert js("return document.getElementById('keysUndo').hidden && document.getElementById('keysReset').hidden && document.getElementById('numberKeys').hidden")
        # Tapping and holding are told apart on the key itself.
        assert js("return [...document.querySelectorAll('[data-key=Tab] span')].map(e => e.textContent).join('|') === 'Tap: Pick up|Hold: Wheel'")
        js("document.querySelector('[data-key=Q]').click()")
        assert js("const b = document.getElementById('keyDetails').getBoundingClientRect(); return b.height > 0 && b.bottom <= innerHeight + 1")
        js("document.querySelector('#keyDetails select').value = 'crouch'")
        peer.sendall(event("pad_keys", 541831000, layout="standard", own=dict(plane=dict(yaw_left=["K"]))))
        wait("document.querySelector('[data-scope=plane]').matches('.own')")
        assert js("return document.querySelector('#keyDetails select').value === 'crouch'")
        peer.sendall(event("pad_keys", 541832000, layout="standard", own={}))
        wait("!document.querySelector('[data-scope=plane]').matches('.own')")
        js("document.querySelector('#keyDetails h3 button').click()")
        assert js("return document.getElementById('keyDetails').hidden && document.activeElement.dataset.key === 'Q'")
        # A key whose actions have no button yet looks like one without a use, and says so when asked.
        assert js("return document.querySelector('[data-key=T]').textContent === 'T' && document.querySelector('[data-key=T]').title.includes('does nothing yet')")
        assert js("return document.querySelector('[data-key=Space]').textContent === 'SpaceJump'")
        assert js("return document.querySelector('[data-action=jump] span').title === 'Cross'")
        with peer.makefile("rb") as reader:
            js("document.querySelector('[data-action=jump] [aria-label^=Add]').click()")
            wait("!document.getElementById('adding').hidden")
            assert js("return document.querySelector('[data-key=KpEnter]').offsetWidth > 30")
            # Enter works the Cancel button; anywhere else it is a key like any other.
            assert js("return document.activeElement.id === 'adding'")
            js("const b = document.getElementById('addCancel'); b.focus(); b.dispatchEvent(new KeyboardEvent('keydown', {code: 'Enter', bubbles: true, cancelable: true})); b.click()")
            assert js("return document.getElementById('adding').hidden && document.getElementById('keysState').textContent === ''")
            js("document.querySelector('[data-action=jump] [aria-label^=Add]').click()")
            js("document.dispatchEvent(new KeyboardEvent('keydown', {code: 'KeyB', bubbles: true, cancelable: true}))")
            sent = json.loads(reader.readline())
            assert sent == dict(play=1, id=3, op="keys", text="version = 2\n[keyboard]\neach_vehicle = true\n[bindings.gameplay]\njump = Space, B\n"), sent
            assert js("return document.getElementById('keysState').textContent === 'Sending'")
            keys_in_use(541840000, 3, dict(gameplay=dict(jump=["Space", "B"])))
            wait("document.getElementById('keysState').textContent === 'In use'")
            assert js("return document.querySelector('[data-key=B]').matches('.own[aria-pressed=true]')")
            assert js("return document.activeElement.getAttribute('aria-label') === 'Add a key to Jump'")  # back where it began
            # Enter still held down does not press the button that has the focus now.
            assert js("const e = new KeyboardEvent('keydown', {code: 'Enter', repeat: true, bubbles: true, cancelable: true}); document.activeElement.dispatchEvent(e); return e.defaultPrevented")
            assert js("return document.querySelector('[data-key=B]').offsetHeight > 30 && document.getElementById('numberKeys').hidden")
            assert js("return new Set([...document.querySelectorAll('[id]')].map(e => e.id)).size === document.querySelectorAll('[id]').length")
            js("document.getElementById('keyEditor').scrollIntoView()")
            capture("keys")
            send("SetWindowRect", width=390, height=830)
            assert js("return document.body.scrollWidth <= window.innerWidth")
            assert js("return !document.getElementById('mainKeys').offsetWidth && document.querySelector('.action').offsetHeight > 0")
            capture("keys-narrow")
            js("document.getElementById('showBoards').click()")
            assert js("return document.querySelector('[data-key=B]').offsetWidth > 40 && document.body.scrollWidth <= window.innerWidth")
            capture("keys-narrow-keyboard")
            js("document.getElementById('showBoards').click()")
            send("SetWindowRect", width=1366, height=900)
            js("document.querySelector('[data-action=jump] .remove').click()")
            assert json.loads(reader.readline())["text"].endswith("jump = B\n")
            keys_in_use(541850000, 4, dict(gameplay=dict(jump=["B"])))
            wait("document.querySelector('[data-key=Space]').title === 'Space: nothing'")
            # Something the program refuses comes back as it was.
            js("document.querySelectorAll('[data-action=pause] .remove')[0].click()")
            js("document.querySelector('[data-action=jump] [aria-label^=Add]').click()")  # nothing is confirmed by this
            assert js("return document.getElementById('keysState').textContent === 'Sending'")
            # Letters typed on the row of another action change nothing.
            js("document.querySelector('[data-action=crouch] [aria-label^=Add]').dispatchEvent(new KeyboardEvent('keydown', {code: 'KeyL', bubbles: true, cancelable: true}))")
            assert js("return !document.getElementById('adding').hidden")
            js("document.getElementById('addCancel').click()")
            assert json.loads(reader.readline())["id"] == 5
            peer.sendall(event("pad_config", 541860000, id=5, ok=False, text="pause needs a key"))
            wait("document.getElementById('profileProblem').hidden")
            wait("document.getElementById('keysState').textContent.includes('pause needs a key')")
            assert js("return document.querySelectorAll('[data-action=pause] .binding').length === 2")
            js("document.querySelector('[data-action=jump] [aria-label^=Add]').click(); document.querySelector('[data-key=F5]').click()")
            assert js("return document.getElementById('keysState').textContent.includes('belongs to the program')")
            js("document.getElementById('addCancel').click(); document.getElementById('keysUndo').click()")
            assert json.loads(reader.readline())["text"].endswith("jump = Space, B\n")
            keys_in_use(541870000, 6, dict(gameplay=dict(jump=["Space", "B"])))
            wait("!document.getElementById('keysReset').hidden && document.getElementById('keysState').textContent === 'In use'")
            # A key set in the game meanwhile stays when an older change here is taken back.
            js("document.querySelector('[data-action=crouch] [aria-label^=Add]')?.click()")
            js("document.dispatchEvent(new KeyboardEvent('keydown', {code: 'KeyJ', bubbles: true, cancelable: true}))")
            assert "J" in json.loads(reader.readline())["text"]
            both = dict(jump=["Space", "B"], crouch=["LCtrl", "J"])
            keys_in_use(541871000, 7, dict(gameplay=both))
            peer.sendall(event("pad_keys", 541871500, layout="standard", own=dict(gameplay=both, helicopter=dict(yaw_left=["K"]))))
            wait("document.querySelector('[data-scope=helicopter]').matches('.own')")
            wait("document.getElementById('keysState').textContent === 'In use' && !document.getElementById('keysUndo').disabled && !document.getElementById('keysUndo').hidden")
            js("document.getElementById('keysUndo').click()")
            back = json.loads(reader.readline())["text"]
            assert "yaw_left = K" in back and "crouch" not in back and "jump = Space, B" in back, back
            keys_in_use(541872000, 8, dict(gameplay=dict(jump=["Space", "B"]), helicopter=dict(yaw_left=["K"])))
            wait("document.getElementById('keysState').textContent === 'In use'")
            # Enter on the button of another action presses that button and is not taken as the new key.
            js("document.querySelector('[data-action=jump] [aria-label^=Add]').click()")
            js("const b = document.querySelector('[data-action=crouch] [aria-label^=Add]'); b.focus(); b.dispatchEvent(new KeyboardEvent('keydown', {code: 'Enter', bubbles: true, cancelable: true}))")
            assert js("return !document.getElementById('adding').hidden && document.getElementById('keysState').textContent === 'In use'")
            # The other layout cannot be changed here, so nothing is captured any more.
            peer.sendall(event("pad_keys", 541873000, layout="compact", own={}))
            wait("document.getElementById('adding').hidden && document.getElementById('keysState').textContent.includes('Only the standard')")
            peer.sendall(event("pad_keys", 541874000, layout="standard", own=dict(gameplay=dict(jump=["Space", "B"]))) + event("pad_sensitivity", 541874000, normal=1.7, aim=1.2))
            wait("document.getElementById('keysState').textContent === 'In use'")
            held = js("const b = document.getElementById('keysReset'); const e = new KeyboardEvent('keydown', {key: 'Enter', repeat: true, cancelable: true}); b.onkeydown(e); return e.defaultPrevented")
            assert held
            js("document.getElementById('keysReset').click(); document.getElementById('keysReset').click()")  # asks first; a double click is once
            assert js("return document.getElementById('keysReset').textContent === 'Press again to reset' && document.getElementById('keysState').textContent === 'In use'")
            time.sleep(.85)
            js("document.getElementById('keysReset').click()")
            assert json.loads(reader.readline())["text"] == "version = 2\n[keyboard]\neach_vehicle = true\n"
            keys_in_use(541880000, 9, {})
            wait("document.getElementById('keysState').textContent === 'In use'")
            assert js("return document.querySelectorAll('#keyEditor .key.own').length === 0")
        js("document.querySelector('[data-scope=map]').click(); document.querySelector('[data-key=LMB]').click()")
        assert js("return document.getElementById('keyDetails').textContent.includes('Cross')")
        capture("keys-map")
        # Every kind of vehicle has keys of its own here, and looking at them does not change the mode.
        for scope in ("motorcycle", "bicycle", "boat", "helicopter", "plane", "parachute"):
            js(f"document.querySelector('[data-scope={scope}]').click()")
            assert js("return document.querySelectorAll('#actionList .action').length > 15 && document.querySelectorAll('.key.used').length > 5"), scope
        assert js("return document.getElementById('context').textContent === 'On foot'")
        js("document.querySelector('[data-scope=plane]').click()")
        assert js("return document.querySelector('[data-key=G]').textContent.includes('Landing gear')")
        assert js("return document.querySelector('[data-key=Space]').textContent.includes('Tap Cross') && document.querySelector('[data-key=Space]').matches('.used')")
        js("const f = document.getElementById('keySearch'); f.value = 'landing'; f.oninput()")
        assert js("return document.getElementById('keyDetails').hidden && document.querySelectorAll('#actionList .action').length === 1 && document.querySelector('[data-key=W]').matches('.other') && !document.querySelector('[data-key=G]').matches('.other')")
        js("document.getElementById('keySearch').onkeydown(new KeyboardEvent('keydown', {key: 'Enter', cancelable: true}))")
        assert js("return document.activeElement.getAttribute('aria-label') === 'Add a key to Landing gear'")
        js("document.activeElement.click()")  # every key can be chosen now, so none is dimmed
        assert js("return !document.querySelector('.key.other') && document.getElementById('addingWhat').textContent.includes('Landing gear')")
        js("document.getElementById('addCancel').click()")
        assert js("return document.querySelector('[data-key=W]').matches('.other')")
        # Looking at the keys of a plane while on foot: what is pressed there is not shown here.
        assert js("return document.getElementById('keysFor').textContent === 'Keys for: Plane. Now playing: On foot.'")
        peer.sendall(event("pad_context", 541894000, context="gameplay") + event("pad_live", 541895000, **dict({k: v for k, v in NEUTRAL.items() if k != "minigame"}, context="gameplay", confirmed_time_us=541895000),
                           keys=["W"], actions=[], layers=[], turned=[0, 0], dropped=0))
        wait("document.getElementById('keys').textContent === 'W'")
        assert js("return !document.querySelector('.key.down')")
        js("document.querySelector('[data-scope=gameplay]').click()")
        assert js("return document.querySelector('[data-key=W]').matches('.down') && document.getElementById('keysFor').hidden")
        js("const f = document.getElementById('keySearch'); f.value = 'nothing like it'; f.oninput()")
        assert js("return document.getElementById('actionList').textContent.includes('No action')")
        js("const f = document.getElementById('keySearch'); f.value = ''; f.oninput()")
        assert js("return !document.querySelector('.key.other')")
        # What needs attention is never inside the closed part, and in view wherever the page is scrolled to.
        js("document.getElementById('keyEditor').scrollIntoView()")
        assert js("return scrollY > 100 && ['stop','connection','limit'].every(id => { const b = document.getElementById(id).getBoundingClientRect(); return b.height && b.top >= 0 && b.bottom < innerHeight; })")
        assert js("return ['warning','reportWarning','controlWarning','gameWarning','saveWarning','limit'].every(id => document.getElementById(id).closest('header'))")
        assert js("return !document.getElementById('troubleshooting').open && ['warning','reportWarning','controlWarning','gameWarning','limit','profileProblem','pedals','hotwire','kept','stop','keyEditor','sensitivity'].every(id => !document.getElementById(id).closest('details'))")
        js("document.querySelector('[data-scope=gameplay]').click()")
        assert js("return document.getElementById('minigame').hidden")  # old stream
        assert js("return document.getElementById('automatic').hidden && document.getElementById('aimRoute').hidden")
        assert js("return document.getElementById('mouseMeasured').hidden")
        capture("play")
        transition = event("pad_context", 541900000, context="minigame", minigame="hotwire")
        peer.sendall(transition)
        wait("document.getElementById('context').textContent === 'Hotwire'")
        assert js("return document.getElementById('frameState').textContent === 'Waiting for a frame'")
        assert js("return document.getElementById('right').textContent === '—'")
        peer.sendall(HOTWIRE)
        wait("document.getElementById('heldPoint').textContent === '0.600 / 0.800'")
        assert js("return document.getElementById('frameState').textContent === 'Frame · Hotwire'")
        assert js("return document.getElementById('pedals').hidden")
        assert js("return document.querySelectorAll('nav > span:not([hidden])').length === 4")
        assert js("return document.querySelector('nav [aria-current=true]').id === 'minigame'")
        assert js("return document.querySelector('#heldRing').getAttribute('cx') === '30'")
        assert js("return document.querySelector('#heldRing').getAttribute('cy') === '-40'")
        assert js("return document.querySelector('#camera').hidden && !document.querySelector('#hotwire').hidden")
        capture("hotwire")
        send("SetWindowRect", width=390, height=830)
        peer.sendall(HOTWIRE)
        assert js("return document.body.scrollWidth <= window.innerWidth")
        capture("hotwire-narrow")
        wait("document.querySelector('#keys').textContent === '—'")
        assert js("return document.querySelector('#held').getAttribute('visibility') === 'hidden'")
        send("Refresh")
        wait("document.querySelector('#context')?.textContent === 'Hotwire' && !document.querySelector('#stop').disabled")
        assert js("return document.querySelector('#connection').textContent !== 'Live'")
        assert js("return document.getElementById('heldPoint').textContent === '—' && document.getElementById('keys').textContent === '—'")
        assert js("return document.getElementById('frameState').textContent === 'Waiting for a frame'")
        center = dict(json.loads(HOTWIRE), aim_held=[0, 0], keys=["MMB"], actions=["minigame_recentre"],
                      left=[128, 128], right=[128, 128])
        peer.sendall((json.dumps(center) + "\n").encode())
        wait("document.querySelector('#heldPoint').textContent === '0.000 / 0.000'")
        assert js("return document.querySelector('#held').getAttribute('visibility') === 'visible'")
        peer.sendall(event("pad_config", 542100000, id=2, ok=True, text=""))
        wait("document.querySelector('#profile').textContent === 'Profile #2 applied'")
        assert js("return document.querySelector('#heldPoint').textContent === '—'")
        # A conflicting sample at the selection timestamp cannot confirm the new mode.
        previous = dict(json.loads(HOTWIRE), time_us=543000000)
        peer.sendall(event("pad_context", 543000000, context="vehicle") +
                     (json.dumps(previous) + "\n").encode() +
                     event("pad_status", 544000000, sent=2, failed=0, longest_gap_us=8000, longest_call_us=10))
        wait("document.querySelector('#clock').textContent === '0:56'")
        wait("document.querySelector('nav [aria-current=true]').id === 'vehicle'")
        assert js("return !document.getElementById('pedals').hidden && document.getElementById('pedals').textContent.includes('release the accelerator')")
        assert js("return document.querySelector('#heldPoint').textContent === '—'")
        assert js("return !document.querySelector('#camera').hidden && document.querySelector('#hotwire').hidden")
        print("ok F4 mode overview, held stick, signed Y axis, stale input, center and exit")
        # Right cancels the radio opener. The logical action and layer can
        # still be active while no button reaches the controller.
        radio = event("pad_live", 544100000, context="vehicle", minigame="", layers=["radio"],
                      keys=["Right", "Q", "LMB"], actions=["radio_menu", "pad_right", "radio_power"],
                      buttons=[], left=[128, 128], right=[128, 128], l2=0, r2=0, turned=[0, 0], dropped=4)
        peer.sendall(device(1, 544010000) + event("taken", 544020000, id=1, ok=True, system_driver=False) + radio)
        wait("document.getElementById('frameState').textContent === 'Frame · Car'")
        assert js("return document.getElementById('actions').textContent.includes('radio power')")
        assert js("return document.getElementById('buttons').textContent === 'None'")
        peer.sendall(event("gone", 544200000, id=1))
        wait("document.getElementById('keys').textContent === '—'")
        assert js("return document.getElementById('frameState').textContent === 'No current frame'")
        js("document.querySelector('#stop').click()")
        with peer.makefile("rb") as reader:
            assert json.loads(reader.readline())["op"] == "stop"
        # Reload during the timeout and again after it. Neither grants another stop.
        send("Refresh")
        wait("document.querySelector('#connection')?.textContent === 'Stop requested'")
        assert js("return document.querySelector('#stop').disabled && !document.querySelector('#minigame').hidden")
        unconfirmed = "document.querySelector('#warning')?.textContent.includes('Stop unconfirmed')"
        wait(unconfirmed)
        send("Refresh")
        wait("document.querySelector('#connection')?.textContent === 'Stop requested'")
        wait(unconfirmed)
        assert js("return document.querySelector('#stop').disabled")
        peer.sendall(event("error", 544900000, where="read", errno=5, text="device gone"))  # does not push it away
        wait("document.querySelector('#warning').textContent.includes('device gone') && document.querySelector('#warning').textContent.startsWith('Stop unconfirmed')")
        peer.sendall(END)
        wait("document.querySelector('#connection').textContent === 'Finished'")
        assert js("return document.querySelector('#stop').disabled && document.querySelector('#limit').hidden")
        assert js("return !document.body.innerText.includes('PrivateTestKey')")
        assert js("return document.querySelector('#removal').textContent === 'Controller removed'")
        assert js("return document.querySelector('#warning').hidden")
        print("ok fresh samples only after refresh and Stop stays pending until removal")
        print("ok play startup, context, controls, timer, calibration, stale input, narrow screen, stop and removal")

    with viewer(tmp) as (_, link, peer):
        send("SetWindowRect", width=1200, height=920)
        send("Navigate", url=link.replace("/#", "/play.html#"))
        start = START.replace(event("pad_context", 1, context="menu"), b"")
        auto = dict(context_from="simulated", context_assumed=True, no_context="none")
        peer.sendall(start + event("pad_context", 100, context="vehicle", **auto))
        wait("document.querySelector('#automatic[aria-current=true]')")
        assert js("return document.getElementById('sessionSource').textContent === 'Simulated'")
        assert js("return document.querySelector('nav [aria-current=true]').id === 'automatic'")
        assert js("return document.getElementById('contextAssumptions').textContent.includes('vehicle and seat')")
        sample = dict(keys=["W"], actions=["accelerate"], layers=[], turned=[0, 0], dropped=0)
        peer.sendall(event("pad_live", 1048000, **DRIVING, confirmed=True, confirmed_time_us=1048000,
                           **sample, **auto, aim_status="unavailable", aim_in_use="stick"))
        wait("document.getElementById('aimRoute').textContent === 'Stick selected · Native unavailable'")
        capture("automatic-car")
        missing = dict(auto, no_context="no_facts", context_assumed=False)
        peer.sendall(event("pad_context", 1056000, context=None, **missing) +
                     event("pad_live", 1064000, **REJECTED, **missing, dropped=0, aim_status="failed", aim_in_use="none"))
        wait("document.getElementById('frameState').textContent.includes('Last confirmed · Car')")
        assert js("return document.getElementById('reportWarning').textContent.includes('simulated controller')")
        assert js("return document.getElementById('context').textContent === 'Waiting for the game'")
        assert js("return document.getElementById('contextReason').textContent === 'No recent game information.'")
        assert js("return document.getElementById('contextAssumptions').hidden && document.getElementById('aimRoute').hidden")
        assert js("return document.getElementById('r2value').textContent === '255'")
        send("SetWindowRect", width=414, height=800)
        capture("automatic-lost")
        neutral = dict(NEUTRAL, context=None, confirmed_time_us=1072000)
        peer.sendall(event("pad_live", 1072000, **neutral, **missing, **dict(sample, keys=[], actions=[]),
                           aim_status="unavailable", aim_in_use="none"))
        wait("document.getElementById('frameState').textContent === 'Frame · No context'")
        assert js("return document.getElementById('connection').textContent === 'Waiting for the game' && !document.querySelector('#connection.ready')")
        assert js("return document.getElementById('r2value').textContent === '0'")
        assert js("return document.body.scrollWidth <= window.innerWidth")
        manual = dict(context_from="player", context_assumed=False, no_context="none")
        peer.sendall(event("pad_context", 1080000, context="vehicle", **manual))
        wait("document.querySelector('#vehicle[aria-current=true]')")
        assert js("return document.querySelector('nav [aria-current=true]').id === 'vehicle'")
        assert js("return document.getElementById('modeNote').hidden && !document.getElementById('automatic').hidden")
        keys = "[...document.querySelectorAll('nav > span')].filter(e => e.checkVisibility()).map(e => e.innerText.trim()).join('|')"
        sleeps = "!document.querySelector('[data-key=F1]').matches('.taken') && document.querySelector('[data-key=F6]').matches('.taken')"
        peer.sendall(event("pad_keys", 1080000, layout="standard", own={}) + event("pad_context", 1082000, context="vehicle", by_hand=False, **auto))
        wait(keys + " === 'F6 Switch by hand'")
        assert js("return " + sleeps)
        peer.sendall(event("pad_live", 1083000, **DRIVING, confirmed=True, confirmed_time_us=1083000, **sample, **auto, aim_status="available", aim_in_use="native"))
        wait("document.getElementById('connection').textContent === 'Live'")
        assert js("return " + keys + " === 'F6 Switch by hand' && " + sleeps)
        assert js("document.querySelector('[data-key=F1]').click(); return document.querySelector('#keyDetails p').textContent.startsWith('Menu mode, after F6.')")
        capture("automatic-locked")
        peer.sendall(event("pad_context", 1084000, context="vehicle", by_hand=True, **auto))
        wait(keys + " === 'F5 Automatic|F1 Menu|F2 On foot|F3 Car|F4 Hotwire|F6 Lock on automatic'")
        assert js("return document.querySelector('[data-key=F1]').matches('.taken') && document.querySelector('nav [aria-current=true]').id === 'automatic'")
        capture("automatic-unlocked")
        peer.sendall(event("pad_context", 1088000, context="vehicle", **auto))
        wait("document.querySelector('#automatic[aria-current=true]')")
        send("Refresh")
        wait("document.querySelector('#automatic[aria-current=true]')")
        assert js("return document.getElementById('aimRoute').hidden && document.getElementById('keys').textContent === '—'")
        assert js("return document.getElementById('sessionSource').textContent === 'Simulated'")
        peer.sendall(END)
        wait("document.getElementById('connection').textContent === 'Finished'")
        print("ok automatic context, F5, missing data, old accepted frame, manual control and refresh")

    with viewer(tmp) as (_, link, peer):
        send("SetWindowRect", width=1200, height=920)
        send("Navigate", url=link.replace("/#", "/play.html#"))
        peer.sendall(START + event("pad_aim", 100000, **AIM))
        wait("document.getElementById('mouseDelivery')?.textContent === 'Calculated only. The game does not receive this.'")
        assert js("return !document.getElementById('mouseMeasured').hidden && document.getElementById('moveDetails').hidden")
        peer.sendall(event("pad_move", 150000, **MOVE))
        wait("document.getElementById('moveTail').textContent === 'Stick unused'")
        assert js("return document.getElementById('measuredRoute').textContent === 'Native · Camera idle · Interface unavailable'")
        values = js("return Array.from(document.querySelectorAll('#mouseMeasured dd'), el => el.textContent)")
        assert values == ["110 / -37", "7 / 0", "4 / 3", "-1 / 0", "100 / -40", "0 / 0", "2.2° / -0.88°",
                          "125 Hz", "3", "81 ms", "10", "100 / -40", "100 / -40", "2.2° / -0.88°",
                          "2350 counts/s", "0.125° / -0.05°", "Stick unused"], values
        capture("measured")
        send("SetWindowRect", width=390, height=830)
        peer.sendall(event("pad_aim", 200000, **dict(AIM, backend="auto", aim_in_use="stick")) +
                     event("pad_move", 240000, **dict(MOVE, stick_tail_ms=0)))
        wait("document.getElementById('moveTail').textContent === '0 ms'")
        assert js("return document.getElementById('measuredRoute').textContent.includes('Stick fallback')")
        assert js("return document.body.scrollWidth <= window.innerWidth")
        capture("measured-narrow")
        send("Refresh")
        wait("document.getElementById('moveTail')?.textContent === '0 ms'")
        assert js("return document.getElementById('mouseDelivery').dataset.consumed === 'no_interface'")
        peer.sendall(END)
        wait("document.getElementById('connection').textContent === 'Finished'")
        print("ok measured mouse, calculated-only warning, Auto fallback, movement timing and refresh")

    with viewer(tmp) as (_, link, peer):
        send("SetWindowRect", width=1200, height=920)
        send("Navigate", url=link.replace("/#", "/play.html#"))
        peer.sendall(START)
        wait("document.getElementById('stop')?.disabled === false")
        peer.sendall(event("pad", 8000, confirmed=False, confirmed_time_us=None))
        wait("document.getElementById('connection').textContent === 'Not confirmed'")
        assert js("return document.getElementById('r2value').textContent === '—'")
        peer.sendall(event("pad_context", 990000, context="vehicle") +
                     event("pad_live", 1000000, **DRIVING, confirmed=True, confirmed_time_us=1000000,
                           keys=["W"], actions=["accelerate"], layers=[], turned=[0, 0], dropped=0))
        wait("document.getElementById('frameState').textContent === 'Frame · Car'")
        peer.sendall(event("pad_context", 1056000, context="gameplay"))
        wait("document.getElementById('context').textContent === 'On foot'")
        assert js("return document.getElementById('frameState').textContent === 'Waiting for a frame'")
        # A reliable change lands even if a live sample was skipped. The last accepted
        # report is 48 ms newer than the last live frame and belongs to the old mode.
        peer.sendall(event("pad", 1056000, **REJECTED))
        rejected = "document.querySelector('#reportWarning.urgent')?.textContent.includes('may still hold R2')"
        wait(rejected)
        assert js("return document.querySelector('#controller.unconfirmed #frameState:not(.ready)').textContent.includes('Car · +1.048 s')")
        assert js("return document.getElementById('r2value').textContent === '255'")
        assert js("return document.getElementById('keys').textContent === '—'")
        assert js("return document.getElementById('context').textContent === 'On foot'")
        capture("rejected-release")
        send("SetWindowRect", width=390, height=830)
        send("Refresh")
        wait(rejected)
        assert js("return document.body.scrollWidth <= window.innerWidth")
        assert js("return document.getElementById('r2value').textContent === '255'")
        assert js("return document.getElementById('connection').textContent === 'Not confirmed'")
        capture("rejected-release-narrow")
        def recovery(at):
            return event("pad_live", at, **dict(NEUTRAL, confirmed_time_us=at),
                         keys=[], actions=[], layers=[], turned=[0, 0], dropped=1)

        peer.sendall(recovery(1064000) + event("pad", 1064000, **NEUTRAL) +
                     event("pad_status", 1100000, confirmed=True, sent=120, failed=2, longest_gap_us=8000, longest_call_us=10))
        wait("document.querySelector('#frameState.ready')?.textContent === 'Frame · On foot'")
        assert js("return document.getElementById('r2value').textContent === '0'")
        assert js("return !document.querySelector('.unconfirmed, .urgent') && !document.body.innerText.includes('may still hold')")
        # Live rejection without a matching reliable record yet. Stop must stay
        # pending through a late sample, and a failed removal must survive pad_end.
        fire = dict(REJECTED, context="gameplay", confirmed_time_us=1112000)
        peer.sendall(event("pad_live", 1120000, **fire, dropped=1))
        wait(rejected)
        assert js("return document.getElementById('frameState').textContent.includes('On foot · +1.112 s')")
        js("document.getElementById('stop').click()")
        with peer.makefile("rb") as reader:
            # The sensitivity chosen in the first session comes along.
            assert json.loads(reader.readline()) == dict(play=1, id=1, op="sensitivity", normal=1.7, aim=1.2)
            assert json.loads(reader.readline())["op"] == "stop"
        peer.sendall(recovery(1128000))
        wait("document.getElementById('reportWarning').textContent.includes('later report was accepted')")
        assert js("return document.getElementById('connection').textContent === 'Stop requested'")
        assert js("return !document.querySelector('#frameState.ready')")
        peer.sendall(event("pad_removed", 1136000, ok=False, text="failed") +
                     event("end", 1144000, reason="pc") + event("pad_end", 1136000, reason="pc"))
        peer.shutdown(socket.SHUT_WR)
        wait("document.querySelector('#connection').textContent === 'Incomplete'")
        assert js("return document.getElementById('warning').textContent === 'Removal failed. Restart the console.'")
        assert js("return document.getElementById('stop').disabled && !document.querySelector('#removal.ready')")
        print("ok failed release, last confirmed mode and time, refresh, recovery, stop and failed removal")

    with viewer(tmp) as (_, link, peer):
        send("Navigate", url=link.replace("/#", "/play.html#"))
        peer.sendall(START + event("pad_context", 990000, context="vehicle"))
        wait("document.getElementById('context')?.textContent === 'Car' && !document.getElementById('stop').disabled")

        def sample(at, pad):
            return event("pad_live", at, **pad, confirmed=True, confirmed_time_us=at, dropped=8,
                         keys=["W"] if pad["r2"] else [], actions=[], layers=[], turned=[0, 0])

        idle = dict(DRIVING, buttons=[], r2=0)
        # A reliable change contradicts a live sample, even if the next several
        # samples are lost. Exercise each part of the controller report alone.
        for n, (before, after) in enumerate(((idle, DRIVING), (DRIVING, idle),
                                             (idle, dict(idle, buttons=["R1"])), (idle, dict(idle, l2=42)),
                                             (idle, dict(idle, r2=32)), (idle, dict(idle, left=[1, 128])),
                                             (idle, dict(idle, right=[128, 0])), (idle, dict(idle, context="menu")))):
            at = 1000000 + n * 100000
            peer.sendall(sample(at, before))
            wait("document.querySelector('#frameState.ready')?.textContent === 'Frame · Car'")
            assert js("return document.getElementById('r2value').textContent === '" + str(before["r2"]) + "'")
            peer.sendall(event("pad", at + 56000, **after, confirmed=True, confirmed_time_us=at + 56000) +
                         sample(at + 48000, before))
            wait("document.getElementById('frameState').textContent === 'Waiting for a frame'")
            assert js("return document.getElementById('connection').textContent !== 'Live' && document.getElementById('reportWarning').hidden")
            assert js("return ['keys','buttons','left','right','l2value','r2value'].every(id => document.getElementById(id).textContent === '—')")
        # The guard can interrupt even a previously accepted neutral, without
        # incrementing the failed counter. A historical zero cannot prove release.
        peer.sendall(sample(2000000, idle) +
                     event("pad", 2008000, **idle, confirmed=True, confirmed_time_us=2008000))
        wait("document.getElementById('connection').textContent === 'Live'")
        peer.sendall(event("pad_status", 2016000, confirmed=False, sent=200, failed=0, longest_gap_us=8000, longest_call_us=10))
        risk = "document.querySelector('#reportWarning.urgent')?.textContent.includes('may still hold R2 or other buttons')"
        wait(risk)
        peer.sendall(event("pad", 2024000, **idle, confirmed=False, confirmed_time_us=2008000))
        wait("document.getElementById('r2value').textContent === '0'")
        assert js("return " + risk)
        assert js("return document.getElementById('connection').textContent === 'Not confirmed'")
        peer.sendall(END)
        wait("document.getElementById('connection').textContent === 'Finished'")
        print("ok dropped samples, conflicting reliable reports, late frames and unconfirmed historical zero")

    if PROBE.exists():
        profile = tmp / "play.cfg"
        profile.write_text("version = 2\n")
        with viewer(tmp, "--profile", profile, "--probe", PROBE) as (_, link, peer):
            peer.sendall(START)
            with peer.makefile("rb") as reader:
                config = json.loads(reader.readline())
            send("Navigate", url=link)
            warning = "!document.querySelector('#controlWarning')?.hidden && " \
                      "document.querySelector('#controlWarning')?.textContent.includes('cannot be changed live')"
            wait(warning)
            peer.sendall(event("pad_config", 3000000, id=config["id"], ok=True, text=""))
            wait("document.querySelector('#profile').textContent === 'Profile #1 applied'")
            assert js("return " + warning)
            send("Refresh")
            wait("document.querySelector('#profile')?.textContent === 'Profile #1 applied'")
            assert js("return " + warning)
            peer.sendall(END)
            print("ok late profile reply preserves the timeout warning, including after refresh")
    else:
        print("skip late profile reply (build kbm_probe or set KBM_PROBE)")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--screenshots", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        with browser(Path(folder)) as session:
            exercise(session, Path(folder), args.screenshots)
