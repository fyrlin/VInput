#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Show USB and virtual controller diagnostic v1 JSONL from stdin or a socket."""
import argparse
import asyncio
from collections import OrderedDict
from contextlib import ExitStack
import hmac
import json
import os
from pathlib import Path
import re
import secrets
import select
import socket
import stat
import subprocess
import sys
import threading
import time
import webbrowser

ROOT = Path(__file__).resolve().parents[1]
MAX_LINE = 65536
MAX_QUEUE = 1 << 20
MAX_DEVICES = 64
MAX_KEYS = 32768
FILES = {"/": "diagnostic.html", "/diagnostic.html": "diagnostic.html",
         "/diagnostic.css": "diagnostic.css", "/diagnostic.js": "diagnostic.js",
         "/diagnostic-page.js": "diagnostic-page.js",
         "/play.html": "play.html", "/play.css": "play.css", "/play.js": "play.js",
         "/client.js": "client.js", "/examples.js": "examples.js", "/pad-buttons.js": "pad-buttons.js", "/keys.js": "keys.js",
         "/context-status.js": "context-status.js"}
TYPES = {".html": "text/html", ".css": "text/css", ".js": "text/javascript"}
COUNTERS = ("reports", "lost")
HEALTH = ("rate_hz", "longest_gap_us", "stalled", "failed", "not_understood")
MOUSE = {"LMB", "RMB", "MMB", "Mouse4", "Mouse5"}
CONTEXT_KEYS = {"menu": "F1", "gameplay": "F2", "vehicle": "F3", "minigame": "F4"}
CONTEXTS = (*CONTEXT_KEYS, "map", "motorcycle", "boat", "helicopter", "plane", "bicycle", "passenger", "parachute", "phone")
CONTEXT_REASONS = {"no_facts": "no fresh game information", "incomplete": "missing information",
                   "not_in_control": "player has no control", "dead": "waiting for respawn",
                   "changing_seat": "changing seats", "settling": "waiting for a stable mode"}
ALREADY_ON = "The mod is on already. Press F10 on the PS5 keyboard, wait a few seconds, and start this again."
NO_GAME = "GTA VI is not running on the PS5. Start it, load your save, and start this again."
PAD_RESTART = "The virtual controller may still be there: restart the console before using it."
PAD_UNCONFIRMED = "!!! Pad report not confirmed | Console may still hold R2 or other buttons"
NO_INTERFACE = "Calculated only. The game does not receive this."


def integer(n, low=0, high=2**53-1):
    return type(n) is int and low <= n <= high


def valid_aim_route(e):
    return (e.get("aim_status") in ("unavailable", "available", "failed")
            and e.get("aim_in_use") in ("none", "stick", "native"))


def valid_measurement(e):
    def pair(key, check):
        values = e.get(key)
        return isinstance(values, list) and len(values) == 2 and all(check(n) for n in values)

    def counts(key):
        return pair(key, lambda n: integer(n, -(2**53-1)))

    def angles(key):
        return pair(key, lambda n: type(n) in (int, float) and -1e15 <= n <= 1e15)

    if not (counts("raw") and counts("sent") and angles("degrees")):
        return False
    if e["type"] == "pad_move":
        return (integer(e.get("ms")) and integer(e.get("reports")) and integer(e.get("peak"))
                and angles("after_deg") and "stick_tail_ms" in e
                and (e["stick_tail_ms"] is None or integer(e["stick_tail_ms"])))
    return (all(counts(key) for key in ("blocked", "other", "skipped", "to_game"))
            and integer(e.get("motion_hz")) and integer(e.get("usb_lost"))
            and e.get("backend") in ("auto", "stick", "native") and valid_aim_route(e)
            and e.get("consumed") in ("no_interface", "unknown", "no", "yes"))


def pad_record(kind):
    return kind == "pad" or kind.startswith("pad_")


def valid_driver(record):
    return "system_driver" in record and (record["system_driver"] is None or type(record["system_driver"]) is bool)


def interface(i):
    return (isinstance(i, dict) and all(integer(i.get(k), 0, 65535)
            for k in ("number", "endpoint", "max_packet", "interval", "longest_report"))
            and all(type(i.get(k)) is bool for k in ("keyboard", "mouse", "boot", "described"))
            and valid_driver(i))


def names(e, key, limit):
    items = e.get(key)
    return (isinstance(items, list) and len(items) <= limit
            and all(isinstance(item, str) and 0 < len(item) <= 64 for item in items))


def valid_context(e):
    if "context" not in e:
        return False
    mode = e["context"]
    # A reliable pad report can carry an earlier context, without the selection fields.
    extended = (e["type"] == "pad" or e.get("context_from") in ("simulated", "game")
                or (e["type"] == "pad_live" and e.get("confirmed") is False and "context_from" in e))
    if mode == "minigame":
        name = e.get("minigame")
        return name == "hotwire" or (extended and isinstance(name, str) and 0 < len(name) <= 64
                                     and name.isascii() and name.replace("_", "").isalnum())
    if e.get("minigame", "") != "":
        return False
    if extended:
        return mode is None or mode in CONTEXTS
    return isinstance(mode, str) and mode in CONTEXT_KEYS


CAMERA_HOOK = {
    "none": "not changed",
    "installed": "change in place",
    "adopted": "change in place, it was already there",
    "unreadable": "not changed: the game's memory is not readable, trying again",
    "other_code": "not changed: unknown code, another version or another mod",
    "mailbox_in_use": "not changed: the memory for the angles is in use",
    "no_room": "not changed: no free room, other mods use it",
    "write_failed": "!!! WRITING FAILED",
    "removed": "original code restored",
    "not_removed": "!!! ORIGINAL CODE NOT RESTORED - CLOSE THE GAME",
}


# Where the program found the player's keys and sensitivity.
KEPT = {
    "console": "Loaded from PS5. At startup, PS5 settings take priority over PC settings.",
    "none": "No PS5 settings yet. Using PC settings where available, otherwise defaults.",
    "invalid": "!!! Couldn't read PS5 settings. Using PC settings where available, otherwise defaults.",
}


def valid_selection(e):
    if "by_hand" in e and type(e["by_hand"]) is not bool:
        return False
    if "context_from" not in e:
        return not any(k in e for k in ("context_assumed", "no_context", "aim_status", "aim_in_use", "by_hand"))
    source, why, assumed = e["context_from"], e.get("no_context"), e.get("context_assumed")
    if (source not in ("player", "simulated", "game") or type(assumed) is not bool
            or not isinstance(why, str) or (why != "none" and why not in CONTEXT_REASONS)):
        return False
    if (source == "player" and (assumed or why != "none")) or (assumed and why != "none"):
        return False
    if e["type"] == "pad_live":
        if not valid_aim_route(e):
            return False
        # A rejected write describes the current selection and a historical frame.
        if e.get("confirmed") is False:
            return True
    return (e.get("context") is None) == (why != "none")


