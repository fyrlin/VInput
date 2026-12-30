# Settings messages

**Version 2.** Version 1 requests get `unsupported_api`. `SettingsService` in `kbm/settings.hpp` implements it. The [live transport](LIVE-SETTINGS.md) wraps the same requests and replies.

Examples: `fixtures/settings/*.json`. A test replays each one against the service, so they cannot go out of date. `event` is something that happens at the machine, such as a key press, and `write` replaces the file. To talk to the real service from a script, run `kbm_probe --settings FILE` and write one request per line.

Each request and reply is one JSON object. Tests can also call the service directly.

## Rules

- A request has `api` (2), `id` (a number the client chooses) and `op`. The reply repeats `id` and has `ok`.
- The service holds two configurations: **applied** (in use now) and **saved** (in the file). `applied_revision` grows with every change; `saved_revision` is the applied revision that the file matches, or null if none is known. The file is read again for every `read`, so edits made by hand show up.
- A **draft** belongs to the client. It is a full configuration in the shape `read` returns. Editing it changes nothing until `apply`.
- `apply`, `save` and `capture_start` carry `revision`, the applied revision the client has seen. If it is out of date, the reply is `stale` and nothing changes.
- Revisions start again when the service restarts. After connecting, always `read` first.
- Request ids belong to one connection. An id whose capture is still waiting cannot be used again. Results go only to the connection that started the capture.
- Key conflicts are warnings. Only errors stop `apply`.
- `id`, `revision`, `slot` and `capture` are written as plain digits: `5`, not `5.0`.
- Unknown fields in a request are errors, so that a typing mistake cannot be ignored. Clients must accept unknown fields in replies.

## Operations

| `op` | Sends | Returns |
|---|---|---|
| `describe` | - | Keyboard layouts, settings with label, type and bounds (in file order), contexts and layers with their ordered actions and labels, triggers, keys with names and glyphs, limits |
| `read` | - | `config` (applied), `saved_config` or null, `file` (`ok`, `missing`, `invalid`), `applied_revision`, `saved_revision` |
| `validate` | `config` | `valid`, `issues` |
| `rebind` | `config`, `context` (or a layer), `action`, `slot`, `key` (null removes), optionally `on` (a trigger, default `press`) and `with` (a key that must be down first) | The edited `config` and its `issues`. Pure: the service stores nothing |
| `set_layout` | `config`, `layout` | The edited `config` and its `issues`. Pure, like `rebind` |
| `reset` | `config`, optionally `context`, and with it `action` | The edited `config` and its `issues`: default keys for that action, that context or layer, or everything. Pure |
| `apply` | `config`, `revision` | `applied_revision`, `issues` |
| `save` | `revision`, optionally `replace_invalid` or `replace_changed` | `saved_revision` |
| `capture_start` | `revision` | At once: `waiting`. Later, a second reply with the same `id` and `result` |
| `capture_cancel` | `capture`, the id of the start request | `cancelled` |

`rebind` is a service operation so that the rules for slots, duplicates and conflicts exist once, in the core. It works on the client's draft, so nothing is lost if the client goes away. A number out of range elsewhere in the draft is kept and does not block the edit.

Saving makes sense whenever `config` and `saved_config` differ, including when there is no file. If the file is `invalid`, `save` is refused unless `replace_invalid` is true, because the player may have edited it by hand. Ask the player first.

If the file is valid but is not what this connection last read, nor what the service last wrote, `save` is refused with `file_changed`. Ask the player, then send `replace_changed: true`, or `read` to see the edit. The permission covers only the edit you were told about: if the file changes again, you are asked again. Another connection's `read` does not count as yours. A small gap remains: an edit made in the instant between this check and the write is lost.

`set_layout` works the same way. It gives every action the player did not set the keys of the new layout, and changes nothing in `own`. In the compact layout, an action whose first key is on the number pad gets a `needs_numpad` warning, from `set_layout` and from `validate`.

## What a configuration contains

```json
{"layout": "standard",
 "settings": {"mouse.sensitivity": 1, "gestures.hold_ms": 220, "...": 0},
 "bindings": {"gameplay": {"jump": ["Space"], "...": []}, "radio": {"radio_power": ["LMB"]}},
 "own": {"gameplay": ["jump"], "radio": []}}
```

- `bindings` lists every action of every context **and layer**, so it always shows the complete result. Contexts and layers never share a name.
- `own` lists the actions the player set. All others follow the defaults, also when a later version changes those. Send it back as you got it: `rebind` adds to it and `reset` removes. Keys that differ from the default count as the player's even if `own` leaves them out.
- A key is text: `E`, `E:hold`, `LCtrl+E`, `LCtrl+E:toggle`. Take it apart at the `+` and the `:`, or show it as it is.

**Layers** lie in front of a context and give some keys another job while everything else goes on, such as the radio menu. `describe` lists them from back to front, with the `contexts` they can open in and the `opener`, the action that opens them (null: the game decides). The action `nothing` blocks a key in a layer.

