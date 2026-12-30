// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

// The keys on the play page: what each one does, drawn as a keyboard, and changing them.
// `inUse` is what the program last said it uses. Only that is shown as in use.
var KeysPage = (function (examples, client, padButtons) {
    "use strict";
    const {contexts, layers, triggers, keys: known, max_keys_per_action: most} = examples.description;
    const defaults = examples.read.config.bindings;
    const $ = id => document.getElementById(id);
    // What play can switch to
    const groups = [["On foot", [["gameplay", "On foot"], ["aiming", "Aiming"], ["weapon_wheel", "Weapon wheel"], ["parachute", "Parachute"]]],
        ["Vehicles", [["vehicle", "Car"], ["motorcycle", "Motorcycle"], ["bicycle", "Bicycle"], ["boat", "Boat"], ["helicopter", "Helicopter"],
            ["plane", "Plane"], ["radio", "Radio menu"]]],
        ["Screens", [["menu", "Menu"], ["map", "Map"], ["minigame", "Hotwiring"]]]];
    const shown = groups.flatMap(([, list]) => list);
    const scopes = Object.fromEntries(shown.map(([id]) => [id, {actions: [...contexts, ...layers].find(s => s.id === id).actions
        .map(a => ({...a, label: a.label.replace("Directional pad", "D-pad")}))}]));
    // The play program takes these for itself, in every mode.
    const taken = {F1: "Menu mode", F2: "On foot mode", F3: "Car mode", F4: "Hotwire mode", F5: "Auto mode", F10: "Stop"};
    let locked;  // true: F1 to F5 do nothing before F6. Undefined: a session without F6, where it is a key like any other
    const asleep = key => locked && /^F[1-5]$/.test(key);
    // No button of their own, but they do something.
    const special = {drag_map: "Pulls the map", minigame_recentre: "Centres the stick", precise: "Slows walking", pressure: "Sets the trigger",
        nothing: "Blocks the key"};
    const names = {Grave: "`", Minus: "-", Equals: "=", LeftBracket: "[", RightBracket: "]", Backslash: "\\", Semicolon: ";",
        Apostrophe: "'", Comma: ",", Period: ".", Slash: "/", LShift: "Shift", RShift: "R Shift", LCtrl: "Ctrl", RCtrl: "R Ctrl",
        LAlt: "Alt", RAlt: "R Alt", CapsLock: "Caps", Backspace: "Back", PageUp: "PgUp", PageDown: "PgDn", Insert: "Ins", Delete: "Del",
        Up: "↑", Down: "↓", Left: "←", Right: "→", KpPlus: "Num +", KpMinus: "Num -", KpMultiply: "Num *", KpDivide: "Num /",
        KpPeriod: "Num .", KpEnter: "Num Enter", LMB: "Left button", RMB: "Right button", MMB: "Middle button", Mouse4: "Side button 1",
        Mouse5: "Side button 2", WheelUp: "Wheel up", WheelDown: "Wheel down"};
    // For a key with a line for each way of pressing. The full name is in its title and in the list.
    const brief = {"Weapon wheel": "Wheel", "Pick up item": "Pick up", "Draw / holster weapon": "Holster"};
    const label = key => names[key] || key.replace(/^Kp/, "Num ");
    const short = {LMB: "Left", MMB: "Middle", RMB: "Right", Mouse4: "Side 1", Mouse5: "Side 2", KpEnter: "Enter"};  // in the drawing
    // Each row fills the same width. A number is a gap.
    const boards = {
        mainKeys: [["Esc", 1, "F1", "F2", "F3", "F4", .5, "F5", "F6", "F7", "F8", .5, "F9", "F10", "F11", "F12"],
            ["Grave", ..."1234567890", "Minus", "Equals", ["Backspace", 2]],
            [["Tab", 1.5], ..."QWERTYUIOP", "LeftBracket", "RightBracket", ["Backslash", 1.5]],
            [["CapsLock", 1.75], ..."ASDFGHJKL", "Semicolon", "Apostrophe", ["Enter", 2.25]],
            [["LShift", 2.25], ..."ZXCVBNM", "Comma", "Period", "Slash", ["RShift", 2.75]],
            [["LCtrl", 1.5], 1, ["LAlt", 1.5], ["Space", 7], ["RAlt", 1.5], 1, ["RCtrl", 1.5]]],
        moreKeys: [["Insert", "Home", "PageUp"], ["Delete", "End", "PageDown"], [1, "Up", 1], ["Left", "Down", "Right"]],
        numberKeys: [["KpDivide", "KpMultiply", "KpMinus", "KpPlus"], ["Kp7", "Kp8", "Kp9", "KpPeriod"], ["Kp4", "Kp5", "Kp6", "Kp0"], ["Kp1", "Kp2", "Kp3", "KpEnter"]],
        mouseKeys: [["LMB", "MMB", "RMB"], ["WheelUp", "Mouse5"], ["WheelDown", "Mouse4"]]
    };
    let own = {}, inUse = {}, open = false, allowed = false, sending = false, timer, undo = [], send = () => {};
    let resetAsked = 0, resetTimer;
    let scope = "gameplay", selected = null, adding = null, chosenBySpace = false, editable = true, held = new Set(), heldIn = [], saveFailed = false, mode = [];
    let touched = false, stored = false, settled = false;  // changed here, kept on the PS5, showing what is in use

    const copy = client.copy;
    const same = (a, b) => JSON.stringify(sorted(a)) === JSON.stringify(sorted(b));
    function sorted(all) {  // the order of modes and actions means nothing
        return Object.keys(all).sort().filter(s => Object.keys(all[s]).length)
            .map(s => [s, Object.keys(all[s]).sort().map(a => [a, all[s][a]])]);
    }
    const bound = (action, where = scope) => own[where]?.[action] ?? defaults[where][action] ?? [];
    const changed = action => own[scope]?.[action] !== undefined;
    const labelOf = action => scopes[scope].actions.find(a => a.id === action)?.label ?? action;
    function button(action) {
        const row = padButtons.find(b => b.action === action && (b.context === scope || b.layer === scope) && (b.layer ?? b.context) === scope);
        return row?.button.replace(/^(Left|Right)Stick(.*)$/, (_, side, way) => side + " stick " + way.toLowerCase())
            .replace(/^(Up|Down|Left|Right)$/, "D-pad $1").replace("+", " + ");
    }
    // Those that are named after a button of the controller press just that one.
    const direct = action => /^(tap|hold)_|^(left|right)_stick_/.test(action) && "Controller button";
    const effect = action => button(action) || special[action] || direct(action);
    function describe(text) {
        const b = client.binding(text), how = triggers.find(t => t.id === b.on);
        return (b.with ? label(b.with) + " + " : "") + label(b.key) + (b.on === "press" ? "" : " · " + how.label.toLowerCase());
    }
    function way(text) {
        const b = client.binding(text);
        return (b.with ? label(b.with) + " + " : "") + ({press: "", short: "Tap: "}[b.on] ?? triggers.find(t => t.id === b.on).label + ": ");
    }
    function on(key) {  // [action, binding] for everything this key does here
        return scopes[scope].actions.flatMap(a => bound(a.id).filter(t => client.binding(t).key === key).map(t => [a.id, t]));
    }
    function alsoUsed(action, text) {
        return scopes[scope].actions.filter(a => a.id !== action && bound(a.id).includes(text)).map(a => a.label);
    }
    function add(parent, tag, css, text) {
        const el = document.createElement(tag);
        if (css) el.className = css;
        if (text !== undefined) el.textContent = text;
        parent.append(el);
        return el;
    }
    function state(message, failed = false) {
        settled = false;
        $("keysState").textContent = message;
        $("keysState").classList.toggle("failed", failed);
    }

    // Nothing to say before the first change: the keys themselves are what is in use.
    function showInUse() {
        state(saveFailed ? "Couldn’t save on PS5" : !touched ? "" : stored ? "Saved" : "In use", saveFailed);
        settled = true;
    }
    // Presses belong to the keys that are being played with, not to those that are being looked at.
    const isDown = key => heldIn.includes(scope) && held.has(key);
    const nameOf = id => shown.find(([s]) => s === id)[1];
    function drawFor() {
        const [context, name] = mode, elsewhere = context && context !== scope && !heldIn.includes(scope);
        $("keysFor").textContent = elsewhere ? "Keys for: " + nameOf(scope) + ". Now playing: " + name + "." : "";
        $("keysFor").hidden = !elsewhere;
    }

    // ---- Changes. Each one goes out at once, and comes back as `inUse`.
    let refused = () => {};  // puts the list of steps right when the program says no
    async function submit(next, onRefusal) {
        own = next;
        refused = onRefusal;
        for (const s of Object.keys(own)) if (!Object.keys(own[s]).length) delete own[s];
        sending = touched = true;
        state("Sending");
        draw();
        clearTimeout(timer);
        const mine = own, failed = () => { if (sending && own === mine) reject("Not confirmed. The old keys may still be in use."); };
        timer = setTimeout(failed, 3000);
        if (!await send(copy(own))) failed();
    }
    function edit(change) {
        const next = copy(own), step = [];
        change(next);
        for (const s of new Set([...Object.keys(own), ...Object.keys(next)]))
            for (const a of new Set([...Object.keys(own[s] || {}), ...Object.keys(next[s] || {})]))
                if (JSON.stringify(own[s]?.[a]) !== JSON.stringify(next[s]?.[a])) step.push([s, a, own[s]?.[a], next[s]?.[a]]);
        if (!step.length) return;
        undo.push(step);
        submit(next, () => { undo = undo.filter(u => u !== step); });
    }
    // Takes back that change only. What was set in the game since then stays.
    function takeBack() {
        const step = undo.pop(), next = copy(own);
        let done = 0;
        for (const [s, a, before, after] of step) {
            if (JSON.stringify(next[s]?.[a]) !== JSON.stringify(after)) continue;
            if (before) (next[s] ??= {})[a] = before;
            else delete next[s][a];
            ++done;
        }
        if (!done) { state("Nothing to undo: these keys were changed again since"); return draw(); }
        submit(next, () => undo.push(step));
    }
    const set = (action, list) => edit(next => { (next[scope] ??= {})[action] = list; });
    function reject(why) {
        clearTimeout(timer);
        sending = false;
        own = copy(inUse);
        refused();
        state(why, true);
        draw();
    }
    function fits(key, trigger) {
        const how = triggers.find(t => t.id === trigger);
        return (!/^Wheel/.test(key) || how.wheel) && (!how.pointer_only || /^(LMB|RMB|MMB|Mouse[45])$/.test(key));
    }
    function assign(action, key, trigger, hold) {
        if (!open) return;
        if (taken[key] || taken[hold]) return state(label(taken[key] ? key : hold) + " belongs to the program: " + (taken[key] || taken[hold]), true);
        if (!fits(key, trigger)) return state("That key cannot do this: " + triggers.find(t => t.id === trigger).label, true);
        if (hold === key) return state("Choose two different keys", true);
        const text = (hold ? hold + "+" : "") + key + (trigger === "press" ? "" : ":" + trigger), list = bound(action);
        selected = key;
        if (list.includes(text)) state("Already set");
        else if (list.length >= most) state("At most " + most + " keys for one action. Remove one first.", true);
        else set(action, [...list, text]);
        if (adding) stopAdding();
        else draw();
    }
    function stopAdding() {  // back to where it began
        const action = adding;
        adding = null;
        draw();
        document.querySelector(`[data-action="${action}"] .add`)?.focus();
    }
    const remove = (action, text) => set(action, bound(action).filter(t => t !== text));

    // ---- Drawing
    const search = () => $("keySearch").value.trim().toLowerCase();
    const matches = name => name.toLowerCase().includes(search());
    function options(select, list, value) {
        select.replaceChildren(...list.map(([id, text]) => new Option(text, id)));
        select.value = value;
    }
    function chip(parent, action, text, name) {
        const el = add(parent, "span", "binding"), others = alsoUsed(action, text);
        add(el, "span", "", name);
        if (others.length) el.title = "The same key also does: " + others.join(", ");
        const x = add(el, "button", "remove", "×");
        x.disabled = !open;
        x.setAttribute("aria-label", "Remove " + describe(text) + " from " + labelOf(action));
        x.onclick = () => remove(action, text);
    }
    function drawBoards() {
        for (const [id, rows] of Object.entries(boards)) $(id).replaceChildren(...rows.map(row => {
            const line = document.createElement("div");
            line.className = "keyRow";
            for (const item of row) {
                const [key, width] = Array.isArray(item) ? item : typeof item === "number" ? [null, item] : [item, 1];
                const el = add(line, key ? "button" : "i", key ? "key" : "");
                el.style.flex = width + " 1 0";
                if (!key) continue;
                const does = on(key), live = does.filter(([a]) => effect(a));
                const text = taken[key] || does.map(([a]) => labelOf(a) + (effect(a) ? "" : " (does nothing yet)")).join(", ");
                el.dataset.key = key;
                add(el, "b", "", short[key] || label(key));
                // Where the way of pressing decides, each way has its line.
                const ways = new Set(live.map(([, t]) => way(t)));
                if (taken[key] || ways.size < 2) add(el, "span", "", taken[key] || [...new Set(live.map(([a]) => labelOf(a)))].join(", "));
                else for (const [a, t] of live) add(el, "span", "way", way(t) + (brief[labelOf(a)] || labelOf(a)));
                const mine = does.some(([a]) => changed(a));
                el.title = label(key) + (text ? ": " + text : ": nothing") + (mine ? ". Changed by you" : "");
                el.setAttribute("aria-label", el.title);
                el.setAttribute("aria-pressed", String(selected === key));
                el.classList.toggle("used", live.length > 0);
                el.classList.toggle("own", mine);
                el.classList.toggle("taken", key in taken && !asleep(key));
                el.classList.toggle("down", isDown(key));
                el.classList.toggle("other", !adding && !!search() && !does.some(([a]) => matches(labelOf(a))));
                el.onclick = () => {
                    if (adding) return assign(adding, key, $("addTrigger").value, $("addHold").value);
                    selected = selected === key ? null : key;
                    draw();
                    document.querySelector(`[data-key="${key}"]`).focus();
                    if (selected) $("keyDetails").scrollIntoView({block: "nearest"});
                };
            }
            return line;
        }));
        // The number pad only where it is of use
        $("numberKeys").hidden = !adding && !boards.numberKeys.flat().some(k => k === selected || on(k).length);
    }
    function drawKey() {
        const box = $("keyDetails"), what = scope + " " + selected;
        const picked = box.dataset.what === what && box.querySelector("select")?.value || "";  // not lost to news from the game
        box.dataset.what = what;
        box.replaceChildren();
        box.hidden = !selected || !!adding;
        if (box.hidden) return;
        const close = add(add(box, "h3", "", label(selected)), "button", "", "Close"), key = selected;
        close.onclick = () => { selected = null; draw(); document.querySelector(`[data-key="${key}"]`).focus(); };
        if (taken[selected]) return add(box, "p", "", taken[selected] + (asleep(selected) ? ", after F6" : "") + ". The mod needs this key, so it cannot be changed.");
        for (const [action, text] of on(selected)) {
            const line = add(box, "div", "does");
            add(line, "strong", "", labelOf(action));
            add(line, "span", "", effect(action) || "Does nothing yet");
            chip(line, action, text, describe(text));
        }
        const line = add(box, "div", "does"), pick = add(line, "select"), go = add(line, "button", "", "Add");
        pick.setAttribute("aria-label", "Action for " + label(selected));
        options(pick, [["", "Add an action"], ...scopes[scope].actions.map(a => [a.id, a.label])], picked);
        pick.disabled = go.disabled = !open;
        go.onclick = () => { const action = pick.value; pick.value = ""; if (action) assign(action, selected, "press", ""); };
    }
    function drawAction(a) {
        const line = document.createElement("div");
        line.className = "action";
        line.classList.toggle("own", changed(a.id));
        line.dataset.action = a.id;
        add(line, "span", "", a.label).title = effect(a.id) || "";
        const list = add(line, "div", "bindings");
        for (const text of bound(a.id)) chip(list, a.id, text, describe(text));
        if (changed(a.id)) {
            const back = add(list, "button", "", "Default");
            back.disabled = !open;
            back.setAttribute("aria-label", "Default keys for " + a.label);
            back.onclick = () => edit(next => { delete next[scope][a.id]; });
        }
        const plus = add(list, "button", "add", "+");
        plus.disabled = !open;
        plus.title = "Add a key";
        plus.setAttribute("aria-label", "Add a key to " + a.label);
        plus.onclick = () => { adding = a.id; if (!sending) showInUse(); draw(); $("adding").scrollIntoView({block: "nearest"}); $("adding").focus({preventScroll: true}); };
        return line;
    }
    function drawActions() {
        const found = scopes[scope].actions.filter(a => matches(a.label)), live = found.filter(a => effect(a.id));
        $("keyEditor").classList.toggle("searching", !!search());
        $("actionList").replaceChildren();
        if (!found.length) add($("actionList"), "p", "", "No action with this name here. Try another mode above.");
        for (const [title, list] of [["", live.filter(a => !direct(a.id))], ["Controller buttons", live.filter(a => direct(a.id))],
            ["These do nothing yet", found.filter(a => !effect(a.id))]]) {
            if (!list.length) continue;
            if (title) add($("actionList"), "h3", "", title);
            add($("actionList"), "div", title === "Controller buttons" ? "actions small" : "actions").append(...list.map(drawAction));
        }
    }
    function draw() {
        const had = document.activeElement, focused = had?.closest("#keyEditor") && had.getAttribute("aria-label");
        $("keyModes").replaceChildren(...groups.map(([title, list]) => {
            const row = document.createElement("div");
            row.setAttribute("role", "group");
            row.setAttribute("aria-label", title);
            for (const [id, name] of list) {
                const b = add(row, "button", "", name);
                b.dataset.scope = id;
                b.classList.toggle("own", Object.keys(own[id] || {}).length > 0);
                b.title = b.matches(".own") ? "Changed by you" : "";
                b.setAttribute("aria-pressed", String(scope === id));
                b.onclick = () => { scope = id; adding = selected = null; draw(); document.querySelector(`[data-scope="${id}"]`).focus(); };
            }
            return row;
        }));
        $("adding").hidden = !adding;
        if (adding) $("addingWhat").textContent = "Press or click the new key for “" + labelOf(adding) + "”";
        $("keysUndo").disabled = !open || sending || !undo.length;
        $("keysUndo").hidden = !undo.length;
        $("keysReset").disabled = !open;
        $("keysReset").hidden = !Object.keys(own).length;
        $("keyEditor").classList.toggle("choosing", !!adding);
        drawFor();
        drawBoards();
        drawKey();
        drawActions();
        if (focused && !document.activeElement?.closest("#keyEditor"))
            document.querySelector(`#keyEditor [aria-label="${CSS.escape(focused)}"]`)?.focus({preventScroll: true});
        if (had?.hidden) document.querySelector("#keyModes [aria-pressed=true]").focus({preventScroll: true});
    }

    options($("addTrigger"), triggers.map(t => [t.id, t.label]), "press");
    options($("addHold"), [["", "No other key"], ...known.filter(k => k.can_hold && !taken[k.name]).map(k => [k.name, label(k.name)])], "");
    $("addCancel").onclick = stopAdding;
    $("keySearch").oninput = () => { selected = null; drawBoards(); drawKey(); drawActions(); };
    $("keySearch").onkeydown = e => {  // from the search straight to what was found
        const first = e.key === "Enter" && search() && document.querySelector("#actionList [aria-label^=\"Add a key\"]");
        if (first) { e.preventDefault(); first.focus(); }
    };
    $("keysUndo").onclick = takeBack;
    function askReset(yes) {
        clearTimeout(resetTimer);
        resetAsked = yes ? Date.now() : 0;
        $("keysReset").textContent = yes ? "Press again to reset" : "Reset all modes";
        if (yes) resetTimer = setTimeout(askReset, 5000, false);
    }
    $("keysReset").onkeydown = e => { if (e.repeat) e.preventDefault(); };  // so is a key that is held down
    $("keysReset").onclick = () => {
        if (!resetAsked) return askReset(true);
        if (Date.now() - resetAsked < 800) return;  // a double click is one decision
        askReset(false);
        edit(next => { for (const s of Object.keys(next)) delete next[s]; });
    };
    $("keysReset").onblur = () => askReset(false);
    // Only on narrow screens; wide ones always show it
    $("showBoards").onclick = () => {
        const on = $("keyEditor").classList.toggle("withBoards");
        $("showBoards").textContent = on ? "Hide keyboard" : "Show keyboard";
        $("showBoards").setAttribute("aria-expanded", String(on));
    };
    document.addEventListener("keydown", e => {
        // One that is held down is one press. The next button may already have the focus.
        if (e.repeat && ["Enter", "Space"].includes(e.code) && e.target.closest?.("button")) return e.preventDefault();
        if (!adding || e.target.tagName === "SELECT" || e.target.tagName === "INPUT") return;
        // Whoever went on to something else is not choosing a key any more.
        if (e.target.closest?.("header, #sensitivity, #keyModes, .keyTools, #actionList")) return;
        if (e.repeat) return e.preventDefault();
        const key = client.physicalKey(e.code);
        // Esc and the keys that work the buttons here can still be chosen by a click.
        if (key === "Esc") { stopAdding(); return e.preventDefault(); }
        if (key === "Tab" || !known.some(k => k.name === key)) return;
        // On another button, Enter and Space press that one.
        if ((key === "Enter" || key === "Space") && e.target.closest?.("button")) return;
        e.preventDefault();
        chosenBySpace = key === "Space";
        assign(adding, key, $("addTrigger").value, $("addHold").value);
    });
    // A Space just chosen as a key would also click the button that has the focus.
    document.addEventListener("keyup", e => { if (e.code === "Space" && chosenBySpace) { chosenBySpace = false; e.preventDefault(); } });
    draw();

    return {
        connect(sender) { send = sender; },
        reset() { open = allowed = sending = touched = stored = false; clearTimeout(timer); undo = []; adding = null; $("keyEditor").hidden = true; },
        enable(yes) { allowed = yes; yes = yes && editable; if (open !== yes) { open = yes; if (!yes) adding = null; draw(); } },
        inUse(e) {
            $("keyEditor").hidden = false;
            editable = e.layout === "standard";  // the defaults here are of that one
            open = allowed && editable;
            if (!open) adding = null;
            inUse = e.own;
            if (sending && !same(own, inUse)) return;  // an answer to an earlier change
            clearTimeout(timer);
            own = copy(inUse);
            sending = stored = false;
            if (editable) showInUse();
            else state("Only the standard layout can be shown and changed here", true);
            draw();
        },
        saved(ok) { saveFailed = !ok; stored = ok; touched ||= !ok; if (settled) showInUse(); },
        playing(context, name) { mode = [context, name]; drawFor(); },
        locked(now) {
            if (locked === now) return;
            locked = now;
            if (now === undefined) delete taken.F6;
            else taken.F6 = "Manual switch";
            draw();
        },
        rejected(why) { const mine = sending; if (mine) reject("Not possible: " + why); return mine; },
        closed(why) { clearTimeout(timer); sending = false; state(why); },
        held(list, where) {
            if (list.length === held.size && list.every(k => held.has(k)) && where.length === heldIn.length && where.every(w => heldIn.includes(w))) return;
            held = new Set(list);
            heldIn = where;
            drawFor();
            for (const el of document.querySelectorAll("#keyEditor [data-key]")) el.classList.toggle("down", isDown(el.dataset.key));
        }
    };
}(SettingsExamples, SettingsClient, PadButtons));