def valid_hold(e):
    if "aim_held" not in e:
        return True
    point = e["aim_held"]
    # Rounding a unit vector to thousandths can put it just outside the circle.
    return (e.get("context") == "minigame" and isinstance(point, list) and len(point) == 2
            and all(type(n) in (float, int) and -1 <= n <= 1 for n in point)
            and point[0]**2 + point[1]**2 <= 1.002)


def valid_pad(e):
    live = e["type"] == "pad_live"
    if live and (not integer(e.get("dropped")) or not valid_selection(e)):
        return False
    if "confirmed" in e or "confirmed_time_us" in e:
        # A failed sample has only the last accepted report, never current input.
        if type(e.get("confirmed")) is not bool or "confirmed_time_us" not in e:
            return False
        at = e["confirmed_time_us"]
        if not e["confirmed"]:
            if any(k in e for k in ("keys", "actions", "layers", "turned", "aim_held")):
                return False
            if at is None:
                return not any(k in e for k in ("context", "minigame", "buttons", "left", "right", "l2", "r2"))
        if not integer(at, 0, e["time_us"]) or (e["confirmed"] and at != e["time_us"]) or not valid_context(e):
            return False
    if live and e.get("confirmed", True):
        turned = e.get("turned")
        if not (valid_context(e) and valid_hold(e)
                and names(e, "keys", 256) and names(e, "actions", 512) and names(e, "layers", 64)
                and isinstance(turned, list) and len(turned) == 2
                and all(type(n) in (float, int) and -1e15 < n < 1e15 for n in turned)):
            return False
    return (names(e, "buttons", 64)
            and all(isinstance(e.get(k), list) and len(e[k]) == 2
                    and all(integer(n, 0, 255) for n in e[k]) for k in ("left", "right"))
            and all(integer(e.get(k), 0, 255) for k in ("l2", "r2")))


# How a click in a menu of the game ended (PadTest::end_click)
CLICKS = {"done": "done", "nothing": "no row there that can be reached", "no_answer": "no answer about the rows", "stuck": "the choice did not move",
          "missed": "the choice went past the row", "too_far": "too many rows", "keys": "ended by a key", "wheel": "ended by the wheel",
          "left": "the menu closed", "interrupted": "the controller was interrupted", "another": "another click followed"}


def valid(e):
    if (not isinstance(e, dict) or not integer(e.get("diag"), 1, 1)
            or not integer(e.get("time_us")) or not isinstance(e.get("type"), str)):
        return False
    kind = e["type"]
    if kind == "pad_hello":
        return (e.get("mode") in ("steps", "keys", "play") and integer(e.get("user"), 0, 2**32-1)
                and (e["mode"] != "play" or integer(e.get("seconds")))
                and isinstance(e.get("system"), str) and isinstance(e.get("version"), str)
                and ("settings" not in e or (isinstance(e["settings"], str) and e["settings"] in KEPT)))
    if kind == "pad_saved":
        return type(e.get("ok")) is bool and isinstance(e.get("text"), str)
    if kind in ("pad_added", "pad_removed"):
        if type(e.get("ok")) is not bool:
            return False
        if e["ok"]:
            return True
        return isinstance(e.get("text"), str) and (kind == "pad_removed" or integer(e.get("errno"), -(2**31)))
    if kind == "pad_context":
        return valid_context(e) and valid_selection(e)
    if kind == "pad_keys":
        return type(e.get("layout")) is str and PageSettings.valid_keys(e.get("own"))
    if kind == "pad_sensitivity":
        return all(type(e.get(k)) in (int, float) and 0 < e[k] <= 10000 for k in ("normal", "aim"))
    if kind == "pad_camera":
        return (isinstance(e.get("hook"), str) and e["hook"] in CAMERA_HOOK and type(e.get("game")) is bool and type(e.get("follow_held")) is bool
                and isinstance(e.get("version"), str) and e.get("version_from") in ("system", "code", "unknown"))
    if kind == "pad_step":
        return integer(e.get("number")) and isinstance(e.get("text"), str)
    if kind == "pad_config":
        return integer(e.get("id")) and type(e.get("ok")) is bool and isinstance(e.get("text"), str)
    if kind == "pad_sees":  # what the prompts of the game say; only for the log
        return all(type(e.get(k)) is bool for k in ("phone", "scrolls", "scope"))
    if kind == "pad_facts":  # what the game listens to, and the kind of vehicle as it counts them; only for the log
        return "kind" in e and (e["kind"] is None or integer(e["kind"], 0, 255)) and names(e, "listens", 64) and integer(e.get("known"), 0, 64)
    if kind == "pad_click":
        return isinstance(e.get("result"), str) and e["result"] in CLICKS and all(integer(e.get(k)) for k in ("id", "x", "y", "presses", "ms"))
    if kind in ("pad", "pad_live"):
        return valid_pad(e)
    if kind in ("pad_aim", "pad_move"):
        return valid_measurement(e)
    if kind == "pad_status":
        return (type(e.get("confirmed", True)) is bool
                and all(integer(e.get(k)) for k in ("sent", "failed", "longest_gap_us", "longest_call_us")))
    if kind == "hello":
        return (e.get("mode") in ("watch", "list") and integer(e.get("seconds"))
                and isinstance(e.get("system"), str) and isinstance(e.get("version"), str))
    if kind in ("end", "pad_end"):
        return isinstance(e.get("reason"), str)
    if kind == "error":
        return (isinstance(e.get("where"), str) and isinstance(e.get("text"), str)
                and integer(e.get("errno"), -(2**31)) and ("id" not in e or integer(e["id"])))
    if not integer(e.get("id")):
        return False
    if kind == "device":
        return (isinstance(e.get("path"), str) and type(e.get("usable")) is bool
                and all(integer(e.get(k), 0, 65535) for k in ("vendor", "product"))
                and isinstance(e.get("interfaces"), list) and len(e["interfaces"]) <= 128
                and all(map(interface, e["interfaces"]))
                and ("why" not in e or isinstance(e["why"], str)))
    if kind in ("taken", "returned"):
        return (type(e.get("ok")) is bool and (kind != "taken" or integer(e.get("refused", 0)))
                and valid_driver(e))
    if kind == "gone":
        return True
    if not all(integer(e.get(k)) for k in COUNTERS):
        return False
    if kind == "input":
        return (isinstance(e.get("keys"), list) and len(e["keys"]) <= 256
                and all(isinstance(k, str) and len(k) <= 64 for k in e["keys"])
                and isinstance(e.get("motion"), list) and len(e["motion"]) == 2
                and all(integer(n, -(2**53-1)) for n in [*e["motion"], e.get("wheel")]))
    return kind == "status" and all(integer(e.get(k)) for k in HEALTH) and valid_driver(e)


def safe(value):
    # Escape newlines, C0/C1, bidi controls and unpaired surrogates, even on a pipe.
    return ascii(value)[1:-1]


def driver_text(value):
    return "unknown" if value is None else str(value)


