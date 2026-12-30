#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic input only. Run with the path to kbm_live. No device captures."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "live"))
import server_test


class Pickup(server_test.Live):
    def test_tab(self):
        page = self.page()
        contexts = self.call(page, "describe")["contexts"]
        foot = next(c for c in contexts if c["id"] == "gameplay")
        item = next(a for a in foot["actions"] if a["id"] == "pick_up")
        self.assertEqual(item["label"], "Pick up item")
        current = self.call(page, "read")
        revision = current["applied_revision"]
        for layout, later in (("standard", 10000), ("compact", 20000)):
            draft = self.call(page, "set_layout", config=current["config"], layout=layout)["config"]
            bindings = draft["bindings"]["gameplay"]
            self.assertEqual(bindings["pick_up"], ["Tab:short"])
            self.assertEqual(bindings["inventory"], ["Tab:hold"])
            self.assertEqual(bindings["interact"], ["E"])
            # Changing settings in the middle of a tap discards the old gesture.
            self.event("down Tab")
            revision = self.call(page, "apply", revision=revision, config=draft)["applied_revision"]
            self.assertEqual(self.held("up Tab"), set())
            self.assertEqual(self.held("down Tab", "up Tab"), {"pick_up"})
            # Advance the replay clock while Tab stays down, with no wall-clock wait.
            self.assertEqual(self.held("down Tab", f"@{later} down Tab"), {"inventory"})
            self.assertEqual(self.held("up Tab"), set())
            self.assertEqual(self.held("down E"), {"interact"})
            self.event("up E")
            self.assertTrue(self.call(page, "capture_start", revision=revision)["waiting"])
            self.assertEqual(self.held("down Tab", "up Tab"), set())
            self.assertEqual(self.line(page, "reply")["key"], "Tab")
            self.assertTrue(self.call(page, "save", revision=revision)["ok"])
            current = self.call(page, "read")
            self.assertEqual(current["saved_config"], draft)

    def held(self, *commands):
        return {b["action"] for b in self.event(*commands)["bindings"] if b["held"]}


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0], "Pickup.test_tab"])
