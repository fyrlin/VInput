// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "diagnostic.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <utility>

using namespace std::chrono_literals;

namespace kbm::diag {
namespace {
constexpr Time scan_every = 1s, show_every = 16'666us, status_every = 1s, escape_hold = 2s;
constexpr int detach_tries = 10, retakes = 10;

const char* text(bool b) { return b ? "true" : "false"; }
const char* text(std::optional<bool> b) { return b ? text(*b) : "null"; }
std::string json_text(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        // Names and paths are plain; anything else in them has no business here.
        out += static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7e ? '?' : c;
    }
    return out + '"';
}
template <class T> std::string field(const char* name, T value) {
    if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) return std::string(",\"") + name + "\":" + std::to_string(value);
    else return std::string(",\"") + name + "\":" + text(value);
}
}  // namespace

struct Diagnostic::Device {
    Device(int number, std::string where, std::unique_ptr<Port> open, std::vector<usb::Source> what, DeviceHub* shared)
        : id(number), path(std::move(where)), port(std::move(open)), sources(std::move(what)), own(input), hub(shared ? *shared : own) {}
    int id;
    std::string path;
    std::unique_ptr<Port> port;
    std::vector<usb::Source> sources;
    Port::Identity identity;
    std::vector<usb::HidInterface> had_driver;  // before we took it
    // An engine of its own for each device, so nothing of another one can show up here.
    Input input;
    DeviceHub own;
    DeviceHub& hub;
    std::optional<usb::Reader> reader;
    KeySet keys;
    MouseCounts motion;
    std::int64_t wheel = 0;
    Time next_show{0}, next_status{0}, last_report{0}, longest_gap{0};
    [[nodiscard]] std::string model() const { return key(path, identity); }
    static std::string key(const std::string& path, Port::Identity i) { return path + ' ' + std::to_string(i.vendor) + ':' + std::to_string(i.product); }
    std::uint64_t reports = 0, reports_at_status = 0;
    int taken_again = 0;
    bool gone = false;
};

Diagnostic::Diagnostic(Bus& bus, Options options, Write write, Sleep sleep)
    : bus_(bus), options_(std::move(options)), write_(std::move(write)), sleep_(std::move(sleep)) {}
Diagnostic::~Diagnostic() {
    for (auto& d : devices_) return_device(*d);
}

void Diagnostic::line(const char* type, Time now, const std::string& fields) {
    if (writable_) writable_ = write_(std::string("{\"diag\":1,\"type\":\"") + type + "\",\"time_us\":" + std::to_string(now.count()) + fields + "}\n");
}
void Diagnostic::problem(const char* where, int error, int id, Time now) {
    line("error", now, ",\"where\":" + json_text(where) + field("errno", error) + ",\"text\":" + json_text(std::strerror(error)) + (id ? field("id", id) : ""));
}

void Diagnostic::start(Time now) {
    started_ = now;
    line("hello", now, std::string(",\"mode\":\"") + (options_.watch ? "watch" : "list") + "\",\"version\":" + json_text(options_.version) +
                           field("seconds", options_.watch ? options_.limit / 1s : 0) + ",\"system\":" + json_text(options_.system));
    scan(now);
    next_scan_ = now + scan_every;
    if (!options_.watch) stop(known_.empty() ? "nothing_to_read" : "done", now);
}

std::optional<bool> Diagnostic::any_driver(Port& port, const std::vector<usb::Source>& sources) {
    std::optional<bool> any = false;
    for (const auto& s : sources) {
        const auto one = port.system_driver(s.interface);
        if (one == true) return true;
        if (!one) any.reset();
    }
    return any;
}

namespace {
// Xbox controllers and the like do not say what they are in the way of HID.
bool vendor_controller(usb::Bytes d) {
    while (d.size() >= 2 && d[0] >= 2 && d[0] <= d.size()) {
        if (d[1] == 4 && d[0] >= 9 && d[5] == 0xff && (d[6] == 0x5d || d[6] == 0x47)) return true;
        d = d.subspan(d[0]);
    }
    return false;
}
}  // namespace

