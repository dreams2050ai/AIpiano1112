# libble_midi

Reusable **BLE-MIDI 1.0** codec, advertisement profile helpers, and MIDI note parser for TuyaOpen applications. Zero dependency on `tkl_*`, `tal_*`, `piano_*`, or NimBLE.

## Specification

Implementation follows the **Bluetooth MIDI Specification 1.0** (MMA), not any third-party project format:

- [MMA BLE-MIDI overview](https://www.midi.org/specifications/midi1-specifications/bluetooth-le-midi)

Service UUID **0x03B8** and GATT layout are defined in `ble_midi_uuid.h`.

## Relationship to pianolux-esp32

This library is **not** a fork or vendored copy of [pianolux-esp32](https://github.com/serifpersia/pianolux-esp32). PianoLux T5 uses pianolux-esp32 only as a **product/design reference** (88-key mapping, splash/velocity effects). BLE MIDI transport and PDU parsing were implemented independently on TuyaOpen (`@copyright Tuya Inc.`).

## Layout

```
components/libble_midi/
  include/
    ble_midi_uuid.h      # 0x03B8 UUID tables
    ble_midi_codec.h     # PDU → raw MIDI bytes
    ble_midi_message.h   # Standard MIDI note on/off state machine
    ble_midi_profile.h   # ADV / scan-response name & UUID filter
    ble_midi_parser.h    # codec + message → note events (callback)
  src/
    ble_midi_*.c
```

## API boundary

| Layer | Headers | Input | Output |
|-------|---------|-------|--------|
| Codec | `ble_midi_codec.h` | Notify/Write PDU | per-byte callback |
| Message | `ble_midi_message.h` | MIDI bytes | `ble_midi_note_event_t` |
| Profile | `ble_midi_profile.h` | AD / scan rsp | name, UUID filter |
| Parser | `ble_midi_parser.h` | PDU | note event callback |

**Transport** (scan, connect, GATT, CCCD) stays in the application (`ble_midi_in.c`, `ble_midi_periph.c`, `ble_midi_stack.c`).

**Glue** to PianoLux (`piano_midi_bus_post`, logging) stays in `ble_midi_common.c`.

## Build (PianoLux app)

Enabled when `CONFIG_ENABLE_PIANO_LUX=y` (CMake; see `components/libble_midi/CMakeLists.txt`):

```cmake
add_subdirectory(${APP_PATH}/components/libble_midi)
target_link_libraries(${EXAMPLE_LIB} PRIVATE libble_midi)
```

App shim: `include/ble_midi_packet.h` forwards to `ble_midi_codec.h`.

## Host test (Loop)

```bash
./harness/ble_midi_packet/run_loop.sh
```

Or on Windows with gcc:

```powershell
gcc -I components/libble_midi/include harness/ble_midi_packet/test_ble_midi_codec.c components/libble_midi/src/ble_midi_codec.c -o test_codec.exe
.\test_codec.exe
```

## Dependencies

- C99, `string.h`, `stdio.h` (profile name formatting only)
- No heap allocation in parser API (caller-owned `ble_midi_parser_t`)
