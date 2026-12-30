# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic menu copies and a local stand-in for the console. No network access."""
import io
import json
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parents[2] / "tools"
sys.path.insert(0, str(TOOLS))
import menu_snapshot as snapshots

# The wire format of snapshot_main.cpp.
HEAD = struct.Struct("<4sIQ")
PAGE = 4096
ADDRESS = 0x100003000
BEGIN = {"snapshot": 1, "type": "begin", "image": 0x10000000, "slot": True, "functions": 5,
         "state": "ok", "menus": [{"name": "Test", "object": ADDRESS, "movie": ADDRESS + 8, "objects": 3}],
         "objects": 3, "pages": 2, "full": False, "ms": 10}


def line(record):
    return json.dumps(record).encode() + b"\n"


def begin(**fields):
    return line({**BEGIN, **fields})


def end(count):
    return HEAD.pack(b"KBMS", 0, count)


FIRST = HEAD.pack(b"KBMS", PAGE, ADDRESS) + bytes(range(256)) * 16
SECOND = HEAD.pack(b"KBMS", PAGE, ADDRESS) + b"\n{\xff\x00" * (PAGE // 4)
BODY = FIRST + SECOND
COMPLETE = begin() + BODY + end(2)


class Receive(unittest.TestCase):
    def rejected(self, wire, reason):
        message, ok = snapshots.receive(io.BytesIO(wire), io.BytesIO())
        self.assertFalse(ok)
        self.assertIn(reason, message.lower())

    def test_complete_keeps_metadata_and_each_address_and_page_in_order(self):
        noise = b"loader\n[]\n" + line({"snapshot": 2, "type": "begin"}) + line({"snapshot": 1, "type": "hello"})
        out = io.BytesIO()
        message, ok = snapshots.receive(io.BytesIO(noise + COMPLETE), out)
        self.assertTrue(ok, message)
        header, pages = out.getvalue().split(b"\n", 1)
        self.assertEqual(json.loads(header), BEGIN)
        self.assertEqual(pages, BODY)

    def test_early_end_in_header_page_or_trailer_and_wrong_totals(self):
        for body in (FIRST[:7], FIRST + SECOND[:-1], BODY, BODY + end(2)[:-1], FIRST + end(1), BODY + end(1)):
            with self.subTest(length=len(body)):
                self.rejected(begin() + body, "early")

    def test_disturbed_marker_length_or_extra_page(self):
        for bad in (HEAD.pack(b"KBMX", PAGE, ADDRESS), HEAD.pack(b"KBMS", PAGE - 1, ADDRESS), BODY + FIRST):
            with self.subTest(head=bad[:8], length=len(bad)):
                self.rejected(begin() + bad + end(2), "disturbed")

    def test_too_many_or_negative_pages_are_rejected_before_copying(self):
        for count in (8193, -1):
            with self.subTest(count=count):
                out = io.BytesIO()
                message, ok = snapshots.receive(io.BytesIO(begin(pages=count)), out)
                self.assertFalse(ok)
                self.assertIn("disturbed", message)
                self.assertEqual(out.getvalue(), b"")

    def test_disturbed_begin_record_is_reported_as_an_incomplete_copy(self):
        for field, wrong in (("pages", "2"), ("pages", True), ("slot", 1), ("functions", 5.0),
                             ("state", False), ("menus", "one")):
            missing = BEGIN.copy()
            del missing[field]
            with self.subTest(missing=field):
                self.rejected(line(missing) + BODY + end(2), "disturbed")
            with self.subTest(field=field, wrong=wrong):
                self.rejected(line({**BEGIN, field: wrong}) + BODY + end(2), "disturbed")

    def test_an_active_icon_program_can_change_the_slot(self):
        out = io.BytesIO()
        message, ok = snapshots.receive(io.BytesIO(begin(slot=False) + BODY + end(2)), out)
        self.assertTrue(ok, message)
        header, pages = out.getvalue().split(b"\n", 1)
        self.assertIs(json.loads(header)["slot"], False)
        self.assertEqual(pages, BODY)

    def test_other_version(self):
        for slot in (True, False):
            with self.subTest(slot=slot):
                self.rejected(begin(slot=slot, functions=4) + BODY + end(2), "different")

    def test_no_menu(self):
        for fields in ({"menus": []}, {"state": "unreadable"}):
            with self.subTest(fields=fields):
                self.rejected(begin(**fields) + BODY + end(2), "no open menu")

    def test_no_game_or_no_image(self):
        for code, reason in (("no_game", "not found"), ("no_image", "program")):
            with self.subTest(code=code):
                self.rejected(line({"snapshot": 1, "type": "error", "text": code}), reason)

    def test_no_answer_or_only_greetings(self):
        for wire in (b"", b"other text\n", line({"snapshot": 1, "type": "hello"})):
            with self.subTest(wire=wire):
                self.rejected(wire, "no answer")


class Objects(unittest.TestCase):
    def test_a_copy_without_the_objects_of_the_menus_is_refused(self):
        message, ok = snapshots.receive(io.BytesIO(begin(objects=0) + BODY + end(2)), io.BytesIO())
        self.assertFalse(ok)
        self.assertIn("not what is in them", message)


class Walk(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.log = self.folder / "log.txt"

    def test_all_steps(self):
        paths = []

        def take(path):
            paths.append(Path(path).name)
            return "copied", True

        count = snapshots.walk(self.folder, take, ask=lambda _: "", say=lambda _: None)
        self.assertEqual(count, 10)
        self.assertEqual(paths, [f"{i:02}-{name}.bin" for i, name in enumerate((
            "pause", "pause-still", "pause-down", "pause-down2", "pause-up",
            "settings", "settings-down", "settings-down2", "settings-up", "settings-page"), 1)])
        self.assertEqual(stat.S_IMODE(self.log.stat().st_mode), 0o600)
        self.assertEqual(self.log.read_text().splitlines(),
                         [f"{i} {name}: copied" for i, (name, _) in enumerate(snapshots.STEPS, 1)])

    def test_retry_uses_the_same_name_skip_leaves_a_gap_and_stop_is_final(self):
        attempts, messages = [], []
        answers = iter(("", "", " S ", "", "Q"))

        def take(path):
            attempts.append(Path(path))
            return ("lost", False) if len(attempts) == 1 else ("done", True)

        count = snapshots.walk(self.folder, take, ask=lambda _: next(answers), say=messages.append)
        self.assertEqual(count, 2)
        first = self.folder / "01-pause.bin"
        self.assertEqual(attempts, [first, first, self.folder / "03-pause-down.bin"])
        self.assertEqual(self.log.read_text().splitlines(), ["1 pause: lost", "1 pause: done", "3 pause-down: done"])
        self.assertTrue(any("again" in m for m in messages))

    def test_unknown_answer_and_quit_never_start_a_transfer(self):
        answers = iter(("next", " quit "))
        self.assertEqual(snapshots.walk(self.folder, self.fail, ask=lambda _: next(answers), say=lambda _: None), 0)
        self.assertFalse(self.log.exists())


class Files(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.program = self.root / "pretend.elf"
        self.program.write_bytes(b"test only")
        self.folder = self.root / "copies"

    def run_tool(self, folder):
        # Stop before the first transfer. Exercise the real CLI and repository check.
        return subprocess.run([sys.executable, "-B", TOOLS / "menu_snapshot.py", "127.0.0.1:1", self.program, folder],
                              input="q\n", text=True, capture_output=True, timeout=5, umask=0)

    def copy(self, stream):
        with patch.object(socket, "create_connection") as connect:
            sock = connect.return_value
            sock.__enter__.return_value = sock
            sock.makefile.return_value = stream
            result = snapshots.snapshot(("localhost", 1), self.program, str(self.folder / "01-pause.bin"))
            sock.sendfile.assert_called_once()
            sock.shutdown.assert_called_once_with(socket.SHUT_WR)
            return result

    def test_new_folder_and_complete_file_are_private(self):
        result = self.run_tool(self.folder)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("private", result.stdout.lower())
        self.assertEqual(stat.S_IMODE(self.folder.stat().st_mode), 0o700)
        message, ok = self.copy(io.BytesIO(COMPLETE))
        self.assertTrue(ok, message)
        saved = self.folder / "01-pause.bin"
        self.assertEqual(list(self.folder.iterdir()), [saved])
        self.assertEqual(stat.S_IMODE(saved.stat().st_mode), 0o600)
        self.assertEqual(saved.read_bytes().split(b"\n", 1)[1], BODY)

    def test_incomplete_or_rejected_copy_leaves_no_file(self):
        self.folder.mkdir()
        for wire in (begin() + FIRST, COMPLETE[:-1], begin() + FIRST + b"?" * HEAD.size,
                     begin(functions=4) + BODY + end(2), b""):
            with self.subTest(size=len(wire)):
                self.assertFalse(self.copy(io.BytesIO(wire))[1])
                self.assertEqual(list(self.folder.iterdir()), [])

    def test_interruption_during_a_copy_leaves_no_file(self):
        class Interrupted(io.BytesIO):
            def read(self, size=-1):
                if self.tell() >= len(begin()) + len(FIRST):
                    raise KeyboardInterrupt
                return super().read(size)

        self.folder.mkdir()
        try:
            self.assertFalse(self.copy(Interrupted(COMPLETE))[1])
        except KeyboardInterrupt:
            pass  # the command handles Ctrl-C outside snapshot()
        self.assertEqual(list(self.folder.iterdir()), [])

    def test_existing_copy_or_unfinished_file_is_never_replaced_or_removed(self):
        self.folder.mkdir()
        for name in ("01-pause.bin", "01-pause.bin.part"):
            with self.subTest(name=name):
                old = self.folder / name
                old.write_bytes(b"earlier copy")
                with self.assertRaises(FileExistsError):
                    self.copy(io.BytesIO(COMPLETE))
                self.assertEqual(list(self.folder.iterdir()), [old])
                self.assertEqual(old.read_bytes(), b"earlier copy")
                old.unlink()

    def test_a_folder_nested_in_a_repository_is_refused(self):
        subprocess.run(["git", "init", "-q", self.root], check=True, timeout=5)
        parent = self.root / "nested"
        parent.mkdir()
        result = self.run_tool(parent / "copies")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("outside", result.stderr)
        self.assertEqual(list(parent.iterdir()), [])

    def test_an_existing_folder_is_refused_and_untouched(self):
        self.folder.mkdir()
        old = self.folder / "01-pause.bin"
        old.write_bytes(b"earlier copy")
        result = self.run_tool(self.folder)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("already exists", result.stderr)
        self.assertEqual(old.read_bytes(), b"earlier copy")


if __name__ == "__main__":
    unittest.main()
