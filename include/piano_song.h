/**
 * @file piano_song.h
 * @brief Built-in simple-score songs for the pixel piano demo.
 * @version 1.0.3
 * @date 2026-11-14
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */
#ifndef __PIANO_SONG_H__
#define __PIANO_SONG_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t note;
    uint16_t duration_ms;
} piano_song_note_t;

typedef struct {
    const char              *name;
    const char              *banner;
    const piano_song_note_t *notes;
    uint16_t                 count;
    uint16_t                 gap_ms;
} piano_song_t;

uint32_t            piano_song_total(void);
const piano_song_t *piano_song_get(uint32_t index);

#ifdef __cplusplus
}
#endif

#endif /* __PIANO_SONG_H__ */
