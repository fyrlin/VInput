#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run with python3 tests/ui/prompt_map_test.py PATH_TO_KBM_PROBE."""
import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import check_prompt_map as maps  # noqa: E402


class Worksheet(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads(maps.TABLE.read_text())
        cls.description, cls.configs = maps.probe_defaults(probe)

    def test_bad_evidence_and_incomplete_catalog(self):
        for change in (lambda rows: rows.pop(), lambda rows: rows.append(rows[0]),
                       lambda rows: rows[0].update(action="not_an_action"),
                       lambda rows: rows[0].update(status="owner_verified", source="owner"),
                       lambda rows: rows[0].update(status="unknown", button="L1"),
                       lambda rows: rows[0].update(status="assumed", source="xbox", button="Cross"),
                       lambda rows: rows[0].update(keys=["Tab"])):
            data = copy.deepcopy(self.data)
            change(data["rows"])
            with self.assertRaises(ValueError):
                maps.validate(data, self.description)

    def test_synthetic_observation_applies_to_one_situation(self):
        data = copy.deepcopy(self.data)
        row = next(r for r in data["rows"] if r["context"] == "vehicle" and r["action"] == "arm_up")
        row.update(status="owner_verified", source="owner", button="L2+R2",
                   build="00.000.000", observation="TEST ONLY | simulated controller")
        text = maps.render(data, self.description, self.configs)
        self.assertEqual(text.count("TEST ONLY"), 1)
        self.assertIn(r"TEST ONLY \| simulated controller", text)
        self.assertIn("L2 + R2", text)
        row["button"] = "L2+L2"
        with self.assertRaises(ValueError):
            maps.validate(data, self.description)

    def test_each_action_is_checked_once_per_situation(self):
        plan = json.loads(maps.PLAN.read_text())
        rows = maps.validate(self.data, self.description)
        assigned = maps.assignments(plan, rows)
        self.assertEqual(assigned.keys(), rows.keys())
        self.assertEqual(assigned["gameplay", None, "move_left"], "F1")
        self.assertNotEqual(assigned["gameplay", None, "look_behind"], "F1")
        self.assertNotEqual(assigned["vehicle", None, "next_radio"],
                            assigned["vehicle", "radio", "next_radio"])
        self.assertEqual(assigned["vehicle", None, "inventory"], "C1")
        self.assertEqual(assigned["passenger", None, "inventory"], "V1")
        for value in ("move_forward move_forward", "misspelled", "weapon_wheel/unknown",
                      "move_left move_right move_back"):
            changed = copy.deepcopy(plan)
            next(c for c in changed["Essentials"] if c["id"] == "F1")["rows"] = value
            with self.assertRaises(ValueError):
                maps.assignments(changed, rows)
        plan["Essentials"][1]["id"] = plan["Essentials"][0]["id"]
        with self.assertRaises(ValueError):
            maps.assignments(plan, rows)

    def test_layout_detects_wrong_button_status_scope_duplicates_and_omissions(self):
        rows = maps.validate(self.data, self.description)
        layout = [dict(context=c, layer=r.get("candidate_layer", layer), action=a, button=r["button"], evidence=r["status"])
                  for (c,layer,a),r in rows.items()
                  if r["status"] in ("researched", "owner_reported", "owner_verified") or r["source"] in maps.ASSUMED_CANDIDATES]
        maps.compare_layout(rows, layout)
        wrong = copy.deepcopy(layout)
        next(r for r in wrong if r["action"] == "quick_throw")["layer"] = None
        with self.assertRaises(ValueError):
            maps.compare_layout(rows, wrong)
        for changes in (dict(button="Triangle"), dict(evidence="owner_verified"), dict(layer="radio"),
                        dict(context="phone"), dict(action="aim")):
            with self.assertRaises(ValueError):
                maps.compare_layout(rows, [dict(layout[0], **changes), *layout[1:]])
        for bad in (layout[1:], [*layout, layout[0]], {"rows":layout}):
            with self.assertRaises(ValueError):
                maps.compare_layout(rows, bad)

    def test_research_scope_and_feature_observations(self):
        rows = maps.validate(self.data, self.description)
        reported = {key: r["button"] for key, r in rows.items() if r["status"] == "owner_reported"}
        self.assertEqual(reported, {
            ("menu", None, "tab_left"): "L1", ("menu", None, "tab_right"): "R1", ("menu", None, "menu_option"): "Square",
            ("vehicle", None, "close_phone"): "Circle", ("vehicle", None, "consume"): "R1",
            ("vehicle", "weapon_wheel", "wheel_equip"): "Cross",
            **{(c, "weapon_wheel", a): b for c in ("gameplay", "vehicle")
               for a, b in (("wheel_drop", "Circle"), ("wheel_next_view", "R1"), ("wheel_pills", "Square"), ("wheel_adrenaline", "Triangle"))},
        })
        self.assertEqual(rows["vehicle", None, "fire"]["button"], "R1")
        self.assertEqual(rows["vehicle", None, "brake"]["button"], "L2")
        self.assertIsNone(rows["vehicle", None, "aim"]["button"])
        self.assertIn("Triangle", rows["gameplay", None, "pick_up"]["note"])
        self.assertEqual(rows["motorcycle", None, "handbrake"]["status"], "assumed")
        self.assertTrue(any(r["status"] == "owner_verified" and r["check"] == "V5" for r in self.data["reports"]))
        self.assertFalse(any(row["status"] == "owner_verified" for row in rows.values()))
        for change in (dict(context="vehicle"), dict(status="owner_verified"), dict(button="L1")):
            data = copy.deepcopy(self.data)
            data["reports"][0].update(change)
            with self.assertRaises(ValueError):
                maps.validate(data, self.description)

    def test_first_play_reports_and_dual_stick_controls(self):
        rows = maps.validate(self.data, self.description)
        reports = {(r["check"], r["context"]) for r in self.data["reports"] if r["source"] == "owner-play"}
        self.assertEqual(reports, {("F1", "gameplay"), ("F2", "gameplay"), ("S7", "minigame")})
        direct = [r for r in rows.values() if r["action"].startswith("pad_")]
        wheel = [r for r in rows.values() if r["source"] == "wheel-direction"]
        self.assertEqual(len(direct), 36)
        self.assertEqual(len(wheel), 32)
        for row in direct + wheel:
            self.assertEqual(row["status"], "assumed")
            self.assertEqual(row["button"], row["action"].split("_")[-1].title())
        for row in direct:
            self.assertIn("D-pad button itself", row["note"])
        for direction in ("up", "down", "left", "right"):
            row = rows["minigame", None, "minigame_" + direction]
            self.assertEqual(row["button"], "LeftStick" + direction.title())
            self.assertEqual(row["status"], "researched")
        self.assertIsNone(rows["minigame", None, "minigame_recentre"]["button"])

    def test_a_shared_check_id_never_verifies_another_context(self):
        data = copy.deepcopy(self.data)
        row = next(r for r in data["rows"] if r["context"] == "boat" and r["action"] == "draw_weapon")
        row.update(status="owner_verified", source="owner", button="L1", build="00.000.000",
                   observation="SYNTHETIC V1, boat only")
        rows = maps.validate(data, self.description)
        assigned = maps.assignments(json.loads(maps.PLAN.read_text()), rows)
        before = maps.validate(self.data, self.description)
        self.assertEqual(assigned["boat", None, "draw_weapon"], assigned["passenger", None, "draw_weapon"])
        for key in rows:
            if key != ("boat", None, "draw_weapon"):
                self.assertEqual(rows[key], before[key])

    def test_first_pass_and_follow_ups_cover_scoped_checks(self):
        plan = json.loads(maps.PLAN.read_text())
        checks = list(maps.session_checks(plan, self.description))
        assigned = maps.assignments(plan, maps.validate(self.data, self.description))
        keys = [(c["id"], c["context"]) for c in checks]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual(set(keys), {(code, key[0]) for key, code in assigned.items()})
        self.assertTrue(all(c["task"] and c["note"] for c in checks))
        first = [c for c in checks if c["group"] == "First pass"]
        self.assertIn("L1", first[0]["task"])
        self.assertIn("L1", first[1]["task"])
        self.assertEqual([c["context"] for c in first if c["id"] == "S1"], ["gameplay", "vehicle"])
        self.assertTrue({"menu", "map", "phone"} <= {c["context"] for c in first})

    def test_notes_survive_refresh_and_stale_tables_fail(self):
        with tempfile.TemporaryDirectory() as tmp, patch.multiple(
                maps, DOC=Path(tmp) / "map.md", SHEET=Path(tmp) / "check.md", PRINT=Path(tmp) / "form.html"):
            marker = '<script id="checks" type="application/json">'
            maps.PRINT.write_text(marker + "stale</script>")
            maps.check(probe, write=True)
            form = maps.PRINT.read_text()
            embedded = json.loads(form.removeprefix(marker).removesuffix("</script>"))
            self.assertEqual(embedded, list(maps.field_guide(self.data, json.loads(maps.PLAN.read_text()),
                                                            self.description, maps.validate(self.data, self.description))))
            maps.PRINT.write_text(form.replace("F1", "XX"))
            with self.assertRaises(ValueError):
                maps.check(probe)
            maps.check(probe, write=True)
            self.assertEqual(maps.PRINT.read_text(), form)
            for path in (maps.DOC, maps.SHEET):
                generated = path.read_text() + "A handwritten note in " + path.name + "\n"
                path.write_text("stale\n" + generated)
                with self.assertRaises(ValueError):
                    maps.check(probe)
                maps.check(probe, write=True)
                self.assertEqual(path.read_text(), generated)
            maps.DOC.write_text("keep this document intact\n" + maps.DOC.read_text())
            saved = maps.DOC.read_text()
            maps.SHEET.write_text("Missing marker\n")
            with self.assertRaises(ValueError):
                maps.check(probe, write=True)
            self.assertEqual(maps.DOC.read_text(), saved)


if __name__ == "__main__":
    probe = sys.argv.pop(1)
    unittest.main()
