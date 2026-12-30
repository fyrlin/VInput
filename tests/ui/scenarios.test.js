// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
"use strict";

const assert = require("node:assert/strict");
const Scenes = require("../../ui/web/scenarios.js");
const Replay = require("../../ui/web/model.js");
const settings = require("../../ui/web/examples.js");

for (const example of [settings.read, settings.compact]) {
    const config = example.config.bindings, before = JSON.stringify(config);
    for (const scene of Scenes.scenes) {
        const sample = Scenes.frame(scene, config, new Map());
        const [frame] = Replay.parse(JSON.stringify(sample));
        const prompts = Replay.prompts(frame, "observed");
        assert.deepEqual(prompts.map(p => p.action), scene.actions);
        for (const prompt of prompts) {
            if (scene.id === "plane" && prompt.action === "flight_mode") {
                assert.deepEqual(config.plane.flight_mode, []);
                assert.ok(prompt.controller && !prompt.key && !prompt.path.length);
            } else {
                assert.ok(prompt.key?.asset, scene.id + "/" + prompt.action);
            }
        }
        for (const origin of ["assumed", "unknown", "unexpected"]) {
            const guarded = Replay.prompts(frame, origin);
            assert.equal(guarded.length, prompts.length);
            assert.ok(guarded.every(p => p.controller && !p.key && !p.path.length));
        }
        if (scene.id === "wheel") {
            for (const [x,y,slot] of [[.5,.5,-1], [.5,.2,0], [.65,.5,2], [.5,.8,4], [.35,.5,6]]) {
                Scenes.move(frame, x, y);
                assert.equal(frame.radial.selected, slot);
                assert.ok(Math.hypot(frame.radial.x, frame.radial.y) <= 1.00001);
            }
        }
        if (frame.cursor.visible) {
            Scenes.move(frame, .125, .75);
            assert.deepEqual(Replay.cursor(frame), {x:.125, y:.75});
        }
    }
    assert.equal(JSON.stringify(config), before);
}
console.log("ok schema 2 simulated views in both layouts, controller fallback, cursor and radial selection");

const overrides = new Map(), config = settings.read.config.bindings;
function inspect(id, action) {
    const scene = Scenes.scenes.find(s => s.id === id);
    const frame = Scenes.frame(scene, config, overrides);
    return Replay.prompts(frame, "observed").find(p => p.action === action);
}
assert.equal(inspect("foot", "pick_up").path[0].on, "short");
overrides.set("plane/landing_gear", ["F8:toggle"]);
assert.equal(inspect("plane", "landing_gear").key.name, "F8");
assert.equal(inspect("plane", "landing_gear").path[0].on, "toggle");
assert.deepEqual(config.plane.landing_gear, ["G"]);
assert.equal(inspect("helicopter", "yaw_right").key.name, "E");
assert.equal(inspect("vehicle", "radio_menu").path[0].on, "hold");
for (const on of ["short","hold","toggle","press"]) {
    overrides.set("gameplay/pick_up", ["LCtrl+J:" + on]);
    const step = inspect("foot", "pick_up").path[0];
    assert.equal(step.on, on);
    assert.equal(step.key.name, "J");
    assert.equal(step.with.name, "LCtrl");
}
overrides.set("radio/next_radio", ["F8:toggle"]);
assert.equal(inspect("radio", "next_radio").key.name, "F8");
overrides.set("vehicle/fire", ["F8"]);
assert.equal(inspect("radio", "fire"), undefined);
assert.equal(inspect("radio", "handbrake"), undefined);
assert.equal(inspect("radio", "draw_weapon"), undefined);
const radio = Scenes.frame(Scenes.scenes.find(s => s.id === "radio"), config, overrides);
for (const b of radio.bindings) {
    if (b.scope === "radio" && b.keys.length) assert.ok(b.usable, b.action);
    if (["fire","handbrake","draw_weapon","inventory"].includes(b.action))
        assert.equal(b.usable, false, b.action);
}
overrides.set("gameplay/fire", ["V","F7"]);
assert.equal(inspect("aiming", "fire").key.name, "F7");
overrides.set("gameplay/fire", ["V"]);
assert.ok(inspect("aiming", "fire").controller);
assert.equal(config.vehicle.next_radio[0], "Period");
overrides.set("gameplay/pick_up", []);
assert.ok(inspect("foot", "pick_up").controller);
console.log("ok simulated tap, hold, toggle, combination and unbound prompts");
