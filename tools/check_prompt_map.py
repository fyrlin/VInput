#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the controller worksheet and compare (or regenerate) its Markdown."""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "data/prompt-map.json"
DOC = ROOT / "docs/PROMPT-MAP.md"
PLAN = ROOT / "data/controller-check.json"
SHEET = ROOT / "docs/CONTROLLER-CHECK.md"
PRINT = ROOT / "ui/web/controller-check.html"
NOTES = "<!-- Owner notes below this line survive --write -->"
BUTTONS = ("Cross Circle Square Triangle L1 R1 L2 R2 L3 R3 Up Down Left Right Options Create Touchpad "
           "LeftStickUp LeftStickDown LeftStickLeft LeftStickRight "
           "RightStickUp RightStickDown RightStickLeft RightStickRight").split()
FIELDS = {"context", "layer", "action", "button", "status", "source"}


def unique(items):
    result = dict(items)
    if len(result) != len(items):
        raise ValueError("Repeated JSON property")
    return result


def probe_defaults(probe):
    requests = ''.join(json.dumps(dict(api=2, id=i, op=op)) + '\n'
                       for i, op in enumerate(("describe", "read"), 1))
    configs = {}
    with tempfile.TemporaryDirectory() as tmp:
        cfg = Path(tmp) / "probe.cfg"
        for layout in ("standard", "compact"):
            cfg.write_text(subprocess.check_output([probe, "--print-default-config", layout], text=True))
            result = subprocess.check_output([probe, "--settings", cfg], input=requests, text=True)
            description, read = map(json.loads, result.splitlines())
            if not description["ok"] or read["file"] != "ok" or read["config"]["layout"] != layout:
                raise ValueError(f"Cannot read {layout} defaults from probe")
            configs[layout] = read["config"]["bindings"]
    return description, configs


def situations(description):
    for context in description["contexts"]:
        name = context["id"]
        yield name, None, context
        for layer in description["layers"]:
            if name in layer["contexts"]:
                yield name, layer["id"], layer


ASSUMED_CANDIDATES = ("car-projection", "foot-projection", "menu-convention", "direct-pad", "wheel-direction", "scheme-projection")
STATUSES = ("owner_verified", "owner_reported", "researched", "assumed", "unknown")


# Raw controls have no default key. What the button does is up to the player.
RAW_ACTIONS = {f"{press}_{button}" for press in ("tap", "hold")
               for button in "cross circle square triangle l1 r1 l2 r2 l3 r3 touchpad options".split()}
RAW_ACTIONS.update(("hold_up", "hold_down", "hold_left", "hold_right"))
RAW_ACTIONS.update(f"{side}_stick_{way}" for side in ("left", "right") for way in ("up", "down", "left", "right"))


def mapped_actions(scope):
    return [a["id"] for a in scope["actions"] if a["id"] != "nothing" and a["id"] not in RAW_ACTIONS]


