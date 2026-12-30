// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// One stream and one ordered sequence of POSTs per connection. Never replay a
// POST across a connection loss: the previous one may already have succeeded.
(function () {
    "use strict";
    if (location.protocol !== "http:" || !/^(127\.0\.0\.1|localhost)$/.test(location.hostname)) return;
    const fragment = location.hash.match(/^#token=([^&]*)$/);
    let token = fragment && fragment[1];
    if (fragment) history.replaceState(null, "", location.pathname + location.search);
    try {
        if (fragment) sessionStorage.setItem("kbm.live", token);
        else token = sessionStorage.getItem("kbm.live");
    } catch (_) { /* A private browser may not offer session storage. */ }
    if (!token && !fragment) return;

    window.kbmLive = {
        open(hooks) {
            let retry = 500, next, disconnect, stopped = false;
            async function connect() {
                const controller = new AbortController();
                let silence, client, receive, close, ended = false;
                let requests = Promise.resolve();
                function lost(expired) {
                    if (ended) return;
                    ended = true;
                    clearTimeout(silence);
                    controller.abort();
                    if (close) close();
                    if (stopped) return;
                    if (expired) {
                        hooks.status("expired", "This link is out of date. Open the new link printed by the program.");
                        return;
                    }
                    hooks.status("waiting", "Disconnected · retrying in " + (retry / 1000) + " s");
                    next = setTimeout(connect, retry);
                    retry = Math.min(8000, retry * 2);
                }
                function heard() {
                    clearTimeout(silence);
                    silence = setTimeout(() => lost(false), 6000);
                }
                async function api(path, body) {
                    const headers = {"X-KBM-Token":token};
                    if (body) {
                        headers["X-KBM-Client"] = String(client);
                        headers["Content-Type"] = "application/json";
                    }
                    const result = await fetch("/api/" + path, {
                        method:body ? "POST" : "GET", headers, body, signal:controller.signal,
                        cache:"no-store", mode:"same-origin", credentials:"omit", redirect:"error"
                    });
                    if (result.status === 403) lost(true);
                    if (result.status !== (body ? 202 : 200)) throw new Error("Live connection closed");
                    return result;
                }
                const transport = {
                    listen(reply, disconnected) { receive = reply; close = disconnected; },
                    send(message) {
                        if (ended) throw new Error("Disconnected");
                        const body = JSON.stringify(message);
                        requests = requests.then(() => api("request", body)).catch(() => lost(false));
                    }
                };
                function process(message) {
                    heard();
                    if (!client) {
                        if (message.type !== "hello" || message.contract !== 1 ||
                            !Number.isSafeInteger(message.client) || !message.instance) throw new Error("Invalid handshake");
                        client = message.client;
                        retry = 500;
                        hooks.status("connected", "Connected");
                        hooks.connected(transport, message.instance);
                    } else if (message.type === "reply") receive(message.reply);
                    else if (message.type === "state") hooks.state(message.state, message.aim, message);
                    else if (message.type === "devices") hooks.devices(message);
                }
                disconnect = lost;
                heard();
                try {
                    const stream = (await api("stream")).body.getReader();
                    const decoder = new TextDecoder();
                    let buffer = "";
                    while (!ended) {
                        const chunk = await stream.read();
                        if (ended || chunk.done) break;
                        buffer += decoder.decode(chunk.value, {stream:true});
                        let newline;
                        while ((newline = buffer.indexOf("\n")) >= 0) {
                            process(JSON.parse(buffer.slice(0, newline)));
                            buffer = buffer.slice(newline + 1);
                        }
                        if (buffer.length > 1048576) break;
                    }
                } catch (_) { /* Close pending operations before starting the next session. */ }
                lost(false);
            }
            window.addEventListener("pagehide", function () {
                stopped = true;
                clearTimeout(next);
                // End this stream before a cached page can resume. Its abort may arrive later.
                disconnect(false);
                hooks.status("waiting", "Disconnected");
            });
            window.addEventListener("pageshow", function (event) {
                if (event.persisted && stopped) { stopped = false; connect(); }
            });
            connect();
        }
    };
}());
