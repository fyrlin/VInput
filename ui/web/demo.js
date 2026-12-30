// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

// Small synthetic schema 1 recording for the offline viewer. Deliberately
// includes a shared key and a text-only keypad binding in the minigame.
var sampleReplay = (function () {
    "use strict";
    function binding(id, label, name, glyph) {
        return {action:id, label:label, keys:[{name:name, glyph:glyph || name.toLowerCase()}], held:false};
    }
    var onFoot = [
        binding("move_forward", "Move forward", "W"), binding("move_left", "Move left", "A"),
        binding("move_back", "Move back", "S"), binding("move_right", "Move right", "D"),
        binding("sprint", "Sprint", "LShift", "shift"), binding("jump", "Jump", "Space"),
        binding("crouch", "Crouch", "LCtrl", "ctrl"), binding("interact", "Interact", "E"),
        binding("enter_vehicle", "Enter vehicle", "F"), binding("inventory", "Inventory", "Tab"),
        binding("aim", "Aim", "RMB"), binding("fire", "Fire", "LMB"),
        binding("reload", "Reload", "R"), binding("map", "Map", "M")
    ];
    var map = [
        binding("set_waypoint", "Set waypoint", "RMB"), binding("select", "Select", "LMB"),
        binding("zoom_in", "Zoom in", "WheelUp"), binding("zoom_out", "Zoom out", "WheelDown"),
        binding("back", "Back", "Esc")
    ];
    var mini = [
        binding("minigame_primary", "Primary action", "Kp1"),
        binding("minigame_secondary", "Secondary action", "Kp1"),
        binding("minigame_exit", "Leave", "Esc")
    ];

    function prompt(b, duration, progress, done) {
        return {action:b.action, label:b.label, keys:b.keys, visible:true, hold_ms:duration,
            progress:progress, state:progress === 1 ? "completed" : progress > 0 ? "holding" : "idle",
            completions:done};
    }

    var frames = [];
    for (var i = 0; i <= 240; i++) {
        var t = i / 20, wheel = t >= 3 && t < 5.5, pad = t >= 6 && t < 7.5;
        var context = t < 7.5 ? "gameplay" : t < 10 ? "map" : "minigame";
        var bindings = context === "gameplay" ? onFoot : context === "map" ? map : mini;
        var progress = t < 2.5 ? Math.max(0, Math.min(1, (t - 0.5) / 1.5)) : 0;
        var held = wheel ? "inventory" : progress ? "interact" : t < 0.5 ? "move_forward" : "";
        var prompts = [];
        if (t < 3 || pad) {
            prompts = [prompt(onFoot[7], 1500, progress, t >= 2 ? 1 : 0), prompt(onFoot[8], 0, 0, 0)];
            if (pad) prompts.forEach(function (p) { p.visible = false; });
        } else if (context === "map") {
            prompts = [prompt(map[0], 0, 0, 0), prompt(map[4], 0, 0, 0)];
        } else if (context === "minigame") {
            prompts = [prompt(mini[0], 0, 0, 0), prompt(mini[2], 0, 0, 0)];
            prompts[1].state = "disabled";
        }
        var turn = Math.min(3, Math.max(0, (t - 3) * 1.6));
        var angle = turn * Math.PI / 4;
        frames.push({
            schema:1, time_us:i * 50000, revision:i, config_revision:0, device:pad ? "controller" : "keyboard_mouse",
            context:context, focused:true, ads:false, capture:{waiting:false, captured:0, key:null},
            cursor:{visible:context === "map", viewport_width:1920, viewport_height:1080,
                x:960 + 440 * Math.sin((t - 7.5) * 2), y:540 - 180 * Math.sin((t - 7.5) * 3)},
            radial:{open:wheel, slots:8, selected:t < 3 ? -1 : Math.round(turn), confirmed:t >= 5.5 ? 1 : 0,
                x:Math.sin(angle), y:Math.cos(angle)},
            bindings:bindings.map(function (b) {
                return {action:b.action, label:b.label, keys:b.keys, held:b.action === held};
            }),
            prompts:prompts
        });
    }
    return frames;
}());

if (typeof module !== "undefined") module.exports = sampleReplay;