// Reads the descriptions only.
bool Diagnostic::look(Port& port, Seen& seen, int id, Time now) {
    const auto identity = port.identity();
    if (!identity) { problem("identity", port.error, id, now); return false; }
    seen.identity = *identity;
    const auto configuration = port.configuration();
    if (configuration.empty()) problem("configuration", port.error, id, now);
    bool controller = vendor_controller(configuration), unclear = false;
    for (const auto& i : usb::find_interfaces(configuration)) {
        std::optional<usb::ReportFormat> format;
        const auto driver = port.system_driver(i);
        // Restarting the device concerns all of them, also those we do not read.
        if (driver == true) seen.had_driver.push_back(i);
        if (i.report_descriptor && seen.identity.vendor != sony) {
            const auto description = port.report_descriptor(i);
            if (description.empty()) problem("report_descriptor", port.error, id, now);
            else format = usb::ReportFormat::parse(description);
        }
        const bool described = format.has_value();
        controller |= format && format->controller();
        unclear |= !described && !i.boot_keyboard && !i.boot_mouse;
        if (!format && i.boot_keyboard) format = usb::ReportFormat::boot_keyboard();
        if (!format && i.boot_mouse) format = usb::ReportFormat::boot_mouse();
        const bool keyboard = format && format->keyboard(), mouse = format && format->mouse();
        seen.interfaces += std::string(seen.interfaces.empty() ? "" : ",") + "{\"number\":" + std::to_string(i.number) +
                           field("endpoint", +i.endpoint) + field("max_packet", +i.max_packet) + field("interval", +i.interval) +
                           field("keyboard", keyboard) + field("mouse", mouse) + field("boot", i.boot_keyboard || i.boot_mouse) +
                           field("longest_report", format ? format->longest() : 0) + field("described", described) +
                           field("system_driver", driver) + "}";
        if (keyboard || mouse) seen.sources.push_back({i, *format, described});
    }
    // Taking the wrong device could cost the player their controller, so any doubt means no.
    seen.unusable = seen.identity.vendor == sony ? "sony" : controller ? "controller" : seen.sources.empty() ? "no_keys_or_mouse" : unclear ? "unclear" : nullptr;
    return true;
}

void Diagnostic::scan(Time& now) {
    const auto paths = bus_.paths();
    if (paths.empty() && bus_.error && bus_.error != last_scan_error_) problem("scan", bus_.error, 0, now);
    last_scan_error_ = paths.empty() ? bus_.error : 0;
    // A path that is gone may come back as another device.
    std::erase_if(known_, [&](const auto& k) {
        return std::find(paths.begin(), paths.end(), k.first) == paths.end() &&
               std::none_of(devices_.begin(), devices_.end(), [&](const auto& d) { return d->path == k.first; });
    });
    for (const auto& path : paths) {
        if (!writable_) return;  // nobody reads: take nothing
        if (known_.contains(path)) continue;
        const int id = next_id_++;
        known_[path] = id;
        auto port = bus_.open(path, false);
        if (!port) { problem("open", bus_.error, id, now); continue; }
        Seen seen;
        if (!look(*port, seen, id, now)) continue;
        port.reset();
        const bool usable = !seen.unusable;
        line("device", now, field("id", id) + ",\"path\":" + json_text(path) + field("vendor", +seen.identity.vendor) + field("product", +seen.identity.product) +
                                field("usable", usable) + (usable ? "" : ",\"why\":" + json_text(seen.unusable)) + ",\"interfaces\":[" + seen.interfaces + "]");
        if (options_.watch && usable && writable_ && failed_[Device::key(path, seen.identity)] < 3) take(path, id, seen, now);
    }
    scanned_ = true;
}

