/**
 * @file ble_midi_in.h
 * @brief BLE MIDI central input (scan/connect piano peripherals)
 * @version 1.0
 * @date 2026-06-22
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_IN_H__
#define __BLE_MIDI_IN_H__

#include <stdbool.h>
#include <stdint.h>
#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BLE_MIDI_SCAN_LIST_MAX 12
#define BLE_MIDI_NAME_MAX      32

/**
 * @brief BLE MIDI connection state
 */
typedef enum {
    BLE_MIDI_ST_OFF = 0,
    BLE_MIDI_ST_SCANNING,
    BLE_MIDI_ST_CONNECTING,
    BLE_MIDI_ST_CONNECTED,
    BLE_MIDI_ST_ERROR,
} ble_midi_state_e;

/**
 * @brief Scanned BLE MIDI device entry
 */
typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    char name[BLE_MIDI_NAME_MAX];
    int8_t rssi;
} ble_midi_scan_entry_t;

/**
 * @brief BLE MIDI runtime status for UI
 */
typedef struct {
    ble_midi_state_e state;
    char device_name[BLE_MIDI_NAME_MAX];
    char status_msg[64];
    int8_t rssi;
    uint8_t scan_count;
} ble_midi_status_t;

/**
 * @brief Initialize BLE MIDI module (does not start scan)
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_init(void);

/**
 * @brief Start BLE stack and scan for MIDI peripherals (tap list to connect)
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_start(void);

/**
 * @brief Stop scan, disconnect and release BLE activity
 * @return none
 */
void ble_midi_stop(void);

/**
 * @brief Disconnect the active BLE MIDI peer while keeping central scan alive.
 * @return OPRT_OK when the disconnect request was accepted
 * @note The GAP disconnect callback resets state and resumes scanning.
 */
OPERATE_RET ble_midi_disconnect(void);

/**
 * @brief Ask the BLE worker to cancel pending connect/discovery and restart MIDI scanning.
 * @return OPRT_OK when the restart request was accepted
 */
OPERATE_RET ble_midi_rescan(void);

/**
 * @brief Query whether BLE MIDI path is actively receiving
 * @return TRUE when running
 */
BOOL_T ble_midi_is_running(void);

/**
 * @brief Query whether a BLE MIDI peer is connected and ready
 * @return TRUE when notifications are enabled and the peer is usable
 */
BOOL_T ble_midi_is_connected(void);

/**
 * @brief Copy current BLE MIDI status snapshot
 * @param[out] out status
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_get_status(ble_midi_status_t *out);

/**
 * @brief Get scanned device count
 * @return number of entries in scan list
 */
uint8_t ble_midi_scan_count(void);

/**
 * @brief Clear the scanned device list
 * @return none
 * @note Called after a successful connection so stale choices disappear.
 */
void ble_midi_scan_clear(void);

/**
 * @brief Get scanned device by index
 * @param[in] index 0-based index
 * @param[out] out entry
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_scan_get(uint8_t index, ble_midi_scan_entry_t *out);

/**
 * @brief Connect to a device from the scan list
 * @param[in] index 0-based index
 * @return OPRT_OK on success
 */
OPERATE_RET ble_midi_connect_index(uint8_t index);

/**
 * @brief Queue one BLE-MIDI note message for the connected central peer
 * @param[in] channel MIDI channel 0-15
 * @param[in] note MIDI note 0-127
 * @param[in] velocity MIDI velocity 0-127
 * @param[in] active true = Note On, false = Note Off
 * @return OPRT_OK when queued, OPRT_NOT_FOUND when no peer is ready
 */
OPERATE_RET ble_midi_send_note(uint8_t channel, uint8_t note, uint8_t velocity, bool active);

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_IN_H__ */
