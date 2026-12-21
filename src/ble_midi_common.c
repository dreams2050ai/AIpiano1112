/**
 * @file ble_midi_common.c
 * @brief BLE MIDI parser bridge to pixel piano.
 */
#include "ble_midi_common.h"
#include "ble_midi_parser.h"
#include "app_piano.h"

#if defined(ENABLE_PIANO_LUX_BLE_MIDI) && (ENABLE_PIANO_LUX_BLE_MIDI == 1)

static ble_midi_parser_t s_ble_pipe_parser;
static bool s_ble_pipe_ready = false;

static void __ble_midi_pipe_on_event(const ble_midi_note_event_t *evt, void *user)
{
    (void)user;
    if (evt == NULL) {
        return;
    }

    app_piano_note_event(evt->note, evt->velocity, evt->active);
}

OPERATE_RET ble_midi_pipe_init(void)
{
    if (s_ble_pipe_ready) {
        return OPRT_OK;
    }

    ble_midi_parser_init(&s_ble_pipe_parser, __ble_midi_pipe_on_event, NULL);
    s_ble_pipe_ready = true;
    return OPRT_OK;
}

void ble_midi_pipe_deinit(void)
{
    if (!s_ble_pipe_ready) {
        return;
    }

    ble_midi_parser_reset(&s_ble_pipe_parser);
    s_ble_pipe_ready = false;
}

void ble_midi_pipe_feed_byte(uint8_t byte)
{
    ble_midi_note_event_t evt;

    if (!s_ble_pipe_ready) {
        return;
    }

    if (ble_midi_message_feed(&s_ble_pipe_parser.msg, byte, &evt)) {
        __ble_midi_pipe_on_event(&evt, NULL);
    }
}

void ble_midi_pipe_feed_pdu(const uint8_t *data, uint16_t len)
{
    if (!s_ble_pipe_ready || data == NULL || len == 0) {
        return;
    }

    ble_midi_parser_feed_pdu(&s_ble_pipe_parser, data, len);
}

#else

OPERATE_RET ble_midi_pipe_init(void)
{
    return OPRT_NOT_SUPPORTED;
}

void ble_midi_pipe_deinit(void)
{
}

void ble_midi_pipe_feed_byte(uint8_t byte)
{
    (void)byte;
}

void ble_midi_pipe_feed_pdu(const uint8_t *data, uint16_t len)
{
    (void)data;
    (void)len;
}

#endif