def terminal(e):
    kind = e["type"]
    tag = f'#{e["id"]} ' if "id" in e and integer(e["id"]) else ""
    if kind == "hello":
        return f'{e["mode"]} | {safe(e["system"])} | {safe(e["version"])}' + (f' | limit {e["seconds"]}s' if e["seconds"] else "")
    if kind == "end":
        return "End: " + safe(e["reason"])
    if kind == "error":
        return f'{tag}Error {safe(e["where"])} ({e["errno"]}): {safe(e["text"])}'
    if kind == "device":
        lines = [f'{tag}{e["vendor"]:04x}:{e["product"]:04x} {safe(e["path"])} usable={e["usable"]}']
        if not e["usable"] and "why" in e:
            lines[0] += " why=" + safe(e["why"])
        for i in e["interfaces"]:
            types = "+".join(k for k in ("keyboard", "mouse") if i[k]) or "other"
            lines.append(f'  IF {i["number"]} EP {i["endpoint"]:#04x} {types} report={i["longest_report"]}B '
                         f'packet={i["max_packet"]}B interval={i["interval"]} boot={i["boot"]} '
                         f'described={i["described"]} driver={driver_text(i["system_driver"])}')
        return "\n".join(lines)
    if kind == "gone":
        return tag + "Unplugged or unreadable | keys and buttons released"
    driver = driver_text(e.get("system_driver"))
    if kind == "returned":
        return f'{tag}restart_accepted={e["ok"]} system_driver={driver} | Check the device separately'
    if kind == "taken":
        detail = f' refused={e["refused"]}' if "refused" in e else ""
        return f'{tag}taken ok={e["ok"]} system_driver={driver}{detail}'
    totals = f'reports={e["reports"]} lost={e["lost"]}'
    if kind == "input":
        keys = " ".join(safe(k) for k in e["keys"] if k not in MOUSE)
        buttons = " ".join(k for k in e["keys"] if k in MOUSE)
        return (f'{tag}keys=[{keys}] buttons=[{buttons}] x={e["motion"][0]} y={e["motion"][1]} '
                f'wheel={e["wheel"]} {totals}')
    return (f'{tag}{e["rate_hz"]} Hz gap={e["longest_gap_us"]}us {totals} stalled={e["stalled"]} '
            f'failed={e["failed"]} not_understood={e["not_understood"]} system_driver={driver}')


class PadRun:
    """Keys and play have their own USB hello/end inside the controller run."""
    def __init__(self, hello):
        self.started = self.last = hello["time_us"]
        self.mode = hello["mode"]
        self.added = self.removed = None
        self.stays = self.mode == "play" and hello.get("seconds") == 0
        self.ended = self.camera_closed = False
        self.failed = self.reports = 0
        self.next_aim = self.started
        self.save_aim = False
        self.saved = False

    def accept(self, e):
        # USB may wait for drivers for three seconds. The final pad_end
        # follows USB end on the wire but still carries the earlier pad time.
        kind = e["type"]
        # Earlier versions gave the last record of the camera a later time than those after it.
        closing = self.camera_closed and kind in ("pad_saved", "pad_removed", "pad_end") and e["time_us"] >= self.started
        if self.ended or (e["time_us"] < self.last and not closing):
            return False
        if kind in ("pad", "pad_live") and e.get("confirmed_time_us") is not None and e["confirmed_time_us"] < self.started:
            return False
        if self.removed is not None and kind != "pad_end":
            return False
        if kind == "pad_step" and self.mode != "steps":
            return False
        if kind in ("pad_live", "pad_config", "pad_aim", "pad_move", "pad_camera", "pad_sensitivity", "pad_keys", "pad_saved", "pad_sees", "pad_facts", "pad_click") and self.mode != "play":
            return False
        if kind == "pad_aim":
            # Keep full-rate measurements for the page and one per second for the terminal and log.
            self.save_aim = e["time_us"] >= self.next_aim
            if self.save_aim:
                self.next_aim = e["time_us"] + 1_000_000
        if kind == "pad_context" and self.mode == "steps":
            return False
        if kind == "pad_added":
            if self.added is not None:
                return False
            self.added = e["ok"]
        elif kind == "pad_camera":
            self.camera_closed = e["hook"] in ("removed", "not_removed")
        elif kind == "pad_removed":
            self.removed = e["ok"]
        elif kind == "pad_end":
            self.ended = True
        self.last = max(self.last, e["time_us"])
        return True

    def display(self, e):
        kind = e["type"]
        if kind == "pad_live":
            return None
        if kind == "pad_aim":
            if not self.save_aim:
                return None
            warning = " | " + NO_INTERFACE if e["consumed"] == "no_interface" else ""
            return (f'Mouse, measured | backend={e["backend"]} native={e["aim_status"]} route={e["aim_in_use"]} '
                    f'consumed={e["consumed"]}{warning} | raw={e["raw"]} blocked={e["blocked"]} other={e["other"]} '
                    f'skipped={e["skipped"]} sent={e["sent"]} to_game={e["to_game"]} degrees={e["degrees"]} '
                    f'motion_hz={e["motion_hz"]} usb_lost={e["usb_lost"]}')
        if kind == "pad_saved":
            if e["ok"] and self.saved:
                return None
            self.saved = e["ok"]
            return ("Settings | Keys and sensitivity saved on PS5." if e["ok"] else
                    f"!!! Couldn't save on PS5: {safe(e['text'])}. Changes work this session. Older PS5 settings may "
                    "return next time. Fix the problem, then change a setting to retry.")
        if kind == "pad_keys":
            count = sum(map(len, e["own"].values()))
            return f"Keys | {count} changed" if count else "Keys | defaults"
        if kind == "pad_sensitivity":
            return f'Mouse sensitivity | normal {e["normal"]:g} | aiming {e["aim"]:g}'
        if kind in ("pad_sees", "pad_facts"):
            return None
        if kind == "pad_click":
            return f'Menu click | {CLICKS[e["result"]]} | {e["presses"]} rows, {e["ms"]} ms'
        if kind == "pad_camera":
            version = f'version {safe(e["version"]) or "unknown"} (from {e["version_from"]})' if e["game"] else "not running"
            held = " | may turn back behind some vehicles" if e["hook"] in ("installed", "adopted") and not e["follow_held"] else ""
            return f'Game camera | {CAMERA_HOOK[e["hook"]]} | GTA VI {version}{held}'
        if kind == "pad_move":
            tail = e["stick_tail_ms"] if e["stick_tail_ms"] is not None else "unused"
            return (f'Mouse movement | {e["ms"]} ms reports={e["reports"]} raw={e["raw"]} sent={e["sent"]} '
                    f'degrees={e["degrees"]} peak={e["peak"]} counts/s after_deg={e["after_deg"]} stick_tail_ms={tail}')
        if kind == "pad_config":
            result = "applied" if e["ok"] else "rejected"
            if e["ok"] and e["text"] in ("sensitivity", "keys"):
                return None
            return f'Profile #{e["id"]} {result} {safe(e["text"])}'.rstrip()
        if kind == "pad_hello":
            limit = "" if self.mode != "play" else "\n" + STAYS if self.stays else f' | limit {e["seconds"]}s | F10 stops'
            return (f'Virtual controller | {self.mode} | {safe(e["system"])} | {safe(e["version"])} | '
                    f'user={e["user"]}{limit}' + (f'\nSettings | {KEPT[e["settings"]]}' if "settings" in e else ""))
        if kind == "pad_added":
            if not e["ok"]:
                return f'!!! Could not add virtual controller ({e["errno"]}): {safe(e["text"])}'
            return "Virtual controller added"
        if kind == "pad_context":
            name = e.get("minigame") or e["context"] or "no context"
            if "context_from" in e:
                source = e["context_from"]
                who = "Manual" if source == "player" else f"Automatic ({source})"
                reason = CONTEXT_REASONS.get(e["no_context"])
                detail = f" | {reason}" if reason else " | assumed" if e["context_assumed"] else ""
                keys = ("F1-F4 manual, F5 automatic" if "by_hand" not in e else  # logs up to play-native-43
                        "F1-F4 manual, F5 automatic, F6 locks" if e["by_hand"] else "F6 unlocks F1-F5")
                return f"Pad context: {name} | {who}{detail} | {keys}"
            return f'Pad context: {name} ({CONTEXT_KEYS[e["context"]]}) selected, waiting for a report'
        if kind == "pad_step":
            seconds = (e["time_us"] - self.started) / 1_000_000
            return f'>>> STEP {e["number"]}  +{seconds:.3f}s | {safe(e["text"])}'
        if kind == "pad":
            prefix = ""
            if "confirmed" in e:
                if e["confirmed_time_us"] is None:
                    return PAD_UNCONFIRMED + " | No accepted report yet"
                seconds = (e["confirmed_time_us"] - self.started) / 1_000_000
                name = e.get("minigame") or e["context"] or "no context"
                if not e["confirmed"]:
                    prefix = PAD_UNCONFIRMED + " | Last confirmed "
                prefix += f"{name} +{seconds:.3f}s | "
            buttons = " ".join(safe(b) for b in e["buttons"])
            return (f'{prefix}Pad buttons=[{buttons}] left={e["left"]} right={e["right"]} '
                    f'L2={e["l2"]} R2={e["r2"]}')
        if kind == "pad_status":
            self.reports += 1
            grew = e["failed"] > self.failed
            self.failed = e["failed"]
            confirmed = e.get("confirmed", True)
            if confirmed and not grew and e["longest_gap_us"] <= 50_000 and self.reports % 10:
                return None
            prefix = "" if confirmed else PAD_UNCONFIRMED + " | "
            return (f'{prefix}Pad sent={e["sent"]} failed={self.failed} gap={e["longest_gap_us"]}us '
                    f'call={e["longest_call_us"]}us')
        if kind == "pad_removed":
            if not e["ok"]:
                return "!!! REMOVAL FAILED - RESTART THE CONSOLE | " + safe(e["text"])
            return "Virtual controller removed"
        if kind == "pad_end":
            return (ENDED.get(e["reason"]) if self.stays else None) or "Pad end: " + safe(e["reason"])


