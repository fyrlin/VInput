#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""The button prompts of GTA VI show your keys, with kbm_prompt_keys.elf.
THIS CHANGES THE RUNNING GAME, in its memory only. Save first.

Together with the mod: diag_view.py --prompts kbm_prompt_keys.elf, and the keys follow what you do.
Alone, with the keys for walking and running, until Ctrl+C:

usage: prompt_keys.py HOST:PORT kbm_prompt_keys.elf LOG.jsonl
"""
import json
import os
import select
import socket
import sys
import threading
import time

MARK, ROOM = b"KBM-OWN-KEYS-01:", 16384
NAMES = {4: "D-pad up", 5: "D-pad down", 6: "D-pad left", 7: "D-pad right", 12: "Left stick up", 13: "Left stick down",
         14: "Left stick left", 15: "Left stick right", 16: "L3", 25: "R3", 30: "Cross", 31: "Circle", 32: "Square", 33: "Triangle",
         34: "L1", 35: "L2", 36: "R1", 37: "R2", 38: "Options", 39: "Touchpad"}
REFUSED = {
    "no_game": "The game was not found. Start GTA VI, load your save, and try again.",
    "in_use": "Something else already uses that place in the game, or an earlier run was cut off. Restart the game, start the other mod first, then this one.",
    "other_version": "This version of the game is not supported. Stop here and send me the log.",
    "not_playing": "The game did not look like normal play for a minute. Close all menus, walk around, and try again.",
    "no_room": "There is no free room left in the game's memory. Other mods use it until the game is restarted. "
               "Until then the game shows PlayStation buttons.",
    "bad_keys": "The keys saved by the web page were not understood. Send me the log.",
}


TAB = {"data_taken": "restart the game", "restart_game": "restart the game", "code_taken": "restart the game: an earlier version of this tab, or another mod, is in its place",
       "place_taken": "restart the game: another mod uses the place"}
# How choosing a key in the tab ended. The rest is only for the log.
CHOSEN = {"added": "key added.", "replaced": "key replaced.", "removed": "key removed.", "default": "this action has its default keys again.",
          "timeout": "no key was pressed, nothing changed.", "no_answer": "the mod did not answer, so the keys of this action were not opened.",
          "not_shown": "the game did not open the keys of this action. Close Settings and open it again."}
FIELDS = {"refused": {"why": str}, "memory": {"ok": bool}, "time": {"left": int, "drawn": int}, "icon": {"button": int},
          "hidden": {"left": int}, "end": {"back": bool, "stuck": bool},
          "tab": {"ok": bool, "why": str}, "tab_key": {"how": str}, "tab_page": {"how": str}}
MAY_HAVE = {"refused": {"back": bool}, "time": {"full": bool, "watching": bool}, "end": {"gone": bool, "asleep": bool}}


def understood(r):
    """Whether a line has what is used of it below."""
    if not isinstance(r, dict) or r.get("prompts") != 1 or not isinstance(r.get("type"), str):
        return False
    fields = dict(FIELDS.get(r["type"], {}))
    if r["type"] == "icon":
        fields |= {"ok": bool, "key": str, "took": int} if r.get("ok") else {"ok": bool} if "ok" in r else {"key": str}
    return all(type(r.get(k)) is t for k, t in fields.items()) and all(type(r[k]) is t for k, t in MAY_HAVE.get(r["type"], {}).items() if k in r)


def config_text(own, layout=""):
    """Keys as pad_keys has them, {scope: {action: [binding]}}, as a configuration."""
    lines = ["version = 2", "[keyboard]", "each_vehicle = true"]
    if layout in ("standard", "compact"):
        lines += [f"layout = {layout}"]
    for scope, actions in own.items():
        lines.append(f"[bindings.{scope}]")
        lines += [f"{action} = {', '.join(keys) or 'none'}" for action, keys in actions.items()]
    return "\n".join(lines) + "\n"


def with_keys(program, settings):
    """The program with the player's own keys written into it."""
    settings.wanted = None
    change = settings.change()
    if not change:
        return program, 0
    own = change[1]["text"].encode()
    if program.count(MARK) != 1 or len(own) >= ROOM - len(MARK):
        raise OSError("your own keys do not fit into this program")
    at = program.index(MARK) + len(MARK)
    return program[:at] + own + program[at + len(own):], sum(map(len, settings.sent_keys.values()))


def name(button):
    return NAMES.get(button, f"picture {button}")


