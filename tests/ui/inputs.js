// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

"use strict";

const fs = require("fs");
const path = require("path");

module.exports = function inputs(settings) {
    const args = process.argv.slice(2);
    if (args.length === 1 && args[0] === "--offline") {
        console.log("offline only: skipping probe and external fixtures");
        return {};
    }
    if (!args[0] || args[0].startsWith("-") || args.length > (settings ? 2 : 1)) {
        const name = path.basename(process.argv[1]);
        throw new Error("Usage: node " + name + " <kbm_probe>" +
            (settings ? " [settings-fixture-directory]" : "") + " | --offline");
    }
    const probe = path.resolve(args[0]);
    fs.accessSync(probe, fs.constants.X_OK);
    if (!fs.statSync(probe).isFile()) throw new Error("Expected probe executable at " + probe);
    return {probe, fixtures:args[1] || path.join(__dirname, "../../fixtures/settings")};
};
