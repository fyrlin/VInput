// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

"use strict";
const assert = require("assert").strict;
const fs = require("fs");
const path = require("path");
const {execFileSync} = require("child_process");
const {probe} = require("./inputs.js")(false);
const Replay = require("../../ui/web/model.js");
const sample = require("../../ui/web/demo.js");
const map = require("../../ui/keyglyph-map.json");
const manifest = require("../../assets/KeyGlyph/manifest.json");
const catalog = require("../../ui/web/catalog.js");

function test(name, fn) {
    fn();
    console.log("ok", name);
}
const jsonl = frames => frames.map(f => JSON.stringify(f)).join("\n");
const frame = sample[25];
const parsed = Replay.parse(jsonl(sample));

test("all offline entries match the pack, including wide keys and mouse rings", () => {
    assert.equal(map.asset_version, manifest.version);
    assert.deepEqual(Object.keys(catalog).sort(), Object.keys(map.glyphs).sort());
    for (const [glyph, id] of Object.entries(map.glyphs)) {
        const {width, height, hold, png, svg} = manifest.icons[id];
        for (const state of manifest.states) {
            assert.deepEqual(Replay.glyph({name:"test", glyph}, state === "pressed").asset, {
                id, width, height, hold, padding:manifest.hold_padding_px,
                svg:state + "/" + svg, png:state + "/" + png
            });
        }
    }
});

test("keypad caps have distinct legends, both image formats and a matching hold outline", () => {
    const pack = path.join(__dirname, "../../assets/KeyGlyph");
    const seen = new Set();
    for (let n = 4; n <= 9; ++n) {
        for (const pressed of [false, true]) {
            const {asset} = Replay.glyph({name:"Kp" + n, glyph:"kp" + n}, pressed);
            assert.notEqual(asset.id, map.glyphs[n]);
            assert.equal(manifest.icons[asset.id].label, "Num " + n);
            const svg = fs.readFileSync(path.join(pack, asset.svg), "utf8");
            assert.ok(svg.includes('width="192" height="128" viewBox="0 0 96 64"'));
            const png = fs.readFileSync(path.join(pack, asset.png));
            assert.equal(png.readUInt32BE(16), asset.width);
            assert.equal(png.readUInt32BE(20), asset.height);
            seen.add(png.toString("base64"));
            const ring = fs.readFileSync(path.join(pack, asset.hold), "utf8");
            assert.ok(ring.includes('viewBox="-9 -9 114 82"'));
            assert.ok(ring.includes('pathLength="100"'));
        }
    }
    assert.equal(seen.size, 12);
});

test("unknown, unmapped, unbound and inherited identifiers cannot generate paths", () => {
    for (const glyph of map.unmapped.concat(["constructor","__proto__","../foo","toString"])) {
        const k = Replay.glyph({name:"Text", glyph}, false);
        assert.equal(k.asset, null);
        assert.equal(k.name, "Text");
    }
    assert.equal(Replay.glyph(null, false).name, "Unbound");
});

test("projection respects the first key, visibility, focus and supplied progress", () => {
    const [hold, tap] = Replay.prompts(frame);
    assert.equal(hold.progress, 0.5);
    assert.equal(hold.hold_ms, 1500);
    assert.equal(hold.key.asset.svg, "pressed/svg/E.svg");
    assert.equal(tap.key.asset.svg, "idle/svg/F.svg");
    const alt = {...frame.prompts[1], keys:[...frame.prompts[1].keys, ...frame.prompts[0].keys]};
    assert.equal(Replay.prompts({...frame, prompts:[alt]})[0].key.name, "F");
    assert.deepEqual(Replay.prompts({...frame, device:"controller"}), []);
    assert.deepEqual(Replay.prompts({...frame, focused:false}), []);
    assert.equal(Replay.prompts(parsed[200])[1].state, "disabled");
    assert.equal(Replay.prompts(parsed[200])[0].key.asset, null);
});

test("a resolved hold key wins over binding order, including an explicit null", () => {
    const wheel = {name:"WheelUp", glyph:"wheelup"}, e = {name:"E", glyph:"e"};
    const show = key => Replay.prompts(Replay.parse(jsonl([{
        ...frame, prompts:[{...frame.prompts[0], keys:[wheel,e], key}]
    }]))[0])[0];
    assert.equal(show(e).key.name, "E");
    assert.equal(show(e).key.asset.svg, "pressed/svg/E.svg");
    assert.equal(show(null).key, null);
    assert.equal(show(undefined).key.name, "WheelUp"); // older recording
    for (const bad of [false, "E", {}, {name:"E", glyph:3}]) assert.throws(() => show(bad), /Invalid prompts/);
});

