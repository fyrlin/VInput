// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later

// One client per connection. The host supplies listen(onReply, onClose)
// and send(request), both using decoded objects. No network assumptions.
var SettingsClient = (function () {
    "use strict";
    function copy(value) { return JSON.parse(JSON.stringify(value)); }

    function connect(transport, timers) {
        var schedule = timers ? timers.setTimeout : setTimeout;
        var clear = timers ? timers.clearTimeout : clearTimeout;
        var deadline = 5000, captureWindow = 15000, lastRead = 0, lastValidation = 0;
        var next = 1, pending = Object.create(null), closed = false, capturing = null;
        var client = {description:null, state:null, needsRead:false};

        function arm(id, ms) {
            pending[id].timer = schedule(function () {
                var operation = pending[id];
                if (!operation) return;
                // A missing reply does not tell us whether the operation ran.
                // A later read or validation can already have superseded it.
                if (id > lastRead && (operation.name !== "validate" || id === lastValidation))
                    client.needsRead = true;
                receive({id:id, ok:false, error:"request_timeout"});
            }, ms);
        }

        function receive(reply) {
            var operation = reply && pending[reply.id];
            if (!operation || typeof reply.id !== "number") return;
            var waiting = operation.name === "capture_start" && reply.ok && reply.waiting === true;
            if (waiting && operation.waiting) return;
            clear(operation.timer);
            if (waiting) {
                operation.waiting = true;
                arm(reply.id, captureWindow + deadline);
            } else {
                delete pending[reply.id];
                if (capturing === reply.id) capturing = null;
            }
            operation.callback(reply);
        }
        function disconnect() {
            if (closed) return;
            closed = true;
            Object.keys(pending).forEach(function (id) {
                receive({id:Number(id), ok:false, error:"disconnected"});
            });
        }
        transport.listen(receive, disconnect);

        function request(name, fields, callback) {
            if (closed) return callback({ok:false, error:"disconnected"});
            if (client.needsRead && (name === "save" || name === "apply" || name === "capture_start"))
                return callback({ok:false, error:"read_required"});
            var id = next++;
            if (name === "validate") lastValidation = id;
            var message = {api:2, id:id, op:name};
            Object.keys(fields).forEach(function (key) { message[key] = fields[key]; });
            pending[id] = {name:name, callback:callback};
            arm(id, deadline);
            if (name === "capture_start") capturing = id;
            // Keep a draft being edited from mutating a queued request.
            try { transport.send(copy(message)); }
            catch (e) {
                if (!pending[id]) throw e;
                disconnect();
            }
        }

        client.load = function (done) {
            request("read", {}, function (read) {
                if (!read.ok) return done(read);
                request("describe", {}, function (description) {
                    if (!description.ok) return done(description);
                    client.description = description;
                    lastRead = read.id;
                    client.needsRead = false;
                    client.state = read;
                    done(read);
                });
            });
        };
        client.validate = function (config, done) {
            request("validate", {config:config}, done);
        };
        client.rebind = function (config, context, action, slot, key, on, withKey, done) {
            if (typeof on === "function") { done = on; on = null; }
            var fields = {config:config, context:context, action:action, slot:slot, key:key};
            if (key && on) fields.on = on;
            if (key && withKey) fields.with = withKey;
            request("rebind", fields, done);
        };
        client.reset = function (config, context, action, done) {
            var fields = {config:config};
            if (context) fields.context = context;
            if (action) fields.action = action;
            request("reset", fields, done);
        };
        client.setLayout = function (config, layout, done) {
            request("set_layout", {config:config, layout:layout}, done);
        };
        client.apply = function (config, done) {
            var submitted = copy(config);
            request("apply", {config:submitted, revision:client.state.applied_revision}, function (reply) {
                if (reply.ok) {
                    client.state.config = submitted;
                    client.state.applied_revision = reply.applied_revision;
                }
                done(reply);
            });
        };
        client.save = function (confirmReplacement, done) {
            var revision = client.state.applied_revision, config = copy(client.state.config);
            function save(replace) {
                var fields = {revision:revision};
                if (replace === "file_invalid") fields.replace_invalid = true;
                if (replace === "file_changed") fields.replace_changed = true;
                request("save", fields, function (reply) {
                    if (reply.ok) {
                        client.state.saved_revision = reply.saved_revision;
                        client.state.saved_config = config;
                        client.state.file = "ok";
                    } else if (reply.error === "file_invalid" || reply.error === "file_changed") {
                        // The file no longer matches our saved copy. An edit during
                        // confirmation needs a new decision, with only its own flag.
                        client.state.file = reply.error === "file_invalid" ? "invalid" : "changed";
                        client.state.saved_config = client.state.saved_revision = null;
                        if (confirmReplacement(reply.error)) return save(reply.error);
                    }
                    done(reply);
                });
            }
            save(null);
        };
        client.startCapture = function (done) {
            if (capturing !== null) return done({ok:false, error:"busy"});
            request("capture_start", {revision:client.state.applied_revision}, done);
        };
        client.cancelCapture = function (done) {
            if (capturing === null) return done({ok:false, error:"not_capturing"});
            request("capture_cancel", {capture:capturing}, done);
        };
        return client;
    }

    var codes = {
        Escape:"Esc", ArrowUp:"Up", ArrowDown:"Down", ArrowLeft:"Left", ArrowRight:"Right",
        ShiftLeft:"LShift", ShiftRight:"RShift", AltLeft:"LAlt", AltRight:"RAlt",
        ControlLeft:"LCtrl", ControlRight:"RCtrl", Backquote:"Grave", Equal:"Equals",
        BracketLeft:"LeftBracket", BracketRight:"RightBracket", Quote:"Apostrophe",
        NumpadAdd:"KpPlus", NumpadSubtract:"KpMinus", NumpadDecimal:"KpPeriod"
    };
    function physicalKey(code) {
        if (!code) return null;
        return Object.prototype.hasOwnProperty.call(codes, code) ? codes[code] :
            code.replace(/^(Key|Digit)/, "").replace(/^Numpad/, "Kp");
    }
    function binding(text) {
        var parts = text.split(":"), keys = parts[0].split("+");
        return {key:keys.pop(), with:keys[0] || null, on:parts[1] || "press"};
    }
    return {connect:connect, physicalKey:physicalKey, binding:binding, copy:copy};
}());

if (typeof module !== "undefined") module.exports = SettingsClient;
