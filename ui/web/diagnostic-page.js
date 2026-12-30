// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
(() => {
    "use strict";
    const $ = id => document.getElementById(id);
    const cards = new Map(), dash = "—";
    const hex = (n, width) => n.toString(16).padStart(width, "0");
    const safe = s => String(s).replace(/[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/g, "�");
    function set(el, value) {
        const s = safe(value ?? dash);
        if (el.textContent !== s) el.textContent = s;
    }
    function problem(message) {
        set($("problem"), message);
        $("problem").hidden = !message;
    }
    function source(label, style = "") {
        set($("source"), label);
        $("source").className = style;
    }
    function fields(parent, values) {
        parent.replaceChildren();
        if (!values.length) set(parent, "None");
        for (const value of values) {
            const el = document.createElement("kbd");
            set(el, value);
            parent.appendChild(el);
        }
    }

    function create(d) {
        const info = d.info;
        const el = $("card").content.firstElementChild.cloneNode(true);
        const part = name => el.querySelector("." + name);
        el.dataset.id = info.id;
        set(el.querySelector("h3"), hex(info.vendor, 4) + ":" + hex(info.product, 4));
        set(part("id"), "Device " + info.id);
        const details = el.querySelector("details");
        details.open = true;
        set(el.querySelector("summary"), info.interfaces.length + (info.interfaces.length === 1 ? " interface" : " interfaces"));
        const body = el.querySelector("tbody");
        for (const i of info.interfaces) {
            const row = body.insertRow();
            const type = [i.keyboard && "Keyboard", i.mouse && "Mouse"].filter(Boolean).join(" + ") || "Other";
            const format = i.described ? (i.boot ? "Described · boot" : "Described") :
                i.keyboard || i.mouse ? "Boot fallback" : "Undescribed";
            const driver = i.system_driver === null ? "Unknown" : i.system_driver ? "Yes" : "No";
            for (const value of [i.number, "0x" + hex(i.endpoint, 2), type, i.longest_report + " B",
                i.max_packet + " B", i.interval, format, driver]) {
                set(row.insertCell(), value);
            }
        }
        let previousKeys;
        const axes = part("motion").querySelectorAll("b");
        function update(device, list) {
            const status = device.status;
            set(part("status"), device.state);
            part("status").className = "status" + (device.state === "Reading" ? " on" :
                /failed|Unplugged|Disconnected/.test(device.state) ? " warn" : "");
            const driver = device.driver === null ? "unknown" : device.driver ? "yes" : "no";
            const notes = [info.path];
            if (!info.usable && info.why) notes.push("Reason " + info.why.replaceAll("_", " "));
            if (device.refused) notes.push("Refused interfaces " + device.refused);
            if (device.restart !== undefined) {
                if (device.gone) notes.push("Previously unplugged or unreadable");
                notes.push("Prior drivers restored " + driver, "Check the device separately");
            } else if (device.driver !== undefined) notes.push("System driver " + driver);
            set(part("path"), notes.join(" · "));
            part("path").classList.toggle("warn", !!device.refused);
            part("metrics").hidden = part("input").hidden = list || !info.usable;
            set(part("rate"), status ? status.rate_hz + " Hz" : dash);
            set(part("reports"), device.reports);
            set(part("loss"), device.lost);
            part("loss").classList.toggle("warn", device.lost > 0);
            set(part("gap"), status ? status.longest_gap_us + " µs" : dash);
            if (previousKeys !== device.keys) {
                fields(part("keys"), device.keys.filter(k => !Diagnostic.isButton(k)));
                fields(part("buttons"), device.keys.filter(Diagnostic.isButton));
                previousKeys = device.keys;
            }
            set(axes[0], device.motion?.[0]);
            set(axes[1], device.motion?.[1]);
            set(axes[2], device.wheel);
            set(part("health"), status ? "Stalled " + status.stalled + " · Failed " + status.failed +
                " · Not understood " + status.not_understood : "No status report");
        }
        $("devices").appendChild(el);
        return {el, info, update};
    }

    function draw(run, file = "") {
        const hello = run.hello, list = hello?.mode === "list";
        const elapsed = Math.max(0, run.time - run.start) / 1000000;
        set($("mode"), hello ? list ? "List" : "Watch" : "");
        set($("clock"), elapsed.toFixed(3) + " s" + (run.end ? " · Ended / " + run.end : ""));
        set($("system"), hello?.system || "USB diagnostic");
        set($("subtitle"), [file, hello?.version, hello?.seconds && hello.seconds + " s limit"].filter(Boolean).join(" · "));
        $("hint").hidden = list || !run.devices.size;
        for (const [id, card] of cards) {
            if (run.devices.get(id)?.info !== card.info) {
                card.el.remove();
                cards.delete(id);
            }
        }
        let active = 0, lost = 0;
        for (const [id, device] of run.devices) {
            if (!cards.has(id)) cards.set(id, create(device));
            cards.get(id).update(device, list);
            if (device.state === "Reading") active++;
            lost += device.lost || 0;
        }
        set($("count"), run.devices.size);
        set($("active"), active);
        set($("lost"), list ? dash : lost);
        $("lost").classList.toggle("warn", lost > 0);
        $("errors").hidden = !run.errors.length;
        const errors = $("errors").querySelector("ol");
        errors.replaceChildren();
        for (const e of run.errors) {
            const item = document.createElement("li");
            set(item, (e.id === undefined ? "" : "#" + e.id + " ") + e.where + " (" + e.errno + ") " + e.text);
            errors.appendChild(item);
        }
    }

    let log, name, position, timer, generation = 0, controller;
    function pause() {
        clearTimeout(timer);
        timer = null;
        set($("play"), "Play");
    }
    function show(i) {
        position = i;
        const e = log.events[i];
        draw(log.seek(i), name);
        set($("event"), (i+1) + " / " + log.events.length + " · " + e.type);
        $("seek").value = i;
        $("prev").disabled = !i;
        $("next").disabled = i === log.events.length-1;
        $("play").disabled = log.events.length < 2;
    }
    function play() {
        if (position === log.events.length-1) return pause();
        const delay = (log.events[position+1].time_us - log.events[position].time_us) / 1000;
        timer = setTimeout(() => { show(position+1); play(); }, Math.min(delay, 5000));
    }
    $("play").onclick = () => {
        if (timer !== null && timer !== undefined) return pause();
        if (position === log.events.length-1) show(0);
        set($("play"), "Pause");
        play();
    };
    $("prev").onclick = () => { pause(); show(position-1); };
    $("next").onclick = () => { pause(); show(position+1); };
    $("seek").oninput = () => { pause(); show(Number($("seek").value)); };
    $("open").onclick = () => $("file").click();
    let loading = 0;
    $("file").onchange = async () => {
        const file = $("file").files[0];
        if (!file) return;
        const request = ++loading;
        $("file").value = "";
        try {
            if (file.size > 16*1024*1024) throw Error("Choose a diagnostic log of 16 MiB or less.");
            const next = Diagnostic.recording(await file.text());
            if (request !== loading) return;
            generation++;
            controller?.abort();
            pause();
            log = next;
            name = file.name;
            $("controls").hidden = false;
            $("live").hidden = !token;
            $("seek").max = log.events.length-1;
            source("Recording");
            problem("");
            const first = log.events.findIndex(e => e.type === "input");
            show(first < 0 ? log.events.length-1 : first);
        } catch (error) {
            if (request === loading) problem(error.message);
        }
    };

    let token;
    if (location.protocol === "http:") {
        token = new URLSearchParams(location.hash.slice(1)).get("token");
        if (location.hash) history.replaceState(null, "", location.pathname);
        try {
            if (token) sessionStorage.setItem("kbm.diag", token);
            else token = sessionStorage.getItem("kbm.diag");
        } catch (_) { /* a private window can still use the link once */ }
    }

    async function connect(retry = 500) {
        const mine = ++generation;
        loading++;
        pause();
        $("live").hidden = $("controls").hidden = true;
        source("Connecting");
        const run = new Diagnostic.Run();
        controller = new AbortController();
        let pending = "", frame, watchdog, expired = false, warning;
        function timeout() {
            clearTimeout(watchdog);
            watchdog = setTimeout(() => controller.abort(), 6000);
        }
        function line(value) {
            const event = Diagnostic.parse(value);
            if (event?.diag === undefined && typeof event?.viewer_warning === "string") {
                warning = event.viewer_warning;
                return;
            }
            if (event?.type === "pad_hello" && event.mode === "play") {
                controller.abort();
                location.replace("/play.html#token=" + encodeURIComponent(token));
                return;
            }
            if (run.accept(event) && !frame) {
                frame = requestAnimationFrame(() => {
                    frame = null;
                    if (generation === mine) {
                        draw(run);
                        source(run.end != null ? "Finished" : "Live", run.end != null ? "" : "on");
                    }
                });
            }
        }
        try {
            timeout();
            const r = await fetch("/api/stream", {headers:{"X-KBM-Token":token}, cache:"no-store",
                signal:controller.signal, redirect:"error"});
            if (generation !== mine) return;
            if (r.status === 403) {
                expired = true;
                source("Expired link", "warn");
                problem("Use the new private link printed by the viewer.");
                return;
            }
            if (!r.ok) throw Error("Stream unavailable");
            source("Live", "on");
            problem("");
            const reader = r.body.getReader(), decoder = new TextDecoder();
            while (true) {
                const {done, value} = await reader.read();
                if (generation !== mine) return;
                if (done) break;
                timeout();
                const lines = (pending + decoder.decode(value, {stream:true})).split("\n");
                pending = lines.pop();
                if (pending.length > 65536) throw Error("Oversized record");
                lines.forEach(line);
            }
            if (pending) line(pending);
        } catch (_) {
            // The final update below clears keys before retrying.
        } finally {
            clearTimeout(watchdog);
            cancelAnimationFrame(frame);
            if (generation === mine && !expired) {
                controller.abort();
                run.release("Disconnected");
                draw(run);
                if (warning) {
                    source("Incomplete", "warn");
                    problem(warning);
                } else if (run.end != null) source("Finished");
                else {
                    source("Disconnected", "warn");
                    setTimeout(() => { if (generation === mine) connect(Math.min(retry*2, 8000)); }, retry);
                }
            }
        }
    }
    $("live").onclick = () => connect();
    if (token) connect();
})();
