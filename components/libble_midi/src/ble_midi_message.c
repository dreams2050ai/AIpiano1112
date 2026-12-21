/**
 * @file ble_midi_message.c
 * @brief Standard MIDI note parser
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#include "ble_midi_message.h"
#include <string.h>

static uint8_t __msg_expected_len(uint8_t status)
{
    uint8_t cmd = status & 0xF0;

    switch (cmd) {
    case 0x80:
    case 0x90:
    case 0xA0:
    case 0xB0:
    case 0xE0:
        return 2;
    case 0xC0:
    case 0xD0:
        return 1;
    default:
        return 0;
    }
}

static bool __emit_note(ble_midi_message_t *m, ble_midi_note_event_t *out)
{
    uint8_t cmd = m->status & 0xF0;

    if (cmd != 0x80 && cmd != 0x90) {
        return false;
    }

    out->channel  = m->status & 0x0F;
    out->note     = m->data[0];
    out->velocity = m->data[1];

    if (cmd == 0x90 && m->data[1] > 0) {
        out->active = true;
    } else {
        out->active   = false;
        out->velocity = 0;
    }

    return true;
}

void ble_midi_message_reset(ble_midi_message_t *m)
{
    if (m == NULL) {
        return;
    }
    memset(m, 0, sizeof(*m));
}

bool ble_midi_message_feed(ble_midi_message_t *m, uint8_t byte, ble_midi_note_event_t *out)
{
    if (m == NULL || out == NULL) {
        return false;
    }

    if (byte >= 0xF8) {
        return false;
    }

    if (byte >= 0x80) {
        if (byte == 0xFE) {
            return false;
        }
        m->status     = byte;
        m->data_count = 0;
        m->expected   = __msg_expected_len(byte);
        if (m->expected == 0) {
            m->status = 0;
        }
        return false;
    }

    if (m->status == 0 || m->expected == 0) {
        return false;
    }

    m->data[m->data_count++] = byte;
    if (m->data_count < m->expected) {
        return false;
    }

    m->data_count = 0;
    return __emit_note(m, out);
}
