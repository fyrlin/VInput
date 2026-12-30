#!/usr/bin/env bash
# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Checks that the portable core compiles and links with the PS5 Payload SDK.
# Build only: nothing is sent to or run on a console, and nothing is kept.
#
# usage: ps5_build_check.sh SDK_DIR     (needs the clang and lld the SDK asks for)
set -euo pipefail
sdk=$(realpath "${1:?usage: ps5_build_check.sh SDK_DIR}")
root=$(realpath "$(dirname "$0")/..")
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
cat > "$work/main.cpp" <<'CPP'
#include "kbm/config.hpp"
#include "kbm/input.hpp"
#include "kbm/replay.hpp"
#include "kbm/ui.hpp"
#include "reader.hpp"
#include <cstdio>
#include <thread>
int main() {
    using namespace std::chrono_literals;
    kbm::Input input;
    std::thread([&] { input.key(kbm::Key::W, true, 1ms); input.mouse({100, 0}, 2ms); }).join();
    kbm::DeviceHub hub(input);
    kbm::usb::Reader usb(hub, 1, [](unsigned long call, void* argument) { return ioctl(-1, call, argument); }, {});
    const auto parsed = kbm::parse_config(kbm::serialize_config(kbm::default_config()));
    std::printf("%d %d %f\n", usb.endpoints(), parsed.ok(), input.snapshot(3ms).aim.yaw);
}
CPP
pids=()
for source in "$root"/src/*.cpp "$root"/src/usb/*.cpp "$root"/platform/usb/*.cpp "$root"/src/truekeys/*.cpp "$root"/src/mnk/*.cpp "$root"/src/gta6/*.cpp "$work/main.cpp"; do
    "$sdk/bin/prospero-clang++" -std=c++20 -O2 -Wall -Wextra -Werror -I"$root/include" -I"$root/platform/usb" \
        -c "$source" -o "$work/$(basename "$source" .cpp).o" & pids+=($!)
done
for pid in "${pids[@]}"; do wait "$pid"; done
"$sdk/bin/prospero-clang++" "$work"/*.o -o "$work/check.elf"
echo "core builds and links for PS5: $(stat -c %s "$work/check.elf") bytes, not run"
