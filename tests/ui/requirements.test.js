// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

"use strict";

const assert = require("assert").strict;
const {spawnSync} = require("child_process");
const path = require("path");

function run(suite, args, expected) {
    const script = path.join(__dirname, suite + ".test.js");
    const result = spawnSync(process.execPath, [script, ...args], {encoding:"utf8", timeout:10000});
    if (result.error) throw result.error;
    if (expected) {
        assert.notEqual(result.status, 0, suite + " silently skipped " + args.join(" "));
        assert.match(result.stderr, expected);
    } else {
        assert.equal(result.status, 0, result.stderr);
        assert.match(result.stdout, /offline only/);
    }
}
for (const suite of ["settings", "replay"]) {
    run(suite, [], /usage:/i);
    run(suite, ["--offline"], null);
    run(suite, ["--offline", "unexpected"], /usage:/i);
    run(suite, [path.join(__dirname, "missing-probe")], /missing-probe/);
}
// The executable exists. Fail on the missing fixtures before launching it.
run("settings", [process.execPath, path.join(__dirname, "missing-fixtures")], /missing-fixtures/);
console.log("ok both UI suites require their inputs unless explicitly run offline");