def validate(data, description):
    if not json.dumps(data, ensure_ascii=False).isascii():
        raise ValueError("Use ASCII in prompt-map.json for the core JSON reader")
    if data["format"] != 2 or set(data) != {"format", "sources", "rows", "reports"}:
        raise ValueError("Expected prompt-map format 2")
    expected = {(c, layer, action) for c, layer, scope in situations(description) for action in mapped_actions(scope)}
    layers = {(c, layer) for c, layer, _ in situations(description) if layer}
    sources = data["sources"]
    for source, text in sources.items():
        if not text.strip() or any(ref not in sources for ref in re.findall(r"\bref\d+\b", text)):
            raise ValueError(f"Bad source {source}")

    def sourced(item):
        status, source = item["status"], item["source"]
        if source not in sources:
            return False
        if status == "owner_verified":
            return source == "owner"
        if status == "owner_reported":
            return source in ("owner-session", "owner-report") or (source == "owner-play" and "check" in item)
        if status == "researched":
            return source.startswith("research-")
        if status == "assumed":
            return source in ("workbench", "xbox", *ASSUMED_CANDIDATES)
        return status == "unknown" and source == "unobserved"

    rows = {}
    for row in data["rows"]:
        key = row["context"], row["layer"], row["action"]
        status, button = row["status"], row["button"]
        if key in rows or key not in expected:
            raise ValueError(f"Duplicate or unexpected situation {key}")
        fields = FIELDS
        if "candidate_layer" in row:
            fields = fields | {"candidate_layer"}
            if key[1] or (key[0], row["candidate_layer"]) not in layers or button is None:
                raise ValueError(f"Bad candidate layer for {key}")
        if status == "owner_verified":
            fields = fields | {"build", "observation"}
            if not re.fullmatch(r"\d{2}\.\d{3}\.\d{3}", row.get("build", "")) or not row.get("observation", "").strip():
                raise ValueError(f"Missing owner observation for {key}")
        elif status in ("researched", "owner_reported") or row["source"] == "direct-pad":
            fields = fields | {"note"}
            if not row.get("note", "").strip():
                raise ValueError(f"Missing condition for {key}")
        if not sourced(row) or fields != row.keys() or (button is None) != (status == "unknown"):
            raise ValueError(f"Invalid evidence or fields for {key}")
        if button is not None:
            parts = button.split("+") if isinstance(button, str) else []
            if not parts or len(set(parts)) != len(parts) or not set(parts) <= set(BUTTONS):
                raise ValueError(f"Bad controller button for {key}")
        rows[key] = row
    projections = {"car-projection": ("vehicle", "motorcycle"), "foot-projection": ("gameplay", "vehicle")}
    for (context, layer, action), row in rows.items():
        if row["source"] in projections:
            source, target = projections[row["source"]]
            original = rows.get((source, None, action))
            if (context != target or layer is not None or not original or
                    original["status"] != "researched" or original["button"] != row["button"]):
                raise ValueError(f"Bad {target} projection for {action}")
    if missing := expected - rows.keys():
        raise ValueError(f"Missing situations, including {next(iter(missing))}")

    # Observations about behaviour, including controls with no known button, are
    # never promoted into the pad layout. Keep unscoped reports unscoped.
    assigned = assignments(json.loads(PLAN.read_text(), object_pairs_hook=unique), rows)
    checks = {(code, key[0]) for key, code in assigned.items()}
    for report in data["reports"]:
        if (set(report) != {"check", "context", "status", "source", "note"} or not sourced(report)
                or not report["note"].strip() or
                (report["context"] is None and report["source"] != "owner-report") or
                (report["source"] == "owner-report" and report["context"] is not None) or
                (report["context"] is not None and (report["check"], report["context"]) not in checks)):
            raise ValueError(f"Invalid scoped observation {report}")
    return rows


def compare_layout(rows, layout):
    """Compare the sparse candidate table in both directions. Include only explicit projections."""
    expected = {}
    for (context, layer, action), row in rows.items():
        if row["status"] in ("researched", "owner_reported", "owner_verified") or row["source"] in ASSUMED_CANDIDATES:
            key = context, row.get("candidate_layer", layer), action
            if key in expected:
                raise ValueError(f"Overlapping pad candidates at {key}")
            expected[key] = row["button"], row["status"]
    if not isinstance(layout, list):
        raise ValueError("Expected a candidate layout array")
    seen = set()
    for entry in layout:
        if set(entry) != {"context", "layer", "action", "button", "evidence"}:
            raise ValueError(f"Bad layout entry {entry}")
        key = entry["context"], entry["layer"], entry["action"]
        if key in seen or (key not in rows and key not in expected):
            raise ValueError(f"Unexpected or duplicate layout key {key}")
        seen.add(key)
        actual = entry["button"], entry["evidence"]
        wanted = expected.pop(key, (None, "unknown"))
        if actual != wanted:
            raise ValueError(f"Pad layout drift at {key}, expected {wanted}, got {actual}")
    if expected:
        raise ValueError(f"Missing pad layout entries including {next(iter(expected))}")


