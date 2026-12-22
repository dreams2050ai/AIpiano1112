# AIpiano1112 · Pixel-Screen BLE MIDI Piano Companion

**English** | [简体中文](README.zh-CN.md)

Turns a 32×32 pixel matrix into a visual side-display for a digital piano: play the keys and rainbow light columns fall down the screen; stop playing and the board drives the piano itself, performing its built-in melodies one after another.

- **Target platform**: TuyaOpen / T5AI (BK7258), board `TUYA_T5AI_PIXEL`
- **Wireless role**: BLE MIDI **Central** (actively scans for and connects to the instrument)
- **Runtime form**: Bluetooth only — no Wi-Fi, no cloud, no app
- **Current version**: 1.0.3

---

## Table of contents

- [Features](#features)
- [Hardware and dependencies](#hardware-and-dependencies)
- [Repository layout](#repository-layout)
- [Quick start](#quick-start)
- [Buttons and interaction](#buttons-and-interaction)
- [Display and pitch mapping](#display-and-pitch-mapping)
- [Configuration](#configuration)
- [How it works](#how-it-works)
- [Documentation index](#documentation-index)
- [Known limitations](#known-limitations)
- [License and credits](#license-and-credits)

---

## Features

1. **BLE MIDI auto-discovery**
   Active scanning, with candidate filtering on two channels at once: the 128-bit MIDI service UUID (`0x03B8`) and device-name keywords (Fingersonic / Keys / Piano / Keyboard / MIDI / GZUT / CASIO / YAMAHA / ROLAND / KORG). Caches up to 12 candidates and 32 peer advertising records.

2. **Three-state application loop**
   `BOOT → SCANNING → CONNECTED`. Entering CONNECTED starts auto-performance automatically; a disconnect returns to scanning and reconnects.

3. **Practice visualization**
   Note On/Off reported by the instrument is mapped to a screen column and falls from row 31 toward row 0 over a 900 ms period, with a 4-pixel trail and a rainbow gradient that shifts hue row by row.

4. **Fallback auto-performance**
   When nobody is playing, five built-in melodies loop in random order (never repeating the previous one) and are sent back to the instrument as BLE MIDI Note On/Off.

5. **20-second idle auto-resume**
   Manual playing interrupts the auto-performance; after 20 seconds without input it resumes **from where it paused** instead of restarting from the beginning (only button B and a reconnect restart from the top).

6. **Stuck-note protection**
   Before a mode switch or a disconnect, a Note Off is sent for every note the auto-performance is currently sounding, so the instrument never hangs on a sustained tone.

7. **Power-on self-test**
   For 4 seconds after boot, a rainbow dot climbs each column from bottom to top, sweeping the whole matrix column by column (hue shifts with both column and row index); BLE scanning then starts after one more second.

8. **On-screen text system**
   Self-rendered text on a Picopixel 3×5 glyph set: measures text width, centers it, and when too wide collapses to "keep head and tail + `*` ellipsis", combined with a scrolling palette for rainbow text.

9. **Standalone BLE-MIDI protocol library**
   `components/libble_midi/` implements BLE-MIDI 1.0 PDU encoding/decoding and a MIDI message state machine with zero dependency on `tkl_*` / `tal_*` / NimBLE, so it can be reused on its own.

---

## Hardware and dependencies

| Item | Description |
| --- | --- |
| MCU | T5AI (BK7258), TuyaOpen platform `TUYA_T5AI_PIXEL` |
| Display | On-board 32×32 pixel matrix, handle obtained via `board_pixel_get_handle()` |
| Buttons | OK / A / B (`BUTTON_NAME` / `BUTTON_NAME_2` / `BUTTON_NAME_3`, defined by the board) |
| Bluetooth | NimBLE, SERVER + CLIENT roles started once at boot |
| Peer device | Digital piano / MIDI keyboard supporting BLE MIDI (GATT service `0x03B8`) |
| SDK | TuyaOpen (`tos.py` for build, flash, monitor) |

---

## Repository layout

```
AIpiano1112/
├── src/
│   ├── tuya_main.c          # Entry: logging, board registration, button registration, main loop
│   ├── app_piano.c          # App state machine, pixel rendering, practice/auto performance, scan-list UI
│   ├── piano_song.c         # Built-in melody library (5 songs)
│   ├── ble_midi_in.c        # BLE MIDI Central: scan/connect/GATT discovery/TX queue
│   ├── ble_midi_stack.c     # One-shot NimBLE init + local MIDI GATT registration
│   └── ble_midi_common.c    # App glue: PDU pipe, event dispatch, statistics
├── include/                 # Headers for the modules above
├── components/
│   └── libble_midi/         # Standalone BLE-MIDI 1.0 codec/parser library (no platform dependency)
├── config/                  # Saved project configuration snapshots
├── docs/
│   ├── ARCHITECTURE.md      # Implementation details (modules, state machine, render pipeline, timing)
│   ├── BUILD_AND_FLASH.md   # Build, version bump, flashing, serial log
│   └── DEBUG_NOTES.md       # Debugging notes and pitfalls
├── app_default.config       # Project default configuration (includes version)
├── CMakeLists.txt
├── Kconfig
├── CHANGELOG.md
├── LICENSE                  # Apache-2.0
└── .gitignore
```

---

## Quick start

Prerequisite: a TuyaOpen SDK checkout with a working `tos.py` (using the Python interpreter from the SDK's own virtual environment is recommended, to avoid a mismatched Python on `PATH`).

```bash
# 1. Enter the project directory (relative to the SDK root)
cd apps/tuya_t5_pixel/AIpiano1112

# 2. Build
python <TuyaOpen root>/tos.py build

# 3. Flash (replace COM5 with your port)
python <TuyaOpen root>/tos.py flash -p COM5

# 4. Watch the log
python <TuyaOpen root>/tos.py monitor -p COM5
```

A successful build ends with `BUILD SUCCESS` and prints `Target / Output / Platform / Chip / Board`.

Version bumps, flashing details and cache cleaning are covered in [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md).

Prebuilt firmware for v1.0.3 is attached to the [Releases](../../releases) page.

---

## Buttons and interaction

| Situation | Action | Behavior |
| --- | --- | --- |
| Scanning, ≥ 2 candidates | A | Move selection up (wraps around) |
| Scanning, ≥ 2 candidates | B | Move selection down (wraps around) |
| Scanning, 0 candidates | OK short press | Restart scanning |
| Scanning, has candidates | OK short press | Connect to the selected device |
| Connected | A | Stop auto-performance, enter practice mode (`PRACTICE`) |
| Connected | B | Pick a new random song from the start, enter auto mode (`AUTO`) |
| Connected | OK short press / 2 s long press | Disconnect and return to scanning |

Button parameters: long press 2000 ms, long-press repeat 500 ms, debounce 50 ms, repeat detection 2 counts / 500 ms.

---

## Display and pitch mapping

- **Range**: MIDI `48` (C3) to `84` (C6) — 37 semitones, exactly 22 white keys and 15 black keys.
- **White-key columns**: `s_white_x[22] = {0,1,3,4,6,7,9,10,12,13,15,16,17,19,20,22,23,25,26,28,29,31}`, matching the uneven spacing of a real keyboard.
- **Black-key columns**: the midpoint between the two neighbouring white keys; if those are ≤ 1 pixel apart it falls back to the left white key's column.
- **Out-of-range snapping**: notes below 48 land on column 0, notes above 84 on column 31, so nothing ever goes out of bounds.
- **Brightness**:
  - Practice / key press: base `0.05`;
  - Auto-performance: base `0.10`;
  - Auto-performance with all 32 columns lit: reduced to `0.03` (whole-screen dim to avoid glare);
  - Per-pixel minimum clamped at `0.004`.
- **Colors**: each trail picks one random hue at creation time (`tal_system_get_random(360)`); at render time the hue is offset by `hue + dist*9` according to the pixel's distance `dist` along the trail, producing a bright head, dim tail and a per-cell color shift.

---

## Configuration

`Kconfig` exposes two switches:

| Option | Default | Purpose |
| --- | --- | --- |
| `CONFIG_ENABLE_PIANO_LUX_BLE_MIDI` | `y` | Enables BLE MIDI Central and `select ENABLE_BLUETOOTH` |
| `CONFIG_ENABLE_PIANO_BLE_ONLY_MODE` | `y` | Bluetooth-only mode: no Wi-Fi / AI / cloud UI; the BLE stack runs as BLE only |

Key entries in `app_default.config`:

```
CONFIG_ENABLE_PIANO_LUX_BLE_MIDI=y
CONFIG_ENABLE_PIANO_BLE_ONLY_MODE=y
CONFIG_PROJECT_VERSION="1.0.3"
```

> When bumping the version, change `CONFIG_PROJECT_VERSION` in **both** `app_default.config` and `config/TUYA_T5AI_PIXEL_AI_PIANO.config`, otherwise the artifact version will not match the actual firmware.

---

## How it works

The design is "one main loop thread + one BLE thread + hardware callbacks":

- **Main thread** (`tuya_app_main`, 4 KB stack, `THREAD_PRIO_1`) runs `user_main()` and finally enters the infinite loop of `app_piano_run()`, rendering one frame every 16 ms.
- **BLE thread** (`ble_midi_in.c`) handles scanning, connecting, GATT discovery and draining the TX queue, interacting with the main thread through mutex-protected state and a ring TX queue.
- **Callback side**: GAP / GATT callbacks parse advertising data in the stack context and feed received PDUs into the `libble_midi` parser, which ultimately calls back `app_piano_note_event()` to spawn a trail.

Module layering, the state machine, the render pipeline and MIDI send/receive with time handling are broken down in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

---

## Documentation index

| Document | Content |
| --- | --- |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Implementation details: module responsibilities, boot flow, state machine, render pipeline, BLE connection sequence, MIDI codec, extension points |
| [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md) | Environment setup, build, version bump, cache cleaning, flashing and serial log |
| [docs/DEBUG_NOTES.md](docs/DEBUG_NOTES.md) | Problems hit during real debugging and how they were fixed (build, stuck notes, time wraparound, lighting effects, song library) |
| [CHANGELOG.md](CHANGELOG.md) | Version history |

---

## Known limitations

- **Single connection**: only one BLE link is maintained at a time; no concurrent multi-keyboard support.
- **Note On/Off only**: other MIDI messages (CC, pitch bend, Program Change, ...) do not participate in visualization or performance.
- **Monophonic song library**: built-in songs are transcribed from public numbered notation as single-voice melody lines, without accompaniment or ornamentation, and their durations are approximate.
- **Fixed performance tempo**: note intervals come from each song's own `duration_ms` and are not driven by the peer device.
- **Scope of on-device validation**: a successful compile is not a passed functional test. BLE connection success rate, actual sound output, visual quality of the lighting and long-run stability still need to be confirmed on real hardware — see the debugging notes.

---

## License and credits

Released under the **Apache License 2.0**; see [LICENSE](LICENSE).

- `components/libble_midi/` is an independently implemented BLE-MIDI 1.0 codec and parser library, following the MMA (MIDI Manufacturers Association) Bluetooth MIDI Specification 1.0. It contains no third-party project code.
- Product-form references (88-key mapping ideas, boot light effects, etc.) were used as design inspiration only; no external project source was imported.
- All built-in songs were transcribed from public numbered notation into single-voice melodies.
