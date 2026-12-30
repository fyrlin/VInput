// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Independent of the gameplay UI schema. A device identity lasts for one run only.
const Diagnostic = (() => {
    "use strict";
    const uint = n => Number.isSafeInteger(n) && n >= 0;
    const word = n => uint(n) && n <= 65535;
    const bool = x => typeof x === "boolean";
    const driver = x => x === null || bool(x);
    const text = x => typeof x === "string";
    const mouse = new Set(["LMB", "RMB", "MMB", "Mouse4", "Mouse5"]);

    function isInterface(i) {
        return i && [i.number, i.endpoint, i.max_packet, i.interval, i.longest_report].every(word) &&
            [i.keyboard, i.mouse, i.boot, i.described].every(bool) && driver(i.system_driver);
    }
    function valid(e) {
        if (!e || e.diag !== 1 || !uint(e.time_us)) return false;
        switch (e.type) {
        case "hello":
            return ["watch", "list"].includes(e.mode) && text(e.version) && text(e.system) && uint(e.seconds);
        case "end": return text(e.reason);
        case "error": return text(e.where) && text(e.text) && Number.isSafeInteger(e.errno) &&
            (e.id === undefined || uint(e.id));
        }
        if (!uint(e.id)) return false;
        switch (e.type) {
        case "device":
            return text(e.path) && word(e.vendor) && word(e.product) && bool(e.usable) &&
                (e.why === undefined || text(e.why)) &&
                Array.isArray(e.interfaces) && e.interfaces.length <= 128 && e.interfaces.every(isInterface);
        case "taken": return bool(e.ok) && driver(e.system_driver) &&
            (e.refused === undefined || uint(e.refused));
        case "returned": return bool(e.ok) && driver(e.system_driver);
        case "gone": return true;
        case "input":
            return uint(e.reports) && uint(e.lost) && Array.isArray(e.keys) && e.keys.length <= 256 &&
                e.keys.every(k => text(k) && k.length <= 64) && Array.isArray(e.motion) && e.motion.length === 2 &&
                e.motion.every(Number.isSafeInteger) && Number.isSafeInteger(e.wheel);
        case "status":
            return [e.reports, e.lost, e.rate_hz, e.longest_gap_us, e.stalled, e.failed, e.not_understood].every(uint) &&
                driver(e.system_driver);
        default: return false;
        }
    }

    class Run {
        constructor() {
            this.devices = new Map();
            this.errors = [];
            this.highest = -1;
            this.time = -1;
            this.start = -1;
        }
        release(reason) {
            for (const d of this.devices.values()) {
                d.keys = [];
                if (d.state === "Reading") d.state = reason;
            }
        }
        accept(e) {
            if (!valid(e)) return false;
            if (e.type === "hello") {
                this.devices.clear();
                this.highest = -1;
                this.errors = [];
                this.hello = e;
                this.end = null;
                this.start = e.time_us;
            } else if (this.end != null || e.time_us < this.time) return false;
            if (e.type === "end") {
                this.end = e.reason;
                this.release("Ended");
            } else if (e.type === "error") {
                this.errors.unshift(e);
                if (this.errors.length > 8) this.errors.pop();
            } else if (e.type === "device") {
                if (e.id <= this.highest || this.devices.size >= 64) return false;
                this.highest = e.id;
                this.devices.set(e.id, {info:e, state:e.usable ? "Listed" : "Unavailable", keys:[]});
            } else if (e.type !== "hello") {
                const d = this.devices.get(e.id);
                if (!d) return false;
                if (e.type === "input" || e.type === "status") {
                    if (d.state !== "Reading") return false;
                    d.lost = e.lost;
                    d.reports = e.reports;
                    if (e.type === "input") {
                        d.keys = e.keys;
                        d.motion = e.motion;
                        d.wheel = e.wheel;
                    } else {
                        d.status = e;
                        d.driver = e.system_driver;
                    }
                } else if (e.type === "taken") {
                    if (!["Listed", "Unavailable"].includes(d.state)) return false;
                    d.state = e.ok ? "Reading" : "Take failed";
                    d.refused = e.refused;
                    d.driver = e.system_driver;
                } else {
                    d.keys = [];
                    if (e.type === "gone") {
                        d.gone = true;
                        d.state = "Unplugged or unreadable";
                    } else {
                        d.restart = e.ok;
                        d.state = e.ok ? "Restart accepted" : "Restart request failed";
                        d.driver = e.system_driver;
                    }
                }
            }
            if (this.start < 0) this.start = e.time_us;
            this.time = e.time_us;
            return true;
        }
    }

    function parse(line) {
        if (line.length > 65536 || !line.trim()) return null;
        try { return JSON.parse(line); } catch (_) { return null; }
    }

    function recording(data) {
        const check = new Run(), events = [];
        for (const line of data.split("\n")) {
            const event = parse(line);
            if (!check.accept(event)) continue;
            if (event.type === "hello") events.length = 0;
            events.push(event);
            if (events.length > 100000) throw Error("The recording exceeds 100,000 events.");
        }
        if (!events.length) throw Error(data.length ? "No diagnostic v1 events found." :
            "The log is empty. No hello received. USB status is unknown.");
        let index = -1, run = new Run();
        return {
            events,
            seek(to) {
                if (!uint(to) || to >= events.length) throw RangeError("Invalid event");
                if (to < index) { run = new Run(); index = -1; }
                while (index < to) run.accept(events[++index]);
                return run;
            }
        };
    }

    return {Run, parse, recording, isButton:k => mouse.has(k)};
})();
if (typeof module !== "undefined") module.exports = Diagnostic;
