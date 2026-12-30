// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

"use strict";

const assert = require("assert").strict;
const fs = require("fs");
const os = require("os");
const path = require("path");
const {execFileSync, spawn} = require("child_process");
const readline = require("readline");
const client = require("../../ui/web/client.js");
const examples = require("../../ui/web/examples.js");
const Replay = require("../../ui/web/model.js");
const stick = require("../../ui/web/stick-aim.js");
const {probe, fixtures} = require("./inputs.js")(true);

function at(file, index) {
    return JSON.parse(fs.readFileSync(path.join(fixtures, file + ".json"), "utf8")).exchange[index];
}

function checkPlayProfiles() {
    const dir = path.join(__dirname, "../../profiles");
    const read = name => execFileSync(probe, ["--print-config", path.join(dir, name)], {encoding:"utf8"});
    const baseline = read("baseline.cfg");
    assert.equal(baseline, execFileSync(probe, ["--print-default-config"], {encoding:"utf8"}));
    assert.equal(read("general-plus20.cfg"), baseline.replace("\nsensitivity = 1\n", "\nsensitivity = 1.2\n"));
    console.log("ok baseline matches the core, +20% changes only general sensitivity");
}

function checkExamples() {
    assert.deepEqual(examples.description, at("describe", 1).reply);
    assert.deepEqual(examples.read, at("read", 1).reply);
    assert.deepEqual(examples.compact.config, at("read_compact", 1).reply.saved_config);
    assert.deepEqual(examples.unsaved, at("read", 5).reply);
    assert.deepEqual(examples.conflict, at("rebind_conflict", 1).reply);
    assert.deepEqual(examples.invalid.config, at("apply_invalid", 0).request.config);
    assert.deepEqual(examples.invalid.issues, at("apply_invalid", 1).reply.issues);
    console.log("ok offline preview matches the version 2 fixtures");
}

function checkStick() {
    const schema = examples.description.settings;
    const old = schema.filter(s => !s.id.startsWith("stick_aim."));
    assert.equal(stick.available(old), false);
    assert.equal(stick.available(schema), true);
    assert.equal(schema.length - old.length, 12);
    assert.equal(stick.calibrate(3, 5, 20, 2000), 216);
    assert.equal(stick.calibrate(1, 7, 20, 2000), 51.43);
    for (const [turns, seconds] of [[0, 1], [1, 0], [1, -3], [1.5, 2], [1, NaN], [1, .1], [1, 20]])
        assert.equal(stick.calibrate(turns, seconds, 20, 2000), null);
    for (const game of [true, false]) for (const aiming of [true, false]) {
        for (const dz of [0, .01, .5]) for (const pow of [1, 3, 5]) {
            assert.equal(stick.rate(dz, dz, game, aiming, pow), 0);
            assert.equal(stick.rate(1, dz, game, aiming, pow), 1);
            let last = 0;
            for (let n = 0; n <= 100; ++n) {
                const y = stick.rate(n / 100, dz, game, aiming, pow);
                assert.ok(y >= last && y <= 1);
                last = y;
            }
        }
    }
    assert.ok(Math.abs(stick.rate(.9, 0, true, false) - .84) < 1e-10);
    assert.equal(stick.rate(.5, 0, true, true), Math.pow(.5, 2.25));
    assert.equal(stick.rate(.75, .5, false, false, 3), .125);
    console.log("ok calibration bounds, old schema and steady turn curves");
}

