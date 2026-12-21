/**
 * @file app_piano.h
 * @brief Pixel piano display and BLE MIDI interaction.
 * @version 1.0.3
 * @date 2026-11-14
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */
#ifndef __APP_PIANO_H__
#define __APP_PIANO_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void app_piano_init(void);
void app_piano_run(void);
void app_piano_note_event(uint8_t note, uint8_t velocity, bool active);
void app_piano_button_ok(void);
void app_piano_button_a(void);
void app_piano_button_b(void);
void app_piano_disconnect(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_PIANO_H__ */
