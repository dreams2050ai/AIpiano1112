/**
 * @file ble_midi_common.h
 * @brief Shared BLE MIDI UUIDs and MIDI parser bridge to piano bus
 * @version 1.1
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_COMMON_H__
#define __BLE_MIDI_COMMON_H__

#include "ble_midi_uuid.h"
#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Macros
 * --------------------------------------------------------------------------- */
#define BLE_MIDI_DEVICE_NAME "T5-MIDI"

/**
 * @brief Initialize shared MIDI parser for BLE paths
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_pipe_init(void);

/**
 * @brief Release shared MIDI parser
 * @return none
 */
void ble_midi_pipe_deinit(void);

/**
 * @brief Feed one raw MIDI byte after BLE-MIDI packet decode
 * @param[in] byte MIDI byte
 * @return none
 */
void ble_midi_pipe_feed_byte(uint8_t byte);

/**
 * @brief Parse BLE-MIDI PDU and post note events to piano bus
 * @param[in] data PDU bytes
 * @param[in] len PDU length
 * @return none
 */
void ble_midi_pipe_feed_pdu(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_COMMON_H__ */