function checkLegacyProfile() {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "kbm-legacy-"));
    try {
        const file = path.join(dir, "legacy.cfg");
        function read(text) {
            fs.writeFileSync(file, text);
            const state = JSON.parse(execFileSync(probe, ["--settings", file], {
                input:'{"op":"read","id":1,"api":2}\n', encoding:"utf8"
            }));
            assert.equal(state.file, "ok");
            assert.equal(fs.readFileSync(file, "utf8"), text);
            return state;
        }
        for (const layout of ["standard", "compact"]) {
            const text = "version = 2\n[keyboard]\nlayout = " + layout +
                "\n[mouse]\nsensitivity = 1.75\ninvert_y = true\n[bindings.vehicle]\nfire = F8\n";
            const state = read(text);
            const expected = client.copy((layout === "compact" ? examples.compact : examples.read).config);
            expected.settings["mouse.sensitivity"] = 1.75;
            expected.settings["mouse.invert_y"] = true;
            for (const context of ["vehicle", "motorcycle", "boat", "bicycle", "helicopter", "plane"]) {
                expected.bindings[context].fire = ["F8"];
                expected.own[context] = ["fire"];
            }
            assert.deepEqual(state.config, expected);
            assert.deepEqual(state.saved_config, expected);
            assert.equal(state.config.settings["stick_aim.smoothing_ms"], 33.4);
            const custom = read(text + "[stick_aim]\nsmoothing_ms = 33\n");
            assert.equal(custom.config.settings["stick_aim.smoothing_ms"], 33);
        }
    } finally { fs.rmSync(dir, {recursive:true, force:true}); }
    console.log("ok both older version 2 layouts inherit stick defaults and load without file changes");
}

function checkDispatch() {
    let receive, close;
    const sent = [], replies = [];
    const api = client.connect({
        listen(reply, disconnected) { receive = reply; close = disconnected; },
        send(request) { sent.push(request); }
    });
    const draft = client.copy(examples.read.config);
    api.validate(draft, r => replies.push(["first", r]));
    draft.settings["mouse.sensitivity"] = 2;
    api.validate(draft, r => replies.push(["second", r]));
    assert.equal(sent[0].api, 2);
    assert.equal(sent[0].config.settings["mouse.sensitivity"], 1);
    assert.equal(sent[1].config.settings["mouse.sensitivity"], 2);
    assert.notEqual(sent[0].id, sent[1].id);
    const latest = {id:sent[1].id, ok:true, valid:true, issues:[], extra:"allowed"};
    receive({id:String(sent[1].id)});
    receive({id:9000});
    receive(latest);
    receive(latest);
    close();
    receive({id:sent[0].id, ok:true});
    api.load(r => replies.push(["closed", r]));
    assert.deepEqual(replies, [
        ["second", latest],
        ["first", {ok:false, id:sent[0].id, error:"disconnected"}],
        ["closed", {ok:false, error:"disconnected"}]
    ]);
    assert.equal(sent.length, 2);
    console.log("ok pending requests, out-of-order replies, duplicates and disconnect");
}

function checkTimeouts() {
    const sent = [], replies = [], queue = new Map();
    let receive, close, next = 0;
    const api = client.connect({
        listen(reply, disconnected) { receive = reply; close = disconnected; },
        send(request) { sent.push(request); }
    }, {
        setTimeout(fn, ms) { queue.set(++next, {fn, ms}); return next; },
        clearTimeout(id) { queue.delete(id); }
    });
    function expire() {
        assert.equal(queue.size, 1);
        const [id, timer] = queue.entries().next().value;
        queue.delete(id);
        timer.fn();
        return timer.ms;
    }
    function answer(value) { receive({...value, id:sent[sent.length - 1].id}); }
    function record(reply) { replies.push(reply); }
    function reload(state) {
        api.load(record);
        answer(client.copy(state));
        answer(examples.description);
        assert.equal(queue.size, 0);
        assert.equal(api.needsRead, false);
    }
    api.load(record);
    expire();
    assert.equal(replies.pop().error, "request_timeout");
    answer(examples.read);
    assert.equal(sent.length, 1);
    reload(examples.read);
    const draft = client.copy(examples.unsaved.config);
    api.apply(draft, record);
    const request = sent[sent.length - 1];
    const deadline = expire();
    assert.equal(replies.pop().error, "request_timeout");
    assert.ok(api.needsRead);
    api.save(assert.fail, record);
    assert.equal(replies.pop().error, "read_required");
    assert.deepEqual(api.state.config, examples.read.config);
    reload(examples.unsaved);
    receive({id:request.id, ok:true, applied_revision:42});
    assert.equal(api.state.applied_revision, examples.unsaved.applied_revision);
    assert.deepEqual(draft, examples.unsaved.config);
    api.save(assert.fail, record);
    expire();
    answer({ok:true, saved_revision:42});
    assert.equal(replies.pop().error, "request_timeout");
    assert.ok(api.needsRead);
    assert.deepEqual(api.state.saved_config, examples.read.config);
    reload(examples.unsaved);
    api.startCapture(record);
    answer({ok:true, waiting:true});
    answer({ok:true, waiting:true});
    assert.ok(expire() >= 15000 + deadline);
    answer({ok:true, result:"captured", key:"F"});
    assert.equal(replies.pop().error, "request_timeout");
    assert.ok(replies.pop().waiting);
    assert.ok(!replies[replies.length - 1].waiting);
    reload(examples.unsaved);
    api.startCapture(record);
    assert.equal(sent[sent.length - 1].op, "capture_start");
    close();
    assert.equal(queue.size, 0);
    assert.equal(replies.pop().error, "disconnected");
    console.log("ok service deadlines, late replies, capture grace, read recovery and timer cleanup");
}

