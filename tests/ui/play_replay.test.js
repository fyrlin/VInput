// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Feed complete or delayed reports to the real play page, without a browser or server.
"use strict";
const assert = require("assert").strict;
const fs = require("fs");
const vm = require("vm");

function element() {
    return {
        textContent: "", hidden: true, dataset: {}, classList: {toggle() {}, remove() {}},
        setAttribute() {}, replaceChildren() { this.textContent = ""; },
        appendChild(child) { this.textContent += child.textContent; }
    };
}

async function replay() {
    const elements = new Map();
    function get(id) {
        if (!elements.has(id)) elements.set(id, element());
        return elements.get(id);
    }
    const text = id => get(id).textContent;
    let deliver;
    const reader = {read: () => new Promise(resolve => { deliver = resolve; })};
    const scripts = ["context-status", "play"].map(name => fs.readFileSync(require.resolve("../../ui/web/" + name + ".js"), "utf8"));
    vm.runInNewContext(scripts.join("\n"), {
        document: {body: element(), createElement: element, getElementById: get},
        KeysPage: {connect() {}, reset() {}, enable() {}, inUse() {}, rejected() {}, held() {}, closed() {}, saved() {}, playing() {}, locked() {}},  // tested in a browser
        location: {hash: ""}, sessionStorage: {getItem: () => "test"},
        URLSearchParams, AbortController, TextDecoder, performance, clearTimeout,
        setInterval() {}, clearInterval() {},
        fetch: async () => ({ok: true, body: {getReader: () => reader}})
    });
    await new Promise(setImmediate);
    async function send(...events) {
        const value = events.map(e => JSON.stringify({diag: 1, ...e}) + "\n").join("");
        assert.equal(typeof deliver, "function", "page did not open the stream");
        const resolve = deliver;
        deliver = null;
        resolve({value: Buffer.from(value)});
        await new Promise(setImmediate);
        assert.equal(typeof deliver, "function", "page stopped reading the stream");
    }

    const neutral = {context: "vehicle", minigame: "", left: [128, 128], right: [128, 128], buttons: [], r2: 0, l2: 0};
    const held = {...neutral, buttons: ["R2"], r2: 255};
    const brake = {...neutral, buttons: ["L2"], l2: 255};
    const pad = (time, state) => ({type: "pad", time_us: time, confirmed: true, confirmed_time_us: time, ...state});
    const live = (time, state) => ({...pad(time, state), type: "pad_live", keys: [], actions: [], layers: [], turned: [0, 0], dropped: 0});
    const waiting = () => {
        assert.equal(text("frameState"), "Waiting for a frame");
        assert.equal(text("connection"), "Waiting for updates");
        for (const id of ["r2value", "l2value", "left", "right", "buttons"]) assert.equal(text(id), "—", id);
    };
    await send({type: "pad_hello", time_us: 1000000, seconds: 600, mode: "play", user: 1, version: "1", system: "simulated"},
               {type: "pad_added", time_us: 1000000, ok: true}, {type: "pad_context", time_us: 1040000, context: "vehicle"});

    // One or more live samples are dropped. A changed reliable report ends the
    // displayed frame, but cannot supply a new one. Check both R2 directions.
    let t = 1344000;
    for (const [before, after] of [
        [neutral, held], [held, neutral], [held, {...held, r2: 80}], [brake, {...brake, l2: 80}],
        [neutral, {...neutral, buttons: ["Cross"]}], [neutral, {...neutral, left: [0, 128]}],
        [neutral, {...neutral, right: [128, 255]}], [neutral, {...neutral, context: "gameplay"}]
    ]) {
        await send(live(t, before), pad(t, before));
        assert.equal(text("r2value"), String(before.r2));
        await send(pad(t + 56000, after));
        waiting();
        await send(live(t + 48000, before), live(t + 56000, before));
        waiting();
        t += 168000;
    }

    // The guard can end a report without increasing the failed write count.
    await send(live(t, neutral), {...pad(t + 8000, neutral), confirmed: false, confirmed_time_us: t});
    assert.match(text("frameState"), /Last confirmed/);
    assert.equal(text("r2value"), "0");
    assert.equal(text("connection"), "Not confirmed");
    assert.equal(get("reportWarning").hidden, false);
    assert.match(text("reportWarning"), /R2.*F10/);
    await send({type: "pad_status", time_us: t + 8000, confirmed: false, failed: 0, sent: 100,
                longest_gap_us: 8000, longest_call_us: 0}, live(t + 8000, neutral));
    assert.equal(text("connection"), "Not confirmed");
    await send(pad(t + 16000, held));
    waiting();
    await send(live(t + 56000, held));
    assert.equal(text("r2value"), "255");
    await send({type: "pad_removed", time_us: t + 64000, ok: false, text: "busy"},
               {type: "pad_end", time_us: t + 64000, reason: "signal"});
    assert.equal(text("r2value"), "—");
    assert.match(text("warning"), /Removal failed/);
    console.log("ok delayed, dropped and rejected controller reports, recovery and failed removal");

    await send({type: "pad_hello", time_us: 0, seconds: 600, mode: "play", user: 1, version: "1", system: "simulated"});
    assert.equal(get("automatic").hidden, true);
    const auto = {context_from: "simulated", context_assumed: false, no_context: "none"};
    for (const [reason, words] of Object.entries({
        no_facts: /recent/, incomplete: /missing/, dead: /respawn/,
        not_in_control: /control/, settling: /settle/, changing_seat: /vehicle/
    })) {
        await send({type: "pad_context", time_us: ++t, ...auto, no_context: reason, context: null});
        assert.equal(text("context"), "Waiting for the game");
        assert.match(text("contextReason"), words);
        assert.equal(get("automatic").hidden, false);
        assert.equal(get("contextAssumptions").hidden, true);
    }
    const shown = () => ["automatic", "menu", "gameplay", "vehicle", "minigame", "byHand"].filter(id => !get(id).hidden);
    await send({type: "pad_context", time_us: ++t, ...auto, by_hand: false, context: "gameplay", context_assumed: true});
    assert.deepEqual(shown(), ["byHand"]);
    assert.match(text("contextAssumptions"), /F6, then F1/);
    await send(live(++t, {...neutral, ...auto, context: "gameplay", aim_status: "available", aim_in_use: "native"}));
    assert.deepEqual(shown(), ["byHand"]);  // no later message brings F4 back
    await send({viewer_hotwire: true});
    assert.deepEqual(shown(), ["byHand"]);  // nor does the viewer after a refresh
    await send({type: "pad_context", time_us: ++t, ...auto, by_hand: false, no_context: "no_facts", context: null});
    assert.match(text("contextReason"), /F6/);
    await send({type: "pad_context", time_us: ++t, ...auto, by_hand: true, context: "gameplay", context_assumed: true});
    assert.equal(shown().length, 6);
    assert.doesNotMatch(text("contextAssumptions"), /F6/);
    console.log("ok F1 to F5 are shown only after F6");
    const car = {type: "pad_context", time_us: ++t, ...auto, context: "vehicle"};
    const failed = {...neutral, ...auto, aim_status: "failed", aim_in_use: "native"};
    await send(car, live(++t, failed));
    assert.equal(text("aimRoute"), "Camera idle · Native failed");
    await send({...car, time_us: ++t, context_from: "player"}, live(t, failed));
    assert.equal(get("aimRoute").hidden, true);
    assert.equal(text("sessionSource"), "Simulated");
    console.log("ok missing context reasons, failed native route and a delayed automatic sample after manual selection");

    await send({type: "pad_move", time_us: ++t, ms: 56, reports: 7, raw: [2, -3], sent: [1, -3],
                degrees: [.022, -.066], peak: 325, after_deg: [0, 0], stick_tail_ms: 18});
    assert.equal(get("mouseMeasured").hidden, false);
    assert.equal(get("mouseTotals").hidden, true);
    assert.equal(text("moveTail"), "18 ms");
    const sample = {type: "pad_aim", raw: [2, -3], sent: [1, -3], blocked: [1, 0], other: [0, 0],
        skipped: [0, 0], to_game: [1, -3], degrees: [.022, -.066], motion_hz: 7, usb_lost: 0,
        backend: "auto", aim_status: "available", aim_in_use: "native"};
    for (const [consumed, expected] of [["unknown", /has not confirmed/], ["yes", /it used/], ["no", /did not use/]]) {
        await send({...sample, time_us: ++t, consumed});
        assert.match(text("mouseDelivery"), expected);
        assert.equal(text("aimToGame"), "1 / -3");
        assert.equal(text("sessionSource"), "Simulated");
    }
    await send({type: "pad_hello", time_us: ++t, seconds: 600, mode: "play", user: 1, version: "1", system: "simulated"});
    assert.equal(get("mouseMeasured").hidden, true);
    assert.equal(get("moveDetails").hidden, true);
    console.log("ok movement before totals, delivery states and reset between sessions");

    // A session is only finished if the game is as it was before.
    const camera = {type: "pad_camera", game: true, version: "01.002.001", version_from: "system", follow_held: true};
    const end = [{type: "pad_removed", time_us: t, ok: true}, {type: "pad_end", time_us: t, reason: "f10"}];
    for (const [hooks, finished] of [[["installed", "removed"], true], [["installed", "not_removed"], false],
                                     [["installed"], false], [["none", "removed"], true], [[], true]]) {
        await send({type: "pad_hello", time_us: t, seconds: 600, mode: "play", user: 1, version: "1", system: "simulated"});
        assert.equal(get("gameWarning").hidden, true);
        assert.equal(get("gameCamera").hidden, true);
        for (const hook of hooks) await send({...camera, time_us: t, hook});
        if (hooks.length) assert.equal(get("gameCamera").hidden, false);
        await send(...end);
        assert.equal(text("connection"), finished ? "Finished" : "Controller removed · Check the game");
        assert.equal(get("gameWarning").hidden, finished);
        assert.equal(/Close the game/.test(text("gameWarning")), !finished);
    }
    console.log("ok a session with a change left in the game is never shown as finished");
}

replay().catch(error => { console.error(error); process.exitCode = 1; });
