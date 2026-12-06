#!/bin/sh
set -eu

project_directory=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
temporary_directory=$(mktemp -d)
trap 'rm -rf "$temporary_directory"' EXIT INT TERM

# The voice module fixture links a fake libpulse from its own directory, as
# Discord's links the real one.
c++ -std=c++20 -O0 -fPIC -shared -Wl,-soname,libpulse.so.0 \
  "$project_directory/test/fixtures/fake_pulse.cc" \
  -o "$temporary_directory/libpulse.so.0"
c++ -std=c++20 -O0 -fPIC -shared \
  "$project_directory/test/fixtures/voice_module.cc" \
  "$temporary_directory/libpulse.so.0" '-Wl,-rpath,$ORIGIN' \
  -o "$temporary_directory/discord_voice.node"
c++ -std=c++20 -O2 \
  "$project_directory/test/fixtures/preload_loader.cc" \
  -ldl \
  -o "$temporary_directory/preload-loader"
c++ -std=c++20 -O2 \
  "$project_directory/test/fixtures/recapture_loader.cc" \
  -ldl \
  -o "$temporary_directory/recapture-loader"

preload_library="$project_directory/native/build/Release/discord_soundshare_fix_preload.so"
inspector="$project_directory/native/build/Release/discord_soundshare_fix_inspect"
test -f "$preload_library"
test -x "$inspector"
inspection=$("$inspector" "$preload_library" "$temporary_directory/discord_voice.node")
printf '%s\n' "$inspection" | grep -q '^compatible'
printf '%s\n' "$inspection" | grep -q '^ring-realign.compatible'
printf '%s\n' "$inspection" | grep -q '^recapture.compatible'
LD_PRELOAD="$preload_library" "$temporary_directory/preload-loader" "$temporary_directory/discord_voice.node"
DISCORD_SOUNDSHARE_FIX_RING_DISABLE=1 LD_PRELOAD="$preload_library" \
  "$temporary_directory/preload-loader" "$temporary_directory/discord_voice.node" ring-disabled
LD_PRELOAD="$preload_library" "$temporary_directory/recapture-loader" "$temporary_directory/discord_voice.node"
DISCORD_SOUNDSHARE_FIX_RECAPTURE_DISABLE=1 LD_PRELOAD="$preload_library" \
  "$temporary_directory/recapture-loader" "$temporary_directory/discord_voice.node" disabled
status_addon="$project_directory/native/build/Release/discord_soundshare_fix_status.node"
env -u LD_PRELOAD node -e 'const s = require(process.argv[1]).readStatus(); if (s.state !== -1) process.exit(1)' "$status_addon"
LD_PRELOAD="$preload_library" node -e 'const s = require(process.argv[1]).readStatus(); if (s.state !== 0 || s.hits !== 0 || s.blocked !== 0 || s.ringState !== 0 || s.realigned !== 0 || s.silentRestarts !== 0 || s.recaptureState !== 0 || s.recaptured !== 0) process.exit(1)' "$status_addon"
DISCORD_SOUNDSHARE_FIX_DISABLE=1 LD_PRELOAD="$preload_library" node -e 'const s = require(process.argv[1]).readStatus(); if (s.state !== 3 || s.recaptureState !== 3) process.exit(1)' "$status_addon"