function checkKeys() {
    const allowed = examples.description.keys.filter(k => k.capturable).map(k => k.name);
    for (const [code,name] of Object.entries({KeyZ:"Z", Digit3:"3", ControlRight:"RCtrl",
        AltLeft:"LAlt", ShiftLeft:"LShift", ArrowDown:"Down", Numpad3:"Kp3", NumpadEnter:"KpEnter",
        NumpadDecimal:"KpPeriod", BracketLeft:"LeftBracket", Equal:"Equals"})) {
        assert.equal(client.physicalKey(code), name);
        assert.ok(allowed.includes(name));
    }
    for (const code of ["", "Escape", "MetaLeft", "constructor"])
        assert.ok(!allowed.includes(client.physicalKey(code)));
    console.log("ok physical modifiers, keypad and unavailable keys");
}

// Activate each scope and exercise every default through the core. Even when
// the player uses an alternative, the prompt shows the preferred binding.
function checkLayout(config, file) {
    const layers = {
        no_gun:["gameplay", "fact gun_in_hand no"],
        aiming:["gameplay", "down RMB"],
        talking:["vehicle", "down E"],
        radio:["vehicle", "down Q"],
        radio_categories:["vehicle", "down Q", "down RMB"],
        weapon_wheel:["gameplay", "down Tab"]
    };
    const commands = [], expected = [];
    const holdMs = config.settings["gestures.hold_ms"];
    let ms = 0;
    for (const [scope, bindings] of Object.entries(config.bindings)) {
        const [context, ...open] = layers[scope] || [scope];
        for (const [action, keys] of Object.entries(bindings)) {
            const where = config.layout + " " + scope + "." + action;
            const raw = /^(?:tap|hold)_(?:cross|circle|square|triangle|[lr][123]|touchpad|options)$/.test(action) ||
                /^(?:hold|left_stick|right_stick)_(?:up|down|left|right)$/.test(action);
            const airTap = action === "tap_cross" && ["helicopter", "plane"].includes(context);
            if ((raw && !airTap) || ["flight_mode","nothing"].includes(action) ||
                (action === "aim" && ["vehicle","boat","motorcycle","bicycle"].includes(context))) {
                assert.deepEqual(keys, [], where);
                continue;
            }
            assert.ok(keys.length, where);
            for (const binding of keys) {
                const {key, on} = client.binding(binding);
                if (config.layout === "compact") assert.ok(!binding.includes("Kp"), where);
                // Reset layer, toggle and pulse state between trials.
                commands.push("blur", "focus", "fact gun_in_hand unknown", "context " + context,
                    "down F12", "up F12");
                // These layers open only once their key has been held long enough.
                const held = open.findIndex(c => c === "down Tab" || c === "down Q");
                open.forEach((c, i) => commands.push((held >= 0 && i === held + 1 ? "@" + (ms += holdMs) + " " : "") + c));
                const wait = held >= 0 && held === open.length - 1 ? "@" + (ms += holdMs) + " " : "";
                commands.push(wait + "prompt " + action + " 0", "frame");
                if (key === "WheelUp" || key === "WheelDown") {
                    commands.push(key === "WheelUp" ? "wheel 1" : "wheel -1");
                } else {
                    commands.push("down " + key);
                    if (on === "drag") commands.push("mouse 45 0");
                    const delay = on === "hold" ? "@" + (ms += holdMs) + " " : "";
                    commands.push(delay + "up " + key);
                }
                commands.push("frame", "unprompt " + action);
                expected.push({context, scope, action, preferred:client.binding(keys[0]), where:where + " " + binding});
            }
        }
    }
    const frames = Replay.parse(execFileSync(probe, ["--config", file, "--ui"], {
        input:commands.join("\n") + "\n", encoding:"utf8", maxBuffer:32 * 1024 * 1024
    }));
    assert.equal(frames.length, expected.length * 2);
    expected.forEach(({context, scope, action, preferred, where}, i) => {
        const frame = frames[2*i], [prompt] = Replay.prompts(frame);
        assert.equal(frame.context, context, where);
        assert.ok(frame.bindings.some(b => b.scope === scope && b.action === action), where);
        assert.equal(prompt.action, action, where);
        assert.ok(prompt.key, where);
        assert.equal(prompt.key.name, preferred.key, where);
        assert.equal(prompt.path[prompt.path.length-1].on, preferred.on, where);
        assert.ok(prompt.key.asset, where);
        assert.equal(frames[2*i+1].prompts[0].completions, prompt.completions + 1, where);
    });
    console.log("ok", config.layout, expected.length, "bindings and preferred prompt glyphs");
}