STAYS = ("No time limit. Closing the terminal or page leaves controls running.\n"
         "If you enabled prompts, wait for their startup message before closing. Active prompts keep working too.\n"
         "F10 stops both. They stop automatically about 10 seconds after the game closes. Press F10 before Rest Mode (untested).")
LEFT = ("PC disconnected. The mod may still be running. Press F10 on the PS5 keyboard to stop it.\n"
        "To change keys or sensitivity again, press F10 on the PS5 keyboard, then restart the mod from the PC.")
ENDED = {"f10": "Mod stopped with F10.", "game_closed": "Mod stopped because the game closed."}


class Session:
    def __init__(self):
        self.pad = None
        self.warnings = set()
        self.start(None)

    def left_running(self):
        """The connection ended, but the mod does not end with it."""
        return bool(self.pad and self.pad.stays and self.pad.added and self.pad.removed is None and not self.pad.ended)

    def check_pad(self):
        # Keep a bounded set across concatenated logs. A later clean run
        # cannot confirm removal of a controller from an earlier run.
        if not self.pad:
            return
        if self.left_running():
            self.warnings.add(LEFT)
            return
        if not self.pad.ended:
            self.warnings.add("Input ended without pad_end. The controller test is incomplete.")
        if (self.hello or (self.pad.mode != "steps" and self.pad.added)) and not self.ended:
            self.warnings.add("USB watch ended without an end record.")
        if not self.pad.removed:
            self.warnings.add(PAD_RESTART)

    def start(self, pad):
        self.check_pad()
        self.last = self.highest = -1
        self.devices = {}
        self.ended = self.hello = False
        self.pad = pad

    def accept(self, e):
        if not valid(e):
            return False
        kind = e["type"]
        if kind == "pad_hello":
            self.start(PadRun(e))
        if pad_record(kind):
            return self.pad is not None and self.pad.accept(e)
        if kind == "hello":
            if not self.pad or self.pad.ended:
                self.start(None)
            elif self.pad.mode == "steps" or self.hello:
                return False
            self.hello = True
        if self.ended or e["time_us"] < self.last or (self.pad and (self.pad.ended or kind == "input")):
            return False
        if kind == "end":
            self.ended = True
        elif kind not in ("hello", "error"):
            key = e["id"]
            if kind == "device":
                if key <= self.highest or len(self.devices) >= MAX_DEVICES:
                    return False
                self.highest = key
                self.devices[key] = "listed"
            elif key not in self.devices:
                return False
            elif kind in ("input", "status"):
                if self.devices[key] != "active":
                    return False
            elif kind == "taken":
                if self.devices[key] != "listed":
                    return False
                self.devices[key] = "active" if e["ok"] else "failed"
            elif kind in ("gone", "returned"):
                self.devices[key] = kind
        self.last = e["time_us"]
        return True


def token():
    """The diagnostic token has its own name and cannot authenticate settings."""
    secret = secrets.token_hex(24)
    base = os.environ.get("XDG_RUNTIME_DIR", "")
    if not os.path.isabs(base):
        return secret
    folder = Path(base) / "kbm-workbench"
    try:
        folder.mkdir(mode=0o700, exist_ok=True)
        st = folder.lstat()
        if not stat.S_ISDIR(st.st_mode) or st.st_uid != os.getuid() or stat.S_IMODE(st.st_mode) != 0o700:
            return secret
        path = folder / "diag-token"
        try:
            with os.fdopen(os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "w") as out:
                out.write(secret)
        except FileExistsError:
            if not stat.S_ISREG(path.lstat().st_mode):
                return secret
            with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as src:
                st = os.fstat(src.fileno())
                if (stat.S_ISREG(st.st_mode) and st.st_uid == os.getuid()
                        and stat.S_IMODE(st.st_mode) == 0o600 and st.st_nlink == 1):
                    raw = src.read(49)
                    if len(raw) == 48 and all(b in b"0123456789abcdef" for b in raw):
                        return raw.decode("ascii")
    except (OSError, AttributeError):
        pass
    return secret


def command(number, op, **fields):
    # The limit includes JSON escaping and the line terminator.
    line = json.dumps(dict(play=1, id=number, op=op, **fields), separators=(",", ":"), ensure_ascii=True)
    data = (line + "\n").encode()
    if len(data) > MAX_LINE:
        raise ValueError("Encoded profile exceeds 64 KiB")
    return data


