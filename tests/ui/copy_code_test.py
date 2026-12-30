# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
import io
import json
import unittest

from copy_code import HEAD, PAGE, receive


def stream(blocks, size, end=True, slot=True):
    out = b'{"code":1,"type":"hello"}\n' + json.dumps({"code": 1, "type": "begin", "slot": slot, "functions": 5, "size": size, "kinds": []}).encode() + b"\n"
    at = 0
    for data, readable in blocks:
        out += HEAD.pack(b"KBMC", len(data), at, readable) + data
        at += len(data)
    return io.BytesIO(out + (HEAD.pack(b"KBMC", 0, at, 0) if end else b""))


class CopyCode(unittest.TestCase):
    A, B = b"\n{" * PAGE, b"\x90" * PAGE

    def test_complete(self):
        out = io.BytesIO()
        lines, ok = receive(stream([(self.A, 0b01), (self.B, 1)], 3 * PAGE), out)
        self.assertTrue(ok)
        self.assertEqual(out.getvalue(), self.A + self.B)
        self.assertIn("1 of 3 pages", lines[0])
        self.assertNotIn("different", lines[0])

    def test_other_version(self):
        self.assertIn("different", receive(stream([(self.B, 1)], PAGE, slot=False), io.BytesIO())[0][0])

    def test_stops_early(self):
        for s in (stream([(self.A, 3)], 3 * PAGE), stream([(self.A, 3)], 3 * PAGE, end=False), io.BytesIO(stream([(self.A, 3)], 2 * PAGE).getvalue()[:-100]),
                  io.BytesIO(stream([(self.A, 3)], 3 * PAGE, end=False).getvalue() + HEAD.pack(b"KBMC", 0, 3 * PAGE, 0))):
            lines, ok = receive(s, io.BytesIO())
            self.assertFalse(ok)
            self.assertIn("early", lines[0])

    def test_disturbed(self):
        raw = stream([(self.B, 1)], PAGE).getvalue().replace(b"KBMC", b"KBMX")
        self.assertFalse(receive(io.BytesIO(raw), io.BytesIO())[1])

    def test_errors(self):
        self.assertIn("not found", receive(io.BytesIO(b'{"code":1,"type":"error","text":"no_game"}\n'), io.BytesIO())[0][0])
        self.assertIn("no answer", receive(io.BytesIO(b""), io.BytesIO())[0][0])


if __name__ == "__main__":
    unittest.main()