def label(button):
    return " + ".join("D-pad " + p.lower() if p in ("Up", "Down", "Left", "Right") else p
                      for p in button.split("+")) if button else "?"


def assignments(plan, rows):
    """Expand each selector in each named context. Every row must belong to exactly one check."""
    assigned = {}
    seen = set()
    for section, checks in plan.items():
        for check in checks:
            if check.keys() != {"id", "contexts", "try", "note", "rows"} or not check["note"].strip():
                raise ValueError(f"Invalid check in {section}")
            code = check["id"]
            if (not re.fullmatch(r"[A-Z]\d+", code) or code in seen or not check["try"].strip()
                    or not check["contexts"].split() or not check["rows"].split()):
                raise ValueError(f"Invalid or duplicate check {code} in {section}")
            seen.add(code)
            for context in check["contexts"].split():
                for selector in check["rows"].split():
                    scope, _, action = selector.rpartition("/")
                    layer = None if scope in ("", "base") else scope
                    matches = [k for k in rows if k[:2] == (context, layer) and action in ("*", k[2])]
                    if not matches:
                        raise ValueError(f"{code} has no row for {context} {selector}")
                    for key in matches:
                        if key in assigned:
                            raise ValueError(f"{key} repeated in {assigned[key]} and {code}")
                        assigned[key] = code
    if missing := rows.keys() - assigned.keys():
        raise ValueError(f"No controller check for {next(iter(missing))}")
    return assigned


def session_checks(plan, description):
    """Keep separate observations for each role even when two checks share an ID."""
    names = {c["id"]: c["label"] for c in description["contexts"]}
    for section, checks in plan.items():
        for item in checks:
            for context in item["contexts"].split():
                first = section == "Essentials" and context in {"gameplay", "vehicle", "menu", "map", "phone"}
                yield dict(id=item["id"], context=context, where=names[context], task=item["try"],
                           note=item["note"], group="First pass" if first else
                           "Other vehicles" if section == "Essentials" else section)


def field_guide(data, plan, description, rows):
    """Project the evidence into each matching check, apart from the editable owner notes."""
    assigned = assignments(plan, rows)
    details = defaultdict(list)
    for report in data["reports"]:
        details[report["check"], report["context"]].append(
            f"{report['status']} · {report['source']} · {report['note']}")
    missing = Counter()
    for key, row in rows.items():
        check = assigned[key], key[0]
        if row["button"] is None:
            missing[check] += 1
            continue
        name = "/".join(filter(None, key[1:]))
        detail = f"{row['status']} · {row['source']} · {name} → {label(row['button'])}"
        if "note" in row:
            detail += ". " + row["note"]
        if "observation" in row:
            detail += f". {row['build']} · {row['observation']}"
        details[check].append(detail)
    for item in session_checks(plan, description):
        check = item["id"], item["context"]
        evidence = details[check] + details[item["id"], None]
        if missing[check]:
            evidence.append(f"unknown · unobserved · {missing[check]} unmapped.")
        yield dict(item, evidence=evidence)


