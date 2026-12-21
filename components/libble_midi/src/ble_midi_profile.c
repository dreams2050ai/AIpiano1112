/**
 * @file ble_midi_profile.c
 * @brief BLE AD / scan-response profile helpers
 * @version 1.0
 * @date 2026-06-26
 * @copyright Copyright (c) Tuya Inc.
 */
#include "ble_midi_profile.h"
#include "ble_midi_uuid.h"
#include <stdio.h>
#include <string.h>

static bool __uuid128_rev_eq(const uint8_t *a, const uint8_t *b)
{
    uint8_t i = 0;

    if (a == NULL || b == NULL) {
        return false;
    }
    for (i = 0; i < 16; i++) {
        if (a[i] != b[15U - i]) {
            return false;
        }
    }
    return true;
}

static bool __ad_parse_name(const uint8_t *data, uint16_t len, char *name, size_t name_sz)
{
    uint16_t i = 0;

    if (data == NULL || name == NULL || name_sz == 0) {
        return false;
    }
    name[0] = '\0';

    while (i + 1 < len) {
        uint8_t field_len = data[i];
        if (field_len == 0 || (uint16_t)(i + field_len) >= len) {
            break;
        }
        uint8_t ad_type = data[i + 1];
        const uint8_t *payload = &data[i + 2];
        uint8_t plen = (uint8_t)(field_len - 1);

        if ((ad_type == 0x08 || ad_type == 0x09) && plen > 0) {
            size_t copy = plen;
            if (copy >= name_sz) {
                copy = name_sz - 1;
            }
            memcpy(name, payload, copy);
            name[copy] = '\0';
            return true;
        }
        i = (uint16_t)(i + field_len + 1);
    }
    return false;
}

void ble_midi_profile_ad_store(ble_midi_profile_ad_t *cache, bool is_scan_rsp, const uint8_t *data,
                               uint16_t len)
{
    uint8_t *dst = NULL;
    uint16_t *dst_len = NULL;
    uint16_t copy = 0;

    if (cache == NULL || data == NULL || len == 0) {
        return;
    }

    if (is_scan_rsp) {
        dst = cache->scan_buf;
        dst_len = &cache->scan_len;
    } else {
        dst = cache->adv_buf;
        dst_len = &cache->adv_len;
    }

    copy = len;
    if (copy > BLE_MIDI_PROFILE_AD_MAX) {
        copy = BLE_MIDI_PROFILE_AD_MAX;
    }
    memcpy(dst, data, copy);
    *dst_len = copy;
}

bool ble_midi_profile_ad_has_service(const uint8_t *data, uint16_t len)
{
    uint16_t i = 0;

    if (data == NULL || len == 0) {
        return false;
    }

    while (i + 1 < len) {
        uint8_t field_len = data[i];
        if (field_len == 0 || (uint16_t)(i + field_len) >= len) {
            break;
        }
        uint8_t ad_type = data[i + 1];
        const uint8_t *payload = &data[i + 2];
        uint8_t plen = (uint8_t)(field_len - 1);

        if ((ad_type == 0x02 || ad_type == 0x03) && plen >= 2) {
            uint16_t uuid16 = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8);
            if (uuid16 == BLE_MIDI_SVC_UUID16) {
                return true;
            }
        }
        if ((ad_type == 0x06 || ad_type == 0x07) && plen >= 16) {
            uint8_t u = 0;
            for (u = 0; u + 16 <= plen; u += 16) {
                if (memcmp(&payload[u], g_ble_midi_svc_uuid128, 16) == 0 ||
                    __uuid128_rev_eq(&payload[u], g_ble_midi_svc_uuid128)) {
                    return true;
                }
            }
        }
        if (ad_type == 0x14 && plen >= 2) {
            uint16_t uuid16 = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8);
            if (uuid16 == BLE_MIDI_SVC_UUID16) {
                return true;
            }
        }
        i = (uint16_t)(i + field_len + 1);
    }
    return false;
}

bool ble_midi_profile_ad_cache_has_service(const ble_midi_profile_ad_t *cache)
{
    if (cache == NULL) {
        return false;
    }
    if (ble_midi_profile_ad_has_service(cache->adv_buf, cache->adv_len)) {
        return true;
    }
    return ble_midi_profile_ad_has_service(cache->scan_buf, cache->scan_len);
}

bool ble_midi_profile_ad_parse_name(const uint8_t *data, uint16_t len, char *name, size_t name_sz)
{
    return __ad_parse_name(data, len, name, name_sz);
}

bool ble_midi_profile_ad_cache_get_name(const ble_midi_profile_ad_t *cache, char *name, size_t name_sz)
{
    if (cache == NULL || name == NULL || name_sz == 0) {
        return false;
    }
    name[0] = '\0';
    if (__ad_parse_name(cache->adv_buf, cache->adv_len, name, name_sz)) {
        return true;
    }
    return __ad_parse_name(cache->scan_buf, cache->scan_len, name, name_sz);
}

bool ble_midi_profile_name_is_fallback(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }
    return (strncmp(name, "MIDI ", 5) == 0);
}

void ble_midi_profile_fill_scan_name(char *out, size_t out_sz, const ble_midi_profile_ad_t *cache,
                                     const char *cached_name, const uint8_t mac[6])
{
    char name[32];

    if (out == NULL || out_sz == 0) {
        return;
    }

    name[0] = '\0';
    if (cached_name != NULL && cached_name[0] != '\0') {
        snprintf(out, out_sz, "%s", cached_name);
        return;
    }
    if (cache != NULL && ble_midi_profile_ad_cache_get_name(cache, name, sizeof(name))) {
        snprintf(out, out_sz, "%s", name);
        return;
    }
    if (out[0] == '\0' || ble_midi_profile_name_is_fallback(out)) {
        if (mac != NULL) {
            snprintf(out, out_sz, "MIDI %02X:%02X", mac[4], mac[5]);
        }
    }
}
