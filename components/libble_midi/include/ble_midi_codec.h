/**
 * @file ble_midi_codec.h
 * @brief BLE-MIDI 1.0 PDU codec
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_CODEC_H__
#define __BLE_MIDI_CODEC_H__

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ble_midi_codec_byte_cb_t)(uint8_t byte, void *user);

void ble_midi_codec_decode(const uint8_t *data, size_t len, ble_midi_codec_byte_cb_t cb, void *user);

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_CODEC_H__ */
