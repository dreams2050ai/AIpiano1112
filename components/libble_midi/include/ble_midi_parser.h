/**
 * @file ble_midi_parser.h
 * @brief BLE-MIDI PDU to note-event parser (codec + message), callback-based
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_PARSER_H__
#define __BLE_MIDI_PARSER_H__

#include "ble_midi_message.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Note event callback from PDU parse pipeline
 * @param[in] evt note event
 * @param[in] user user pointer
 * @return none
 */
typedef void (*ble_midi_parser_event_cb_t)(const ble_midi_note_event_t *evt, void *user);

typedef struct {
    ble_midi_message_t        msg;
    ble_midi_parser_event_cb_t cb;
    void                      *user;
} ble_midi_parser_t;

/**
 * @brief Initialize parser instance (caller allocates storage)
 * @param[in] p parser instance
 * @param[in] cb event callback
 * @param[in] user user pointer for callback
 * @return none
 */
void ble_midi_parser_init(ble_midi_parser_t *p, ble_midi_parser_event_cb_t cb, void *user);

/**
 * @brief Reset parser message state
 * @param[in] p parser instance
 * @return none
 */
void ble_midi_parser_reset(ble_midi_parser_t *p);

/**
 * @brief Feed BLE-MIDI PDU; invokes callback for each completed note event
 * @param[in] p parser instance
 * @param[in] pdu PDU bytes
 * @param[in] len PDU length
 * @return none
 */
void ble_midi_parser_feed_pdu(ble_midi_parser_t *p, const uint8_t *pdu, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_PARSER_H__ */