async function exercise(api, event, file) {
    const call = (op, ...args) => new Promise(resolve => api[op](...args, resolve));
    const edit = (config, action, slot, key) => call("rebind", config, "gameplay", action, slot, key);
    const noPrompt = () => assert.fail("unexpected overwrite prompt");
    const initial = await call("load");
    assert.equal(initial.file, "missing");
    assert.equal(initial.saved_config, null);
    assert.deepEqual(api.description, examples.description);
    const config = initial.config;
    assert.deepEqual(config, examples.read.config);
    for (const c of api.description.contexts.concat(api.description.layers))
        assert.deepEqual(c.actions.map(a => a.id), Object.keys(config.bindings[c.id]));
    assert.ok((await call("save", noPrompt)).ok);
    assert.deepEqual((await call("load")).saved_config, config);
    console.log("ok missing file, full schema, all binding contexts and first save");

    const method = api.description.settings.find(s => s.id === "aim.backend");
    assert.equal(method.type, "choice");
    assert.deepEqual(method.choices, ["auto", "stick", "native"]);
    assert.equal(config.settings[method.id], "auto");
    const aim = client.copy(config);
    for (const field of ["native_aim.smoothing_ms", "native_aim.acceleration"]) assert.equal(aim.settings[field], 0);
    Object.assign(aim.settings, {"aim.backend":"native", "native_aim.smoothing_ms":12.5, "native_aim.acceleration":.8});
    assert.ok((await call("validate", aim)).valid);
    assert.deepEqual((await edit(aim, "interact", 0, "R")).config.settings, aim.settings);
    assert.deepEqual((await call("setLayout", aim, "compact")).config.settings, aim.settings);
    for (const [id, value] of [["aim.backend","unknown"], ["native_aim.smoothing_ms",101], ["native_aim.acceleration",2.01]]) {
        const bad = client.copy(aim);
        bad.settings[id] = value;
        const result = await call("validate", bad);
        assert.ok(!result.valid && result.issues.some(i => i.setting === id));
    }
    aim.settings["aim.backend"] = false;
    assert.equal((await call("validate", aim)).error, "bad_request");
    console.log("ok aim choice, native defaults, validation and draft preservation");

    const compact = await call("setLayout", config, "compact");
    assert.ok(compact.ok);
    assert.deepEqual(compact.config, examples.compact.config);
    assert.deepEqual(compact.issues, []);
    assert.equal(compact.config.layout, "compact");
    assert.equal(config.layout, "standard");
    assert.equal(api.state.config.layout, "standard");
    const standard = await call("setLayout", compact.config, "standard");
    assert.deepEqual(standard.config, config);
    const custom = (await call("rebind", config, "helicopter", "pitch_up", 0, "O")).config;
    const keep = await call("setLayout", custom, "compact");
    assert.deepEqual(keep.config.bindings.helicopter.pitch_up, ["O", "Kp5"]);
    assert.deepEqual(keep.config.bindings.helicopter.pitch_down, ["W"]);
    assert.deepEqual(keep.config.bindings.helicopter.roll_left, ["A"]);
    assert.deepEqual(keep.config.bindings.helicopter.roll_right, ["D"]);
    assert.deepEqual(keep.config.bindings.motorcycle.lean_forward, ["LShift"]);
    assert.deepEqual(keep.config.bindings.motorcycle.lean_back, ["LCtrl"]);
    assert.deepEqual((await call("setLayout", keep.config, "standard")).config, custom);
    assert.ok(!(await call("setLayout", config, "unknown")).ok);
    console.log("ok layout defaults, round trip and custom binding preservation");

    const oneRollKey = (await call("rebind", config, "helicopter", "roll_left", 1, null)).config;
    const padOnly = (await call("rebind", oneRollKey, "helicopter", "roll_left", 0, "Kp1")).config;
    const warned = await call("setLayout", padOnly, "compact");
    assert.deepEqual(warned.config.bindings.helicopter.roll_left, ["Kp1"]);
    assert.deepEqual(padOnly, at("set_layout", 0).request.config);
    assert.deepEqual(warned.issues, at("set_layout", 1).reply.issues);
    assert.ok(warned.issues.some(i => i.code === "needs_numpad" && i.action === "roll_left"));
    assert.deepEqual((await call("validate", warned.config)).issues, warned.issues);

    for (const fixture of ["rebind_hold", "rebind_combination", "rebind_bad_trigger", "reset"]) {
        const q = at(fixture, 0).request, expected = at(fixture, 1).reply;
        const actual = q.op === "reset" ? await call("reset", q.config, q.context, q.action) :
            await call("rebind", q.config, q.context, q.action, q.slot, q.key, q.on, q.with);
        assert.deepEqual(actual, {...expected, id:actual.id}, fixture);
    }
    const pinned = (await call("rebind",config,"helicopter","pitch_up",0,"K")).config;
    const roundTrip = (await call("setLayout", (await call("setLayout",pinned,"compact")).config,"standard")).config;
    assert.deepEqual(roundTrip,pinned);
    assert.deepEqual(pinned.own.helicopter, ["pitch_up"]);
    const combo = (await call("rebind", pinned, "radio", "radio_power", 0, "R", "hold", "LCtrl")).config;
    assert.deepEqual(combo.bindings.radio.radio_power, ["LCtrl+R:hold", "Space"]);
    assert.deepEqual((await call("reset", combo, "radio", null)).config, pinned);
    assert.deepEqual((await call("reset", combo, null, null)).config, config);
    assert.deepEqual(client.binding("LCtrl+R:hold"), {key:"R", on:"hold", with:"LCtrl"});
    console.log("ok trigger, combination, explicit override, page and action resets");

    const invalid = examples.invalid.config;
    const validation = await call("validate", invalid);
    assert.equal(validation.valid, false);
    assert.deepEqual(validation.issues, examples.invalid.issues);
    assert.equal((await call("apply", invalid)).error, "invalid");
    const preserved = await edit(invalid, "interact", 0, "R");
    assert.deepEqual(preserved.config.settings, invalid.settings);
    assert.ok(preserved.issues.some(i => i.severity === "error"));
    const fractional = client.copy(config);
    fractional.settings["device.cooldown_ms"] = 0.5;
    assert.equal((await edit(fractional, "interact", 0, "R")).error, "invalid");
    fractional.settings["device.cooldown_ms"] = null;
    assert.equal((await call("validate", fractional)).error, "bad_request");
    assert.equal(api.state.applied_revision, 0);
    console.log("ok service validation, malformed values and incomplete drafts");

    const second = (await edit(config, "melee", 1, "G")).config;
    const appended = (await edit(second, "melee", 2, "J")).config;
    assert.deepEqual(appended.bindings.gameplay.melee, ["Mouse4","G","J"]);
    assert.deepEqual((await edit(appended, "melee", 0, "J")).config.bindings.gameplay.melee, ["J","G"]);
    assert.deepEqual((await edit(appended, "melee", 1, null)).config.bindings.gameplay.melee, ["Mouse4","J"]);
    assert.deepEqual(config.bindings.gameplay.melee, ["Mouse4"]);
    const single = (await edit(config, "pause", 1, null)).config;
    assert.equal((await edit(single, "pause", 0, null)).issues[0].code, "essential_unbound");
    const conflict = await edit(config, "interact", 0, "R");
    assert.deepEqual(conflict.issues, examples.conflict.issues);
    assert.deepEqual(conflict.config, examples.conflict.config);
    assert.deepEqual(api.state.config, config);
    console.log("ok rebind is pure, required keys are protected and conflicts list both actions");

    const applying = call("apply", conflict.config);
    conflict.config.bindings.gameplay.interact.length = 0;
    assert.equal((await applying).applied_revision, 1);
    assert.deepEqual(api.state.config, examples.conflict.config);
    assert.deepEqual(api.state.saved_config, config);
    assert.ok((await call("save", noPrompt)).ok);
    assert.equal(api.state.saved_revision, 1);
    assert.deepEqual((await call("load")).saved_config, examples.conflict.config);
    // Another writer applies through the same probe without updating our view.
    event(JSON.stringify({api:2, id:9999, op:"apply", revision:1, config}));
    assert.equal((await call("save", noPrompt)).error, "stale");
    assert.equal((await call("apply", config)).error, "stale");
    assert.equal((await call("startCapture")).error, "stale");
    assert.equal((await call("load")).applied_revision, 2);
    assert.deepEqual(api.state.saved_config, examples.conflict.config);
    assert.deepEqual(api.state.config, config);
    console.log("ok immutable submission, apply, save, stale revisions and reload");

    fs.writeFileSync(file, "broken file");
    let prompts = 0;
    assert.equal((await call("save", () => { ++prompts; return false; })).error, "file_invalid");
    assert.equal(fs.readFileSync(file, "utf8"), "broken file");
    assert.equal(api.state.saved_config, null);
    assert.equal((await call("load")).file, "invalid");
    assert.ok((await call("save", () => { ++prompts; return true; })).ok);
    assert.equal(prompts, 2);
    assert.deepEqual((await call("load")).saved_config, config);
    console.log("ok invalid files survive refusal and require explicit confirmation");

    const external = key => "version = 1\n[bindings.gameplay]\njump = " + key + "\n";
    fs.writeFileSync(file, external("J"));
    const refuse = await call("save", error => {
        assert.equal(error, "file_changed");
        return false;
    });
    assert.equal(refuse.error, "file_changed");
    assert.equal(fs.readFileSync(file, "utf8"), external("J"));
    assert.equal(api.state.saved_config, null);
    let attempts = 0;
    const raced = await call("save", error => {
        assert.equal(error, "file_changed");
        if (++attempts > 1) return false;
        fs.writeFileSync(file, external("K"));
        return true;
    });
    assert.equal(raced.error, "file_changed");
    assert.equal(attempts, 2);
    assert.equal(fs.readFileSync(file, "utf8"), external("K"));
    assert.ok((await call("save", error => error === "file_changed")).ok);
    assert.deepEqual((await call("load")).saved_config, config);
    console.log("ok valid external changes require a separate confirmation per edit");

    checkLayout(config, file);
    assert.ok((await call("apply", compact.config)).ok);
    assert.deepEqual(api.state.saved_config, config);
    assert.ok((await call("save", noPrompt)).ok);
    assert.deepEqual((await call("load")).saved_config, compact.config);
    checkLayout(compact.config, file);
    assert.ok((await call("apply", standard.config)).ok);
    assert.ok((await call("save", noPrompt)).ok);
    assert.deepEqual((await call("load")).saved_config, config);

    assert.ok((await call("apply", combo)).ok);
    assert.ok((await call("save", noPrompt)).ok);
    assert.deepEqual((await call("load")).saved_config, combo);
    assert.ok((await call("apply", config)).ok);

    async function start() {
        let finish;
        const result = new Promise(resolve => { finish = resolve; });
        const first = await new Promise(resolve => {
            let waiting = false;
            api.startCapture(reply => {
                if (waiting) finish(reply);
                else { waiting = true; resolve(reply); }
            });
        });
        assert.ok(first.ok && first.waiting);
        return {result:result.then(reply => {
            assert.equal(reply.id, first.id);
            assert.equal(reply.waiting, false);
            return reply;
        })};
    }
    const capture = await start();
    assert.equal((await call("startCapture")).error, "busy");
    event("down Mouse4");
    const captured = await capture.result;
    assert.equal(captured.result, "captured");
    assert.equal(captured.key, "Mouse4");
    event("up Mouse4");
    const late = await start();
    event("down Mouse5");
    // Write the cancel before the probe's key reply arrives at the client.
    const cancellation = call("cancelCapture");
    assert.equal((await late.result).key, "Mouse5");
    assert.equal((await cancellation).error, "not_capturing");
    event("up Mouse5");
    const cancelled = await start();
    assert.ok((await call("cancelCapture")).cancelled);
    assert.equal((await cancelled.result).result, "cancelled");
    assert.equal((await call("cancelCapture")).error, "not_capturing");
    const superseded = await start();
    assert.ok((await call("apply", examples.unsaved.config)).ok);
    assert.equal((await superseded.result).result, "superseded");
    for (const [command, result] of [["wait 15000","timeout"], ["controller","controller"], ["blur","unfocused"]]) {
        const pending = await start();
        event(command);
        assert.equal((await pending.result).result, result);
    }
    assert.equal((await call("startCapture")).error, "unfocused");
    event("focus");
    const retry = await start();
    event("down Esc");
    assert.equal((await retry.result).result, "cancelled");
    console.log("ok two-reply capture, busy, cancellation, apply, timeout, controller and focus");
}

