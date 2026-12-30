// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

(function (transport, examples) {
    "use strict";
    function id(name) { return document.getElementById(name); }
    function add(parent, tag, css, text) {
        var el = document.createElement(tag);
        el.className = css;
        if (text) el.textContent = text;
        parent.appendChild(el);
        return el;
    }
    function option(parent, value, label) { add(parent, "option", "", label).value = value; }
    function visible(el) { return !el.disabled && el.offsetWidth > 0; }

    var page = "mouse", profile = id("profile"), rows = id("rows");
    var selected = {bindings:"gameplay", layers:"radio"};
    var service = transport ? SettingsClient.connect(transport) : null;
    var live = window.kbmLive, connected = false, instance, revision, changed = false;
    var current, draft, schema, capturing = null, keys = Object.create(null);
    var settings = id("settings"), dialog = id("capture"), toggle = id("settingsToggle");
    var sampleHidden, issues = [], busy = false, validation = 0, pending = false;
    var messages = {
        request_timeout:"No reply from the service. Reload to check the settings and keep your draft.",
        read_required:"Reload to check the settings and keep your draft.",
        disconnected:"Service disconnected. Reconnect before making changes.",
        stale:"The applied configuration changed. Reload to see the new values.",
        not_capturing:"Capture already ended.", busy:"A capture is already in progress.",
        file_changed:"Your external edits were kept. Reload to see them.",
        file_invalid:"The invalid file was left untouched.", io:"The file could not be saved.",
        unfocused:live ? "Capture unavailable (unfocused). Focus the test window and capture its pointer." : "Input is suspended.", cancelled:"Capture cancelled.", timeout:"Capture timed out.",
        superseded:"The configuration changed during capture. Reload before editing.",
        controller:"Capture cancelled by the controller."
    };
    function reason(reply) {
        if (reply.issues && reply.issues.length) return reply.issues.map(function (i) { return i.message; }).join(" ");
        return messages[reply.error || reply.result] || reply.message || "Settings request failed.";
    }
    // JSON object member order has no meaning. Binding slot order does.
    function equal(a, b) {
        if (a === b) return true;
        if (!a || !b || typeof a !== "object" || typeof b !== "object") return false;
        var names = Object.keys(a);
        return names.length === Object.keys(b).length && names.every(function (k) {
            return Object.prototype.hasOwnProperty.call(b, k) && equal(a[k], b[k]);
        });
    }
    function dirty() { return !equal(draft, current.config); }
    function describe(description) {
        schema = description;
        id("stick_aimPage").hidden = !StickAim.available(schema.settings);
        if (page === "stick_aim" && id("stick_aimPage").hidden) {
            id("stick_aimPage").setAttribute("aria-pressed", "false");
            page = "mouse";
            id("mousePage").setAttribute("aria-pressed", "true");
        }
        id("trigger").textContent = id("withKey").textContent = id("keyChoice").textContent = "";
        schema.triggers.forEach(function (t) { option(id("trigger"), t.id, t.label); });
        option(id("withKey"), "", "None");
        keys = Object.create(null);
        var choices = id("layoutChoices");
        choices.textContent = "";
        (schema.layouts || []).forEach(function (layout) {
            var parts = layout.label.split(", ");
            var b = add(choices, "button", "", parts[0]);
            b.id = "layout-" + layout.id;
            if (parts.length > 1) add(b, "small", "", parts.slice(1).join(", "));
            b.onclick = function () { switchLayout(layout); };
        });
        id("keyboardLayout").hidden = !choices.childElementCount;
        selected = {bindings:schema.contexts[0].id, layers:schema.layers[0].id};
        scopes();
        schema.keys.forEach(function (k) {
            keys[k.name] = k;
            // Esc cancels physical capture but is a valid explicit choice.
            if (k.can_hold) option(id("withKey"), k.name, k.name);
            option(id("keyChoice"), k.name, k.name);
        });
    }

    function switchLayout(layout) {
        if (!service) {
            id("example").value = layout.id === "compact" ? "compact" : "read";
            preview(true);
            return;
        }
        if (busy || pending || draft.layout === layout.id) return;
        if (missingNumber()) return status("Complete the empty number before switching layouts.");
        busy = true;
        draw("Switching layout…");
        service.setLayout(draft, layout.id, function (reply) {
            busy = false;
            if (reply.ok) {
                draft = reply.config;
                issues = reply.issues;
            }
            draw(reply.ok ? layout.label.split(", ")[0] + " selected in draft." : reason(reply));
            if (document.activeElement === document.body) id("layout-" + layout.id).focus();
        });
    }

    function showLayout() {
        if (id("keyboardLayout").hidden) return;
        var active = "";
        schema.layouts.forEach(function (layout) {
            var b = id("layout-" + layout.id);
            b.setAttribute("aria-pressed", String(draft.layout === layout.id));
            b.disabled = busy || pending;
            if (current.config.layout === layout.id) active = layout.label.split(", ")[0];
        });
        var hint = id("layoutHint");
        if (!service) hint.textContent = "Choose a layout to view its recorded bindings.";
        else if (draft.layout === current.config.layout)
            hint.textContent = "Custom bindings stay in place when you switch.";
        else hint.textContent = "Active layout · " + active + ". Apply to use this draft.";
    }

    function status(message) {
        showLayout();
        var list = id("issues");
        list.textContent = "";
        if (current.file === "invalid")
            add(list, "div", "warning", "The saved file is invalid. Saving requires confirmation.");
        if (current.file === "changed")
            add(list, "div", "warning", "The settings file changed outside this session. Reload to see the edits.");
        if (draft.settings["aim.backend"] === "native")
            add(list, "div", "warning", "Native now requires a game interface, even for older profiles. Without it the camera stays still. Choose Auto for stick fallback.");
        issues.forEach(function (issue) { add(list, "div", issue.severity, issue.message); });
        if (service && service.needsRead) add(list, "div", "warning",
            live && current.applied_revision < revision ? "Settings changed in another window. Reload to review them and keep your draft." : messages.read_required);
        else if (changed && dirty()) add(list, "div", "warning", "Applied settings changed. Your draft is still here. Applying it will replace those changes.");
        list.tabIndex = list.childNodes.length ? 0 : -1;
        var blocked = busy || pending || (service && service.needsRead) || issues.some(function (i) { return i.severity === "error"; });
        var saved = equal(current.config, current.saved_config);
        id("state").textContent = dirty() ? "Draft" : saved ? "Saved" : "Applied · not saved";
        id("status").textContent = message || "";
        id("apply").disabled = blocked || !dirty();
        id("save").disabled = blocked || (!dirty() && saved);
        id("discard").disabled = busy || !dirty();
        id("restore").disabled = busy || !current.saved_config || equal(draft, current.saved_config);
        id("reload").disabled = busy;
    }

    // These are the existing profile fields. Smoothing also appears on the
    // calibration page, where the frame presets edit the same draft value.
    const mouseControls = {
        "mouse.sensitivity": ["General sensitivity", "Sets horizontal sensitivity and the base for vertical motion"],
        "mouse.ads_sensitivity": ["ADS sensitivity", "Multiplies General while aiming down sights"],
        "mouse.vehicle_sensitivity": ["Vehicle sensitivity", "Multiplies General in vehicles"],
        "mouse.vertical_scale": ["Vertical sensitivity", "Scales up and down relative to left and right"],
        "stick_aim.smoothing_ms": ["Smoothing (ms) · Stick", "At least one controller interval (usually 8 ms). Longer averaging adds delay"],
        "native_aim.smoothing_ms": ["Native smoothing (ms)", "Zero responds immediately. Higher values spread a turn over time"],
        "native_aim.acceleration": ["Native acceleration", "Extra gain per 1,000 counts/s, up to 4× total. Zero keeps sensitivity constant"]
    };
    function settingLabel(spec) {
        return mouseControls[spec.id]?.[0] || spec.label;
    }
    // A draft is a preference. Only the running adapter can confirm native input.
    let activeAim;
    function showAim() {
        const select = id("value-backend");
        if (!select) return;
        const available = activeAim?.status === "available";
        const native = available && activeAim.in_use === "native";
        const option = select.querySelector('[value="native"]');
        const name = available ? "Native" : "Native (unavailable)";
        if (option && option.textContent !== name) option.textContent = name;
        const state = id("aimStatus");
        const route = activeAim?.in_use === "none" ? "Camera idle" : "Stick in use";
        const status = available ? "available" : activeAim?.status === "failed" ? "failed" : "unavailable";
        const summary = !activeAim ? "Native unavailable · No live status" :
            native ? "Native selected" : route + " · Native " + status;
        if (state.textContent !== summary) state.textContent = summary;
        state.classList.toggle("native", native);
        id("aimUnavailable").hidden = available;
    }
    function aimPicker(spec) {
        const group = add(rows, "div", "aimPicker");
        const copy = add(group, "div", "");
        const label = add(copy, "label", "", spec.label);
        const status = add(copy, "p", "");
        status.id = "aimStatus";
        status.setAttribute("role", "status");
        const select = add(group, "select", "");
        label.htmlFor = select.id = "value-backend";
        select.disabled = busy || !service;
        for (const choice of spec.choices) option(select, choice, choice[0].toUpperCase() + choice.slice(1));
        select.value = draft.settings[spec.id];
        select.onchange = function () { draft.settings[spec.id] = select.value; validate(); };
    }
    function mouseFields() {
        const backend = schema.settings.find(s => s.id === "aim.backend");
        if (backend) aimPicker(backend);
        const hint = add(rows, "p", "stickSetup mouseHint");
        if (backend) {
            add(hint, "strong", "", "Native has no stick fallback. Without a game interface the mouse cannot turn the camera. ").id = "aimUnavailable";
            hint.append("Auto falls back to the stick when Native is unavailable. Stick always uses the controller. " +
                        "Wheels and minigames use the stick in every mode. ");
            showAim();
        }
        hint.append("Sensitivity cannot raise the stick’s maximum turning speed.");
        const matching = prefix => schema.settings.filter(s => s.id.startsWith(prefix));
        const mouse = matching("mouse.");
        mouse.filter(s => mouseControls[s.id]).forEach(field);
        mouse.filter(s => s.id === "mouse.invert_y" || s.id === "mouse.invert_x").forEach(field);
        schema.settings.filter(s => s.id === "stick_aim.smoothing_ms").forEach(field);
        const native = matching("native_aim.");
        if (native.length) {
            add(rows, "h3", "otherMouse", "Native aiming");
            add(rows, "p", "stickSetup mouseHint", "Set both values to zero for a fixed angle per count with no smoothing or response curve.");
            native.forEach(field);
        }
        add(rows, "h3", "otherMouse", "Other mouse settings");
        mouse.filter(s => !mouseControls[s.id] && !s.id.startsWith("mouse.invert_")).forEach(field);
    }

    // Do not let a delayed validation replace issues for a later draft.
    function validate(message) {
        var ticket = ++validation;
        if (page === "stick_aim") StickAim.refresh();
        issues = [];
        schema.settings.forEach(function (s) {
            if (draft.settings[s.id] === null) issues.push({severity:"error", message:"Enter a number for " + settingLabel(s) + "."});
        });
        pending = !issues.length;
        status(message);
        if (!pending) return;
        service.validate(draft, function (reply) {
            if (ticket !== validation) return;
            pending = false;
            issues = reply.ok ? reply.issues : [{severity:"error", message:reason(reply)}];
            status(message);
        });
    }
    function field(spec) {
        var name = spec.id;
        var row = add(rows, "div", "setting");
        var label = add(row, "label", "", settingLabel(spec)), input = add(row, "input", "");
        label.htmlFor = input.id = "value-" + (name.startsWith("native_aim.") ? "native_" : "") + name.split(".")[1];
        input.disabled = busy || !service;
        if (spec.type === "boolean") {
            input.type = "checkbox";
            input.checked = draft.settings[name];
            input.onchange = function () { draft.settings[name] = input.checked; validate(); };
        } else {
            const hint = mouseControls[name]?.[1];
            add(label, "small", "", (hint ? hint + " · " : "") + spec.min + " – " + spec.max);
            input.type = "number";
            input.min = spec.min;
            input.max = spec.max;
            input.step = spec.type === "integer" ? "1" : "any";
            input.required = true;
            input.value = draft.settings[name] === null ? "" : draft.settings[name];
            input.oninput = function () {
                var value = input.value === "" ? NaN : Number(input.value);
                draft.settings[name] = isFinite(value) ? value : null;
                validate();
            };
        }
    }

    function slotButton(parent, action, slot, name) {
        var b = add(parent, "button", name ? "" : slot ? "add" : "add empty");
        b.id = action.id + "-" + slot;
        b.title = (service ? (name ? "Replace " + name : "Add key") : "Test a local key") + " · " + action.label;
        b.setAttribute("aria-label", b.title);
        b.disabled = busy;
        if (name) {
            var spec = SettingsClient.binding(name);
            Preview.gesture(b, Replay.step({
                name:spec.key, glyph:keys[spec.key].glyph, on:spec.on, with:keys[spec.with]
            }, false));
        } else b.textContent = slot ? "+" : "Unbound +";
        b.onclick = function () { start(action, slot, name); };
    }
    function binding(action) {
        var row = add(rows, "div", "setting");
        var label = add(row, "span", "", action.label);
        if (draft.own[profile.value].indexOf(action.id) >= 0) {
            var own = add(label, "div", "");
            add(own, "span", "custom", "Custom");
            if (service) {
                var button = add(own, "button", "resetOne", "Reset");
                button.id = "reset-" + action.id;
                button.setAttribute("aria-label", "Reset " + action.label);
                button.disabled = busy;
                button.onclick = function () { reset(profile.value, action.id); };
            }
        }
        var list = draft.bindings[profile.value][action.id], slots = add(row, "div", "slots");
        list.forEach(function (name, i) { slotButton(slots, action, i, name); });
        if (!service && !list.length) add(slots, "small", "", "Unbound");
        if (service && list.length < schema.max_keys_per_action) slotButton(slots, action, list.length, null);
    }

    function scopes() {
        var which = page === "layers" ? "layers" : "bindings";
        profile.textContent = "";
        profile.setAttribute("aria-label", which === "layers" ? "Layer" : "Binding context");
        (which === "layers" ? schema.layers : schema.contexts).forEach(function (scope) {
            option(profile, scope.id, scope.label);
        });
        profile.value = selected[which];
    }

    function reset(scope, action) {
        if (busy) return;
        if (missingNumber()) return status("Complete the empty number before resetting keys.");
        ++validation;
        pending = false;
        busy = true;
        draw("Restoring default keys…");
        service.reset(draft, scope, action, function (reply) {
            busy = false;
            if (reply.ok) {
                draft = reply.config;
                issues = reply.issues;
            }
            draw(reply.ok ? "Default keys restored in draft." : reason(reply));
            if (action && profile.value === scope && id(action + "-0")) id(action + "-0").focus();
        });
    }
    id("resetScope").onclick = function () { reset(profile.value, null); };
    id("resetAll").onclick = function () { reset(null, null); };

    function scopeDetails(scope) {
        id("resetOptions").hidden = !service;
        id("resetScope").disabled = busy || !draft.own[scope.id].length;
        id("resetAll").disabled = busy || !Object.keys(draft.own).some(function (s) { return draft.own[s].length; });
        var hint = "The first key is preferred. Custom bindings apply to both layouts.";
        if (draft.bindings[scope.id].draw_weapon)
            hint = "Drawing a weapon holds Aim automatically until you holster it. The weapon wheel temporarily releases Aim.";
        if (page === "layers") {
            var contexts = schema.contexts.filter(function (c) { return scope.contexts.indexOf(c.id) >= 0; });
            var opener = "Controlled by the game";
            schema.contexts.concat(schema.layers).forEach(function (s) {
                s.actions.forEach(function (a) { if (a.id === scope.opener) opener = "Opens with " + a.label; });
            });
            hint = opener + " · " + contexts.map(function (c) { return c.label; }).join(", ");
        }
        id("scopeHint").textContent = hint;
    }

    function draw(message) {
        if (!live) Scenarios.synchronize(draft.bindings);
        rows.textContent = "";
        profile.hidden = id("scopeInfo").hidden = page !== "bindings" && page !== "layers";
        id("editorTitle").textContent = id(page + "Page").textContent;
        if (!profile.hidden) {
            var scope = (page === "layers" ? schema.layers : schema.contexts)[profile.selectedIndex];
            scopeDetails(scope);
            scope.actions.forEach(binding);
        } else if (page === "mouse") mouseFields();
        else schema.settings.forEach(function (spec) {
            if (spec.id.split(".")[0] === page) field(spec);
        });
        id("stickTools").hidden = page !== "stick_aim";
        if (page === "stick_aim") StickAim.refresh();
        status(message);
    }

    function gestureHint() {
        var hints = {
            press:"Active while the key is down.",
            short:"Release before " + draft.settings["gestures.hold_ms"] + " ms for a short press.",
            hold:"Keep the key down for " + draft.settings["gestures.hold_ms"] + " ms to activate.",
            toggle:"Press once to turn on, then again to turn off.",
            click:"Release a mouse button without dragging in a menu or on the map.",
            drag:"Move more than " + draft.settings["gestures.drag_counts"] + " counts with a mouse button down."
        };
        var first = id("withKey").value;
        id("triggerHint").textContent = (first ? "Hold " + first + " first. " : "") + hints[id("trigger").value];
    }
    id("trigger").onchange = id("withKey").onchange = gestureHint;

    function start(action, slot, name) {
        capturing = {action:action, slot:slot, context:profile.value};
        id("captureTitle").textContent = (service ? (name ? "Replace " + name : "Add key") : "Test input") + " · " + action.label;
        id("keyChoice").selectedIndex = 0;
        var spec = SettingsClient.binding(name || "");
        if (spec.key) id("keyChoice").value = spec.key;
        id("trigger").value = spec.on;
        id("withKey").value = spec.with || "";
        gestureHint();
        id("captureError").textContent = "";
        id("remove").hidden = !service || !name;
        dialog.hidden = false;
        remote(false);
        id("target").focus();
    }
    function close(message) {
        var old = capturing;
        capturing = null;
        dialog.hidden = true;
        draw(message);
        var slot = Math.min(old.slot, draft.bindings[old.context][old.action.id].length);
        var button = id(old.action.id + "-" + slot);
        if (button) button.focus();
    }
    function cancel() {
        if (!capturing) return;
        var waiting = capturing.remote;
        close("Capture cancelled.");
        if (waiting) service.cancelCapture(function () {});
    }
    function missingNumber() {
        return Object.keys(draft.settings).some(function (n) { return draft.settings[n] === null; });
    }
    function finish(name) {
        var c = capturing;
        if (!c || c.remote || c.editing) return;
        if (!service) return close("Local input · " + name + " (preview only)");
        if (missingNumber()) {
            id("captureError").textContent = "Finish the empty numeric field before editing a binding.";
            return;
        }
        c.editing = true;
        service.rebind(draft, c.context, c.action.id, c.slot, name, id("trigger").value, id("withKey").value, function (reply) {
            c.editing = false;
            if (c !== capturing) return;
            if (!reply.ok) {
                id("captureError").textContent = reason(reply);
                id("target").focus();
                return;
            }
            ++validation;
            pending = false;
            draft = reply.config;
            issues = reply.issues;
            close(c.action.label + " updated in draft.");
        });
    }

    function remote(waiting) {
        capturing.remote = waiting;
        id("remote").hidden = id("gestureOptions").hidden = !service || waiting;
        id("target").hidden = id("picker").hidden = waiting;
        id("remove").disabled = waiting;
        id("captureHint").textContent = waiting ? "Waiting for input on the service device…" :
            "Press a local key, click in the box or scroll over it. Tab moves to the picker. Esc cancels.";
    }
    id("remote").onclick = function () {
        var c = capturing;
        if (!c || c.editing || c.remote) return;
        remote(true);
        id("captureError").textContent = "";
        id("cancel").focus();
        service.startCapture(function (reply) {
            if (c !== capturing || reply.waiting) return;
            remote(false);
            if (reply.ok && reply.result === "captured") finish(reply.key);
            else close(reason(reply));
        });
    };

    id("choose").onclick = function () { finish(id("keyChoice").value); };
    id("cancel").onclick = cancel;
    id("remove").onclick = function () { finish(null); };
    // Closing capture puts focus back on a button. Repeated Enter keydowns
    // and a Space keyup can activate it even after the initial keydown was
    // cancelled. Consume only the rest of that physical press.
    var swallowed = Object.create(null);
    function suppressCaptured(e) {
        if (!swallowed[e.code]) return;
        if (e.type === "keyup" || !e.repeat) delete swallowed[e.code];
        if (e.type === "keyup" || e.repeat) {
            e.preventDefault();
            e.stopPropagation();
        }
    }
    function loseFocus() {
        swallowed = Object.create(null);
        cancel();
    }
    document.addEventListener("keydown", suppressCaptured, true);
    document.addEventListener("keyup", suppressCaptured, true);
    window.addEventListener("blur", loseFocus);
    document.addEventListener("visibilitychange", function () { if (document.hidden) loseFocus(); });
    // The target is the only mouse capture surface. A click on a dialog
    // control must never become a binding. Wait for mouseup before closing
    // so the click cannot activate the button underneath.
    var target = id("target");
    target.oncontextmenu = function (e) { e.preventDefault(); };
    target.onmousedown = function (e) { e.preventDefault(); target.focus(); };
    target.onmouseup = function (e) {
        e.preventDefault();
        var key = ["LMB","MMB","RMB","Mouse4","Mouse5"][e.button];
        if (key) finish(key);
    };
    target.onwheel = function (e) {
        e.preventDefault();
        if (e.deltaY) finish(e.deltaY < 0 ? "WheelUp" : "WheelDown");
    };

    function moveFocus(e, root, step) {
        var controls = root.querySelectorAll("button,input,select,summary,[tabindex='0']");
        var list = Array.prototype.filter.call(controls, visible);
        var index = list.indexOf(e.target);
        e.preventDefault();
        list[index < 0 ? 0 : (index + step + list.length) % list.length].focus();
    }
    document.addEventListener("keydown", function (e) {
        if (settings.hidden) return;
        var code = e.keyCode;
        if (capturing) {
            if (code === 27 || e.key === "Escape") { e.preventDefault(); cancel(); return; }
            if (code === 9) return moveFocus(e, dialog, e.shiftKey ? -1 : 1);
            if (e.target === target && !e.code && code === 13) return moveFocus(e, dialog, 1);
            if (e.target === target && (e.code || code < 37 || code > 40)) {
                e.preventDefault();
                if (e.repeat) return;
                var name = SettingsClient.physicalKey(e.code);
                if (keys[name] && keys[name].capturable) {
                    swallowed[e.code] = true;
                    finish(name);
                } else id("captureError").textContent = "Choose a supported key from the list.";
                return;
            }
        }
        if (e.altKey || e.ctrlKey || e.metaKey || code < 37 || code > 40) return;
        if ((e.target.tagName === "SELECT" || e.target.type === "number" || e.target === id("issues")) &&
            (code === 38 || code === 40)) return;
        moveFocus(e, capturing ? dialog : document, code < 39 ? -1 : 1);
    });

    function selectPage(name) {
        id(page + "Page").setAttribute("aria-pressed", "false");
        page = name;
        scopes();
        id(page + "Page").setAttribute("aria-pressed", "true");
        draw();
    }
    ["mouse","stick_aim","device","gestures","analog","bindings","layers"].forEach(function (p) {
        id(p + "Page").onclick = function () { selectPage(p); };
    });
    profile.onchange = function () { selected[page] = profile.value; draw(); };
    function apply(save) {
        if (changed && dirty() && !window.confirm("Applied settings changed since you started editing. Replace them with your draft?")) return;
        busy = true;
        draw(save ? "Saving…" : "Applying…");
        function complete(reply) {
            busy = false;
            draw(reply.ok ? (save ? "Saved." : "Applied.") : reason(reply));
        }
        function confirmReplacement(error) {
            if (error === "file_changed")
                return window.confirm("The settings file was edited outside this session. Replace those edits with the applied settings?");
            return window.confirm("The existing settings file is invalid. Replace it with the applied settings?");
        }
        if (save && !dirty()) return service.save(confirmReplacement, complete);
        service.apply(draft, function (reply) {
            if (reply.issues) issues = reply.issues;
            if (reply.ok) changed = false;
            if (reply.ok && save) service.save(confirmReplacement, complete);
            else complete(reply);
        });
    }
    id("apply").onclick = function () { apply(false); };
    id("save").onclick = function () { apply(true); };
    function edit(config, message) {
        draft = SettingsClient.copy(config);
        draw();
        validate(message);
    }
    id("discard").onclick = function () { changed = false; edit(current.config, "Draft discarded."); };
    id("restore").onclick = function () { edit(current.saved_config, "Saved values loaded into draft."); };

    function noticeRevision() {
        if (connected && current && current === service.state && revision > current.applied_revision) {
            service.needsRead = true;
            status("Reload to review the latest settings.");
        }
    }

    function reload(reconnect) {
        if (live && !connected) return;
        var refresh = current && (reconnect === true || service.needsRead);
        var keep = refresh && (dirty() || !live);
        var original = current && current.config;
        var context = profile.value;
        if (current && !keep && dirty() && !window.confirm("Discard your draft and reload from the service?")) return;
        busy = true;
        ++validation;
        pending = false;
        id("reload").disabled = true;
        id("keyboardLayout").hidden = id("editorLayout").hidden = id("editorFooter").hidden = true;
        id("note").textContent = "Loading settings…";
        service.load(function (reply) {
            busy = false;
            id("reload").disabled = false;
            if (!reply.ok) {
                if (current) {
                    id("keyboardLayout").hidden = id("editorLayout").hidden = id("editorFooter").hidden = false;
                    issues = [{severity:"error", message:reason(reply)}];
                    id("note").textContent = "Could not reload. Your draft is still here.";
                    draw();
                    return;
                }
                id("note").textContent = reason(reply);
                return;
            }
            id("note").textContent = "Choose Apply to use your changes now or Save to apply them and update the settings file.";
            id("editorLayout").hidden = id("editorFooter").hidden = false;
            current = service.state;
            changed = !!(live && keep && (changed || !equal(original, current.config)));
            describe(service.description);
            if (keep && draft.bindings[context] && !profile.hidden) selected[page] = profile.value = context;
            if (keep) edit(draft, "Settings refreshed. Your draft was kept.");
            else edit(current.config);
            noticeRevision();
        });
    }
    id("reload").onclick = reload;
    function preview(fromLayout) {
        var name = id("example").value;
        current = name === "compact" || name === "unsaved" ? examples[name] : examples.read;
        draft = SettingsClient.copy(examples[name].config);
        issues = examples[name].issues || [];
        if (fromLayout || name === "compact") {
            if (!fromLayout || (page !== "bindings" && page !== "layers")) selected.bindings = "helicopter";
            selectPage(fromLayout && page === "layers" ? "layers" : "bindings");
        } else {
            selected.bindings = "gameplay";
            selectPage(name === "conflict" ? "bindings" : "mouse");
        }
    }
    id("example").onchange = function () { preview(false); };
    id("demoBadge").hidden = id("examples").hidden = !!service || !!live;
    ["reload","restore","discard","apply","save"].forEach(function (name) { id(name).hidden = !service && !live; });
    if (!service && !live) {
        describe(examples.description);
        preview();
    }

    toggle.onclick = function () {
        var opening = settings.hidden;
        if (opening) sampleHidden = id("sample").hidden;
        settings.hidden = !opening;
        if (live) id("live").classList.toggle("editing", opening);
        id("replay").hidden = opening;
        id("load").hidden = opening || !!live;
        id("sample").hidden = opening || sampleHidden;
        document.querySelector("h1").textContent = opening ? "Settings" : live ? "Live monitor" : "Replay studio";
        toggle.textContent = opening ? live ? "Live monitor" : "Back to replay" : "Settings";
        if (opening && service && !current && !busy) reload();
        window.scrollTo(0,0);
    };

    function liveLabel(name, value) {
        const label = id(name);
        if (label.textContent !== value) label.textContent = value;
        label.hidden = !value;
    }

    if (live) {
        id("live").hidden = false;
        id("sample").hidden = id("load").hidden = true;
        document.querySelector(".transport").hidden = document.querySelector(".chapters").hidden = true;
        id("keyboardLayout").hidden = id("editorLayout").hidden = id("editorFooter").hidden = true;
        id("note").textContent = "Connecting to the running program…";
        document.title = "VInput · Live settings";
        toggle.disabled = settings.inert = true;
        toggle.onclick();
        live.open({
            status:function (state, text) {
                connected = state === "connected";
                id("connection").textContent = text;
                id("connection").setAttribute("data-status", state);
                settings.inert = !connected;
                toggle.disabled = !connected;
                if (!connected) {
                    activeAim = null;
                    showAim();
                    if (capturing) close("Capture cancelled.");
                    liveLabel("liveSource", "");
                    liveLabel("liveMode", "");
                    liveLabel("liveContextNote", "");
                    id("replay").classList.add("noContext");
                    id("liveContext").textContent = id("liveInput").textContent = id("liveFocus").textContent = "";
                    id("liveDevices").hidden = true;
                    id("note").textContent = current ? "Waiting for a connection. Your draft is kept here." : text;
                }
            },
            connected:function (channel, nextInstance) {
                // A restart can reuse the same revision number for different values.
                if (instance !== nextInstance) revision = null;
                instance = nextInstance;
                service = SettingsClient.connect(channel);
                reload(true);
            },
            state:function (frame, aim, message = {}) {
                const {manual, source, reason, assumption} = ContextStatus.describe({...message, context:frame.context});
                const origin = message.simulated ? "Simulated" : source;
                liveLabel("liveSource", origin);
                id("liveSource").dataset.kind = message.simulated ? "simulated" : message.context_from || "";
                liveLabel("liveMode", !message.context_from ? "" :
                    manual ? "Manual · F5 for automatic" : "Automatic · F5 · F1–F4 for manual");
                liveLabel("liveContextNote", reason || assumption);
                activeAim = reason && aim ? {...aim, in_use:"none"} : aim;
                showAim();
                revision = frame.config_revision;
                id("liveContext").textContent = reason ? "No context" : Preview.context(frame);
                id("liveInput").textContent = frame.device === "controller" ? "Controller" : "Keyboard + mouse";
                id("liveFocus").textContent = frame.focused ? "Input active" : "Input suspended";
                id("replay").classList.toggle("noContext", !!reason);
                if (!reason) Preview.draw(frame);
                noticeRevision();
            },
            devices:function (sample) {
                var names = sample.devices.map(function (device) {
                    var kind = device.keyboard && device.mouse ? "Keyboard + mouse" : device.keyboard ? "Keyboard" : "Mouse";
                    return kind + " · " + device.name;
                });
                if (sample.report_hz > 0) names.push(Math.round(sample.report_hz) + " Hz");
                id("liveDevices").textContent = names.join("   /   ") || "No devices connected";
                id("liveDevices").hidden = false;
            }
        });
    }
}(window.kbmSettingsTransport, SettingsExamples));