void Diagnostic::take(const std::string& path, int id, const Seen& before, Time& now) {
    auto port = bus_.open(path, true);
    if (!port) return problem("take", bus_.error, id, now);
    // Another device may be there by now. Only what this very file says counts.
    Seen seen;
    if (!look(*port, seen, id, now)) return;
    if (seen.identity != before.identity || seen.unusable) {
        line("error", now, ",\"where\":\"changed\"" + field("errno", 0) + ",\"text\":\"another device\"" + field("id", id));
        known_.erase(path);
        return;
    }
    auto device = std::make_unique<Device>(id, path, std::move(port), seen.sources, options_.hub);
    auto& p = *device->port;
    device->identity = seen.identity;
    device->had_driver = seen.had_driver;
    bool changed = false;
    std::vector<int> refused(seen.sources.size());  // errno of the latest attempt, 0 if it was accepted
    const auto let_go = [&] {
        for (std::size_t i = 0; i < refused.size(); ++i) {
            const auto& interface = seen.sources[i].interface;
            refused[i] = 0;
            if (p.system_driver(interface) == false) continue;
            if (p.detach(interface)) changed = true;
            else refused[i] = p.error ? p.error : EIO;
        }
        return any_driver(p, seen.sources);
    };
    const auto any_refused = [&] { return std::any_of(refused.begin(), refused.end(), [](int e) { return e != 0; }); };
    // The system may take it back at once; Control Hub saw that on firmware 5.02.
    auto held = let_go();
    for (int i = 0; (held == true || (!held && any_refused())) && i < detach_tries; ++i) {
        now = sleep_(100ms);
        held = let_go();
    }
    for (const int e : refused) if (e) problem("detach", e, id, now);
    // Refused, and no word on who holds it: then it is not ours.
    bool ok = held == false || (!held && !any_refused());
    for (const auto& s : seen.sources) {
        // Only these can switch at all. The system's driver may have chosen the other format.
        if (!ok || (!s.interface.boot_keyboard && !s.interface.boot_mouse)) continue;
        changed = true;
        if (p.set_protocol(s.interface, s.described)) continue;
        problem("set_protocol", p.error, id, now);
        if (!s.described) ok = false;  // its reports would be read wrongly
    }
    if (ok) {
        device->reader.emplace(device->hub, id, [&p](unsigned long request, void* argument) { return p.call(request, argument); }, seen.sources);
        if (scanned_) device->reader->device().doubt();
        ok = device->reader->endpoints() > 0;
        if (!ok || device->reader->refused()) problem("read", device->reader->counters().last_error, id, now);
    }
    line("taken", now, field("id", id) + field("ok", ok) + field("system_driver", held) + field("refused", device->reader ? device->reader->refused() : 0));
    if (!ok) {
        ++failed_[device->model()];  // giving it back can make it look new
        if (!changed) return;  // so there is nothing to undo
        return_device(*device);
        line("returned", now, field("id", id) + field("ok", device->port->error == 0) + field("system_driver", std::optional<bool>{}));
        return;
    }
    // Makes the engine listen, so that not even the first small movement is held back.
    device->input.key(Key::F12, true, now);
    device->input.key(Key::F12, false, now);
    const auto s = device->input.snapshot(now);
    device->motion = s.motion;
    device->last_report = now;
    device->next_status = now + status_every;
    devices_.push_back(std::move(device));
}

void Diagnostic::add(Moved& to, const Device& d) {
    if (!d.reader) return;
    const auto m = d.reader->device().moved();
    const auto& c = d.reader->counters();
    to.counts = {to.counts.x + m.x, to.counts.y + m.y};
    to.reports += d.reader->device().movements();
    to.lost += c.failed + c.stalled + d.reader->not_understood();
}
Diagnostic::Moved Diagnostic::moved() const {
    auto all = gone_;
    for (const auto& d : devices_) add(all, *d);
    return all;
}

void Diagnostic::return_device(Device& device) {
    add(gone_, device);
    device.reader.reset();  // stops the transfers first
    device.port->error = 0;
    if (!device.port->give_back() && device.port->error == 0) device.port->error = -1;
}

void Diagnostic::show(Device& d, Time now) {
    const auto keys = d.reader ? d.reader->device().keys() : KeySet{};
    if (options_.hub) { d.keys = keys; return; }
    const auto s = d.input.snapshot(now);
    if (keys == d.keys && ((s.motion == d.motion && s.wheel == d.wheel) || now < d.next_show)) return;
    d.keys = keys;
    d.motion = s.motion;
    d.wheel = s.wheel;
    d.next_show = now + show_every;
    std::string names;
    for (std::size_t k = 0; k < key_count; ++k)
        if (keys[k]) names += (names.empty() ? "" : ",") + json_text(key_name(static_cast<Key>(k)));
    const auto& c = d.reader->counters();
    line("input", now, field("id", d.id) + ",\"keys\":[" + names + "],\"motion\":[" + std::to_string(d.motion.x) + "," + std::to_string(d.motion.y) + "]" +
                           field("wheel", d.wheel) + field("reports", c.reports) + field("lost", c.failed + c.stalled));
}

