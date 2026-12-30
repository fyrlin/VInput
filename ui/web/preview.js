// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

var Preview = (function () {
    "use strict";
    var base = "../../assets/KeyGlyph/";
    function id(name) { return document.getElementById(name); }
    function add(parent, tag, css, text) {
        var el = document.createElement(tag);
        el.className = css;
        if (text) el.textContent = text;
        parent.appendChild(el);
        return el;
    }
    function svg(parent, tag, attributes) {
        var el = document.createElementNS("http://www.w3.org/2000/svg", tag);
        Object.keys(attributes).forEach(function (k) { el.setAttribute(k, attributes[k]); });
        parent.appendChild(el);
        return el;
    }

    // Same contour and viewBox as KeyGlyph 0.4 hold/*.svg. The outline has
    // to be inline to set the dash offset under file:// without fetching SVG.
    function ring(root, asset, progress, completed) {
        var w = asset ? asset.width / 2 : 64, r = w === 52 ? 26 : 17;
        var edge = r - 5, end = w - edge, arc = " a" + r + " " + r + " 0 0 1 ";
        var path = "M" + (w / 2) + " -5 H" + end + arc + r + " " + r + " V" + (64-edge) +
            arc + -r + " " + r + " H" + edge + arc + -r + " " + -r + " V" + edge + arc + r + " " + -r + " Z";
        var icon = svg(root, "svg", {viewBox:"-9 -9 " + (w + 18) + " 82", fill:"none", "aria-hidden":"true"});
        icon.style.width = (100 * (w + 18) / w) + "%";
        icon.style.left = (-900 / w) + "%";
        svg(icon, "path", {d:path, stroke:"#1b1b1a", "stroke-width":7});
        if (progress > 0) svg(icon, "path", {
            d:path, stroke:completed ? "#fffdf7" : "#e6e2d8", "stroke-width":4.5,
            "stroke-linecap":"round", pathLength:100, "stroke-dasharray":100,
            "stroke-dashoffset":100 - 100 * progress
        });
    }

    function key(parent, k) {
        var box = add(parent, "span", "key " + k.state);
        box.title = k.name;
        function fallback() { add(box, "span", "fallback", k.name); }
        if (!k.asset) fallback();
        else {
            var img = add(box, "img", "");
            img.alt = k.name;
            img.onerror = function () {
                img.onerror = function () { box.removeChild(img); fallback(); };
                img.src = base + k.asset.png;
            };
            img.src = base + k.asset.svg;
        }
        return box;
    }

    function gesture(parent, step) {
        var group = add(parent, "span", "gesture");
        var caption = step.on === "press" ? "" : step.on;
        if (step.keep) caption = caption && caption !== "hold" ? caption + " + keep" : "Keep down";
        if (caption) add(group, "small", "", caption);
        if (step.with) {
            key(group, step.with);
            add(group, "span", "join", "+");
        }
        return key(group, step.key);
    }

    function prompts(list) {
        var root = id("prompts");
        root.textContent = "";
        list.forEach(function (p) {
            var row = add(root, "div", "prompt " + p.state);
            var icon;
            if (p.controller) {
                var pad = id("pad").cloneNode(true);
                pad.removeAttribute("id");
                pad.removeAttribute("aria-hidden");
                pad.removeAttribute("style");
                pad.setAttribute("class", "originalPad");
                pad.setAttribute("role", "img");
                pad.setAttribute("aria-label", "Controller prompt");
                row.appendChild(pad);
            }
            p.path.forEach(function (step, i) {
                if (i) add(row, "span", "join", "→");
                icon = gesture(row, step);
            });
            var label = add(row, "span", "");
            if (icon && p.hold_ms > 0) {
                ring(icon, p.key.asset, p.progress, p.state === "completed");
                add(label, "small", "", p.state === "completed" ? "Complete" :
                    p.state === "holding" ? "Hold · " + Math.floor(p.progress * 100) + "%" : "Hold");
            }
            add(label, "span", "", p.label);
        });
    }

    function wheel(r) {
        var root = id("wheel");
        root.textContent = "";
        if (!r.open) return;
        var disk = svg(root, "svg", {viewBox:"-110 -110 220 220", role:"img",
            "aria-label":"Radial menu, " + (r.selected < 0 ? "no selection" : "slot " + r.selected)});
        svg(disk, "circle", {r:103, fill:"#171716", opacity:0.87, stroke:"#aaa7a0", "stroke-width":0.7});
        for (var i = 0; i < r.slots; i++) {
            var angle = i * Math.PI * 2 / r.slots;
            var x = 78 * Math.sin(angle), y = -78 * Math.cos(angle);
            var chosen = i === r.selected;
            svg(disk, "circle", {cx:x, cy:y, r:14, fill:chosen ? "#e6e2d8" : "#4c4b47"});
            svg(disk, "text", {x:x, y:y+5, "text-anchor":"middle", "font-size":14,
                fill:chosen ? "#1b1b1a" : "white"}).textContent = i;
        }
        svg(disk, "line", {x1:0, y1:0, x2:59*r.x, y2:-59*r.y,
            stroke:"#e6e2d8", "stroke-width":3, "stroke-linecap":"round"});
        svg(disk, "circle", {r:6, fill:"#e6e2d8"});
    }

    function bindings(frame) {
        var root = id("bindings"), warnings = id("warnings"), held = 0;
        var scroll = root.scrollTop;
        root.textContent = "";
        var order = frame.schema === 2 ? frame.layers.slice().reverse().concat(frame.context) : [];
        var lastScope, list = frame.bindings;
        if (order.length > 1) list = list.slice().sort(function (a,b) {
            return order.indexOf(a.scope) - order.indexOf(b.scope);
        });
        list.forEach(function (b) {
            if (order.length > 1 && b.scope !== lastScope) {
                add(root, "div", "scope", b.scope === frame.context ? context(frame) : layerName(b.scope));
                lastScope = b.scope;
            }
            if (b.held) held++;
            var row = add(root, "div", b.held ? "binding held" : "binding");
            if (b.usable === false) row.className += " unavailable";
            var label = add(row, "span", "", b.label);
            if (b.toggled) add(label, "small", "latched", "Toggled on");
            var keys = add(row, "span", "keys");
            b.keys.forEach(function (k, i) { gesture(keys, Replay.step(k, b.held && i === 0)); });
            if (!b.keys.length) key(keys, Replay.glyph(null, false));
        });
        root.scrollTop = scroll;
        id("count").textContent = frame.bindings.length;
        id("held").textContent = held + " held";
        warnings.textContent = "";
        var conflicts = Replay.conflicts(frame.bindings);
        conflicts.forEach(function (c) {
            add(warnings, "div", "", "Shared key " + c.key + " · " + c.labels.join(" / "));
        });
        warnings.hidden = !conflicts.length;
    }

    function context(frame) {
        var names = {gameplay:"Gameplay", menu:"Menu", map:"Map", minigame:"Minigame",
            vehicle:"Car", motorcycle:"Motorcycle", boat:"Boat", aircraft:"Aircraft", helicopter:"Helicopter",
            plane:"Plane", bicycle:"Bicycle", passenger:"Passenger", parachute:"Parachute", phone:"Phone"};
        return Object.prototype.hasOwnProperty.call(names, frame.context) ? names[frame.context] : "Gameplay";
    }

    function layerName(name) {
        var names = {radio:"Radio menu", radio_categories:"Radio categories", aiming:"Aiming",
            weapon_wheel:"Weapon wheel", talking:"Talking", no_gun:"No gun"};
        return Object.prototype.hasOwnProperty.call(names, name) ? names[name] : name;
    }
    function percent(value) { return Math.round(100 * value) + "%"; }
    function level(side, amount) {
        id(side + "Fill").style.width = percent(amount);
        id(side + "Value").textContent = percent(amount);
    }
    function telemetry(frame) {
        var p = frame.pressure;
        id("telemetry").hidden = id("meter").hidden = frame.schema !== 2;
        if (frame.schema !== 2) return;
        id("layers").textContent = frame.layers.length ? frame.layers.map(layerName).join(" → ") : "Base controls";
        id("movement").textContent = "Move  X " + percent(frame.move.x) + "  Y " + percent(frame.move.y);
        id("steering").textContent = "Steer  " + percent(frame.steer);
        id("meter").hidden = !p.open && p.left >= 1 && p.right >= 1;
        id("meterTitle").textContent = p.open ? "Adjusting pressure" : "Trigger pressure";
        id("leftName").textContent = p.split ? "L2" : "Both";
        id("rightLevel").hidden = !p.split;
        level("left", p.left);
        if (p.split) level("right", p.right);
    }

    function surface(frame) {
        var root = id("sceneView"), radial = frame.radial;
        var layers = frame.layers || [];
        var inventory = frame.bindings.some(function (b) { return b.action === "inventory" && b.held; });
        var mode = radial.open || layers.indexOf("weapon_wheel") >= 0 ? "wheel" :
            frame.context === "map" ? "map" : inventory ? "inventory" :
            layers.indexOf("radio") >= 0 ? "radio" :
            frame.context === "menu" || frame.context === "phone" ? frame.context : "";
        id("mapView").hidden = mode !== "map";
        root.hidden = !mode;
        root.textContent = "";
        root.className = mode;
        if (!mode) return;
        var title = mode === "wheel" ? "Weapon wheel" : mode[0].toUpperCase() + mode.slice(1);
        add(root, "span", "viewTitle", title + " preview");
        if (mode === "wheel") {
            add(root, "span", "slot", radial.selected < 0 ? "No selection" :
                "Slot " + radial.selected + " · " + radial.slots + " slots");
            return;
        }
        if (mode === "map") return;
        var actions = {
            menu:["select","back","tab_left","tab_right"],
            phone:["select","scroll_up","scroll_down","back"],
            inventory:["weapon_unarmed","weapon_melee","weapon_sidearm","weapon_gadget","weapon_long","weapon_other"],
            radio:["previous_radio","radio_power","next_radio"]
        }[mode];
        var grid = add(root, "div", "viewActions");
        actions.forEach(function (action) {
            var b = frame.bindings.find(function (b) {
                return b.action === action && (mode !== "radio" || b.scope === "radio");
            });
            if (b) add(grid, "span", b.held || b.toggled ? "active" : "", b.label);
        });
    }

    // Keep the list and its scroll position intact during motion-only frames.
    var lastBindings, lastPrompts, lastWheel, lastContext, lastSurface;
    function draw(frame, event, origin) {
        telemetry(frame);
        var controller = frame.device === "controller";
        id("context").textContent = context(frame);
        id("device").textContent = controller ? "Controller" : "Keyboard + mouse";
        id("keyboard").style.display = controller ? "none" : "";
        id("pad").style.display = controller ? "" : "none";
        var message = !frame.focused ? "Input suspended" :
            frame.capture && frame.capture.waiting === true ? "Waiting for a key" : event;
        id("feedback").hidden = !message;
        id("feedback").textContent = message || "";
        var cursor = Replay.cursor(frame);
        id("cursor").hidden = !cursor;
        if (cursor) {
            id("cursor").style.left = (cursor.x * 100) + "%";
            id("cursor").style.top = (cursor.y * 100) + "%";
        }
        var b = JSON.stringify(frame.bindings), p = Replay.prompts(frame, origin);
        var serialized = JSON.stringify(p), radial = JSON.stringify(frame.radial);
        var view = JSON.stringify([frame.context, frame.layers, frame.radial.open, frame.radial.slots, frame.radial.selected]);
        if (view !== lastSurface || b !== lastBindings) surface(frame);
        lastSurface = view;
        if (lastContext !== frame.context) id("bindings").scrollTop = 0;
        if (b !== lastBindings) bindings(frame);
        if (serialized !== lastPrompts) prompts(p);
        if (radial !== lastWheel) wheel(frame.radial);
        lastBindings = b;
        lastContext = frame.context;
        lastPrompts = serialized;
        lastWheel = radial;
    }
    return {draw:draw, context:context, layerName:layerName, key:key, gesture:gesture};
}());
