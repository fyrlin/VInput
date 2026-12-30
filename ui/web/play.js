// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
(() => {
    "use strict";
    const $ = id => document.getElementById(id);
    const modes = ["menu", "gameplay", "vehicle", "minigame"];
    let simulated = false;
    const clean = s => String(s).replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/g, "�");
    function text(id, value) {
        const s = clean(value);
        if ($(id).textContent !== s) $(id).textContent = s;
    }
    function status(label, ok = false) {
        text("connection", label);
        $("connection").classList.toggle("ready", ok);
    }
    const doubt = "Stop unconfirmed. Press F10 on the PS5 keyboard.";
    let stopDoubt = false;
    function warn(message) {
        // A later stream warning or pad_end cannot turn a failed removal into an unknown one.
        if (removed === false) message = "Removal failed. Restart the console.";
        else if (ended && removed == null) message = "Removal unconfirmed. Restart the console.";
        // Neither can a later one push away what has to be done now.
        else if (stopDoubt && message !== doubt) message = doubt + (message ? "\n" + message : "");
        text("warning", message);
        $("warning").hidden = !message;
    }
    function chips(id, values) {
        const group = $(id);
        const key = JSON.stringify(values);
        if (group.dataset.last === key) return;
        group.dataset.last = key;
        group.replaceChildren();
        if (!values) return text(id, "—");
        if (!values.length) return text(id, "None");
        for (const value of values) {
            const item = document.createElement(id === "keys" ? "kbd" : "span");
            item.textContent = clean(value.replaceAll("_", " "));
            group.appendChild(item);
        }
    }
    function mapping(e = {}) {
        e = {...e, by_hand: e.by_hand ?? selection?.by_hand};  // live frames do not say it
        const extended = !!e.context_from;
        const {manual, source, reason, assumption} = ContextStatus.describe(e);
        const context = e.context;
        const auto = extended && !manual;
        text("context", context === null ? "Waiting for the game" : ContextStatus.name(e));
        const origin = simulated ? "Simulated" : source || "Source unconfirmed";
        text("sessionSource", origin);
        $("sessionSource").dataset.kind = origin === "Simulated" ? "simulated" : source ? "game" : "unknown";
        $("sessionSource").hidden = $("sessionSource").dataset.kind === "game";  // as it should be
        // F6 comes first: without it the other keys do nothing. Older logs know no F6.
        const locked = extended && e.by_hand === false;
        $("automatic").hidden = !extended || locked;
        $("byHand").hidden = !extended || e.by_hand === undefined;
        text("byHandDoes", locked ? "Switch by hand" : "Lock on automatic");
        KeysPage.locked(extended ? e.by_hand === undefined ? undefined : locked : undefined);
        $("automatic").setAttribute("aria-current", String(auto));
        text("contextReason", reason);
        $("contextReason").hidden = !reason;
        text("contextAssumptions", assumption);
        $("contextAssumptions").hidden = !assumption;
        $("modeNote").hidden = !reason && !assumption;
        $("pedals").hidden = context !== "vehicle";
        const hotwire = context === "minigame" && ["hotwire", "lockpicking"].includes(e.minigame);
        for (const mode of modes.slice(0, 3)) $(mode).hidden = locked;
        if (extended || hotwire) $("minigame").hidden = locked;
        $("camera").hidden = context === "minigame" || context === null;
        $("hotwire").hidden = !hotwire;
        document.body.classList.toggle("hotwire", hotwire);
        KeysPage.playing(context, ContextStatus.name(e));
        for (const mode of modes) $(mode).setAttribute("aria-current", String(!auto && context === mode));
    }
    function aimRoute(e) {
        $("aimRoute").hidden = !e?.aim_status;
        if (!e?.aim_status) return text("aimRoute", "");
        const native = e.aim_status === "available" && e.aim_in_use === "native";
        const route = e.aim_in_use === "stick" ? "Stick selected" : "Camera idle";
        text("aimRoute", native ? "Native selected" : route + " · Native " + e.aim_status);
    }
    // The state of the change in the game. What turns the camera is aimRoute.
    const hooks = {
        none: "Not changed", installed: "Change in place", adopted: "Change in place, it was already there",
        unreadable: "Not changed · Memory not readable", other_code: "Not changed · Unknown version or another mod",
        mailbox_in_use: "Not changed · Memory in use", no_room: "Not changed · No free room",
        write_failed: "Change failed", removed: "Original code restored", not_removed: "Original code not restored"
    };
    let hook = null;
    function gameCamera(e) {
        hook = e?.hook ?? null;
        $("gameCamera").hidden = !hook;
        text("gameCamera", !hook ? "" : "Game camera · " + (!e.game && hook === "none" ? "Game not running" : hooks[hook] || "Unknown state"));
        gameWarning(hook === "not_removed" ? "The original game code was not restored. Close the game before playing on." : "");
    }
    function gameWarning(message) {
        text("gameWarning", message);
        $("gameWarning").hidden = !message;
    }
    const delivery = {
        no_interface: "Calculated only. The game does not receive this.",
        unknown: "The game interface has not confirmed whether it used the input.",
        no: "The game interface reports that it did not use the input.",
        yes: "The game interface reports that it used the input. Check the actual turn in the game."
    };
    function resetMeasurements() {
        $("mouseMeasured").hidden = $("mouseTotals").hidden = $("moveDetails").hidden = true;
        text("moveHint", "Waiting for a completed movement.");
        text("measuredRoute", "");
        text("movedAt", "");
        text("mouseDelivery", "Waiting for game interface status.");
        $("mouseDelivery").dataset.consumed = "unknown";
    }
    function sampleTime(e) {
        return "+" + ((e.time_us - start) / 1e6).toFixed(2) + " s";
    }
    function angles(values) {
        return values.map(n => n + "°").join(" / ");
    }
    function measured(e) {
        $("mouseMeasured").hidden = $("mouseTotals").hidden = false;
        const backend = {auto:"Auto", stick:"Stick", native:"Native"}[e.backend];
        const fallback = e.backend === "auto" && e.aim_status !== "available";
        const route = e.aim_in_use === "stick" ? (fallback ? "Stick fallback" : "Stick selected") :
                      e.aim_in_use === "native" ? "Native selected" : "Camera idle";
        text("measuredRoute", backend + " · " + route + " · Interface " + e.aim_status);
        text("mouseDelivery", delivery[e.consumed]);
        $("mouseDelivery").dataset.consumed = e.consumed;
        text("measuredAt", sampleTime(e));
        text("aimRaw", e.raw.join(" / "));
        text("aimBlocked", e.blocked.join(" / "));
        text("aimOther", e.other.join(" / "));
        text("aimSkipped", e.skipped.join(" / "));
        text("aimSent", e.sent.join(" / "));
        text("aimToGame", e.to_game.join(" / "));
        text("aimDegrees", angles(e.degrees));
        text("aimHz", e.motion_hz + " Hz");
        text("aimLost", e.usb_lost);
    }
    function movement(e) {
        $("mouseMeasured").hidden = $("moveDetails").hidden = false;
        text("moveHint", "Angles · Yaw / pitch");
        text("movedAt", sampleTime(e));
        text("moveMs", e.ms + " ms");
        text("moveReports", e.reports);
        text("moveRaw", e.raw.join(" / "));
        text("moveSent", e.sent.join(" / "));
        text("moveDegrees", angles(e.degrees));
        text("movePeak", e.peak + " counts/s");
        text("moveAfter", angles(e.after_deg));
        text("moveTail", e.stick_tail_ms === null ? "Stick unused" : e.stick_tail_ms + " ms");
    }
    function heldPosition(point) {
        $("held").setAttribute("visibility", point ? "visible" : "hidden");
        if (!point) return text("heldPoint", "—");
        // Stick coordinates have positive Y up. Both the SVG and HID bytes have Y down.
        const [x, y] = point;
        $("heldLine").setAttribute("x2", x * 50);
        $("heldLine").setAttribute("y2", -y * 50);
        $("heldRing").setAttribute("cx", x * 50);
        $("heldRing").setAttribute("cy", -y * 50);
        text("heldPoint", x.toFixed(3) + " / " + y.toFixed(3));
    }
    let fullSince, previous, rejected, latestPad;
    function sameReport(a, b) {
        return a.context === b.context && (a.minigame ?? "") === (b.minigame ?? "") &&
               a.l2 === b.l2 && a.r2 === b.r2 && ["buttons", "left", "right"].every(key =>
                   a[key].length === b[key].length && a[key].every((v, i) => v === b[key][i]));
    }
    function reportWarning(message) {
        text("reportWarning", message);
        $("reportWarning").hidden = !message;
        $("reportWarning").classList.toggle("urgent", !!rejected);
        $("controller").classList.toggle("unconfirmed", !!rejected);
    }
    // The reliable pad stream covers failures and recoveries between live samples.
    // Only pad_live can supply a fresh frame, including after a page refresh.
    function report(e) {
        if (e.confirmed === false) {
            if (!rejected || e.type !== "pad_status") rejected = e;
            const target = simulated ? "simulated controller" : "console";
            reportWarning("Controller report not confirmed. The " + target +
                          " may still hold R2 or other buttons. Release all inputs. Press F10 on the PS5 keyboard.");
            if (!stopping) status("Not confirmed");
            frame();
        } else if (e.confirmed && (rejected || (e.type === "pad" && previous && !sameReport(previous, e)))) {
            if (rejected) {
                rejected = null;
                reportWarning("A controller report was unconfirmed. A later report was accepted. Release all inputs. Press F10 on the PS5 keyboard.");
            }
            if (!stopping) status("Waiting for updates");
            frame(null, true);
        } else if (e.type === "pad_status" && e.failed && !rejected && $("reportWarning").hidden) {
            reportWarning("A controller report failed during this session. Release all inputs. Press F10 on the PS5 keyboard.");
        }
    }
    function frame(e, waiting = false) {
        KeysPage.held(e?.keys || [], e ? [e.context, ...e.layers || []] : []);
        let label = e ? "Frame · " + ContextStatus.name(e) : waiting ? "Waiting for a frame" : "No current frame";
        const pad = rejected ? (rejected.confirmed_time_us != null ? rejected : null) : e;
        if (rejected) {
            label = pad ? "Last confirmed · " + ContextStatus.name(pad) + " · +" +
                          ((pad.confirmed_time_us - start) / 1e6).toFixed(3) + " s" : "No confirmed frame";
        }
        text("frameState", label);
        if (!e && $("connection").textContent === "Live") status("Waiting for input");
        $("frameState").classList.toggle("ready", !!e);
        for (const id of ["layers", "keys", "actions"]) chips(id, e?.[id]);
        chips("buttons", pad?.buttons);
        for (const id of ["left", "right"]) {
            const [x, y] = pad?.[id] ?? [128, 128];
            const dot = $(id + "Dot");
            const scale = v => (v - 128) * 50 / (v < 128 ? 128 : 127);
            dot.setAttribute("cx", scale(x));
            dot.setAttribute("cy", scale(y));
            dot.setAttribute("visibility", pad ? "visible" : "hidden");
            text(id, pad ? x + " / " + y : "—");
        }
        for (const id of ["l2", "r2"]) {
            $(id).value = pad?.[id] ?? 0;
            text(id + "value", pad?.[id] ?? "—");
        }
        heldPosition(e?.aim_held);
        const full = e && e.context !== "minigame" && [0, 255].includes(e.right[0]) && Math.abs(e.right[1] - 128) <= 2;
        if (!full || !previous || previous.right[0] !== e.right[0] || previous.context !== e.context ||
            previous.dropped !== e.dropped || e.time_us - previous.time_us > 150000) fullSince = null;
        if (full) fullSince ??= e.time_us;
        $("full").classList.toggle("ready", !!full);
        text("full", full ? "Full · " + ((e.time_us - fullSince) / 1e6).toFixed(2) + " s" : e ? "Below full" : "—");
        previous = e;
        aimRoute(e);
        if (!e) return text("turned", "—");
        mapping(e);
        text("turned", e.turned.map(n => n.toFixed(1) + "°").join(" / "));
        text("dropped", e.dropped + " live updates dropped");
    }

    let token = new URLSearchParams(location.hash.slice(1)).get("token");
    if (location.hash) history.replaceState(null, "", location.pathname);
    try {
        if (token) sessionStorage.setItem("kbm.diag", token);
        else token = sessionStorage.getItem("kbm.diag");
    } catch (_) { /* Private link still works without storage. */ }
    const request = {headers: {"X-KBM-Token": token}, cache: "no-store", redirect: "error"};
    let start, limit, lastLive, removed, ended, stopping, lastPacket, stale, stopTimer;
    let selection;
    function unconfirmed() {
        if (stopping && !ended && removed == null) { stopDoubt = true; warn(doubt); }
    }
    function stopRequested(elapsed) {
        if (stopping || ended || removed != null) return;
        $("stop").disabled = stopping = true;
        sensitivityEnabled();
        status("Stop requested");
        frame();
        if (elapsed >= 2000) unconfirmed();
        else stopTimer = setTimeout(unconfirmed, 2000 - elapsed);
    }
    function finishReports() {
        clearTimeout(stopTimer);
        $("stop").disabled = $("limit").hidden = true;
        settingsClosed("Session ended");
        rejected = null;
        reportWarning("");
        frame();
    }
    $("stop").onclick = async () => {
        stopRequested(0);
        try {
            const reply = await fetch("/api/stop", {...request, method: "POST"});
            if (!reply.ok) unconfirmed();
        } catch (_) { unconfirmed(); }
    };
    // Shown as in use only once the program says so.
    // Nothing to say before the first change: the numbers themselves are what is in use.
    let saveFailed = false, touched = false, stored = false, settled = false;
    function showInUse() {
        sensitivityState(saveFailed ? "Couldn’t save on PS5" : !touched ? "" : stored ? "Saved" : "In use", saveFailed);
        settled = true;
    }
    function saved(ok) {
        saveFailed = !ok;
        stored = ok;
        touched ||= !ok;
        if (settled) showInUse();
        KeysPage.saved(ok);
    }
    function notice(id, problem) {
        text(id, problem);
        $(id).hidden = !problem;
    }
    let sensitivityOpen = false, wanted = null, wantedTimer;
    const sensitivityInputs = ["normalRange", "normalNumber", "aimRange", "aimNumber", "sensitivityReset"];
    function sensitivityState(message, failed = false) {
        settled = false;
        text("sensitivityState", message);
        $("sensitivityState").classList.toggle("failed", failed);
    }
    function sensitivityEnabled() {
        const on = sensitivityOpen && !stopping && !ended && removed == null;
        for (const id of sensitivityInputs) $(id).disabled = !on;
        KeysPage.enable(on);
    }
    function settingsClosed(why) {
        clearTimeout(wantedTimer);
        wanted = null;
        sensitivityOpen = false;
        sensitivityEnabled();
        sensitivityState(why);
        KeysPage.closed(why);
    }
    const standard = [1.7, 1.2];  // as play_defaults() in pad_test.hpp
    function showSensitivity(normal, aim) {
        $("normalRange").value = $("normalNumber").value = normal;
        $("aimRange").value = $("aimNumber").value = aim;
        $("sensitivityReset").classList.toggle("atDefault", normal === standard[0] && aim === standard[1]);
    }
    function sensitivityInUse(e) {
        $("sensitivity").hidden = false;
        // An answer to an earlier change must not move what was chosen since.
        if (wanted && (Math.abs(wanted[0] - e.normal) > .0004 || Math.abs(wanted[1] - e.aim) > .0004)) return;
        clearTimeout(wantedTimer);
        wanted = null;
        showSensitivity(+e.normal.toFixed(3), +e.aim.toFixed(3));
        stored = false;
        showInUse();
    }
    async function sendSensitivity(normal, aim) {
        const values = [normal, aim].map(v => Math.round(Number(v) * 1000) / 1000);
        if (!values.every(v => v >= .1 && v <= 5)) return sensitivityState("Use values from 0.1 to 5", true);
        showSensitivity(...values);
        const mine = wanted = values;
        touched = true;
        sensitivityState("Sending");
        clearTimeout(wantedTimer);
        const failed = () => { if (wanted === mine) sensitivityState("Not confirmed. The old values may still be in use.", true); };
        wantedTimer = setTimeout(failed, 3000);
        try {
            const reply = await fetch("/api/sensitivity/" + values.join("/"), {...request, method: "POST"});
            if (!reply.ok) failed();
        } catch (_) { failed(); }
    }
    for (const name of ["normal", "aim"]) {
        const range = $(name + "Range"), number = $(name + "Number");
        // What is being typed or dragged is neither in use nor saved.
        range.oninput = () => { number.value = range.value; number.oninput(); };
        number.oninput = () => { if (settled) sensitivityState(""); };
        range.onchange = number.onchange = event => {
            (event.target === range ? number : range).value = event.target.value;
            sendSensitivity($("normalNumber").value, $("aimNumber").value);
        };
    }
    $("sensitivityReset").onclick = () => { $("normalRange").focus(); sendSensitivity(...standard); };
    KeysPage.connect(async own => {
        try {
            return (await fetch("/api/keys", {...request, method: "POST", body: JSON.stringify(own)})).ok;
        } catch (_) { return false; }
    });
    function receive(e) {
        if (e.viewer_warning) return warn(e.viewer_warning);
        if (e.viewer_hotwire) { $("minigame").hidden = selection?.by_hand === false; return; }
        if (Number.isFinite(e.viewer_stop_ms)) return stopRequested(e.viewer_stop_ms);
        if (e.viewer_control_warning) {
            text("controlWarning", e.viewer_control_warning);
            $("controlWarning").hidden = false;
            if ($("profile").textContent.startsWith("Waiting for profile")) text("profile", "Profile unconfirmed");
            return;
        }
        if (typeof e.viewer_sensitivity === "boolean") {
            sensitivityOpen = e.viewer_sensitivity;
            sensitivityEnabled();
            return;
        }
        if (e.viewer_profile) return text("profile", e.viewer_profile);
        if (typeof e.viewer_control === "boolean") {
            $("stop").disabled = !e.viewer_control || stopping || ended || removed != null;
            return;
        }
        if (e.type === "pad_hello") {
            simulated = /^simulated(?: desktop)?$/i.test(e.system);
            touched = false;
            notice("saveWarning", "");
            notice("kept", e.settings && !["console", "none"].includes(e.settings) ?
                "Couldn’t read the settings saved on the PS5. Using those from the PC, or the defaults." : "");
            start = e.time_us;
            limit = e.seconds;
            text("clockLabel", limit ? "left" : "");
            resetMeasurements();
            clearTimeout(stopTimer);
            selection = latestPad = null;
            $("stop").disabled = true;
            ended = stopping = stale = stopDoubt = false;
            removed = null;
            lastLive = performance.now();
            rejected = null;
            reportWarning("");
            warn("");
            $("controlWarning").hidden = true;
            gameCamera(null);
            wanted = null;
            sensitivityOpen = false;
            sensitivityEnabled();
            $("sensitivity").hidden = true;
            KeysPage.reset();
            saved(true);
            $("minigame").hidden = true;
            mapping();
            frame();
            status("Connected", true);
            text("removal", "Waiting for controller");
            $("removal").classList.remove("ready");
            text("profile", "Built-in profile");
            $("profileProblem").hidden = true;
            text("dropped", "—");
        }
        // A reliable update can outlive a dropped sample. Never let a delayed
        // sample restore the old state or move the countdown backwards.
        if (e.type === "pad" || e.type === "pad_live") {
            if (latestPad && e.time_us < latestPad.time_us) return;
            if (previous && e.time_us < previous.time_us) return;
            if (e.type === "pad") latestPad = e;
            else if (e.time_us === latestPad?.time_us && e.confirmed !== false &&
                     (latestPad.confirmed === false || (latestPad.confirmed && !sameReport(latestPad, e)))) return;
        }
        if (start != null && removed == null && !ended && e.time_us != null) {
            const passed = (e.time_us - start) / 1e6;
            const left = limit ? Math.max(0, Math.ceil(limit - passed)) : Math.floor(passed);  // without a limit it counts up
            text("clock", Math.floor(left / 60) + ":" + String(left % 60).padStart(2, "0"));
            $("limit").hidden = !limit || left > 60;
        }
        switch (e.type) {
        case "pad_aim": measured(e); break;
        case "pad_move": movement(e); break;
        case "pad_camera": gameCamera(e); break;
        case "pad_sensitivity": sensitivityInUse(e); break;
        case "pad_keys": KeysPage.inUse(e); break;
        case "pad_saved":
            saved(e.ok);
            notice("saveWarning", e.ok ? "" : "Couldn’t save on PS5: " + e.text +
                   ". Changes work this session. Older PS5 settings may return next time. Fix the problem, then change a setting to retry.");
            break;
        case "pad_added":
            text("removal", !e.ok ? "Controller unavailable" :
                simulated ? "Simulated controller added" : "Controller added · Check user on TV");
            if (!e.ok) warn(e.text);
            break;
        case "pad_context":
            selection = e;
            mapping(e);
            if (!rejected && !stopping) status(e.context === null ? "Waiting for the game" : "Waiting for input");
            frame(null, true);
            break;
        case "pad_live":
            if (e.confirmed === false) return report(e);
            // A sample from the previous mapping cannot confirm a new selection.
            if (selection && e.time_us < selection.time_us) break;
            if (selection && (e.confirmed || e.time_us === selection.time_us) &&
                (e.context !== selection.context || e.context_from !== selection.context_from ||
                 (e.minigame || "") !== (selection.minigame || ""))) break;
            report(e);
            if (stopping || rejected) break;
            if ("minigame" in e && selection?.by_hand !== false) $("minigame").hidden = false;
            lastLive = performance.now();
            stale = false;
            status(e.context === null ? "Waiting for the game" : "Live", e.context !== null);
            frame(e);
            break;
        case "gone":
            if (removed == null && !ended) frame();
            break;
        case "pad_config":
            if (e.ok) frame();
            if (!e.ok && !KeysPage.rejected(e.text)) {
                if (wanted) {
                    clearTimeout(wantedTimer);
                    wanted = null;
                    sensitivityState("Not possible: " + e.text, true);
                } else {
                    text("profileProblem", "The mod did not accept the settings file: " + e.text);
                    $("profileProblem").hidden = false;
                }
            }
            if (e.ok && e.text !== "sensitivity" && e.text !== "keys") $("profileProblem").hidden = true;
            if (!e.ok || (e.text !== "sensitivity" && e.text !== "keys")) text("profile", "Profile #" + e.id + (e.ok ? " applied" : " rejected · " + e.text));
            break;
        case "pad":
        case "pad_status": report(e); break;
        case "error": warn(e.where + " · " + e.text); break;
        case "pad_removed":
            removed = e.ok;
            stopDoubt = false;
            finishReports();
            status(removed ? "Ending" : "Removal failed");
            text("removal", removed ? "Controller removed" : "Removal failed");
            $("removal").classList.toggle("ready", removed);
            if (!removed) warn();
            else if ($("warning").textContent.startsWith("Stop unconfirmed")) warn("");
            break;
        case "pad_end": {
            ended = true;
            finishReports();
            const restored = !hook || hook === "removed";
            status(!removed ? "Incomplete" : restored ? "Finished" : "Controller removed · Check the game", removed && restored);
            if (!removed) warn();
            if (!restored) gameWarning("No confirmation that the original game code was restored. Close the game before playing on.");
            break;
        }
        }
    }
    async function connect(retry = 500) {
        const controller = new AbortController();
        let finished = false, warning;
        lastPacket = performance.now();
        const watch = setInterval(() => {
            const now = performance.now();
            if (now - lastPacket > 6000) controller.abort();
            if (!ended && removed == null && !stale && now - lastLive > 1000) {
                stale = true;
                frame();
                if (!stopping && !rejected) status("Waiting for updates");
            }
        }, 250);
        try {
            const reply = await fetch("/api/stream", {...request, signal: controller.signal});
            if (reply.status === 403) {
                finished = true;
                status("Expired link");
                return warn("Open the latest private viewer link.");
            }
            if (!reply.ok) throw Error();
            const reader = reply.body.getReader(), decoder = new TextDecoder();
            let pending = "";
            while (true) {
                const {done, value} = await reader.read();
                if (done) break;
                lastPacket = performance.now();
                const lines = (pending + decoder.decode(value, {stream:true})).split("\n");
                pending = lines.pop();
                if (pending.length > 65536) throw Error();
                for (const line of lines) if (line) {
                    const e = JSON.parse(line);
                    if (e.viewer_warning) warning = e.viewer_warning;
                    receive(e);
                }
            }
            finished = ended || !!warning;
            if (!ended) status("Disconnected");
        } catch (_) {
            if (!ended) status("Disconnected");
        } finally {
            clearInterval(watch);
            controller.abort();
            frame();
            $("stop").disabled = true;
            settingsClosed(ended ? "Session ended" : "Not connected");
            if (!finished && !ended) {
                if (removed == null) warn(limit === 0 ? "Connection lost. This page can’t reconnect or tell whether the mod is running. " +
                                              "To change keys or sensitivity again, press F10 on the PS5 keyboard, then restart the mod from the PC." :
                                              "Connection lost. Release all inputs. Check controller removal.");
                setTimeout(() => connect(Math.min(retry * 2, 8000)), retry);
            }
        }
    }
    frame();
    if (token) connect();
    else {
        status("Offline");
        warn("Open the private link printed by the viewer.");
    }
})();