**Triggers** say when within a press the action happens. `describe` gives their labels; `wheel` says whether the mouse wheel can use one, `pointer_only` that it needs a mouse button in the menu or on the map.

| `on` | The action is on |
|---|---|
| `press` | while the key is down |
| `short` | for a moment (`gestures.pulse_ms`) after release, if released before `gestures.hold_ms` |
| `hold` | from `gestures.hold_ms` until release. Exactly at the limit is a hold |
| `toggle` | from one press to the next |
| `click` | for a moment after release, if the mouse moved at most `gestures.drag_counts` |
| `drag` | from the moment it moved further, until release |

## Aiming method

`describe` includes a string choice in addition to booleans and numbers.

```json
{"id":"aim.backend","label":"Aiming method","type":"choice","choices":["auto","stick","native"],"default":"auto"}
```

In `config.settings`, use the exact lowercase string. Without an available game interface, `auto` falls back to the stick and `native` leaves the camera still. This applies to older profiles too. Use `stick` to stay on the controller path. Wheels and minigames use the stick in every mode. All three choices are valid even when the interface is unavailable. The [live state](LIVE-SETTINGS.md#aiming-status) reports the actual route separately. Neither a draft nor a saved preference establishes availability.

The two numeric settings `native_aim.smoothing_ms` (0–100 ms) and `native_aim.acceleration` (0–2 extra gain per 1,000 counts/s) default to 0. [Mouse scales and inversion](UI.md#mouse-aiming) are shared. The `stick_aim` group applies only to the stick.

API 2 clients should fetch `describe` and `read` again on connection. A full draft must include all three fields. A missing field or wrong JSON type gives `bad_request`. Unknown choices and out-of-range numbers fail validation. A draft cached from an older service can be incomplete.

Profile files still use version 2. The new `[aim]` and `[native_aim]` sections are optional on load. Earlier files retain their stick calibration and inherit the defaults above. When 7.1.2 reads a file with these sections it warns, ignores them and omits them on its next save.

## Keyboard layouts

A configuration has a `layout`: `standard`, or `compact` for a keyboard without a number pad. `describe` lists them with labels. Prompts need nothing extra: they show the first key that is bound.

In the file it is `layout` under `[keyboard]`, and it decides the keys of all actions the file leaves out. A saved file lists only what the player set, so changing that line by hand works too. `kbm_probe --print-config FILE` shows the complete result.

A file from version 1 is still read, with a `version` warning. The first save converts it and keeps the old one as `FILE.v1`. If that name holds a different file, it becomes `FILE.v1.2`, then `.v1.3`; no copy is ever replaced. If no copy can be made, saving fails and the old file stays.

## Wrong shape or wrong value

- **Wrong shape:** a missing or unknown field, the wrong JSON type, text outside ASCII, or more than four keys for one action. This is a mistake in the client: `bad_request` with a `message`.
- **Wrong value:** out of range, an unknown key name, a fraction where a whole number is needed. `validate` answers `ok: true`, `valid: false` and lists the issues. `apply` and `rebind` answer `invalid` with the issues.

## Capture results

A start that fails gets one error reply and no result: `stale`, `busy` (a capture is already waiting) or `unfocused`. A start that succeeds gets exactly one result:

| `result` | Meaning |
|---|---|
| `captured` | `key` has the name |
| `cancelled` | By request, or Esc was pressed |
| `controller` | The player used the controller |
| `unfocused` | The game lost focus |
| `superseded` | A configuration was applied, or something else started a capture |
| `timeout` | Nothing was pressed for 15 seconds. A key pressed later is not captured, even if the result is still on its way |

A cancel request can arrive just after the key. It is then answered `not_capturing`, and the start request still gets `captured`.

If the connection closes, the capture ends and nothing is sent.

`capture_start` listens to the keyboard and mouse of the machine that runs the service. A page open on another device can also read its own keyboard, without this operation.

## Issues

`severity` (`warning`, `error`), `code`, `message` for people, and where it is: `setting` (such as `mouse.sensitivity`), or `context` with `action` or `key`. A conflict also lists `actions`. `context` may name a layer. New codes: `bad_trigger` (this key cannot be used that way there) and `layer_unreachable` (warning: the action that opens a layer has no key). Fields that do not apply are absent.

## Errors

`ok` is false and `error` is one of `bad_request`, `unsupported_api`, `unknown_op`, `invalid` (with `issues`), `stale` (with `applied_revision`), `io` (saving failed), `file_invalid`, `file_changed`, `busy`, `unfocused` or `not_capturing`.

## Security, for the network version

- Loopback only unless the player switches on network access.
- Pairing code shown on the machine running the service, then a random token on every request. Limited attempts.
- Check `Host` and `Origin`, so that a web page elsewhere cannot use the player's browser to change settings.
- Maximum request size of 64 KiB. Key presses are never logged; a capture reports one key, to the client that asked.