test("time search, stepping and event feedback survive seeks and skipped frames", () => {
    const marks = Replay.index(parsed);
    assert.deepEqual(marks.chapters, [0,60,120,150,200]);
    assert.equal(Replay.at(parsed, 1299999), 25);
    assert.equal(Replay.at([frame,frame], frame.time_us), 1);
    assert.equal(marks.events[44], "Interact complete");
    assert.equal(marks.events[52], undefined);
    assert.equal(marks.events[110], "Slot 3 confirmed");
    assert.equal(marks.events[120], undefined);
    const tap = {...frame.prompts[1], completions:1, state:"idle"};
    assert.equal(Replay.index([frame,{...frame, prompts:[tap]}]).events[1], "Enter vehicle complete");
});

test("counter resets and session restarts cancel feedback and forget old baselines", () => {
    function record(revision, total, confirmed, present = true) {
        return {...frame, revision, time_us:frame.time_us,
            prompts:present ? [{...frame.prompts[0], completions:total}] : [],
            radial:{...frame.radial, confirmed, confirmed_slot:2}};
    }
    function events(...records) { return Replay.index(Replay.parse(jsonl(records))).events; }
    const a = record(10,4,3);
    const prompt = events(a,record(11,5,3),record(12,0,3),record(13,1,3));
    assert.equal(prompt[1], "Interact complete");
    assert.equal(prompt[2], undefined);
    assert.equal(prompt[3], "Interact complete");
    const radial = events(a,record(11,4,4),record(12,4,0),record(13,4,1));
    assert.equal(radial[1], "Slot 2 confirmed");
    assert.equal(radial[2], undefined);
    assert.equal(radial[3], "Slot 2 confirmed");
    const restarted = events(a,record(11,5,3),record(1,0,7,false),record(2,8,7),record(3,9,7));
    assert.equal(restarted[2], undefined);
    assert.equal(restarted[3], undefined);
    assert.equal(restarted[4], "Interact complete");
});

test("reopened radial preserves last confirmation across different slot counts", () => {
    const radial = {...frame.radial, open:true, slots:2, selected:-1, confirmed:1, confirmed_slot:7};
    const reopened = {...frame, radial};
    const records = Replay.parse(jsonl([frame, reopened]));
    assert.equal(Replay.index(records).events[1], "Slot 7 confirmed");
    assert.equal(records[1].radial.selected, -1);
    const old = Replay.parse(jsonl([{...frame, radial:undefined, capture:undefined}]));
    assert.equal(old[0].radial.open, false);
});

test("shared physical keys warn, shared artwork does not", () => {
    assert.deepEqual(Replay.conflicts(parsed[200].bindings),
        [{key:"Kp1", labels:["Primary action","Secondary action"]}]);
    assert.deepEqual(Replay.conflicts(["LShift","RShift"].map(name => ({keys:[{name,glyph:"shift"}]}))), []);
    assert.equal(Replay.conflicts(frame.bindings).length, 0);
});

test("cursor hot spot is in viewport units and disappears on handoff", () => {
    const mapFrame = parsed[150];
    assert.deepEqual(Replay.cursor(mapFrame), {x:0.5,y:0.5});
    assert.equal(Replay.cursor({...mapFrame, device:"controller"}), null);
    assert.equal(Replay.cursor(frame), null);
});

test("malformed input fails with a line number and additive fields are accepted", () => {
    assert.throws(() => Replay.parse("   "), /no frames/);
    assert.throws(() => Replay.parse("\n{"), /Line 2/);
    for (const bad of [{schema:2}, {time_us:0}, {bindings:[{}]}, {prompts:[null]},
        {cursor:{...frame.cursor, viewport_height:0}}, {radial:{...frame.radial, slots:17}}]) {
        assert.throws(() => Replay.parse(jsonl([frame, {...frame,...bad}])), /Line 2/);
    }
    assert.equal(Replay.parse("\r\n" + jsonl([{...frame, extra:true}]))[0].extra, true);
});

