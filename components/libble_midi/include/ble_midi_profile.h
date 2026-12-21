/**
 * @file ble_midi_profile.h
 * @brief BLE advertisement / scan-response parsing for MIDI service and device name
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#ifndef __BLE_MIDI_PROFILE_H__
#define __BLE_MIDI_PROFILE_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Macros
 * --------------------------------------------------------------------------- */
#define BLE_MIDI_PROFILE_AD_MAX 31U

/* ---------------------------------------------------------------------------
 * Type definitions
 * --------------------------------------------------------------------------- */
typedef struct {
    uint8_t  adv_buf[BLE_MIDI_PROFILE_AD_MAX];
    uint16_t adv_len;
    uint8_t  scan_buf[BLE_MIDI_PROFILE_AD_MAX];
    uint16_t scan_len;
} ble_midi_profile_ad_t;

/**
 * @brief Store ADV or scan-response payload (replaces on each update of same type)
 * @param[in,out] cache AD cache
 * @param[in] is_scan_rsp true for scan response, false for advertising data
 * @param[in] data AD payload
 * @param[in] len length
 * @return none
 */
void ble_midi_profile_ad_store(ble_midi_profile_ad_t *cache, bool is_scan_rsp, const uint8_t *data,
                               uint16_t len);

/**
 * @brief Check whether AD structure contains BLE-MIDI service UUID 0x03B8
 * @param[in] data AD payload
 * @param[in] len length
 * @return true if MIDI UUID present
 */
bool ble_midi_profile_ad_has_service(const uint8_t *data, uint16_t len);

/**
 * @brief Check cached ADV + scan response for MIDI service UUID
 * @param[in] cache AD cache
 * @return true if MIDI UUID in either buffer
 */
bool ble_midi_profile_ad_cache_has_service(const ble_midi_profile_ad_t *cache);

/**
 * @brief Parse Complete/Short Local Name from one AD buffer
 * @param[in] data AD payload
 * @param[in] len length
 * @param[out] name output name buffer
 * @param[in] name_sz name buffer size
 * @return true if name field found
 */
bool ble_midi_profile_ad_parse_name(const uint8_t *data, uint16_t len, char *name, size_t name_sz);

/**
 * @brief Get device name from cached ADV then scan response
 * @param[in] cache AD cache
 * @param[out] name output name buffer
 * @param[in] name_sz name buffer size
 * @return true if name resolved
 */
bool ble_midi_profile_ad_cache_get_name(const ble_midi_profile_ad_t *cache, char *name, size_t name_sz);

/**
 * @brief Check whether label is MAC fallback placeholder "MIDI xx:xx"
 * @param[in] name device label
 * @return true if fallback pattern
 */
bool ble_midi_profile_name_is_fallback(const char *name);

/**
 * @brief Fill UI scan list name from cache, optional cached name, or MAC fallback
 * @param[out] out output name buffer
 * @param[in] out_sz output buffer size
 * @param[in] cache AD cache (may be NULL)
 * @param[in] cached_name peer name if already known (may be NULL)
 * @param[in] mac 6-byte MAC for fallback suffix
 * @return none
 */
void ble_midi_profile_fill_scan_name(char *out, size_t out_sz, const ble_midi_profile_ad_t *cache,
                                     const char *cached_name, const uint8_t mac[6]);

#ifdef __cplusplus
}
#endif

#endif /* __BLE_MIDI_PROFILE_H__ */