class Profile:
    """Wait for a complete save. Validate the very bytes that go over the wire."""
    def __init__(self, path, probe):
        self.path, self.probe = path, probe
        self.observed = self.checked = None

    @staticmethod
    def stamp(st):
        return st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns

    def change(self):
        try:
            st = self.path.stat()
        except FileNotFoundError:
            self.observed = self.checked = None
            raise ValueError("Waiting for the profile to be saved") from None
        if not stat.S_ISREG(st.st_mode):
            raise ValueError("Expected a regular profile file")
        st = self.stamp(st)
        if st == self.checked:
            return
        if st != self.observed:
            self.observed = st
            return
        with self.path.open("rb") as src:
            data = src.read(MAX_LINE + 1)
            if self.stamp(os.fstat(src.fileno())) != st:
                return
        self.checked = st
        if len(data) > MAX_LINE or b"\x00" in data:
            raise ValueError("Profile exceeds 64 KiB or contains binary data")
        if not data.isascii():
            raise ValueError("Play requires an ASCII profile")
        text = data.decode("ascii")
        try:
            check = subprocess.run([self.probe, "--check-config", "/dev/stdin"], input=data,
                                   capture_output=True, timeout=1)
        except FileNotFoundError:
            raise ValueError("Build kbm_probe or set --probe to validate profiles") from None
        if check.returncode:
            issues = check.stderr.decode("utf-8", "replace").splitlines()
            raise ValueError(next((s for s in issues if s.startswith("error")), "Invalid profile"))
        if self.stamp(self.path.stat()) == st:
            return text


class PageSettings:
    """What the page changes: two sensitivities, and keys. Kept for the next session. Sent when one begins,
    unless the console has settings of its own."""
    LOW, HIGH = 0.1, 5.0
    NAME = re.compile(r"[a-z_]{1,40}", re.ASCII)
    BINDING = re.compile(r"[A-Za-z0-9]{1,20}(?:\+[A-Za-z0-9]{1,20})?(?::[a-z]{1,10})?", re.ASCII)

    def __init__(self):
        base = os.environ.get("XDG_CONFIG_HOME", "")
        self.folder = (Path(base) if os.path.isabs(base) else Path.home() / ".config") / "kbm-workbench"
        self.lock = threading.Lock()
        self.wanted = self.keys = self.sent_keys = self.sent_first = None
        self.together = False
        self.each_vehicle = True  # the keys know that each kind of vehicle has its own; before that the console spreads those of the car
        saved = self.load("play-sensitivity.json")
        if isinstance(saved, dict) and self.fits(saved.get("normal"), saved.get("aim")):
            self.wanted = saved["normal"], saved["aim"]
        saved = self.load("play-keys.json")
        if isinstance(saved, dict) and saved.get("each_vehicle") is True:
            saved = saved.get("keys")
        else:
            self.each_vehicle = False
        if saved and self.valid_keys(saved):
            self.keys = saved

    def load(self, name):
        try:
            with (self.folder / name).open("rb") as src:
                return json.loads(src.read(MAX_KEYS + 1))
        except (OSError, ValueError, RecursionError):
            return None

    def keep(self, name, value):
        try:
            self.folder.mkdir(mode=0o700, parents=True, exist_ok=True)
            part = (self.folder / name).with_suffix(".tmp")
            part.write_text(json.dumps(value) + "\n")
            part.replace(self.folder / name)
        except OSError as exc:
            print(f"Not kept for the next session: {exc}", file=sys.stderr, flush=True)

    @classmethod
    def fits(cls, *values):
        return all(type(n) in (int, float) and cls.LOW <= n <= cls.HIGH for n in values)

    @classmethod
    def valid_keys(cls, own):
        """{scope: {action: [binding]}}. Only the form: the program itself knows what exists."""
        return (isinstance(own, dict) and len(own) <= 40 and all(
            cls.NAME.fullmatch(scope) and isinstance(actions, dict) and len(actions) <= 300 and all(
                cls.NAME.fullmatch(action) and isinstance(keys, list) and len(keys) <= 8 and
                all(isinstance(k, str) and cls.BINDING.fullmatch(k) for k in keys)
                for action, keys in actions.items())
            for scope, actions in own.items()))

    def set(self, normal, aim):
        with self.lock:
            self.wanted = normal, aim
        self.keep("play-sensitivity.json", {"normal": normal, "aim": aim})

    def set_keys(self, own):
        with self.lock:
            self.keys, self.each_vehicle = own, True

    def begin(self, kept):
        """What the console says it has. Its own settings count: those of this PC may be older. Later changes still
        go out. If it has none, it gets ours in one piece, so that it never keeps half of them."""
        with self.lock:
            if kept == "console":
                self.wanted = self.keys = None
            self.together = kept in ("none", "invalid")

    def change(self):
        """The next command, as its name and fields."""
        with self.lock:
            extra, first, self.together = {}, self.together, False
            self.sent_first = None
            if first and self.wanted is not None and self.keys is not None:
                self.sent_first, self.wanted = self.wanted, None
                extra = dict(normal=self.sent_first[0], aim=self.sent_first[1])
            if self.wanted is not None:
                (normal, aim), self.wanted = self.wanted, None
                self.sent_keys = None
                return "sensitivity", dict(normal=normal, aim=aim)
            if self.keys is not None:
                own, self.keys = self.keys, None
                self.sent_keys = {"each_vehicle": True, "keys": own} if self.each_vehicle else own  # as it is kept
                lines = ["version = 2"] + (["[keyboard]", "each_vehicle = true"] if self.each_vehicle else [])
                for scope, actions in own.items():
                    lines.append(f"[bindings.{scope}]")
                    lines += [f"{action} = {', '.join(keys) or 'none'}" for action, keys in actions.items()]
                return "keys", dict(text="\n".join(lines) + "\n", **extra)

    def answered(self, ok):
        """Keys are kept once the program took them: a bad set must not come back every time."""
        with self.lock:
            own, self.sent_keys = self.sent_keys, None
            first, self.sent_first = self.sent_first, None
            if not ok and first is not None and self.wanted is None:
                self.wanted = first  # refused for the keys: then the sensitivity alone
        if ok and own is not None:
            self.keep("play-keys.json", own)


