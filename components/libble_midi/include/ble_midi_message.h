/**
 * @file ble_midi_message.h
 * @brief Standard MIDI byte-stream parser (note on/off), no OS dependencies
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_MESSAGE_H__
#define __BLE_MIDI_MESSAGE_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Type definitions
 * --------------------------------------------------------------------------- */
typedef struct {
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
    bool    active;
} ble_midi_note_event_t;

typedef struct {
    uint8_t status;
    uint8_t data[2];
    uint8_t data_count;
    uint8_t expected;
} ble_midi_message_t;

/**
 * @brief Reset message parser state
 * @param[in] m parser state
 * @return none
 */
void ble_midi_message_reset(ble_midi_message_t *m);

/**
 * @brief Feed one MIDI byte; emit note event when a message completes
 * @param[in] m parser state
 * @param[in] byte incoming byte
 * @param[out] out output event when true is returned
 * @return true if out is filled with a complete note event
 */
bool ble_midi_message_feed(ble_midi_message_t *m, uint8_t byte, ble_midi_note_event_t *out);

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_MESSAGE_H__ */
