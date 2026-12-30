# Live settings interface

The browser page, connected to the running program. Optional and off by default. Contract version 1, decided by the core; the messages themselves are in [SETTINGS-API.md](SETTINGS-API.md) and [UI-CONTRACT.md](UI-CONTRACT.md).

## Shape

```
browser page  <-- HTTP on 127.0.0.1 -->  LiveServer (own thread) --> SettingsService --> Input, settings file
                                              |--> Input::view() --> make_ui_state()
device threads --> Input --> game output          (never wait for the server)
```

Plain HTTP/1.1 in our own code, with no library. The page is served by the same server, so it has one origin and works in any browser. We do not use WebSocket: it needs more protocol code and gives us nothing here.

## Rules that must not break

1. **Input never waits.** The server runs on one thread of its own and only calls `Input::view`, `set_config` and the capture calls, all of which hold the lock for microseconds. State text is built from the view, outside the lock. `Input::ui_state` is not used.
2. **A failure stays in the server.** No exception leaves its thread, a broken connection ends only that connection, and if the port is taken the program runs on and says so.
3. **Only this computer.** The server binds `127.0.0.1` and has no option for any other address.
4. **Bounded.** At most 4 pages, 8 KiB of headers, 64 KiB per request, 1 MiB waiting per page. A page that reads too slowly is disconnected. All sockets are non-blocking.
5. Nothing is written except the settings file, through `SettingsService`. No key press is logged.

## Access

- Every start needs a secret of at least 128 random bits. It is kept in `$XDG_RUNTIME_DIR/kbm-workbench/live-token` (folder 0700, file 0600), so an open page can reconnect after the program restarts. Without that folder the secret lives only as long as the program.
- The program prints one link: `http://127.0.0.1:PORT/#token=SECRET`. The part after `#` is never sent to a server. The page moves it to `sessionStorage` and removes it from the address.
- Every `/api/` request carries `X-KBM-Token`. Compare it in constant time. Wrong or missing: 403.
- Every request must have `Host: 127.0.0.1:PORT` or `localhost:PORT`, otherwise 403. If `Origin` is present it must be the same. No CORS headers are ever sent, so other web pages cannot use it.
- Files come only from `/ui/web/`, `/ui/keyglyph-map.json` and `/assets/KeyGlyph/`, by a fixed list of types, never through `..` or a link that leads outside. They need no secret. Send `nosniff`, `no-store`, `X-Frame-Options: DENY`; the page's policy allows `connect-src 'self'`.

## Endpoints

| Request | Meaning |
|---|---|
| `GET /` | Redirects to `/ui/web/index.html` |
| `GET /api/stream` | Opens a connection. The reply never ends: one JSON object per line. Read it with `fetch`, not `EventSource`, which cannot send the secret |
| `POST /api/request` with `X-KBM-Client` | One settings message as the body. Answer: 202 and no content, once the service has taken it. 409 if that client is not connected |

The settings replies come through the stream, because one request can have two replies and their order matters.

| Line | When |
|---|---|
| `{"type":"hello","contract":1,"client":N,"instance":"..."}` | First. `N` is the client number for requests; never reused while the program runs. `instance` changes with every start |
| `{"type":"reply","reply":{...}}` | A message of `SettingsService` for this client |
| `{"type":"state","state":{...},"aim":{"status":"unavailable","in_use":"stick"}}` | A UI frame (schema 2) and the aiming status. Right after `hello`, then when something other than time or revision changed, at most 30 a second. Only the newest waits |
| `{"type":"devices",...}` | Connected keyboards and mice: `devices` with `name`, `keyboard`, `mouse`, and `report_hz`. After `hello` and when the list changes. Absent if the program does not know |
| `{"type":"ping"}` | After 2 s without anything else. The page treats 6 s of silence as a lost connection |

### Context selection

The host can add selection status beside `state` in the same message. A change to this status sends a new message even when input is idle. Recorded schema 2 frames stay unchanged.

