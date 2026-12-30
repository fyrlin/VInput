#!/usr/bin/env python3
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise a single copied HTML file in a temporary offline Firefox profile."""
import base64
import datetime
import json
from pathlib import Path
import re
import shutil
import tempfile
import time

from browser_test import browser, root


def exercise(send, page, downloads):
    def js(code, *args):
        return send("ExecuteScript", script=code, args=list(args), newSandbox=True)["value"]

    def wait(predicate):
        deadline = time.monotonic() + 6
        while not predicate():
            if time.monotonic() > deadline:
                raise TimeoutError(js("return document.body.innerText.slice(0,600)"))
            time.sleep(.04)

    def set_field(field, value):
        js("""
            const el = document.getElementById(arguments[0]);
            el.value = arguments[1];
            el.dispatchEvent(new Event(el.tagName === "SELECT" ? "change" : "input"));
        """, field, value)

    def value(field):
        return js("return document.getElementById(arguments[0]).value", field)

    def click(button):
        js("document.getElementById(arguments[0]).click()", button)

    def load(text):
        js("""
            const file = document.getElementById("file"), transfer = new DataTransfer();
            transfer.items.add(new File([arguments[0]], "session.json"));
            file.files = transfer.files;
            file.dispatchEvent(new Event("change"));
        """, text)

    def dialog():
        return js("return document.querySelector('dialog').open")

    send("Navigate", url=page.as_uri())
    assert js("return location.protocol === 'file:' && !performance.getEntriesByType('resource').length")
    assert value("version") == "01.002.001"
    assert js("return Array.from(document.getElementById('version').list.options, o => o.value)") == ["01.002.001", "01.003.001"]
    set_field("version", "01.003.001")  # the other version keeps working, also in saved sheets
    assert value("date") == datetime.date.today().isoformat()
    assert js("return document.querySelectorAll('tbody tr').length") == 14
    assert js("return document.querySelector('tbody tr').id") == "C1-vehicle"
    assert js("return Array.from(document.querySelectorAll('.state')).every(e => e.textContent === 'untested')")
    assert js("return Array.from(document.querySelectorAll('textarea')).every(e => !e.value)")
    assert js("return document.body.innerText.includes('Back up your saves first')")
    assert js("return Array.from(document.querySelectorAll('tbody details')).every(el => el.querySelector('li'))")
    assert js("return document.querySelector('#F3-gameplay details').textContent.includes('Triangle')")
    assert js("return document.querySelector('#C1-vehicle details').textContent.includes('owner_reported')")
    print("ok standalone file, scoped evidence, metadata and untested first pass")

    set_field("date", "2026-12-24")
    set_field("preset", "Test preset")
    set_field("C1-vehicle-control", "L1")
    set_field("C1-vehicle-tap", "Test only · driver")
    set_field("C1-vehicle-holdRelease", "Synthetic hold\nRelease <b>text</b>")
    set_field("S1-gameplay-control", "Foot test")
    set_field("S1-vehicle-control", "Car test")
    set_field("P1-phone-tap", "test")
    set_field("P1-phone-tap", "  ")
    assert js("return document.querySelector('#P1-phone .state').textContent") == "untested"
    set_field("group", "Other vehicles · Passenger")
    set_field("V1-passenger-tap", "Separate passenger test")
    send("Refresh")
    assert value("V1-passenger-tap") == "Separate passenger test"
    set_field("group", "First pass")
    assert value("S1-gameplay-control") == "Foot test"
    assert value("S1-vehicle-control") == "Car test"
    assert value("C1-vehicle-tap") == "Test only · driver"
    assert value("date") == "2026-12-24" and value("preset") == "Test preset"
    print("ok local reload and independent driver, passenger and on-foot observations")

    click("export")
    path = downloads / "controller-check-01.003.001-2026-12-24.json"
    wait(lambda: path.is_file() and path.stat().st_size and not list(downloads.glob("*.part")))
    text = path.read_text()
    data = json.loads(text)
    assert data["gameVersion"] == "01.003.001" and data["date"] == "2026-12-24"
    assert data["preset"] == "Test preset"
    assert {row["status"] for row in data["rows"]} == {"notes", "untested"}
    assert sum(row["status"] == "notes" for row in data["rows"]) == 4
    assert len(data["rows"]) == js("return JSON.parse(document.getElementById('checks').textContent).length")

    # A copy at a new path starts empty, then restores every group from the actual download.
    copy = page.parent.parent / "second" / page.name
    copy.parent.mkdir()
    shutil.copyfile(page, copy)
    send("Navigate", url=copy.as_uri())
    assert not value("C1-vehicle-tap")
    set_field("C1-vehicle-tap", "Keep until confirmed")
    load(text)
    wait(dialog)
    click("cancel")
    assert value("C1-vehicle-tap") == "Keep until confirmed"
    load(text)
    wait(dialog)
    click("replace")
    send("Refresh")
    assert value("C1-vehicle-tap") == "Test only · driver"
    assert value("C1-vehicle-holdRelease") == "Synthetic hold\nRelease <b>text</b>"
    assert not js("return !!document.querySelector('tbody b')")
    assert value("date") == "2026-12-24" and value("preset") == "Test preset"
    set_field("group", "Other vehicles · Passenger")
    assert value("V1-passenger-tap") == "Separate passenger test"
    set_field("group", "First pass")
    print("ok Firefox download, canceled import and full JSON restore in a fresh copy")

    rows = data["rows"]
    for change in (dict(schema=9), dict(date="2026-02-31"), dict(gameVersion=""), dict(rows=rows[1:]),
                   dict(rows=[rows[1], *rows[1:]]), dict(rows=[dict(rows[0], status="confirmed"), *rows[1:]])):
        load(json.dumps({**data, **change}))
        wait(lambda: js("return !document.getElementById('error').hidden"))
        assert not dialog() and value("C1-vehicle-tap") == "Test only · driver"
        send("Refresh")
    assert value("C1-vehicle-tap") == "Test only · driver"
    click("new")
    click("cancel")
    assert value("C1-vehicle-tap") == "Test only · driver"
    click("new")
    click("replace")
    assert not value("C1-vehicle-tap") and not value("preset")
    print("ok invalid imports preserve notes, explicit reset")

    js("""
        document.querySelectorAll("textarea").forEach(el => {
            el.value = "Test " + el.id;
            el.dispatchEvent(new Event("input"));
        });
    """)
    for width, height in ((21, 29.7), (21.59, 27.94)):
        pdf = send("Print", page={"width":width, "height":height}, shrinkToFit=False)["value"]
        assert len(re.findall(rb"/Type\s*/Page\b", base64.b64decode(pdf))) == 1
    send("SetWindowRect", width=500, height=800)
    assert js("return document.documentElement.scrollWidth <= innerWidth")
    print("ok short results on one page for A4 and Letter, narrow layout")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        standalone = folder / "first" / "controller-check.html"
        standalone.parent.mkdir()
        shutil.copyfile(root / "ui/web" / standalone.name, standalone)
        profile = folder / "profile"
        downloads = profile / "Downloads"
        downloads.mkdir(parents=True)
        (profile / "prefs.js").write_text(
            'user_pref("browser.download.folderList", 2);\n'
            'user_pref("browser.download.dir", ' + json.dumps(str(downloads)) + ');\n'
            'user_pref("browser.download.useDownloadDir", true);\n'
            'user_pref("browser.helperApps.neverAsk.saveToDisk", "application/json");\n')
        with browser(profile) as session:
            exercise(session, standalone, downloads)