test("schema 2 paths carry gestures, combinations and keep instructions", () => {
    const path = [
        {name:"Q", glyph:"q", on:"toggle", with:null, keep:false},
        {name:"RMB", glyph:"rmb", on:"press", with:null, keep:true},
        {name:"E", glyph:"e", on:"hold", with:{name:"LCtrl", glyph:"ctrl"}, keep:false}
    ];
    const p = {...frame.prompts[0], key:null, keys:undefined, path};
    const v2 = {...frame, schema:2, layers:["radio"], bindings:[], prompts:[p],
        pressure:{open:true, split:true, left:0.25, right:0.9}, move:{x:0.3,y:-0.2}, steer:-0.35};
    const [result] = Replay.prompts(Replay.parse(jsonl([v2]))[0]);
    assert.deepEqual(result.path.map(step => step.key.name), ["Q","RMB","E"]);
    assert.equal(result.path[1].keep, true);
    assert.equal(result.path[2].with.name, "LCtrl");
    assert.equal(result.path[2].on, "hold");
    assert.equal(result.key.name, "E");
    const noKey = {...p, path:[], key:{name:"Q",glyph:"q"}};
    assert.equal(Replay.prompts({...v2, prompts:[noKey]})[0].key, null);
    for (const bad of [{layers:[null]}, {pressure:{...v2.pressure, left:2}}, {steer:-2},
        {move:{x:4,y:0}}, {prompts:[{...p,path:null}]}, {prompts:[{...p,path:[{...path[0],with:1}]}]},
        {prompts:[{...p,path:[{...path[0],keep:"no"}]}]}])
        assert.throws(() => Replay.parse(jsonl([{...v2, ...bad}])), /Line 1/);
    const bind = (scope, on) => ({scope, label:on, keys:[{...path[0],on}]});
    assert.deepEqual(Replay.conflicts([bind("map","drag"),bind("map","click"),bind("radio","press")]), []);
    assert.deepEqual(Replay.conflicts([bind("map","short"),bind("map","hold")]), []);
    assert.equal(Replay.conflicts([bind("map","press"),bind("map","hold")]).length, 1);
});

test("arrow companions allow the intended pair and still detect other collisions", () => {
    for (const [direction, extra] of [["up","answer_phone"], ["down","drop_weapon"], ["left","radio_menu"],
            ["left","indicator_left"], ["right","quick_use"], ["right","indicator_right"]]) {
        const bind = action => ({action, scope:"gameplay", label:action, keys:[{name:direction, on:"press"}]});
        const pair = [bind("pad_" + direction), bind(extra)];
        assert.deepEqual(Replay.conflicts(pair), []);
        assert.deepEqual(Replay.conflicts([...pair, bind("fire")])[0].labels, [pair[0].action, extra, "fire"]);
    }
});

if (probe) {
    const read = name => fs.readFileSync(path.join(__dirname, "../../fixtures", name + ".replay"));
    function run(input) {
        return Replay.parse(execFileSync(probe, ["--ui","--fps","60"], {input, encoding:"utf8", maxBuffer:16 << 20}));
    }
    test("live pressure, precise steering and nested radio steps", () => {
        function capture(input) {
            return Replay.parse(execFileSync(probe, ["--ui"], {input, encoding:"utf8", maxBuffer:16 << 20}));
        }
        const [car, radio, nested, level, split] = capture([
            "context vehicle","down D","down Grave","prompt category_up 0","frame",
            "down Q","@400 frame","down RMB","frame","up RMB","up Q","down LAlt","mouse 0 250","frame",
            "up LAlt","context minigame","fact split_triggers yes","down LAlt","mouse 90 -130","frame",""
        ].join("\n"));
        assert.equal(car.schema, 2);
        assert.ok(car.steer > 0 && car.steer < 1);
        assert.deepEqual(Replay.prompts(car)[0].path.map(s => s.key.name), ["Q","RMB","WheelUp"]);
        assert.deepEqual(radio.layers, ["radio"]);
        assert.ok(radio.bindings.some(b => b.held && !b.toggled && b.action === "radio_menu"));
        assert.ok(radio.bindings.some(b => !b.usable && b.action === "fire"));
        assert.deepEqual(Replay.prompts(nested)[0].path.map(s => s.key.name), ["WheelUp"]);
        assert.ok(level.pressure.open && !level.pressure.split && level.pressure.left < 1);
        assert.ok(split.pressure.split && split.pressure.left !== split.pressure.right);
    });
    test("real session and vehicle JSONL from the C++ core", () => {
        const session = run(read("session")), vehicles = run(read("vehicles"));
        assert(session.some(f => f.context === "map" && Replay.cursor(f)));
        assert(session.some(f => f.device === "controller" && !Replay.prompts(f).length));
        assert(session.some(f => Replay.prompts(f).some(p => p.progress > 0 && p.progress < 1)));
        assert(Replay.index(vehicles).events.includes("Slot 2 confirmed"));
        assert(vehicles.some(f => ["aircraft","helicopter","plane"].includes(f.context)));
        assert(session.concat(vehicles).every(f => !Replay.conflicts(f.bindings).length));
    });
}