class PlayControl:
    """One writer, at most one outstanding save. Reading never waits for a reply."""
    def __init__(self, sock, feed, profile):
        self.sock, self.feed, self.profile = sock, feed, profile
        self.closed = threading.Event()
        self.stopping = threading.Event()
        self.answered = threading.Event()
        self.pending = None
        self.deadline = 0
        self.last_message = None
        self.send_lock = threading.Lock()
        self.number = 1

    def status(self, message, warning=False):
        if message == self.last_message:
            return
        self.last_message = message
        print("Play: " + safe(message), file=sys.stderr, flush=True)
        if self.feed:
            self.feed.notice("viewer_control_warning" if warning else "viewer_profile", message)

    def start(self):
        if self.profile:
            threading.Thread(target=self.write, daemon=True).start()

    def reply(self, answer):
        if answer["id"] == self.pending and time.monotonic() < self.deadline:
            if isinstance(self.profile, PageSettings):
                self.profile.answered(answer["ok"])
            self.answered.set()

    def send(self, data):
        # Caller holds send_lock for one nonblocking write only. Python would
        # poll for the reader's entire timeout on sock.send, even with DONTWAIT.
        # fromfd gives us independent Python timeout state. Never change the
        # shared file description's blocking flags.
        try:
            with socket.fromfd(self.sock.fileno(), self.sock.family, self.sock.type) as writer:
                # Windows has no such flag. The timeout set in main() already keeps this socket from waiting there.
                if writer.send(data, getattr(socket, "MSG_DONTWAIT", 0)) != len(data):
                    # An unfinished JSON line cannot safely have Stop appended.
                    raise OSError("Partial command")
            self.number += 1
            return True
        except BlockingIOError:
            return False  # No bytes written. Only a profile may retry.
        except OSError:
            self.closed.set()
            return False

    def unavailable(self):
        if self.feed:
            self.feed.notice("viewer_control", False)
        self.status("PC commands unavailable. Use F10 on the keyboard to stop.", warning=True)

    def stop(self):
        # Bypass file validation, backpressure and the profile reply timer.
        with self.send_lock:
            if self.closed.is_set() or self.stopping.is_set():
                return False
            self.stopping.set()
            if self.send(command(self.number, "stop")):
                if self.feed:
                    self.feed.notice("viewer_stop_ms", 0)
                return True
            self.closed.set()
        self.unavailable()
        return False

    def sensitivity(self, normal, aim):
        source = self.profile  # the writer may drop it at any time
        if not isinstance(source, PageSettings) or self.closed.is_set() or self.stopping.is_set():
            return False
        source.set(normal, aim)
        return True

    def keys(self, own):
        source = self.profile
        if not isinstance(source, PageSettings) or self.closed.is_set() or self.stopping.is_set():
            return False
        source.set_keys(own)
        return True

    def next_save(self):
        if self.pending is not None:
            if self.answered.is_set():
                self.pending = None
            elif time.monotonic() >= self.deadline:
                self.profile = None
                if self.feed:
                    self.feed.notice("viewer_sensitivity", False)
                self.status("No reply in 2 s. Settings cannot be changed live here. "
                            "Use F10 on the keyboard to stop.", warning=True)
            return
        try:
            change = self.profile.change()
            if change is None:
                return None
            if isinstance(self.profile, PageSettings):
                return command(self.number, change[0], **change[1])
            return command(self.number, "config", text=change)
        except (ValueError, OSError, subprocess.TimeoutExpired) as exc:
            self.status(f"Profile not sent. {exc}")

    def write(self):
        while self.profile and not self.closed.is_set() and not self.stopping.is_set():
            data = self.next_save()
            if data and not self.stopping.is_set() and not self.closed.is_set():
                self.answered.clear()
                self.pending = self.number
                if not isinstance(self.profile, PageSettings):
                    self.status(f"Waiting for profile #{self.pending}")
                self.deadline = time.monotonic() + 2  # One budget for sending and receiving the reply.
                while True:
                    with self.send_lock:
                        if self.closed.is_set() or self.stopping.is_set():
                            return
                        if time.monotonic() >= self.deadline:
                            self.closed.set()
                        elif self.send(data):
                            break
                    if self.closed.is_set():
                        self.unavailable()
                        return
                    self.stopping.wait(.05)
            self.closed.wait(.05)


class Feed:
    """One bounded latest-state snapshot plus one bounded mailbox per viewer."""
    def __init__(self):
        self.lock = threading.Lock()
        self.snapshot = OrderedDict()
        self.size = 0
        self.clients = set()
        self.done = None  # empty string on success or a warning for a truncated source
        self.errors = 0
        self.play = False
        self.control = None
        self.stop_started = None
        self.hotwire = False

    def notice(self, name, value):
        self.put({"type": name}, json.dumps({name: value}).encode())

    def replay(self):
        # Called with the feed locked. A new tab waits for a new controller
        # sample, but joins an existing stop request with its original deadline.
        data = b"".join(self.snapshot.values())
        if self.hotwire:
            data += b'{"viewer_hotwire":true}\n'
        if self.stop_started is not None:
            elapsed = int((time.monotonic() - self.stop_started) * 1000)
            data += (json.dumps({"viewer_stop_ms": elapsed}) + "\n").encode()
        return data

    def put(self, event, line):
        # Forward the original, already validated UTF-8 so unknown fields don't
        # change representation or push a valid record over the size limit.
        data = line.rstrip(b"\r\n") + b"\n"
        kind = event["type"]
        with self.lock:
            if kind in ("pad_hello", "pad_end"):
                self.play = kind == "pad_hello" and event["mode"] == "play"
            if kind == "pad_hello" or (kind == "hello" and not self.play):
                self.snapshot.clear()
                self.size = 0
                self.hotwire = False
                self.stop_started = None
            if kind in ("pad_removed", "pad_end"):
                self.stop_started = None
            if kind in ("pad_context", "pad_live") and "minigame" in event:
                self.hotwire = True
            if kind == "viewer_stop_ms":
                self.stop_started = time.monotonic()
            elif kind != "pad_live":
                key = (kind, event.get("id") if kind in ("device", "taken", "status", "input", "returned", "gone") else None)
                if kind == "error":
                    self.errors += 1
                    key = (kind, self.errors % 8)
                self.size -= len(self.snapshot.pop(key, b""))
                self.snapshot[key] = data
                self.size += len(data)
                while self.size > MAX_QUEUE:
                    self.size -= len(self.snapshot.popitem(last=False)[1])
            for client in self.clients:
                if client.pending is not None:
                    if len(client.pending) + len(data) > MAX_QUEUE:
                        client.pending = None
                    else:
                        client.pending.extend(data)


def headers(status, content_type, length=None):
    text = (f"HTTP/1.1 {status}\r\nConnection: close\r\nContent-Type: {content_type}; charset=utf-8\r\n"
            "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
            "Referrer-Policy: same-origin\r\nContent-Security-Policy: default-src 'none'; "
            "style-src 'self'; script-src 'self'; connect-src 'self'; frame-ancestors 'none'\r\n")
    if length is not None:
        text += f"Content-Length: {length}\r\n"
    return (text + "\r\n").encode()


