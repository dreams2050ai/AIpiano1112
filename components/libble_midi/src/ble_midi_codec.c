/**
 * @file ble_midi_codec.c
 * @brief BLE-MIDI 1.0 timestamp header stripper
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#include "ble_midi_codec.h"
#include <stdbool.h>

#define BLE_MIDI_STATUS_REALTIME_MIN 0xF8

static uint8_t __ble_midi_status_data_len(uint8_t status)
{
    uint8_t cmd = status & 0xF0;

    switch (cmd) {
    case 0xC0:
    case 0xD0:
        return 1;
    case 0x80:
    case 0x90:
    case 0xA0:
    case 0xB0:
    case 0xE0:
        return 2;
    default:
        return 0;
    }
}

void ble_midi_codec_decode(const uint8_t *data, size_t len, ble_midi_codec_byte_cb_t cb, void *user)
{
    size_t i = 0;
    bool pending_timestamp = true;
    uint8_t data_remaining = 0;

    if (data == NULL || cb == NULL || len == 0) {
        return;
    }

    while (i < len) {
        uint8_t b = data[i++];

        if (b >= BLE_MIDI_STATUS_REALTIME_MIN) {
            cb(b, user);
            pending_timestamp = true;
            data_remaining = 0;
            continue;
        }

        if (b >= 0xF0) {
            cb(b, user);
            pending_timestamp = true;
            data_remaining = 0;
            continue;
        }

        if (b & 0x80) {
            if (pending_timestamp) {
                pending_timestamp = false;
                continue;
            }

            data_remaining = __ble_midi_status_data_len(b);
            cb(b, user);
            if (data_remaining == 0) {
                pending_timestamp = true;
            }
            continue;
        }

        cb(b, user);
        if (data_remaining > 0) {
            data_remaining--;
            if (data_remaining == 0) {
                pending_timestamp = true;
            }
        }
    }
}