def worksheet(data, plan, description, rows):
    lines = [
        "# Controller check", "",
        "**Back up your saves first.** Use your own controller in the unmodified game, version `01.002.001` or `01.003.001`. "
        "Leave the USB diagnostic closed. Use a fresh sheet for each build and control preset.", "",
        "[Open the offline worksheet](../ui/web/controller-check.html) in Firefox. You can copy the HTML file "
        "by itself. Check the game version and local date, then enter the control preset. "
        "Choose **Print** for a blank one-page first pass or for the current group with notes.", "",
        "Open **Evidence** on any row for the existing candidates, source IDs and conflicting observations. "
        "These come from [the prompt map](PROMPT-MAP.md#sources). The editable columns are for a fresh test on this build. "
        "`researched` refers to the supplied draft, which was not tested on this build.", "",
        "## First pass", "",
        "Start in a parked car as the driver. **Try L1 first.** Tap once, reset the starting state, "
        "then hold and release. Repeat on foot. Include the vehicle, seat, item, open menu or wheel and "
        "the exact prompt. Note whether the action starts on press, while held or on release. "
        "For a combination, use `+` for buttons pressed together and give the order for a sequence.", "",
        "For **S1**, start with several weapons available. Test each direction with the wheel closed. "
        "Check whether gadgets or thrown items are skipped. If the only way you found was the wheel, record "
        "how you opened it, which stick selected a slot and how you confirmed or cancelled. "
        "Keep the car result separate from the on-foot result.", "",
        "Leave a field empty if you did not try it. If you tried it and saw no change, write that down. "
        "Every row starts **untested**. Entering text marks it **notes** for review. "
        "One observation never confirms other actions or contexts.", "",
    ]
    checks = list(field_guide(data, plan, description, rows))
    groups = dict.fromkeys(c["group"] for c in checks)
    for group in groups:
        if group != "First pass":
            lines += ["<details>", f"<summary>{group}</summary>", ""]
        lines += ["| ID | Where | What to do | What to note | Button / stick | Tap | Hold / release | Status |",
                  "|---|---|---|---|---|---|---|---|"]
        for c in checks:
            if c["group"] == group:
                lines.append(f"| {c['id']} | {c['where']} | {c['task']} | {c['note']} | | | | untested |")
        lines.append("")
        lines += ["<details>", "<summary>Evidence by situation</summary>", ""]
        for c in checks:
            if c["group"] == group:
                lines += [f"**{c['id']} · {c['where']}**", ""]
                lines += ["- " + " ".join(line.split()) for line in c["evidence"]]
                lines.append("")
        lines += ["</details>", ""]
        if group == "First pass":
            lines += [
                "## Save and share", "",
                "The page saves edits in this browser for this file path when storage is available. "
                "**Export JSON** before moving the page or switching browsers. Send the JSON file for review. "
                "It contains the version, date, preset and all groups, including untested rows. "
                "Use **Import JSON** to resume from that file. Export current notes before replacing a draft. "
                "If storage is blocked, rely on the exported file.", "",
                "The [prompt map](PROMPT-MAP.md) links all " + str(len(rows)) + " situations to these check IDs. "
                "Match the ID, context, layer and exact action before recording evidence for `PadLayout`. "
                "F1 camera movement is a note only. Neither filling the page nor importing a file changes a binding.", "",
                "## Optional checks", "",
                "Use the group selector in the page for these checks. Record each seat and vehicle separately. "
                "Read any delete prompt without confirming it.", "",
            ]
        else:
            lines += ["</details>", ""]
    return "\n".join(lines) + "\n" + NOTES + "\n"


