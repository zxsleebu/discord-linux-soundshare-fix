# Discord Linux Soundshare Fix

[![CI](https://github.com/zxsleebu/discord-linux-soundshare-fix/actions/workflows/ci.yml/badge.svg)](https://github.com/zxsleebu/discord-linux-soundshare-fix/actions/workflows/ci.yml)
[![MIT License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Linux x86_64](https://img.shields.io/badge/platform-Linux%20x86__64-fcc624?logo=linux&logoColor=black)](#compatibility)

Prevents Discord screen-share audio from dropping out when PipeWire or
PulseAudio creates a new audio node on Linux, from reaching viewers about a
second late when an application's stream starts behind Discord's mixer, and
from leaving out an application that was paused when sharing started.

Discord normally treats every newly monitored sink input as a fresh successful
soundshare start. That duplicate notification reaches
`LocalUser::SignalOnSoundshare`, destroys the active WebRTC audio send stream,
and creates it again. This fix makes only duplicate success notifications
idempotent while audio is playing. The first start, every stop/failure, and
Discord's original audio capture cadence remain unchanged.

After at least 0.5 s in which Discord read no soundshare audio, a duplicate is
forwarded again. Discord sends viewers no audio frames while every captured
application is silent or paused; continuing the old send stream after such a
gap was observed to leave viewers' audio one to two seconds behind the picture,
typically when a video player was opened. Restarting during silence drops
nothing, exactly as unpatched Discord does. Silence is detected by the
late-stream hook below; on a build where that hook is unsupported, every
duplicate is suppressed as before.

Separately, Discord mixes every captured application into a one-second ring
buffer. A stream that starts or resumes behind the reader is ignored by
Discord's own bookkeeping and stays about one second late until it is paused
again; a video player is the usual victim. The second hook moves such a stream
to the reader, as Discord itself does when a stream is uncorked. See
[late streams](#late-streams-in-the-soundshare-mixer).

An application can also go missing from the share altogether. If sharing
starts while its stream is paused, PipeWire never connects Discord's capture of
it, and `pipewire-pulse` drops that capture after about 35 seconds. Discord does
not notice, so when the application plays again, viewers hear nothing from it
until the share is restarted. The fix has Discord capture the stream again once
it plays. See [paused streams](#paused-streams).

The default installer hooks Discord only in memory. It does not modify
`discord_voice.node`, Discord's JavaScript, or any system file. The optional
in-app indicator below adds a backed-up JavaScript loader.

## Optional in-app indicator

![Soundshare Fix indicator on Discord's screen-share button, showing a verified active hook and blocked duplicate restarts](docs/images/soundshare-indicator.png)

After building and installing the preload fix, enable the indicator for your client:

```bash
node bin/discord-soundshare-fix.mjs indicator-install --channel stable
node bin/discord-soundshare-fix.mjs indicator-status --channel stable
```

Fully quit Discord (including the tray process) and start it from the usual icon.
A small dot appears at the upper-right corner of the screen-share button.
Hover over the dot, or focus the button with the keyboard, to see the tooltip.
Clicks still reach the original button, including **Stop Streaming**.

- Green: the native hook is installed and its jump bytes still match.
- Yellow: the library is waiting for the voice module.
- Red: the fix is absent, disabled, failed to install, or the hook no longer matches.
- Grey: status is unavailable, including an older loaded library without telemetry.

The tooltip reports signal calls and suppressed duplicate restarts in this renderer
process, not just the current stream. Zero suppressed restarts is normal. Further
lines count restarts forwarded after silence, late streams moved back to the
mixer's reader, and paused streams captured again, or say why one of those fixes
is inactive; they never change the dot color. Green does not prove audio quality,
A/V sync, or delivery to viewers.

The UI uses a separate, read-only Node-API bridge to the already-loaded preload
library. It does not install another hook, expose privileged APIs to the page,
open a debugging port, or change Electron security settings. Exact English and
Russian accessible screen-share button names are supported; unknown labels are
ignored. Pop-out windows without the voice module are not covered.

Installation backs up `discord_voice/index.js` next to the original, adds the
`discord-soundshare-indicator/` subdirectory, and updates our preload library
(saving the previous library as `.before-indicator`). Changes to the loader or its
backup are checksum-protected. Existing client mods are preserved. Uninstall with:

```bash
node bin/discord-soundshare-fix.mjs indicator-uninstall --channel stable
```

Then restart Discord. This restores the original loader but leaves the audio fix
installed. Inert indicator payload files are retained for any still-running client.
Discord updates can replace the loader: rerun `indicator-install` for a new build.
**An absent indicator is not a healthy status.** `indicator-status` checks files,
not the state of a running client. The indicator itself requires the voice wrapper
to load; if it cannot load, no badge can be drawn.

## Automatic repair after Discord updates (optional)

For a Linux desktop using systemd's XDG autostart generator (including this
KDE setup), enable local maintenance after installing the preload fix:

```bash
node bin/discord-soundshare-fix.mjs maintenance-install --channel stable
node bin/discord-soundshare-fix.mjs maintenance-status
```

This opts the selected client into indicator repair and adds:

- A preflight check in the existing launcher, before Discord starts.
- `discord-soundshare-fix-maintenance.service`, a user service polling only the
  selected Discord installations and the fix's managed launch files every 3 seconds.
- A separate drop-in for the existing generated autostart unit, such as
  `app-discord@autostart.service.d/50-soundshare-fix.conf`. It sends autostart through
  our launcher and the version-independent `/usr/bin/discord` entrypoint. Rewriting
  `~/.config/autostart/discord.desktop` no longer bypasses the fix in a systemd XDG
  session. No second autostart entry is created, and the native autostart toggle and
  conditions remain in control. Supported plain flags such as `--start-minimized`
  are preserved; later argument customizations are reported for review.

Maintenance uses a self-contained copy in the installed payload, not this Git
checkout or a temporary Node version-manager path. It does not download or execute
updates from the internet. The service runs without root, with a read-only filesystem
except the selected Discord config roots, the fix payload, and the applications
directory; code writes only its specific managed files.

New builds must have a recognizable voice wrapper and stable wrapper/module
fingerprints for at least two seconds before injection. The original is backed up.
The launcher and watcher serialize writes with `flock`. A byte-identical original
that lost its injection can be restored, as can missing owned payloads. **A changed
existing wrapper, backup, library, or payload is not silently overwritten.** In-place
module updates with a different wrapper may therefore require manual review rather
than automatic repair. The native compatibility inspector is rerun when a settled
module changes; an incompatible hook needs a new fix build, not another reinstall.

If Discord is already running without the library, or repair happens after its
voice module loaded, a deduplicated desktop notification asks for a full restart.
Maintenance never kills, restarts, or injects into a running Discord process.
The preflight is bounded; a maintenance failure does not prevent Discord opening.
State and diagnostics are stored in `maintenance-state.json` and the user service
journal. `status` distinguishes a protected systemd autostart from a changed desktop
entry; file checks alone are not proof of a healthy running hook.

To remove maintenance and restore the previous launcher:

```bash
node bin/discord-soundshare-fix.mjs maintenance-uninstall
```

The audio fix and indicator remain installed, but automatic repair/autostart
protection are removed. Remove maintenance before uninstalling the indicator or
base fix. Ownership checks prevent uninstall from overwriting later custom changes;
original managed-file contents are saved in `maintenance.json`. Inert maintenance
payload files are retained for diagnosis.

## Install

Download and extract the latest release, then run:

```bash
./install.sh
```

No root access and no systemd service are required. Fully quit Discord,
including its tray process, and start it again from the usual icon.

The installer supports Stable, Canary, and PTB desktop entries. To select one:

```bash
./install.sh --channel canary
```

### Build from source

Requirements: Linux x86_64, Node.js 20 or newer, Python, a C++20 compiler,
`make`, and the PulseAudio client headers (`libpulse-dev` on Debian and Ubuntu,
`libpulse` on Arch, `pulseaudio-libs-devel` on Fedora). The library uses their
types only and does not link libpulse.

```bash
git clone https://github.com/zxsleebu/discord-linux-soundshare-fix.git
cd discord-linux-soundshare-fix
npm install
npm run verify
./install.sh
```

## What the installer changes

The payload is stored entirely in the user's data directory:

```text
~/.local/share/discord-soundshare-fix/
  libdiscord_soundshare_fix_preload.so
  discord-soundshare-fix-launch
  preload-installation.json
```

It also creates an XDG override at the same desktop ID, for example:

```text
/usr/share/applications/discord.desktop
            ↓ overridden by
~/.local/share/applications/discord.desktop
```

The override retains Discord's existing name, icon, `StartupWMClass`, URL
handler, and command-line arguments. KDE/GNOME therefore presents the same
Discord application and the same pinned icon. The only functional difference
is that the command first exports `LD_PRELOAD` and then executes the original
Discord binary.

If Discord already has an XDG autostart entry, the installer wraps that entry
too and preserves an exact backup for uninstall.

Launching `/usr/bin/discord` directly bypasses the desktop override. Launching
Discord from the application menu, a pinned icon, or a `discord://` link uses
the fix.

Flatpak is not supported by this installer yet because its sandbox requires a
different library placement and environment override.

## Discord updates

The native resolver is not tied to a Discord version. On every process start the
preload library waits for `discord_voice.node`, reads its local ELF symbol
table, finds the exact mangled symbol for
`LocalUser::SignalOnSoundshare(bool)`, and decodes enough whole x86-64
instructions for a safe trampoline. No version-specific file offset or object
layout offset is stored.

However, Discord can overwrite its autostart entry during an update, bypassing
the launcher. `status` reports this as `needs repair`; it is an installation
check, not proof that the fix is running. The optional UI loader may also need
reinstallation after updates.

The same resolver has been checked against:

| Discord build | Platform | Result |
| --- | --- | --- |
| Stable 1.0.156 | Linux x86_64 | Compatible, symbol `0x3bf110` |
| Canary 1.0.1773 | Linux x86_64 | Compatible, symbol `0x3c14f0` |
| Stable 1.0.164 | Linux x86_64 | Compatible, symbol `0x3ce1d0`; late-stream hook compatible |
| Canary 1.0.2165 | Linux x86_64 | Compatible, symbol `0x3cda90`; late-stream hook compatible |
| Stable 1.0.172 | Linux x86_64 | Compatible, symbol `0x3c8cc0`; late-stream hook and paused-stream recapture compatible |

The late-stream hook is stricter, because it reads Discord's mixer state.
`PulseAudioController::ReadAvailable()` must match a byte template of the
1.0.164 build; only the four controller field offsets and the
`pa_stream_is_corked` call may differ, and those are read from its
instructions. Any other difference disables just this hook.

This cannot promise compatibility with an arbitrary future rewrite. If Discord
removes local symbols, introduces an unsafe position-dependent prologue, or
changes the soundshare semantics, the hook fails closed and Discord continues
without the fix. In that case this project needs an update; it will not guess an
address and corrupt the process.

## Status, diagnostics, and uninstall

```bash
node ./bin/discord-soundshare-fix.mjs status
node ./bin/discord-soundshare-fix.mjs uninstall
```

Uninstall verifies the managed files, restores pre-existing user/autostart
entries byte-for-byte, and removes generated overrides and the payload.

Set `DISCORD_SOUNDSHARE_FIX_DISABLE=1` to load Discord without any part of the
fix. `DISCORD_SOUNDSHARE_FIX_RING_DISABLE=1` turns off only the late-stream hook,
and `DISCORD_SOUNDSHARE_FIX_RECAPTURE_DISABLE=1` only the capture of paused
streams. For runtime messages and the counters, launch once with:

```bash
DISCORD_SOUNDSHARE_FIX_DEBUG=1 \
  ~/.local/share/discord-soundshare-fix/discord-soundshare-fix-launch \
  /usr/bin/discord
```

Release archives also contain an offline compatibility inspector. A
`ring-realign` line reports the late-stream hook and a `recapture` line the
capture of paused streams; neither changes the exit status:

```bash
./dist/discord_soundshare_fix_inspect \
  ./dist/libdiscord_soundshare_fix_preload.so \
  ~/.config/discord/app-*/modules/discord_voice-*/discord_voice/discord_voice.node
```

To see the mixer itself, `scripts/soundshare-ring-snapshot.py` reads the running
client's memory read-only and prints how far each captured application is from
the reader. Reading another process needs root under the default
`kernel.yama.ptrace_scope=1`. `--watch` keeps running and logs only stalls,
bursts, late streams, stream changes and every restart the fix blocks or
forwards after silence; press Enter to mark the moment you hear a delay:

```bash
sudo python3 scripts/soundshare-ring-snapshot.py --watch | tee -i ~/soundshare-ring.log
```

## Safety model

- The Discord binary and `discord_voice.node` are never modified or
  redistributed.
- Function discovery uses an exact C++ symbol, not a byte-pattern guess.
- The decoder rejects relative branches, calls, RIP-relative operands, and
  unknown instructions in the overwritten prologue.
- Loaded bytes must match the ELF file before memory is changed.
- The trampoline jump preserves every CPU register.
- The libpulse calls the library defines change behavior only when
  `discord_voice.node` makes them; every other caller reaches libpulse unchanged.
- Desktop writes are atomic and pre-existing user files are backed up.
- Unrecognized updates fail closed.

## Verified event chain

```text
new PulseAudio sink input
  → PulseAudioController::MonitorSinkInput
  → duplicate Status::Success
  → AudioDevice::Impl::OnStart
  → LocalUser::SignalOnSoundshare(true)
  → DestroyAudioStream + CreateAudioStream
```

The preload hook tracks active `LocalUser` instances itself, so it does not rely
on Discord's changing object layout. A duplicate `true` is suppressed unless no
soundshare audio was available for 0.5 s; `false` removes that instance from the
active set and is forwarded to Discord.

## Late streams in the soundshare mixer

`PulseAudioController` mixes every monitored sink input into one ring of 96000
samples, one second of 48 kHz stereo. Each stream adds its samples at its own
write counter; the reader copies 10 ms frames to WebRTC and stops at the slowest
active stream, which `ReadAvailable()` computes as the smallest
`write - read`. A new stream and an uncorked stream start at the current reader.

That subtraction is unsigned. When a stream's counter ends up behind the reader,
which was observed for players and notification sounds as they started, its
distance wraps to a huge number and the stream is no longer considered. Its
samples land in slots the reader reaches only after a full lap, so viewers hear
that application roughly one second late, until the stream is corked and
uncorked again. If every active stream is behind, the reader would never stop.

Before Discord computes the minimum, the hook moves every active stream that is
behind the reader up to the reader. It skips corked streams just as Discord does,
and it changes only the counter with an atomic compare-and-swap. Samples the
stream had already written behind the reader may still play once, a lap later.

## Paused streams

When sharing starts, `PulseAudioController` opens one record stream per sink
input and points it at that sink input with `pa_stream_set_monitor_stream`.
PipeWire connects such a capture only while the stream it monitors runs. If a
player is paused (corked) at that moment, the capture waits, and `pipewire-pulse`
gives up on it after about 35 seconds; its journal then shows
`[discord_capture] timeout on stream`. Discord sets no state callback on its
captures, so it never learns this:

```text
share starts while the player is corked
  → SinkIdentified → pa_stream_connect_record(monitor of the player)
  → ~35 s later: pipewire-pulse fails the capture, Discord is not told
player uncorks → sink input change → "cork state 0", the failed capture is kept
```

Viewers then hear every other application but not that one until the share
restarts. It happens whenever sharing starts during a pause in a player that
keeps one stream and corks it while paused, such as mpv or a music player.

The library wraps three libpulse calls when `discord_voice.node` makes them:

- `pa_stream_connect_record` gives each capture of a sink input a state callback,
  which remembers the capture once it fails.
- `pa_context_set_subscribe_callback` wraps Discord's event handler,
  `PulseAudioController::OnPulseAudioEvent`, which Discord subscribes with its
  controller as userdata. After Discord has handled a change to a sink input
  whose capture failed, the library asks the server whether the sink input is
  still corked. Once it plays, Discord is told the sink input was removed, so
  `OnSinkDeleted` drops the failed capture, and the library then calls
  `PulseAudioController::MonitorSinkInput` on the controller with the sink
  input's info, which makes a new capture.
- `pa_stream_disconnect` forgets a failed capture that Discord lets go.

`MonitorSinkInput` is called directly because `SinkIdentified` captures a sink
input only the first time it sees its index after sharing starts. Telling
Discord the sink input was added again is not enough: it keeps the index in that
set and only updates the cork state of a capture it no longer has.

No Discord code is patched. The recapture is enabled only when the voice module
imports every libpulse call it relies on, sets no stream state callback of its
own, and has both functions under their exact symbols. The inspector's
`recapture` line reports this. A sink input whose new captures fail three times
in a row while it plays is left alone.

## Credits

Root cause analysis and the first working patch were developed collaboratively
by [sleebu](https://github.com/zxsleebu) and OpenAI Codex, using runtime logs and
reverse engineering of the locally installed Discord module.

Discord is a trademark of Discord Inc. This project is an independent,
unofficial compatibility fix and is not affiliated with Discord Inc.