def summary(records, broken=0, asked=False):
    """The conclusion, as lines, from what the console sent."""
    kinds = {}
    for r in records:
        kinds.setdefault(r.get("type"), []).append(r)
    if "refused" in kinds:
        r = kinds["refused"][0]
        out = ["NOT STARTED: " + REFUSED.get(r["why"], f"It stopped at '{r['why']}'. Send me the log.")]
        out.append("The game was not changed." if r.get("back", True) else "RESTART THE GAME: it could not be put back.")
        return out
    if "hello" not in kinds:
        return ["The console sent no answer. Is the payload loader running, and are the address and port right?"]
    out = []
    icons = kinds.get("icon", [])
    drawn = [i for i in icons if i.get("ok") and i["key"]]  # no key: the picture of the game again
    if drawn:
        shown = sorted({(i["button"], i["key"]) for i in drawn})
        took = sorted(i["took"] for i in drawn)
        out.append(f"DRAWN: {len(drawn)} times. Shown at some time: " + ", ".join(f"{name(b)} = {k}" for b, k in shown))
        out.append(f"Time from finding a button to showing the key: usually {took[len(took) // 2]} ms, at most {took[-1]} ms.")
    elif icons and not any("ok" in i and not i["ok"] for i in icons):
        out.append("NO KEYS SHOWN: the game kept its own pictures, as no button had a key to show.")
    elif icons:
        out.append("FOUND, NOT DRAWN: buttons were found, but no key could be drawn.")
    elif "no_text" in kinds or not all(m["ok"] for m in kinds.get("memory", [])):
        out.append("NOT WORKING: the menus could not be watched.")
    else:
        out.append("NOT FOUND: no button prompt was seen.")
    failed = sorted({i["button"] for i in icons if not i.get("ok") and i.get("key") != ""})
    if failed:
        out.append("Did not work at least once: " + ", ".join(map(name, failed)))
    plain = sorted({i["button"] for i in icons if i.get("key") == "" and "ok" not in i})
    if plain:
        out.append("Kept the game's picture: " + ", ".join(map(name, plain)))
    if any(t.get("full") or not t.get("watching", True) for t in kinds.get("time", [])):
        out.append("It stopped looking for new prompts before the end.")
    end = kinds.get("end")
    if not end and asked:
        out.append("You ended it. It is not certain that the game's own pictures are back. Restart the game.")
    elif not end:
        out.append("The connection ended early, so it is not known whether the game was put back. Restart the game.")
    elif end[0].get("gone"):
        out.append("THE GAME CLOSED during the test. Start it again, and send me the log.")
    elif end[0]["back"] and not end[0]["stuck"]:
        left = sum(h["left"] for h in kinds.get("hidden", []))
        out.append("The game is back as it was." + (" Except for some prompts, which may still show a key. Restart the game to be sure." if left else ""))
    else:
        out.append("RESTART THE GAME: it could not be put back completely.")
    if broken:
        out.append("Part of the answer was damaged. Send me the log.")
    return sorted(out, key=lambda text: "estart the game" not in text and "RESTART THE GAME" not in text)  # what to do comes first


class Run:
    """One run of the program on the console. Only one thread uses it. Nothing here waits for the console to read."""
    TICK, SILENCE = 0.05, 90

    def __init__(self, address, program, log, on_line, must_talk=False):
        self.log, self.on_line = log, on_line
        self.records, self.broken, self.ready = [], 0, False
        self.received, self.to_send = b"", b""
        self.sock = socket.create_connection(address, timeout=10)
        try:
            self.sock.sendall(program)
            self.can_talk = bool(select.select([self.sock], [], [], 10 if must_talk else 2)[0])
            if must_talk and not self.can_talk:
                raise OSError("the program did not answer")
            if not self.can_talk:  # some loaders wait for the end of the program
                self.sock.shutdown(socket.SHUT_WR)
            self.sock.setblocking(False)
        except BaseException:
            self.sock.close()
            raise

    def send(self, op, **fields):
        if self.can_talk:
            self.to_send += json.dumps({"prompts": 1, "op": op, **fields}, separators=(",", ":")).encode() + b"\n"

    def read(self, tick=lambda: True):
        """Until the program has ended, the connection is gone, or tick() says no. tick() comes often, and may send."""
        heard = time.monotonic()
        while tick() and time.monotonic() - heard < self.SILENCE:
            while b"\n" in self.received:
                line, _, self.received = self.received.partition(b"\n")
                if self.line(line + b"\n"):
                    return
            try:
                readable, writable, _ = select.select([self.sock], [self.sock] if self.to_send else [], [], self.TICK)
                if writable:
                    self.to_send = self.to_send[self.sock.send(self.to_send):]
                if not readable:
                    continue
                data = self.sock.recv(65536)
            except BlockingIOError:
                continue
            except OSError:
                return
            if not data:
                while b"\n" in self.received:
                    line, _, self.received = self.received.partition(b"\n")
                    self.line(line + b"\n")
                return
            heard = time.monotonic()
            self.received += data

    def line(self, line):
        """True: that was the last one."""
        if self.log:
            try:
                self.log.write(line)
                self.log.flush()
            except OSError as error:  # the game matters more than the log
                self.log = None
                print(f"The log of the prompts ends here: {error}", file=sys.stderr, flush=True)
        try:
            r = json.loads(line)
        except (ValueError, RecursionError):
            r = None
        if not understood(r):
            self.broken += line.startswith(b'{"prompts"')
            return False
        self.records.append(r)
        self.ready = self.ready or r["type"] == "ready"
        self.on_line(r)
        return r["type"] in ("end", "refused")

    def close(self):
        self.sock.close()


