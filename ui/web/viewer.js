// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

(function () {
    "use strict";
    function id(name) { return document.getElementById(name); }
    function two(n) { return (n < 10 ? "0" : "") + n; }
    function time(us, precise) {
        return two(Math.floor(us / 60000000)) + ":" + two(Math.floor(us / 1000000) % 60) +
            (precise ? "." + two(Math.floor(us / 10000) % 100) : "");
    }

    var frames, marks, position, origin, elapsed, chapter, leaveSimulation;
    function restore() {
        var index = position;
        position = -1;
        show(index);
    }
    var seek = id("seek"), play = id("play"), nav = id("chapters");
    var speeds = [1, 1.5, 2, 0.25, 0.5], speed = 0, playing = false, previousTime, timer;
    function show(i) {
        if (i === position) return;
        position = i;
        var frame = frames[i], last = frames.length - 1;
        id("previewType").textContent = frames === sampleReplay ? "Simulated demo" : "Recorded preview";
        Preview.draw(frame, marks.events[i]);
        id("time").textContent = time(frame.time_us - origin, true);
        id("frame").textContent = "Frame " + (i+1) + " / " + frames.length;
        seek.value = i;
        seek.setAttribute("aria-valuetext", id("time").textContent);
        var pct = (last ? i * 100 / last : 0) + "%";
        seek.style.background = "linear-gradient(to right,#1b2a41 " + pct + ",#d0aca3 " + pct + ")";
        id("prev").disabled = !i;
        id("next").disabled = i === last;
        var active = 0;
        while (active + 1 < marks.chapters.length && marks.chapters[active + 1] <= i) active++;
        if (chapter !== active) {
            if (chapter !== -1) nav.children[chapter].removeAttribute("aria-current");
            chapter = active;
            var button = nav.children[chapter];
            button.setAttribute("aria-current", "true");
            var left = button.getBoundingClientRect().left - nav.getBoundingClientRect().left;
            if (left < 0 || left + button.offsetWidth > nav.clientWidth)
                nav.scrollLeft += left - (nav.clientWidth - button.offsetWidth) / 2;
        }
    }

    function setPlaying(value) {
        playing = value;
        play.setAttribute("aria-label", playing ? "Pause" : "Play");
        id("playIcon").style.display = playing ? "none" : "";
        id("pauseIcon").style.display = playing ? "" : "none";
        window.clearTimeout(timer);
        if (playing) {
            if (position === frames.length - 1) show(0);
            elapsed = frames[position].time_us;
            previousTime = Date.now();
            tick();
        }
    }
    function tick() {
        var now = Date.now();
        elapsed += Math.max(0, now - previousTime) * 1000 * speeds[speed];
        previousTime = now;
        show(Replay.at(frames, elapsed));
        if (position === frames.length - 1) setPlaying(false);
        else timer = window.setTimeout(tick, 16);
    }
    function jump(i) {
        setPlaying(false);
        show(Math.max(0, Math.min(i, frames.length - 1)));
    }
    function chapterButton(i) {
        var f = frames[i], button = document.createElement("button");
        var stamp = document.createElement("small");
        stamp.textContent = time(f.time_us - origin, (f.time_us - origin) % 1000000 !== 0);
        button.appendChild(stamp);
        var label = !f.focused ? "Suspended" : f.device === "controller" ? "Controller" :
            f.radial.open ? "Radial menu" : f.schema === 2 && f.layers.length ?
                Preview.layerName(f.layers[f.layers.length - 1]) : Preview.context(f);
        button.appendChild(document.createTextNode(label));
        button.onclick = function () { jump(i); };
        nav.appendChild(button);
    }
    function load(list, name, start) {
        if (leaveSimulation) leaveSimulation();
        setPlaying(false);
        id("error").hidden = true;
        id("filename").textContent = name;
        id("sample").hidden = list === sampleReplay;
        frames = list;
        origin = frames[0].time_us;
        marks = Replay.index(frames);
        nav.textContent = "";
        marks.chapters.forEach(chapterButton);
        id("duration").textContent = time(frames[frames.length-1].time_us - origin, true);
        seek.max = frames.length - 1;
        play.disabled = seek.disabled = frames.length === 1;
        position = chapter = -1;
        jump(start);
    }

    function demo() { load(sampleReplay, "Demo recording", 26); }
    function error(message) {
        id("error").textContent = message;
        id("error").hidden = false;
    }
    id("load").onclick = function () {
        setPlaying(false);
        if (!window.FileReader) return error("This browser cannot open local files. The demo remains available.");
        id("file").click();
    };
    id("file").onchange = function () {
        var file = this.files[0];
        if (!file) return;
        this.value = "";
        if (file.size > 16 * 1024 * 1024) return error("Choose a JSONL recording of 16 MiB or less.");
        var reader = new FileReader();
        reader.onerror = function () { error("Could not read the recording."); };
        reader.onload = function () {
            try { load(Replay.parse(reader.result), file.name, 0); }
            catch (e) { error(e.message); }
        };
        reader.readAsText(file);
    };
    id("sample").onclick = demo;
    id("settingsToggle").addEventListener("click", function () { setPlaying(false); });
    play.onclick = function () { if (!play.disabled) setPlaying(!playing); };
    id("prev").onclick = function () { jump(position-1); };
    id("next").onclick = function () { jump(position+1); };
    seek.oninput = seek.onchange = function () { jump(Number(seek.value)); };
    id("rate").onclick = function () {
        speed = (speed + 1) % speeds.length;
        this.textContent = speeds[speed] + "×";
        this.setAttribute("aria-label", "Playback speed " + this.textContent);
    };
    id("expand").onclick = function () {
        var large = document.body.classList.toggle("large");
        this.setAttribute("aria-pressed", String(large));
    };

    // Native controls handle Enter and the range arrows. Support browsers
    // forwarding controller D-pad navigation as direction keys.
    document.addEventListener("keydown", function (e) {
        if (window.kbmLive || id("simulation").value || e.target.tagName === "SELECT" || id("replay").hidden || e.altKey || e.ctrlKey || e.metaKey) return;
        var code = e.keyCode, target = e.target;
        if (code === 32 && target.tagName !== "BUTTON") play.onclick();
        else if (code === 188 || code === 190) jump(position + (code === 188 ? -1 : 1));
        else if (code === 27 && document.body.classList.contains("large")) id("expand").click();
        else if (code >= 37 && code <= 40) {
            if (target === seek && (code === 37 || code === 39)) return;
            if ((target === id("bindings") || target === id("warnings")) && (code === 38 || code === 40)) return;
            var controls = document.querySelectorAll("button, #seek, #bindings, #warnings");
            var list = Array.prototype.filter.call(controls, function (c) { return c.offsetWidth && !c.disabled; });
            var current = list.indexOf(target);
            if (current < 0) (play.disabled ? id("load") : play).focus();
            else list[(current + (code < 39 ? -1 : 1) + list.length) % list.length].focus();
        } else return;
        e.preventDefault();
    });
    if (!window.kbmLive) {
        demo();
        leaveSimulation = Scenarios.mount(function () { setPlaying(false); }, restore);
    }
}());