async function integration() {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), "kbm-settings-"));
    const file = path.join(dir, "test.cfg");
    const child = spawn(probe, ["--settings", file], {stdio:["pipe","pipe","inherit"]});
    const lines = readline.createInterface({input:child.stdout});
    const event = line => child.stdin.write(line + "\n");
    const api = client.connect({
        listen(reply, disconnected) {
            lines.on("line", line => reply(JSON.parse(line)));
            lines.on("close", disconnected);
        },
        send(request) { event(JSON.stringify(request)); }
    });
    const exit = new Promise(resolve => child.on("close", resolve));
    let timer;
    try {
        const failure = new Promise((resolve, reject) => {
            child.on("error", reject);
            child.stdin.on("error", reject);
            timer = setTimeout(() => reject(new Error("settings probe timed out")), 15000);
        });
        await Promise.race([exercise(api, event, file), failure]);
        child.stdin.end();
        assert.equal(await Promise.race([exit, failure]), 0);
    } finally {
        clearTimeout(timer);
        if (child.exitCode === null) child.kill();
        await exit;
        fs.rmSync(dir, {recursive:true, force:true});
    }
}

checkKeys();
checkStick();
checkDispatch();
checkTimeouts();
if (probe) {
    checkExamples();
    checkPlayProfiles();
    checkLegacyProfile();
    integration().catch(error => { console.error(error); process.exitCode = 1; });
}