def render(data, description, configs, *, include_sheet=False, rows=None):
    if rows is None:
        rows = validate(data, description)
    plan = json.loads(PLAN.read_text(), object_pairs_hook=unique)
    assigned = assignments(plan, rows)
    if set(configs) != {"standard", "compact"}:
        raise ValueError("Both keyboard layouts are required")
    glyphs = json.loads((ROOT / "ui/keyglyph-map.json").read_text())["glyphs"]
    icons = json.loads((ROOT / "assets/KeyGlyph/manifest.json").read_text())["icons"]
    keys = {k["name"]: k["glyph"] for k in description["keys"]}

    def picture(binding):
        names = [glyphs[keys[k]] for k in binding.partition(":")[0].split("+")]
        for asset in names:
            if asset not in icons:
                raise ValueError(f"{binding} has no artwork for {asset}")
        return "+".join(names)

    def column(bindings):
        return ", ".join(f"`{b}` → `{picture(b)}`" for b in bindings) or "Unbound"

    counts = Counter(r["status"] for r in rows.values())
    intro = [
        "# Controller prompt worksheet", "",
        f"**{len(rows)} situations** · " + " · ".join(f"{counts[k]} {k}" for k in STATUSES) + ".", "",
        "The [controller check](CONTROLLER-CHECK.md) lists the same IDs. The table counts evidence "
        "for controller buttons. Reports about a feature or a keyboard preference are kept separately.", "",
        "The pad direction actions send the buttons themselves. Which game action follows depends on the screen. "
        "In hotwiring, pressing the middle mouse button centers the virtual stick locally. It has no controller button.", "",
        "The binding scope names the section in the table. A `candidate_layer` restricts the controller "
        "output further. For example, quick throw is bound on foot but R1 is a candidate only while aiming.", "",
        "The supplied research draft covers the default preset on foot and the driver of a normal car. "
        "It was not tested on `01.002.001` or `01.003.001`. A shared button can have several outcomes. Read the "
        "condition before trying any candidate. For each binding, the arrow points to its KeyGlyph asset.", "",
        "## Observations and conflicts", "",
        "| Check | Context | Evidence | Source | Scope and open questions |", "|---|---|---|---|---|",
    ]
    for item in data["reports"]:
        note = " ".join(item["note"].split()).replace("|", r"\|")
        intro.append(f"| {item['check']} | {item['context'] or 'unspecified'} | {item['status']} | "
                     f"{item['source']} | {note} |")
    intro += ["", "## Sources", "",
              "Reference numbers follow the owner's research draft dated 2026-12-25. They identify "
              "its sources and do not imply independent checks here.", ""]
    for name, source in data["sources"].items():
        intro.append(f"- **{name}** — {source}")
    intro += [
        "", "## Record a controller check", "",
        "Use the unmodified game. Record the version, preset, seat, layer, prompt, gesture and result. "
        "Only the owner can verify a button. A report that a feature works leaves its button unknown "
        "until that button is identified. Keep each action scoped to the situation tested.", "",
        "Edit [the data](../data/prompt-map.json) to change evidence. `owner_verified` needs source `owner`, "
        "the exact button, `build` and `observation`. `owner_reported` and `researched` need the source and "
        "a condition in `note`. An `assumed` button comes from the workbench, Xbox projection, menu conventions or another context. "
        "An `unknown` button is null with source `unobserved`. `+` joins simultaneous buttons.", "",
        "Use `python3 tools/check_prompt_map.py build/kbm_probe --write` to regenerate both worksheets. "
        "Omit `--write` to detect drift. The checker compares the candidate layout with the scoped data. "
        "Use a Phase 6 probe. The notes sections survive regeneration.", "",
        "## Buttons needing several pictures", "",
        "Each entry below groups every use of one physical button in that context, including "
        "components of chords and actions in different layers. These are potential conflicts "
        "across situations, without any claim that the prompts appear together. "
        "Distinct triggers count even with identical artwork. Both layouts and alternate keys "
        "are listed in the full tables. Rebinding can split any shared group.", "",
        "| Context | Button | Layer / action | Standard / Compact preferred pictures |",
        "|---|---|---|---|",
    ]
    shared, across = defaultdict(list), defaultdict(set)
    body = []
    for context, layer, scope in situations(description):
        if not layer:
            body.extend(["", f"## {scope['label']} (`{context}`)"])
        body.extend(["", f"### {scope['label'] if layer else 'Base'}" + (f" (`{layer}`)" if layer else ""),
                     "", "| Button | Action | Standard | Compact | Status · source | Check |", "|---|---|---|---|---|---|"])
        actions = mapped_actions(scope)
        for action in sorted(actions, key=lambda a: rows[context, layer, a]["button"] or "~"):
            row = rows[context, layer, action]
            button = row["button"]
            choices = [cfg[scope["id"]][action] for cfg in configs.values()]
            evidence = f"{row['status']} · {row['source']}"
            if "candidate_layer" in row:
                evidence += f" · only in {row['candidate_layer']}"
            if "note" in row:
                evidence += " · " + " ".join(row["note"].split()).replace("|", r"\|")
            if row["status"] == "owner_verified":
                note = " ".join(row["observation"].split()).replace("|", r"\|")
                evidence += f" · {row['build']} · {note}"
            body.append(f"| {label(button)} | `{action}` | {column(choices[0])} | {column(choices[1])} | {evidence} | {assigned[context, layer, action]} |")
            hints = []
            for bindings in choices:
                if bindings:
                    key, sep, trigger = bindings[0].partition(":")
                    hints.append(picture(key) + sep + trigger)
                else:
                    hints.append("unbound")
            for part in button.split("+") if button else []:
                hint = " / ".join(dict.fromkeys(hints))
                shared[context, part].append((f"{layer or 'base'}/{action}", hint))
                across[part].add(hint)
    same = []
    for (context, part), entries in shared.items():
        if len(entries) > 1:
            names, hints = zip(*entries)
            if len(set(hints)) == 1:
                same.append(f"- {context} · {label(part)} — " + ", ".join(names) + f" → {hints[0]}")
            else:
                intro.append(f"| {context} | {label(part)} | " + " · ".join(names) + " | " + " · ".join(hints) + " |")
    if same:
        intro.extend(["", "**Shared with the same preferred picture** until a binding changes.", "", *same])
    intro.extend(["", "**Across all contexts**, one fixed picture would also have to cover the following variants.", ""])
    intro += [f"- {label(b)} — " + ", ".join(sorted(hints)) for b, hints in across.items() if len(hints) > 1]
    full = "\n".join(intro + body) + "\n\n" + NOTES + "\n"
    return (full, worksheet(data, plan, description, rows)) if include_sheet else full


