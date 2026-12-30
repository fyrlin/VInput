// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Local UI fixtures. Context and prompt identity are supplied by the simulation.
// The recording, live input and saved settings are never edited.
var Scenarios = (function (examples, client) {
    "use strict";

    const scenes = [
        ["foot", "On foot", "gameplay", null, "pick_up inventory interact"],
        ["armed", "Armed", "gameplay", null, "aim reload holster"],
        ["aiming", "Aiming", "gameplay", "aiming", "aim_down_sight quick_throw fire"],
        ["inventory", "Inventory", "gameplay", null, "weapon_melee weapon_sidearm weapon_gadget"],
        ["wheel", "Weapon wheel", "gameplay", "weapon_wheel", "wheel_previous_item wheel_equip wheel_next_item"],
        ["vehicle", "Car", "vehicle", null, "draw_weapon inventory radio_menu"],
        ["motorcycle", "Motorcycle", "motorcycle", null, "lean_back handbrake exit_vehicle"],
        ["boat", "Boat", "boat", null, "accelerate sharp_turn exit_vehicle"],
        ["bicycle", "Bicycle", "bicycle", null, "bicycle_bell bicycle_hop sprint"],
        ["passenger", "Passenger", "passenger", null, "change_seat emergency_stop exit_vehicle"],
        ["helicopter", "Helicopter", "helicopter", null, "throttle_up roll_left yaw_right"],
        ["plane", "Plane", "plane", null, "roll_left landing_gear flight_mode"],
        ["parachute", "Parachute", "parachute", null, "chute_deploy chute_brake_left chute_brake_right"],
        ["radio", "Radio", "vehicle", "radio", "previous_radio radio_power next_radio"],
        ["map", "Map", "map", null, "set_waypoint drag_map back"],
        ["menu", "Menu", "menu", null, "select tab_right back"],
        ["phone", "Phone", "phone", null, "select scroll_down back"]
    ].map(([id, name, context, layer, actions]) => ({id, name, context, layer, actions:actions.split(" ")}));
    // The simulated radio owns L1, R1 and Cross, even if a different
    // physical key would normally perform the underlying vehicle action.
    const radioBlocked = new Set(["draw_weapon", "inventory", "fire", "handbrake"]);
    const schema = examples.description;
    const keys = new Map(schema.keys.map(key => [key.name, key]));
    const scopes = new Map(schema.contexts.concat(schema.layers).map(scope => [scope.id, scope.actions]));

    function key(name) {
        const spec = keys.get(name);
        return spec ? {name, glyph:spec.glyph} : null;
    }
    function binding(text) {
        const spec = client.binding(text);
        return {...key(spec.key), on:spec.on, with:key(spec.with)};
    }
    function frame(scene, config, overrides) {
        const layers = scene.layer ? [scene.layer] : [];
        const bindings = [];
        const taken = new Set();
        for (const scope of [...layers, scene.context]) {
            for (const {id:action, label} of scopes.get(scope)) {
                const change = overrides.get(scope + "/" + action);
                const names = change === undefined ? config[scope][action] : change;
                const keys = names.map(binding);
                if (scope === scene.layer) {
                    for (const k of keys) if (!k.with) taken.add(k.name);
                }
                if (action === "nothing") continue;
                const behind = scope === scene.context && !!scene.layer;
                const blocked = behind && scene.layer === "radio" && radioBlocked.has(action);
                const usable = !blocked && keys.some(k => !behind || !taken.has(k.name));
                bindings.push({scope, action, label, keys, held:false, toggled:false, usable});
            }
        }
        const prompts = scene.actions.map(action => {
            const b = bindings.find(candidate => candidate.action === action);
            const first = b.usable && b.keys.find(k => b.scope !== scene.context || !taken.has(k.name));
            return {action, label:b.label, visible:true, state:"idle", key:first || null,
                path:first ? [{...first, keep:false}] : [], progress:0, completions:0, hold_ms:0};
        });
        const cursor = ["map","menu","phone","inventory"].includes(scene.id);
        const open = scene.id === "wheel";
        if (scene.id === "inventory") bindings.find(b => b.action === "inventory").held = true;
        return {schema:2, time_us:0, revision:0, device:"keyboard_mouse", focused:true,
            context:scene.context, layers, bindings, prompts, move:{x:0,y:0}, steer:0,
            pressure:{open:false, split:false, left:1, right:1},
            cursor:{visible:cursor, x:800, y:450, viewport_width:1600, viewport_height:900},
            radial:{open, slots:open ? 8 : 0, selected:open ? 2 : -1,
                x:open ? .82 : 0, y:0, confirmed:0, confirmed_slot:-1}};
    }

    // Pointer coordinates are normalized to the preview's own viewport.
    function move(f, x, y) {
        if (f.cursor.visible) {
            f.cursor.x = x * f.cursor.viewport_width;
            f.cursor.y = y * f.cursor.viewport_height;
        }
        const r = f.radial;
        if (!r.open) return;
        const dx = (x - .5) * 5, dy = (.5 - y) * 5 * 9 / 16;
        const distance = Math.hypot(dx, dy), scale = Math.max(1, distance);
        r.x = dx / scale;
        r.y = dy / scale;
        r.selected = distance < .18 ? -1 :
            (r.slots + Math.round(Math.atan2(dx, dy) * r.slots / (2 * Math.PI))) % r.slots;
    }

    let config = examples.read.config.bindings, refresh;
    const overrides = new Map();
    function synchronize(bindings) {
        if (config === bindings) return;
        config = bindings;
        overrides.clear();
        if (refresh) refresh();
    }
    function mount(pause, resume) {
        const $ = id => document.getElementById(id);
        const select = $("simulation"), action = $("testAction"), input = $("testKey");
        const trigger = $("testGesture"), modifier = $("testModifier"), origin = $("testOrigin");
        const panel = document.querySelector(".scene");
        const options = (el, spec) => el.add(new Option(spec.name, spec.id));
        scenes.forEach(s => options(select, s));
        for (const k of keys.values()) {
            input.add(new Option(k.name, k.name));
            if (k.can_hold) modifier.add(new Option(k.name, k.name));
        }
        for (const t of schema.triggers) trigger.add(new Option(t.label, t.id));
        let scene, current;
        function draw() {
            Preview.draw(current, null, origin.value);
        }
        function showBinding() {
            const b = current.bindings.find(b => b.action === action.value);
            const k = b.keys[0];
            input.value = k?.name || "";
            trigger.value = k?.on || "press";
            modifier.value = k?.with?.name || "";
            restrict();
        }
        function restrict() {
            const name = input.value;
            trigger.disabled = modifier.disabled = !name;
            for (const [i,t] of schema.triggers.entries()) {
                const pointer = ["map","menu"].includes(scene.context) && /^(LMB|RMB|MMB|Mouse[45])$/.test(name);
                trigger.options[i].disabled = (t.pointer_only && !pointer) ||
                    (!t.wheel && name.startsWith("Wheel"));
            }
            if (trigger.selectedOptions[0]?.disabled) trigger.value = "press";
            for (const option of modifier.options) option.disabled = !!name && option.value === name;
            if (modifier.value === name || !name) modifier.value = "";
        }
        function update() {
            const next = frame(scene, config, overrides);
            next.cursor = current.cursor;
            next.radial = current.radial;
            current = next;
            showBinding();
            draw();
        }
        function edit() {
            restrict();
            const b = current.bindings.find(b => b.action === action.value);
            const combo = (modifier.value ? modifier.value + "+" : "") + input.value + ":" + trigger.value;
            overrides.set(b.scope + "/" + b.action, input.value ? [combo] : []);
            update();
        }
        refresh = () => { if (scene) update(); };
        function choose() {
            pause();
            scene = scenes.find(s => s.id === select.value);
            $("testControls").hidden = !scene;
            document.querySelector(".transport").hidden = document.querySelector(".chapters").hidden = !!scene;
            panel.classList.remove("interactive");
            if (!scene) {
                panel.insertBefore($("prompts"), $("cursor"));
                return resume();
            }
            // Leave all slots and the pointer visible, including on narrow screens.
            panel.after($("prompts"));
            $("previewType").textContent = "Simulated preview · " + scene.name;
            current = frame(scene, config, overrides);
            panel.classList.toggle("interactive", current.cursor.visible || current.radial.open);
            action.replaceChildren();
            for (const prompt of current.prompts) action.add(new Option(prompt.label, prompt.action));
            showBinding();
            draw();
        }
        select.onchange = choose;
        origin.onchange = draw;
        action.onchange = showBinding;
        trigger.onchange = modifier.onchange = input.onchange = edit;
        $("testReset").onclick = () => { overrides.clear(); update(); };
        panel.addEventListener("pointermove", e => {
            if (!scene || !(current.cursor.visible || current.radial.open)) return;
            const rect = panel.getBoundingClientRect();
            const clamp = n => Math.max(0, Math.min(1, n));
            move(current, clamp((e.clientX-rect.left)/rect.width), clamp((e.clientY-rect.top)/rect.height));
            draw();
        });
        $("simulationBar").hidden = false;
        return () => { if (scene) { select.value = ""; choose(); } };
    }
    return {scenes, frame, move, mount, synchronize};
}(typeof module !== "undefined" ? require("./examples.js") : SettingsExamples,
  typeof module !== "undefined" ? require("./client.js") : SettingsClient));
if (typeof module !== "undefined") module.exports = Scenarios;
