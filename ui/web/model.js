// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

// Renderer-independent projection of schemas 1 and 2. Asset paths are relative to
// KeyGlyph/. No path or HTML is ever taken from a recording.
var Replay = (function (catalog) {
    "use strict";

    function glyph(key, pressed) {
        var id = key && key.glyph;
        var entry = Object.prototype.hasOwnProperty.call(catalog, id) && catalog[id];
        var state = pressed ? "pressed" : "idle";
        var result = {name: key ? key.name : "Unbound", glyph: id, state: state, asset: null};
        if (entry) {
            var stem = entry[0], width = entry[1];
            result.asset = {
                id: stem, width: width, height: 128,
                svg: state + "/svg/" + stem + ".svg",
                png: state + "/png/" + stem + ".png",
                hold: "hold/" + (width / 2) + ".svg", padding: 18
            };
        }
        return result;
    }

    function step(k, pressed) {
        return {key:glyph(k, pressed), on:k.on || "press", keep:k.keep === true,
            with:k.with ? glyph(k.with, pressed) : null};
    }

    function prompt(p, version) {
        var pressed = p.state === "holding" || p.state === "completed", path;
        if (version === 2) {
            path = p.path.map(function (k, i) {
                return step(k, pressed && (k.keep || i === p.path.length - 1));
            });
        } else {
            var k = p.key === undefined ? p.keys[0] : p.key;
            path = k ? [{key:glyph(k, pressed), on:"press", keep:false, with:null}] : [];
        }
        return {
            action:p.action, label:p.label, state:p.state, path:path,
            key:path.length ? path[path.length - 1].key : null,
            hold_ms:p.hold_ms, progress:p.progress, completions:p.completions
        };
    }

    function prompts(frame, origin) {
        if (!frame.focused || frame.device !== "keyboard_mouse") return [];
        return frame.prompts.filter(function (p) { return p.visible; }).map(function (p) {
            var result = prompt(p, frame.schema);
            // Recordings retain the path resolved by the core. Simulation
            // supplies state certainty separately from the UiState schema.
            if (origin !== undefined && (origin !== "observed" || !result.key)) {
                result.path = [];
                result.key = null;
                result.controller = true;
            }
            return result;
        });
    }

    // These pairs share a physical binding intentionally. Keep in sync with
    // companions in src/config.cpp. A third, unrelated action still conflicts.
    var companions = new Set([
        "quick_throw/reply_positive", "answer_phone/pad_up", "drop_weapon/pad_down",
        "pad_left/radio_menu", "indicator_left/pad_left", "pad_right/quick_use", "indicator_right/pad_right"
    ]);

    // Only bindings in the same scope and with the same modifier can conflict.
    function conflicts(bindings) {
        var users = Object.create(null);
        bindings.forEach(function (b) {
            b.keys.forEach(function (k) {
                var name = (k.with ? k.with.name + "+" : "") + k.name;
                var id = JSON.stringify([b.scope, name]);
                var group = users[id] || (users[id] = {key:name, entries:[]});
                group.entries.push({binding:b, on:k.on || "press"});
            });
        });
        var result = [];
        Object.keys(users).forEach(function (id) {
            var group = users[id], labels = [];
            group.entries.forEach(function (e) {
                var clashes = group.entries.some(function (other) {
                    var pair = [e.on, other.on].sort().join("/");
                    var actions = [e.binding.action, other.binding.action].sort().join("/");
                    if (companions.has(actions)) return false;
                    return other.binding !== e.binding && pair !== "hold/short" && pair !== "click/drag";
                });
                if (clashes && labels.indexOf(e.binding.label) < 0) labels.push(e.binding.label);
            });
            if (labels.length) result.push({key:group.key, labels:labels});
        });
        return result;
    }

    function cursor(frame) {
        var c = frame.cursor;
        if (!frame.focused || frame.device !== "keyboard_mouse" || !c.visible) return null;
        return {x: c.x / c.viewport_width, y: c.y / c.viewport_height};
    }

    function number(n) { return typeof n === "number" && isFinite(n); }
    function integer(n, low, high) { return number(n) && Math.floor(n) === n && n >= low && n <= high; }
    function count(n) { return integer(n, 0, 4294967295); }
    function text(s) { return typeof s === "string" && s.length > 0 && s.length <= 256; }
    function key(k) { return k && text(k.name) && text(k.glyph); }
    function gesture(k) {
        return key(k) && ["press","hold","short","toggle","click","drag"].indexOf(k.on) >= 0 &&
            (k.with === null || key(k.with));
    }
    function action(a) { return a && text(a.action) && text(a.label); }
    function list(a, valid) {
        return Array.isArray(a.keys) && a.keys.length <= 4 && a.keys.every(valid);
    }
    function validBinding(b, v2) {
        return action(b) && typeof b.held === "boolean" && list(b, v2 ? gesture : key) &&
            (!v2 || (text(b.scope) && typeof b.toggled === "boolean" && typeof b.usable === "boolean"));
    }
    function unit(n) { return number(n) && n >= 0 && n <= 1; }
    function live(f) {
        var p = f.pressure, m = f.move;
        return Array.isArray(f.layers) && f.layers.every(text) &&
            p && typeof p.open === "boolean" && typeof p.split === "boolean" && unit(p.left) && unit(p.right) &&
            m && number(m.x) && number(m.y) && m.x*m.x + m.y*m.y <= 1.00001 &&
            number(f.steer) && Math.abs(f.steer) <= 1;
    }
    function validPrompt(p, v2) {
        if (!action(p)) return false;
        if (v2) {
            if (!Array.isArray(p.path) || !p.path.every(function (s) {
                return gesture(s) && typeof s.keep === "boolean";
            })) return false;
        } else if (!list(p, key)) return false;
        return (p.key === undefined || p.key === null || key(p.key)) && typeof p.visible === "boolean" &&
            ["idle", "holding", "disabled", "completed"].indexOf(p.state) >= 0 &&
            number(p.hold_ms) && p.hold_ms >= 0 && number(p.progress) &&
            p.progress >= 0 && p.progress <= 1 && count(p.completions);
    }
    function validRadial(r) {
        return r && typeof r.open === "boolean" && integer(r.slots, r.open ? 2 : 0, 16) &&
            number(r.x) && number(r.y) && Math.abs(r.x) <= 1 && Math.abs(r.y) <= 1 &&
            integer(r.selected, -1, r.slots - 1) && count(r.confirmed) &&
            (r.confirmed_slot === undefined || integer(r.confirmed_slot, -1, 15));
    }

    // Early schema 1 recordings predate radial menus and rebinding.
    function parse(jsonl) {
        var frames = [], last = 0;
        jsonl.split("\n").forEach(function (line, i) {
            if (!line.trim()) return;
            function fail(message) { throw new Error("Line " + (i + 1) + " · " + message); }
            var f;
            try { f = JSON.parse(line); } catch (e) { fail("Invalid JSON"); }
            if (!f || (f.schema !== 1 && f.schema !== 2)) fail("Expected UI schema 1 or 2");
            var v2 = f.schema === 2;
            if (v2 && !live(f)) fail("Invalid layers, pressure or axes");
            if (!integer(f.time_us, last, 9007199254740991)) fail("Invalid or decreasing time_us");
            if (!text(f.context) || typeof f.focused !== "boolean" ||
                ["keyboard_mouse", "controller"].indexOf(f.device) < 0) fail("Invalid context or device");
            var c = f.cursor;
            if (!c || typeof c.visible !== "boolean" || !number(c.x) || !number(c.y) ||
                !number(c.viewport_width) || !number(c.viewport_height) ||
                c.viewport_width < 1 || c.viewport_height < 1 || c.x < 0 || c.y < 0 ||
                c.x > c.viewport_width || c.y > c.viewport_height) fail("Invalid cursor");
            if (f.radial === undefined) f.radial = {open:false, slots:0, selected:-1, confirmed:0, x:0, y:0};
            if (!validRadial(f.radial)) fail("Invalid radial menu");
            if (!Array.isArray(f.bindings) || !f.bindings.every(function (b) { return validBinding(b, v2); })) fail("Invalid bindings");
            if (!Array.isArray(f.prompts) || f.prompts.length > 8 || !f.prompts.every(function (p) { return validPrompt(p, v2); }))
                fail("Invalid prompts");
            frames.push(f);
            last = f.time_us;
        });
        if (!frames.length) throw new Error("The recording contains no frames.");
        return frames;
    }

    // Index changes once. Seeking backwards and skipping display frames must
    // produce the same feedback as stepping through the recording in order.
    function index(frames) {
        var chapters = [], events = [], previous, latest;
        var totals = Object.create(null);
        frames.forEach(function (frame, i) {
            var r = frame.radial;
            // A new session can start at a nonzero count. Drop old feedback
            // and baselines, including actions absent from this frame.
            var reset = previous && (frame.revision < previous.revision ||
                r.confirmed < previous.radial.confirmed || frame.prompts.some(function (p) {
                    return p.completions < totals[p.action];
                }));
            if (reset) totals = Object.create(null);
            var changed = !previous || reset || frame.context !== previous.context ||
                frame.device !== previous.device || frame.focused !== previous.focused;
            if (changed || JSON.stringify(frame.layers) !== JSON.stringify(previous.layers) || (r.open && !previous.radial.open)) chapters.push(i);
            if (changed) latest = null;

            if (previous && !reset && r.confirmed > previous.radial.confirmed) {
                var slot = r.confirmed_slot === undefined ? r.selected : r.confirmed_slot;
                latest = {time: frame.time_us, label: slot < 0 ? "Confirmed" : "Slot " + slot + " confirmed"};
            }
            frame.prompts.forEach(function (p) {
                var before = totals[p.action];
                if (before !== undefined && p.completions > before && p.visible)
                    latest = {time: frame.time_us, label: p.label + " complete"};
                totals[p.action] = p.completions;
            });
            if (latest && frame.time_us - latest.time < 600000) events[i] = latest.label;
            previous = frame;
        });
        return {chapters: chapters, events: events};
    }

    // Last frame at or before t. Equal timestamps remain individually step-able.
    function at(frames, t) {
        var low = 0, high = frames.length;
        while (low + 1 < high) {
            var mid = Math.floor((low + high) / 2);
            if (frames[mid].time_us <= t) low = mid;
            else high = mid;
        }
        return low;
    }

    return {glyph:glyph, step:step, prompts:prompts, cursor:cursor, conflicts:conflicts, parse:parse, index:index, at:at};
}(typeof module !== "undefined" ? require("./catalog.js") : KeyGlyphCatalog));

if (typeof module !== "undefined") module.exports = Replay;
