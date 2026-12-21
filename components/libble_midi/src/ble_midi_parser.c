/**
 * @file ble_midi_parser.c
 * @brief BLE-MIDI PDU to note-event pipeline
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#include "ble_midi_parser.h"
#include "ble_midi_codec.h"

static void __parser_on_byte(uint8_t byte, void *user)
{
    ble_midi_parser_t *p = (ble_midi_parser_t *)user;
    ble_midi_note_event_t evt;

    if (p == NULL || p->cb == NULL) {
        return;
    }
    if (ble_midi_message_feed(&p->msg, byte, &evt)) {
        p->cb(&evt, p->user);
    }
}

void ble_midi_parser_init(ble_midi_parser_t *p, ble_midi_parser_event_cb_t cb, void *user)
{
    if (p == NULL) {
        return;
    }
    ble_midi_message_reset(&p->msg);
    p->cb   = cb;
    p->user = user;
}

void ble_midi_parser_reset(ble_midi_parser_t *p)
{
    if (p == NULL) {
        return;
    }
    ble_midi_message_reset(&p->msg);
}

void ble_midi_parser_feed_pdu(ble_midi_parser_t *p, const uint8_t *pdu, size_t len)
{
    if (p == NULL || pdu == NULL || len == 0) {
        return;
    }
    ble_midi_codec_decode(pdu, len, __parser_on_byte, p);
}