class Prompts(threading.Thread):
    """Next to the mod: starts when the mod works in the game, and passes on what the player does.
    Whatever goes wrong here, the mod goes on. event() and stop() only note what is wanted; the
    connection and the log belong to the thread."""
    AGAIN = {"no_game", "not_playing"}  # not yet, or no longer
    HOOKED = {"installed", "adopted"}
    LAYERS = (["aiming"], ["talking"], ["weapon_wheel"], ["radio"])  # each alone: what two at once do to a button is not certain
    END = 45  # seconds the program has for putting the game back

    def __init__(self, address, program, log, say=lambda text: print(text, flush=True), pause=10):
        super().__init__(daemon=True)
        self.address, self.program, self.log, self.say, self.pause = address, program, log, say, pause
        self.ready, self.ending, self.leave = threading.Event(), threading.Event(), threading.Event()
        self.lock = threading.Lock()  # of the next two only, and never held while waiting
        self.now = {"context": None, "layer": ""}
        self.keys = ({}, "")  # changed ones, and the layout
        self.result = []
        self.stays = False  # the mod goes on without the PC
        self.linked = self.installed = self.told_waiting = False  # the program on the console now running: it hears the mod itself

    def event(self, e):
        """Each line of the mod that was accepted. Does not wait."""
        kind = e.get("type")
        if kind == "pad_hello":
            self.stays = e.get("seconds") == 0
        elif kind == "pad_camera":
            (self.ready.set if e.get("game") and e.get("hook") in self.HOOKED else self.ready.clear)()
        elif kind == "pad_keys":
            with self.lock:
                self.keys = e.get("own") or {}, e.get("layout", "")
        elif kind == "pad_end":
            self.ending.set()
        elif kind == "pad_live":
            layers = e.get("layers") or []
            # The picture of the game, when it is not certain what a button does. A key from before
            # would be wrong: the mouse button that shot on foot is another one in a car.
            known = e.get("confirmed", True) and (not layers or layers in self.LAYERS)
            now = {"context": e.get("context") if known else None, "layer": layers[0] if known and layers else ""}
            with self.lock:
                self.now = now

    def detach(self):
        """The mod goes on without the PC, and on the console the prompts follow it."""
        self.leave.set()
        if self.is_alive():
            self.join(5)

    def on_line(self, r):
        if r["type"] == "waiting" and not self.told_waiting:
            self.told_waiting = True
            self.say("Prompts: waiting for normal play.")
        if r["type"] == "link":
            self.linked = True
            if self.installed:
                self.say("Prompts: they now keep working without the PC.")
        if r["type"] == "tab":
            self.say('Settings in the game: the tab "VInput" is there. Open Settings to see it.' if r["ok"] else
                     f"Settings in the game: no tab of ours ({TAB.get(r['why'], r['why'])}). The rest goes on.")
        if r["type"] in ("tab_key", "tab_page"):
            told = CHOSEN.get(r["how"])
            if told:
                self.say("Settings in the game: " + told)
        if r["type"] == "installed":
            self.installed = True
            if self.stays and not self.linked:
                self.say("Prompts: active, but only while the PC is connected. Keep this terminal open.")
                return
            self.say("Prompts: active. Your keys show on the next button prompt in the game.")

    def play(self, run):
        """Until this run is over. Commands go out only after "ready": earlier ones could get lost in the loader."""
        told = {}

        def tick():
            if self.ending.is_set():
                told.setdefault("until", time.monotonic() + self.END)
            if self.leave.is_set() or time.monotonic() > told.get("until", float("inf")):
                return False  # the program puts the game back when the connection closes
            if not run.ready or run.to_send or told.get("stop"):
                return True
            if self.ending.is_set():
                told["stop"] = True
                run.send("stop")
                return True
            with self.lock:
                keys, now = self.keys, self.now
            if told.get("keys") != keys:
                told["keys"] = keys
                run.send("keys", text=config_text(*keys))
            if told.get("now") != now:
                told["now"] = now
                run.send("now", **now)
            return True

        run.read(tick)

    def run(self):
        try:
            self.work()
        except Exception as error:  # anything: the mod must go on
            self.say(f"Prompts: ended by an error in this script ({type(error).__name__}: {error}). The mod goes on.")
        finally:
            if self.log:
                self.log.close()

    def work(self):
        waiting = False
        while not self.ending.is_set() and not self.leave.is_set():
            if not self.ready.wait(0.2) or self.ending.is_set() or not self.ready.is_set():
                continue
            self.linked = self.installed = False
            try:
                run = Run(self.address, self.program, self.log, self.on_line, must_talk=True)
            except OSError as error:
                self.say(f"Prompts: not started ({error}). The mod goes on without them.")
                return
            try:
                self.play(run)
            finally:
                run.close()
            if self.leave.is_set():
                return
            why = next((r["why"] for r in run.records if r["type"] == "refused"), None)
            ended = next((r for r in run.records if r["type"] == "end"), None)
            if self.stays and run.ready and not why and not ended and not self.ending.is_set():
                self.say("Prompts: PC disconnected. They may still be active in the game.")
                return
            if why == "not_playing" and not waiting:
                waiting = True
                self.say("Prompts: waiting for normal play.")
            if not self.ending.is_set() and (why in self.AGAIN or (ended and ended.get("gone"))):
                self.ending.wait(self.pause)
                continue
            self.result = summary(run.records, run.broken, self.ending.is_set())
            self.say("Prompts: " + "\n  ".join(self.result))
            return

    def stop(self, seconds=END + 3):
        """Lets the program put the game back, and waits for that."""
        self.ending.set()
        if self.is_alive():
            self.join(seconds)
        if self.is_alive():
            self.leave.set()  # closing the connection makes the program put the game back too
            self.join(5)
            self.say("Prompts: it is not certain that the game's own pictures are back. Restart the game.")