class Client:
    def __init__(self, web, reader, writer):
        self.web, self.reader, self.writer = web, reader, writer
        self.pending = bytearray()

    async def stream(self):
        feed = self.web.feed
        with feed.lock:
            if len(feed.clients) >= 4:
                self.reply("503 Busy")
                return
            feed.clients.add(self)
            self.pending.extend(feed.replay())
        self.writer.write(headers("200 OK", "application/x-ndjson"))
        ping = time.monotonic() + 2
        while not self.reader.at_eof():
            with feed.lock:
                if self.pending is None:
                    return
                chunk, self.pending = self.pending, bytearray()
                done = feed.done
            if chunk or time.monotonic() >= ping:
                self.writer.write(chunk or b"\n")
                await asyncio.wait_for(self.writer.drain(), 3)
                ping = time.monotonic() + 2
            if done is not None:
                if done:
                    # Viewer status is separate from the source records and the raw log.
                    self.writer.write((json.dumps({"viewer_warning": done}) + "\n").encode())
                break
            await asyncio.sleep(.025)

    def reply(self, status, content=b"", mime="text/plain"):
        self.writer.write(headers(status, mime, len(content)) + content)

    async def run(self):
        try:
            raw = await asyncio.wait_for(self.reader.readuntil(b"\r\n\r\n"), 3)
        except asyncio.LimitOverrunError:
            return self.reply("431 Headers too large")
        if len(raw) > 8192:
            return self.reply("431 Headers too large")
        request, *lines = raw[:-4].decode("ascii").split("\r\n")
        fields = {}
        for line in lines:
            name, sep, value = line.partition(":")
            if not sep or not name or name.strip() != name or name.lower() in fields:
                return self.reply("400 Bad request")
            fields[name.lower()] = value.strip()
        host = fields.get("host")
        if host not in self.web.hosts or fields.get("origin", "http://" + host) != "http://" + host:
            return self.reply("403 Forbidden")
        size = fields.get("content-length", "0")
        body = request.split(" ")[1:2] == ["/api/keys"]
        if "transfer-encoding" in fields or not re.fullmatch(r"[0-9]{1,6}", size, re.ASCII) or int(size) > (MAX_KEYS if body else 0):
            return self.reply("413 No body allowed")
        parts = request.split(" ")
        if len(parts) != 3 or parts[2] != "HTTP/1.1":
            return self.reply("400 Bad request")
        method, path, _ = parts
        if path in ("/api/stream", "/api/stop", "/api/keys") or path.startswith("/api/sensitivity/"):
            if not hmac.compare_digest(fields.get("x-kbm-token", ""), self.web.secret):
                return self.reply("403 Forbidden")
        if path == "/api/stop":
            if method != "POST":
                return self.reply("405 POST only")
            control = self.web.feed.control
            if not control or not control.stop():
                return self.reply("409 No active play session")
            return self.reply("202 Accepted")
        if path == "/api/keys":
            if method != "POST":
                return self.reply("405 POST only")
            try:
                own = json.loads(await asyncio.wait_for(self.reader.readexactly(int(size)), 3))
            except (ValueError, RecursionError):
                own = None
            if not PageSettings.valid_keys(own):
                return self.reply("400 Bad request")
            control = self.web.feed.control
            if not control or not control.keys(own):
                return self.reply("409 Cannot be changed now")
            return self.reply("202 Accepted")
        if path.startswith("/api/sensitivity/"):
            if method != "POST":
                return self.reply("405 POST only")
            found = re.fullmatch(r"/api/sensitivity/(\d{1,2}(?:\.\d{1,4})?)/(\d{1,2}(?:\.\d{1,4})?)", path, re.ASCII)
            values = tuple(map(float, found.groups())) if found else ()
            if not values or not PageSettings.fits(*values):
                return self.reply("400 Bad request")
            control = self.web.feed.control
            if not control or not control.sensitivity(*values):
                return self.reply("409 Cannot be changed now")
            return self.reply("202 Accepted")
        if method != "GET":
            return self.reply("405 GET only")
        if path == "/api/stream":
            return await self.stream()
        if path not in self.web.files:
            return self.reply("404 Not found")
        self.reply("200 OK", *self.web.files[path])


class Web:
    def __init__(self, feed, port):
        self.feed, self.port, self.secret = feed, port, token()
        self.connections = 0
        self.ready = threading.Event()
        self.error = None
        self.files = {}
        for route, name in FILES.items():
            path = ROOT / "ui/web" / name
            if name.startswith("play.") and not path.exists():
                continue  # Older diagnostic bundles only have the USB page.
            if path.resolve() != path:
                raise ValueError("Linked diagnostic asset refused")
            self.files[route] = path.read_bytes(), TYPES[path.suffix]

    async def handle(self, reader, writer):
        if self.connections >= 32:
            writer.close()
            return
        self.connections += 1
        client = Client(self, reader, writer)
        try:
            await client.run()
            await asyncio.wait_for(writer.drain(), 3)
        except (OSError, asyncio.TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError, UnicodeError):
            pass
        finally:
            self.connections -= 1
            with self.feed.lock:
                self.feed.clients.discard(client)
            writer.close()

    async def serve(self):
        server = await asyncio.start_server(self.handle, "127.0.0.1", self.port, limit=8192)
        self.port = server.sockets[0].getsockname()[1]
        self.hosts = {f"{host}:{self.port}" for host in ("127.0.0.1", "localhost")}
        self.ready.set()
        async with server:
            await server.serve_forever()

    def start(self, show=False):
        def launch():
            try:
                asyncio.run(self.serve())
            except OSError as exc:
                self.error = exc
                self.ready.set()
        threading.Thread(target=launch, daemon=True).start()
        self.ready.wait()
        if self.error:
            raise self.error
        address = f"http://127.0.0.1:{self.port}/#token={self.secret}"
        print(address, file=sys.stderr, flush=True)
        if show:
            threading.Thread(target=webbrowser.open, args=(address,), daemon=True).start()  # some browsers only return when closed


class Carried:
    """vinput.elf starts the button prompts itself and passes on what they say. Tells the player what matters of it."""
    def __init__(self, say=lambda text: print(text, flush=True)):
        from prompt_keys import Prompts
        self.say, self.prompts = say, Prompts(None, None, None, say=say)
        self.prompts.stays = self.prompts.linked = True

    def line(self, r):
        from prompt_keys import REFUSED, understood
        if r.get("type") == "not_started":
            self.say("Prompts: not started. The game shows PlayStation buttons and has no tab of ours. Playing works.")
        elif not understood(r):
            return False
        elif r["type"] == "refused":
            self.say("Prompts: " + REFUSED.get(r["why"], f"stopped at '{safe(r['why'])}'."))
        elif r["type"] != "link":
            self.prompts.on_line(r)
        return True


def invalid_constant(value):
    raise ValueError(value)


def consume(src, log, feed, control=None, prompts=None):
    session = Session()
    try:
        return consume_lines(session, src, log, feed, control, prompts)
    except (OSError, KeyboardInterrupt):
        session.check_pad()
        for text in (PAD_RESTART, LEFT):
            if text in session.warnings:
                print("\n" + text, file=sys.stderr, flush=True)
        raise
    finally:
        if prompts and session.left_running():
            prompts.detach()
        if control:
            control.closed.set()
        if feed:
            feed.control = None