def with_notes(path, result, blank):
    old = path.read_text() if path.exists() else ""
    if old and old.count(NOTES + "\n") != 1:
        raise ValueError(f"Restore the owner notes marker in {path.name} before regenerating")
    notes = old.partition(NOTES + "\n")[2] if old else blank
    return old, result + notes


def printable(data, description, rows):
    """Embed the same prompts in the self-contained page, leaving the UI intact."""
    text = PRINT.read_text()
    marker = '<script id="checks" type="application/json">'
    before, _, body = text.partition(marker)
    _, end, after = body.partition("</script>")
    if text.count(marker) != 1 or not end:
        raise ValueError("Restore the controller worksheet data block")
    checks = field_guide(data, json.loads(PLAN.read_text(), object_pairs_hook=unique), description, rows)
    records = ",\n".join("  " + json.dumps(c, ensure_ascii=False) for c in checks)
    records = records.replace("<", r"\u003c")
    return text, before + marker + "\n[\n" + records + "\n]\n" + end + after


def check(probe, write=False):
    data = json.loads(TABLE.read_text(), object_pairs_hook=unique)
    description, configs = probe_defaults(probe)
    rows = validate(data, description)
    result, short = render(data, description, configs, include_sheet=True, rows=rows)
    layout = json.loads(subprocess.check_output([probe, "--pad-layout"], text=True), object_pairs_hook=unique)
    compare_layout(rows, layout)
    # Verify both markers before writing either worksheet.
    documents = {
        PRINT: printable(data, description, rows),
        DOC: with_notes(DOC, result, (
            "\n## Owner notes\n\n| Build | Context / layer | Icon | Tap or hold | Action text and result | Other prompts |\n"
            "|---|---|---|---|---|---|\n| | | | | | |\n")),
        SHEET: with_notes(SHEET, short, (
            "\n## Results\n\nKeep notes below this heading. They survive regeneration. "
            "Copy only directly observed results to the [matching rows](PROMPT-MAP.md#record-a-controller-check).\n\n"
            "| ID | Date / build / preset | Context / layer / seat | Button or axis | Tap, hold or release | Prompt and outcome |\n"
            "|---|---|---|---|---|---|\n| | | | | | |\n")),
    }
    for path, (old, new) in documents.items():
        if old == new:
            continue
        if write:
            path.write_text(new)
        else:
            raise ValueError(f"{path.name} is stale. Run tools/check_prompt_map.py KBM_PROBE --write")
    print(result.splitlines()[2])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe")
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    try:
        check(args.probe, args.write)
    except (OSError, subprocess.CalledProcessError, ValueError, KeyError, TypeError, AttributeError) as error:
        sys.exit(f"Prompt map error: {error}")