def main():
    from diag_view import PageSettings
    if len(sys.argv) != 4 or ":" not in sys.argv[1]:
        sys.exit(__doc__.strip())
    host, _, port = sys.argv[1].rpartition(":")
    with open(sys.argv[2], "rb") as f:
        program, own = with_keys(f.read(), PageSettings())
    shown, asked = set(), False

    def on_line(r):
        if r["type"] == "installed":
            print(">> Running. Play on foot, and look at the button prompts.", flush=True)
        elif r["type"] == "icon" and r.get("ok") and r["key"] and r["button"] not in shown:
            shown.add(r["button"])
            print(f"\r>> {name(r['button'])} now shows {r['key']}          ", flush=True)
        elif r["type"] == "time":
            print(f"\r{r['drawn']} drawn ", end="", flush=True)

    with os.fdopen(os.open(sys.argv[3], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as log:
        run = Run((host, int(port)), program, log, on_line)
        print(f"Starting with your keys ({own} changed by you). Close all menus in the game. Ctrl+C here ends it.", flush=True)
        try:
            run.read()
        except KeyboardInterrupt:
            asked = True
            if run.can_talk:
                print("\nEnding, and waiting until the game is back as it was. At most 45 seconds.", flush=True)
                until, sent = time.monotonic() + 45, False

                def tick():
                    nonlocal sent
                    if run.ready and not sent:  # earlier it could get lost in the loader
                        sent = True
                        run.send("stop")
                    return time.monotonic() < until
                try:
                    run.read(tick)
                except KeyboardInterrupt:
                    pass
        finally:
            run.close()
    print("\n" + "\n".join(summary(run.records, run.broken, asked)))
    print(f"Log: {sys.argv[3]}")


if __name__ == "__main__":
    try:
        main()
    except FileExistsError:
        sys.exit("That log already exists. Use a new name.")
    except OSError as error:
        sys.exit(f"prompt_keys: {error}")