| Field | Meaning |
|---|---|
| `simulated` | True for simulated input, including a manual override in a simulation. The window-free test host sets it. |
| `context_from` | `player` for manual selection, `simulated` or `game` for automatic selection. Hosts without automatic selection omit it and the page hides F5. |
| `by_hand` | Only from the mod in the game, in `pad_context`: true after F6, when F1 to F5 work. False: they do nothing, and the page shows F6 instead of them. |
| `no_context` | `none` when `state.context` applies. Otherwise `no_facts`, `incomplete`, `not_in_control`, `dead`, `changing_seat` or `settling`. The page explains the reason and hides the previous controls. |
| `context_assumed` | True when automatic selection filled in gaps. The flag cannot identify the missing information. |

The **Simulated** badge describes the source for this run. **Game data** describes the source of a selection. Neither records a completed console test.

### Aiming status

`aim.status` describes the native adapter (`unavailable`, `available` or `failed`). `aim.in_use` gives the chosen camera route (`stick`, `native` or `none` for an idle camera). A change in either sends a frame even while input is idle.

**Delivery can fail on the chosen route.** An available adapter can reject a publish while `in_use` still says `native`. Neither field guarantees that a turn reached the camera. The [measurement panel](UI.md#mouse-measured) shows the separate delivery status when supplied.

Without an interface the host reports `unavailable`. The applied [aiming method](SETTINGS-API.md#aiming-method) then determines the camera route. Auto and Stick use `stick`. Native uses `none` and the mouse cannot turn the camera. This change also affects older profiles. The editor warns before applying Native. A draft cannot change the active route.

Older streams can omit `aim`. The page clears live status on disconnect and on `pagehide`. A restored page keeps its draft and waits for a new state before showing an active route. Recorded schema 2 frames are unchanged.

Connection numbers belong to the stream. When it ends, the server calls `SettingsService::disconnected`, which also ends a waiting capture.

## What the page does

- After a loss it reconnects by itself, waiting 0.5 s, then doubling up to 8 s. Every connection gets a new `SettingsClient` and reads first. A draft being edited is kept.
- **Old pages cannot overwrite newer settings.** `apply` and `save` carry the revision the page has seen; the core compares and applies in one step. `state.config_revision` shows at once that someone else changed something. The page then says so, and asks before a draft replaces it. Revisions start again with a new `instance`, so after a restart the page compares the settings themselves, not the numbers.
- On 403 it says that the link is out of date and asks for the new one. It does not keep trying.
- Without a server the page works as before: recordings and examples.
- Key capture happens in the browser by default. "Capture on service device" needs the test window to be focused, which it is not while someone uses the page on the same computer; the page then shows `unfocused`.

## Program side

`kbm::live::Server` in `platform/live/`, POSIX sockets, no SDL:

```cpp
struct Device { std::string name; bool keyboard, mouse; };
struct AimState {
    AimStatus status = AimStatus::Unavailable;
    AimRoute in_use = AimRoute::Stick;
};
enum class ContextFrom { Player, Simulated, Game };
struct ContextState {
    ContextFrom from;
    NoContext why = NoContext::None;
    bool assumed = false;
};
struct Options {
    std::uint16_t port = 8714;               // 0: any free one
    std::filesystem::path root;              // holds ui/ and assets/
    std::string config_path;
    std::function<Time()> now;               // the clock the input events use
    std::function<std::optional<Devices>()> devices;  // may be empty; called at most once a second
    std::function<AimState()> aim{};
    std::function<ContextState()> context{};
    bool simulated = false;
};
class Server {                               // starts its thread; stops and joins in the destructor
public:
    Server(Input&, Options);
    std::string url() const;                 // empty if it could not start
    std::string error() const;
};
```

`Options::aim` runs on the server thread. A host should take a synchronized copy of `GameLink::aim_status()` and `GameLink::aim_in_use()` from the same game update. Return that copy from the callback. A missing or throwing callback yields `unavailable` with the route described above.

`Options::context` also runs on the server thread. Supply a synchronized snapshot of the selection. Leave the callback empty for hosts with manual selection only. If it throws, the server sends `no_context` set to `no_facts` and omits the selection source until the next successful read.

`kbm_desktop --live [PORT]` starts it. `kbm_live` runs the same server without a window or devices and takes simulated replay lines on standard input.

While it runs, the desktop application may still change and save settings by itself. The revision check covers the first, the file check in `SettingsService` the second.
