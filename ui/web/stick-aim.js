// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Optional helpers for the settings editor. Only the regular fields edit the draft.
var StickAim = (function () {
    "use strict";
    const required = ["turn_speed", "aim_turn_speed", "deadzone", "game_curve", "curve", "aim_curve", "smoothing_ms"];
    function available(specs) {
        return required.every(name => specs.some(s => s.id === "stick_aim." + name));
    }

    function calibrate(turns, seconds, min, max, integer) {
        if (!Number.isSafeInteger(turns) || turns <= 0 || !Number.isFinite(seconds) || seconds <= 0) return null;
        const speed = 360 * turns / seconds;
        if (speed < min || speed > max) return null;
        return integer ? Math.round(speed) : Math.round(speed * 100) / 100;
    }

    // Normalized steady horizontal rate, before any changes in direction or speed.
    // The researched curves use set 1 from input_pipeline.md, sections 2 and 4.
    function rate(stick, deadzone, game, aiming, exponent) {
        const m = Math.max(0, (stick - deadzone) / (1 - deadzone));
        if (!game) return Math.pow(m, exponent);
        if (aiming) return Math.pow(m, 2.25);
        const gain = m <= .9 ? .7 * Math.pow(m / .9, 2) : .7 + .05 * Math.sqrt((m - .9) / .1);
        return m * gain / .75;
    }

    const id = name => document.getElementById(name);
    const field = name => id("value-" + name);
    function write(input, value) {
        if (input.disabled || value === null || input.valueAsNumber === value) return;
        input.value = value;
        input.dispatchEvent(new Event("input", {bubbles:true}));
    }
    function measure() {
        const input = field(id("turnView").value);
        const turns = id("turnCount").valueAsNumber, seconds = id("turnSeconds").valueAsNumber;
        const speed = calibrate(turns, seconds, +input.min, +input.max, input.step === "1");
        id("turnResult").textContent = speed !== null ? "360° × " + turns + " ÷ " + seconds + " s = " + speed + "°/s" :
            "Enter whole turns and positive seconds for a speed between " + input.min + " and " + input.max + "°/s.";
        id("useTurn").disabled = input.disabled || speed === null || speed === input.valueAsNumber;
        id("useTurn").onclick = () => write(input, speed);
    }

    function refresh() {
        const smoothing = field("smoothing_ms");
        for (const button of id("framePresets").children) {
            const ms = +button.dataset.ms;
            button.setAttribute("aria-pressed", String(smoothing.valueAsNumber === ms));
            button.disabled = smoothing.disabled || ms < +smoothing.min || ms > +smoothing.max;
            button.onclick = () => write(smoothing, ms);
        }
        measure();
        const game = field("game_curve").checked, dz = field("deadzone");
        const valid = dz.validity.valid && (game || (field("curve").validity.valid && field("aim_curve").validity.valid));
        for (const aiming of [false, true]) {
            const exponent = field(aiming ? "aim_curve" : "curve");
            // Leave an invalid draft accessible so it can still be corrected.
            exponent.disabled = smoothing.disabled || (game && exponent.validity.valid);
            const points = [];
            if (valid) for (let i = 0; i <= 100; ++i) {
                const y = rate(i / 100, dz.valueAsNumber, game, aiming, exponent.valueAsNumber);
                points.push((i ? "L" : "M") + (37 + i * 2.55).toFixed(2) + " " + (92 - 83 * y).toFixed(2));
            }
            id(aiming ? "aimLine" : "lookLine").setAttribute("d", points.join(""));
        }
        id("curveNote").textContent = !valid ? "Check the deadzone and curve values." :
            game ? "Clear “Use the measured response curves” below to edit the exponents." :
                "Custom curves. A higher exponent slows small movements.";
    }
    if (typeof document !== "undefined") {
        id("turnView").onchange = id("turnCount").oninput = id("turnSeconds").oninput = measure;
    }
    return {available, calibrate, rate, refresh};
}());
if (typeof module !== "undefined") module.exports = StickAim;