void Diagnostic::status(Device& d, Time now) {
    const auto& c = d.reader->counters();
    const auto passed = std::max<Time>(now - (d.next_status - status_every), 1us);
    const auto held = any_driver(*d.port, d.sources);
    line("status", now, field("id", d.id) + field("rate_hz", static_cast<std::int64_t>(c.reports - d.reports_at_status) * 1'000'000 / passed.count()) +
                            field("longest_gap_us", d.longest_gap.count()) + field("reports", c.reports) + field("lost", c.failed + c.stalled) +
                            field("stalled", c.stalled) + field("failed", c.failed) + field("not_understood", d.reader->not_understood()) +
                            field("system_driver", held));
    d.reports_at_status = c.reports;
    d.longest_gap = Time{0};
    d.next_status = now + status_every;
    if (held != true || d.taken_again >= retakes) return;
    ++d.taken_again;
    for (const auto& s : d.sources) {
        if (d.port->system_driver(s.interface) != true) continue;
        if (!d.port->detach(s.interface)) { problem("detach", d.port->error, d.id, now); continue; }
        if (s.interface.boot_keyboard || s.interface.boot_mouse) d.port->set_protocol(s.interface, s.described);
    }
}

void Diagnostic::service(Device& d, Time now) {
    d.gone = !d.reader->service(now);
    if (const auto reports = d.reader->counters().reports; reports != d.reports) {
        // Only between reports close together: a mouse at rest is not a slow one.
        if (d.reports && now - d.last_report < 100ms) d.longest_gap = std::max(d.longest_gap, now - d.last_report);
        d.reports = reports;
        d.last_report = now;
    }
    show(d, now);
    if (d.gone) {
        // Unplugged, or still there but no longer readable: then the system must get it back.
        const bool there = d.port->identity().has_value();
        if (there) { problem("read", d.reader->counters().last_error, d.id, now); ++failed_[d.model()]; }
        return_device(d);
        line("gone", now, field("id", d.id));
        if (there) line("returned", now, field("id", d.id) + field("ok", d.port->error == 0) + field("system_driver", std::optional<bool>{}));
    } else if (now >= d.next_status) status(d, now);
}

KeySet Diagnostic::keys() const {
    KeySet out;
    for (const auto& d : devices_) out |= d->keys;
    return out;
}

bool Diagnostic::step(Time now) {
    if (ended_) return false;
    for (auto& d : devices_) service(*d, now);
    for (auto& d : devices_) if (d->gone) known_.erase(d->path);
    std::erase_if(devices_, [](const auto& d) { return d->gone; });

    const bool escape = std::any_of(devices_.begin(), devices_.end(), [](const auto& d) { return d->keys[index(Key::Escape)]; });
    if (!escape) escape_since_.reset();
    else if (!escape_since_) escape_since_ = now;

    if (!writable_) stop("output_closed", now);
    else if (options_.limit > 0s && now - started_ >= options_.limit) stop("time", now);
    else if (escape_since_ && now - *escape_since_ >= escape_hold) stop("escape", now);
    else if (now >= next_scan_) {
        scan(now);
        next_scan_ = now + scan_every;
    }
    return !ended_;
}

void Diagnostic::stop(const char* reason, Time now) {
    if (std::exchange(ended_, true)) return;
    if (options_.before_end) options_.before_end(now);
    struct Returned { int id; bool ok; std::string path; Port::Identity identity; std::vector<usb::HidInterface> had_driver; };
    std::vector<Returned> returned;
    for (auto& d : devices_) {
        return_device(*d);
        if (d->port->error) problem("give_back", d->port->error, d->id, now);
        returned.push_back({d->id, d->port->error == 0, d->path, d->identity, d->had_driver});
    }
    devices_.clear();  // closes them
    if (!returned.empty()) now = sleep_(3s);  // the system looks at them again
    for (const auto& r : returned) {
        std::optional<bool> back;
        // By now something else may be plugged in there. Then nothing is known about this one.
        if (auto port = bus_.open(r.path, false); port && port->identity() == r.identity && !r.had_driver.empty()) {
            back = true;
            for (const auto& i : r.had_driver) {
                const auto one = port->system_driver(i);
                if (one == false) { back = false; break; }
                if (!one) back.reset();
            }
        }
        line("returned", now, field("id", r.id) + field("ok", r.ok) + field("system_driver", back));
    }
    line("end", now, std::string(",\"reason\":\"") + reason + "\"");
}
}  // namespace kbm::diag