def consume_lines(session, src, log, feed, control=None, prompts=None):
    received = False
    early_error = False
    skipping = False
    refused = None
    carried = None
    while True:
        try:
            line = src.readline(MAX_LINE + 1)
        except (ConnectionError, socket.timeout):
            break
        if not line:
            break
        received = True
        # Keep legacy USB logs byte-exact. During play only known, validated
        # records can go to disk. A malformed or truncated live frame is private too.
        play = session.pad and session.pad.mode == "play"
        oversized = skipping or len(line) > MAX_LINE
        skipping = oversized and not line.endswith(b"\n")
        event = None
        if not oversized:
            try:
                event = json.loads(line.decode("utf-8"), parse_constant=invalid_constant)
            except (ValueError, RecursionError):
                pass
        if isinstance(event, dict) and event.get("prompts") == 1 and "diag" not in event:
            carried = carried or Carried()
            if carried.line(event) and log and log.write(line) != len(line):
                raise OSError("Incomplete write to the raw log")
            continue
        kind = event.get("type") if isinstance(event, dict) else None
        accepted = session.accept(event)
        save = kind != "pad_live" and (kind != "pad_aim" or (accepted and session.pad.save_aim))
        if log and save and (accepted or (not play and b"pad_live" not in line)):
            if log.write(line) != len(line):
                raise OSError("Incomplete write to the raw log")
        if not accepted:
            continue
        if prompts:
            prompts.event(event)
        if pad_record(kind):
            message = session.pad.display(event)
            if session.pad.mode == "play":
                if feed:
                    feed.put(event, line)
                if kind == "pad_hello" and control and isinstance(control.profile, PageSettings):
                    control.profile.begin(event.get("settings"))
                if kind == "pad_added" and event["ok"]:
                    if feed:
                        feed.control = control
                        feed.notice("viewer_control", control is not None)
                        feed.notice("viewer_sensitivity", bool(control) and isinstance(control.profile, PageSettings))
                    if control:
                        control.start()
                if kind == "pad_config" and control:
                    control.reply(event)
                if kind in ("pad_removed", "pad_end") and control:
                    control.closed.set()
        else:
            if kind == "error" and not session.hello:
                early_error = True
                refused = {"already_running": ALREADY_ON, "no_game": NO_GAME}.get(event["where"])
            if feed:
                feed.put(event, line)
            message = terminal(event)
        if message:
            print(message, flush=True)

    if not received:
        return "Connection ended without a single line. No hello received. USB status is unknown."
    session.check_pad()
    if session.pad or session.warnings:
        return "\n".join(sorted(session.warnings))
    if not session.hello:
        if refused:
            return refused
        if early_error:
            return "Diagnostic reported an error before startup."
        return "Input ended without a diagnostic v1 hello. USB status is unknown."
    if not session.ended:
        return "Input ended without an end record. The diagnostic is incomplete."
    return ""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--connect", metavar="HOST:PORT")
    parser.add_argument("--send", type=Path, metavar="ELF", help="send the specified standalone program before reading")
    parser.add_argument("--log", type=Path, help="private log, omits pad_live and samples pad_aim once per second (USB diagnostics can contain keys)")
    parser.add_argument("--prompts", type=Path, metavar="ELF", help="also show your keys on the button prompts in the game, with kbm_prompt_keys.elf (needs --send and --log)")
    parser.add_argument("--web", action="store_true", help="keep a private USB or play viewer open on loopback")
    parser.add_argument("--open", action="store_true", help="show the web view in the browser")
    parser.add_argument("--profile", type=Path, metavar="FILE", help="send validated saves to kbm_play over --connect")
    parser.add_argument("--probe", type=Path, default=ROOT / "build/kbm_probe", help="profile validator (build/kbm_probe)")
    parser.add_argument("--port", type=int, default=0, help="web port (default: choose a free port)")
    args = parser.parse_args()
    if args.profile and not args.connect:
        parser.error("--profile requires --connect")
    if args.prompts and not (args.send and args.log):
        parser.error("--prompts requires --send and --log")
    if args.send and not args.connect:
        parser.error("--send requires --connect")
    if not 0 <= args.port <= 65535 or (args.port and not args.web):
        parser.error("use --web with a port from 0 to 65535")
    if args.connect is not None:
        host, _, port = args.connect.rpartition(":")
        host = host.strip("[]")
        if not host or not port.isdecimal() or not 1 <= int(port) <= 65535:
            parser.error("expected --connect HOST:PORT")
    prompts_program = prompts_log = None
    with ExitStack() as stack:
        log = None
        program = stack.enter_context(args.send.open("rb")) if args.send else None  # missing: nothing is begun
        if args.prompts:  # all of this before anything is started on the console
            from prompt_keys import Prompts
            prompts_program = args.prompts.read_bytes()
            if args.log.exists():
                raise FileExistsError(f"{args.log} exists already. Choose another name for the log.")
            fd = os.open(args.log.with_suffix(".prompts.jsonl"), os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            prompts_log = stack.enter_context(os.fdopen(fd, "wb"))
        if args.log:
            fd = os.open(args.log, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
            log = stack.enter_context(os.fdopen(fd, "wb", buffering=0))
        feed = None
        if args.web:
            try:
                feed = Feed()
                Web(feed, args.port).start(args.open)
            except (OSError, ValueError) as error:
                print(f"Web view unavailable: {error}", file=sys.stderr)
                feed = None
        src = sys.stdin.buffer
        control = None
        if args.connect:
            sock = stack.enter_context(socket.create_connection((host, int(port)), timeout=10))
            duplex = True
            if args.send:
                sock.sendfile(program)
                duplex = args.web or args.profile is not None
                # Older loaders may wait for EOF before starting the program.
                if duplex and not select.select([sock], [], [], 2)[0]:
                    print("No startup reply. Trying read-only mode. Use F10 to stop.", file=sys.stderr)
                    duplex = False
                if not duplex:
                    sock.shutdown(socket.SHUT_WR)
            if duplex and (args.profile or feed):
                profile = Profile(args.profile, args.probe) if args.profile else PageSettings()
                control = PlayControl(sock, feed, profile)
            elif args.profile:
                print("Settings cannot be changed live here.", file=sys.stderr)
            sock.settimeout(150)
            src = stack.enter_context(sock.makefile("rb"))
        print("Input is visible. Do not type passwords.", file=sys.stderr)
        prompts = None
        if args.prompts:
            prompts = Prompts((host, int(port)), prompts_program, prompts_log)
            try:
                prompts.start()
            except RuntimeError as error:  # no thread to be had: the program on the console runs already
                print(f"Prompts: not started ({error}). The mod goes on without them.", file=sys.stderr)
                prompts = None
        try:
            warning = consume(src, log, feed, control, prompts)
        finally:
            if prompts and not prompts.leave.is_set():
                print("Ending the button prompts, and waiting until the game is back as it was. At most a minute.", file=sys.stderr, flush=True)
                prompts.stop()
    if warning:
        print(warning, file=sys.stderr)
    if feed:
        with feed.lock:
            feed.done = warning
        print("Input ended. Press Ctrl+C to close the web view.", file=sys.stderr, flush=True)
        while True:  # in pieces: Windows hears Ctrl+C only between two of them
            time.sleep(1)
    return int(bool(warning))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        pass
    except (OSError, ValueError) as exc:
        sys.exit(f"diag_view: {exc}")
