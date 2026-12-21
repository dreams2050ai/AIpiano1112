/**
 * @file piano_song.c
 * @brief Note and duration tables for the looping demo songs.
 * @version 1.0.3
 * @date 2026-11-14
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */
#include "piano_song.h"

#include <stddef.h>

enum {
    NOTE_C3 = 48,
    NOTE_D3 = 50,
    NOTE_E3 = 52,
    NOTE_F3 = 53,
    NOTE_G3 = 55,
    NOTE_A3 = 57,
    NOTE_B3 = 59,
    NOTE_C4 = 60,
    NOTE_D4 = 62,
    NOTE_E4 = 64,
    NOTE_F4 = 65,
    NOTE_G4 = 67,
    NOTE_A4 = 69,
    NOTE_B4 = 71,
    NOTE_C5 = 72,
    NOTE_D5 = 74,
    NOTE_E5 = 76,
    NOTE_F5 = 77,
    NOTE_G5 = 79,
    NOTE_A5 = 81,
    NOTE_B5 = 83,
    NOTE_C6 = 84,
};

static const piano_song_note_t s_twinkle_notes[] = {
    {NOTE_C4, 420}, {NOTE_C4, 420}, {NOTE_G4, 420}, {NOTE_G4, 420}, {NOTE_A4, 420}, {NOTE_A4, 420}, {NOTE_G4, 840},
    {NOTE_F4, 420}, {NOTE_F4, 420}, {NOTE_E4, 420}, {NOTE_E4, 420}, {NOTE_D4, 420}, {NOTE_D4, 420}, {NOTE_C4, 840},
    {NOTE_G4, 420}, {NOTE_G4, 420}, {NOTE_F4, 420}, {NOTE_F4, 420}, {NOTE_E4, 420}, {NOTE_E4, 420}, {NOTE_D4, 840},
    {NOTE_G4, 420}, {NOTE_G4, 420}, {NOTE_F4, 420}, {NOTE_F4, 420}, {NOTE_E4, 420}, {NOTE_E4, 420}, {NOTE_D4, 840},
    {NOTE_C4, 420}, {NOTE_C4, 420}, {NOTE_G4, 420}, {NOTE_G4, 420}, {NOTE_A4, 420}, {NOTE_A4, 420}, {NOTE_G4, 840},
    {NOTE_F4, 420}, {NOTE_F4, 420}, {NOTE_E4, 420}, {NOTE_E4, 420}, {NOTE_D4, 420}, {NOTE_D4, 420}, {NOTE_C4, 840},
};

static const piano_song_note_t s_jingle_notes[] = {
    {NOTE_E4, 300}, {NOTE_E4, 300},  {NOTE_E4, 600}, {NOTE_E4, 300},  {NOTE_E4, 300}, {NOTE_E4, 600}, {NOTE_E4, 300},
    {NOTE_G4, 300}, {NOTE_C5, 300},  {NOTE_D5, 300}, {NOTE_E5, 1200}, {NOTE_F5, 300}, {NOTE_F5, 300}, {NOTE_F5, 300},
    {NOTE_F5, 300}, {NOTE_F5, 300},  {NOTE_E5, 300}, {NOTE_E5, 300},  {NOTE_E5, 300}, {NOTE_E5, 300}, {NOTE_E5, 300},
    {NOTE_D5, 300}, {NOTE_D5, 300},  {NOTE_E5, 300}, {NOTE_D5, 600},  {NOTE_G4, 600}, {NOTE_E4, 300}, {NOTE_E4, 300},
    {NOTE_E4, 600}, {NOTE_E4, 300},  {NOTE_E4, 300}, {NOTE_E4, 600},  {NOTE_E4, 300}, {NOTE_G4, 300}, {NOTE_C5, 300},
    {NOTE_D5, 300}, {NOTE_E5, 1200}, {NOTE_F5, 300}, {NOTE_F5, 300},  {NOTE_F5, 300}, {NOTE_F5, 300}, {NOTE_F5, 300},
    {NOTE_E5, 300}, {NOTE_E5, 300},  {NOTE_G5, 300}, {NOTE_G5, 300},  {NOTE_F5, 300}, {NOTE_D5, 300}, {NOTE_C5, 1200},
};

static const piano_song_note_t s_donkey_notes[] = {
    {NOTE_C4, 300}, {NOTE_C4, 300}, {NOTE_C4, 300}, {NOTE_E4, 300},
    {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_G4, 300},
    {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_C5, 300},
    {NOTE_G4, 600},
    {NOTE_F4, 300}, {NOTE_F4, 300}, {NOTE_F4, 300}, {NOTE_A4, 300},
    {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_E4, 300},
    {NOTE_D4, 300}, {NOTE_D4, 300}, {NOTE_D4, 300}, {NOTE_E4, 300},
    {NOTE_C4, 600},
    {NOTE_C4, 300}, {NOTE_C4, 300}, {NOTE_C4, 300}, {NOTE_E4, 300},
    {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_G4, 300},
    {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_C5, 300},
    {NOTE_G4, 600},
    {NOTE_F4, 300}, {NOTE_F4, 300}, {NOTE_F4, 300}, {NOTE_A4, 300},
    {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_E4, 300},
    {NOTE_D4, 300}, {NOTE_D4, 300}, {NOTE_D4, 300}, {NOTE_E4, 300},
    {NOTE_C4, 600},
};

static const piano_song_note_t s_duck_notes[] = {
    {NOTE_E4, 300}, {NOTE_C4, 300}, {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_C4, 300},
    {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_G4, 300}, {NOTE_A4, 300}, {NOTE_G4, 300},
    {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_G4, 300}, {NOTE_F4, 300},
    {NOTE_F4, 300}, {NOTE_F4, 300},
    {NOTE_D4, 300}, {NOTE_E4, 300}, {NOTE_D4, 300}, {NOTE_C4, 300}, {NOTE_D4, 300},
    {NOTE_E4, 300}, {NOTE_C4, 300}, {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_C4, 300},
    {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_G4, 300}, {NOTE_A4, 300}, {NOTE_G4, 300},
    {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_A4, 300}, {NOTE_G4, 300}, {NOTE_F4, 300},
    {NOTE_F4, 300}, {NOTE_F4, 300},
    {NOTE_D4, 300}, {NOTE_E4, 300}, {NOTE_D4, 300}, {NOTE_C4, 300}, {NOTE_D4, 300},
    {NOTE_E4, 300}, {NOTE_C4, 300}, {NOTE_E4, 300}, {NOTE_C4, 300},
    {NOTE_E4, 300}, {NOTE_E4, 300}, {NOTE_G4, 300}, {NOTE_A4, 300}, {NOTE_G4, 600},
    {NOTE_C5, 300}, {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_A4, 300}, {NOTE_E4, 300},
    {NOTE_D4, 300}, {NOTE_C4, 300}, {NOTE_D4, 300}, {NOTE_E4, 300}, {NOTE_G4, 600},
    {NOTE_C5, 300}, {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_A4, 300}, {NOTE_E4, 300},
    {NOTE_D4, 300}, {NOTE_C4, 300}, {NOTE_D4, 300}, {NOTE_E4, 300}, {NOTE_G4, 600},
    {NOTE_C5, 300}, {NOTE_G4, 300}, {NOTE_G4, 300}, {NOTE_A4, 300}, {NOTE_E4, 300},
    {NOTE_D4, 300}, {NOTE_C4, 300}, {NOTE_D4, 300}, {NOTE_E4, 300}, {NOTE_C4, 600},
};

static const piano_song_note_t s_hanky_notes[] = {
    {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_G4, 350}, {NOTE_E4, 350},
    {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_D4, 350}, {NOTE_E4, 350},
    {NOTE_G4, 700},
    {NOTE_G4, 350}, {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_A4, 350}, {NOTE_G4, 350},
    {NOTE_E4, 350}, {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_D4, 350},
    {NOTE_C4, 350}, {NOTE_D4, 350}, {NOTE_E4, 350}, {NOTE_G4, 350},
    {NOTE_E4, 350}, {NOTE_D4, 350}, {NOTE_C4, 350}, {NOTE_D4, 350},
    {NOTE_E4, 700},
    {NOTE_A4, 350}, {NOTE_G4, 350}, {NOTE_A4, 350}, {NOTE_G4, 350},
    {NOTE_D4, 350}, {NOTE_E4, 350}, {NOTE_G4, 700},
    {NOTE_A4, 350}, {NOTE_G4, 350}, {NOTE_A4, 350}, {NOTE_G4, 350},
    {NOTE_D4, 350}, {NOTE_E4, 350}, {NOTE_C4, 700},
    {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_G4, 350}, {NOTE_E4, 350},
    {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_D4, 350}, {NOTE_E4, 350},
    {NOTE_G4, 700},
    {NOTE_G4, 350}, {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_A4, 350}, {NOTE_G4, 350},
    {NOTE_E4, 350}, {NOTE_G4, 350}, {NOTE_E4, 350}, {NOTE_D4, 350},
    {NOTE_C4, 350}, {NOTE_D4, 350}, {NOTE_E4, 350}, {NOTE_G4, 350},
    {NOTE_E4, 350}, {NOTE_D4, 350}, {NOTE_C4, 350}, {NOTE_D4, 350},
    {NOTE_E4, 700},
    {NOTE_A4, 350}, {NOTE_G4, 350}, {NOTE_A4, 350}, {NOTE_G4, 350},
    {NOTE_D4, 350}, {NOTE_E4, 350}, {NOTE_G4, 700},
    {NOTE_A4, 350}, {NOTE_G4, 350}, {NOTE_A4, 350}, {NOTE_G4, 350},
    {NOTE_D4, 350}, {NOTE_E4, 350}, {NOTE_C4, 700},
};

static const piano_song_t s_songs[] = {
    {
        .name   = "Twinkle Twinkle Little Star",
        .banner = "STAR",
        .notes  = s_twinkle_notes,
        .count  = (uint16_t)(sizeof(s_twinkle_notes) / sizeof(s_twinkle_notes[0])),
        .gap_ms = 1600,
    },
    {
        .name   = "Jingle Bells",
        .banner = "JINGLE",
        .notes  = s_jingle_notes,
        .count  = (uint16_t)(sizeof(s_jingle_notes) / sizeof(s_jingle_notes[0])),
        .gap_ms = 1400,
    },
    {
        .name   = "Xiao Mao Lü",
        .banner = "DONKEY",
        .notes  = s_donkey_notes,
        .count  = (uint16_t)(sizeof(s_donkey_notes) / sizeof(s_donkey_notes[0])),
        .gap_ms = 1400,
    },
    {
        .name   = "Shu Ya Zi",
        .banner = "DUCK",
        .notes  = s_duck_notes,
        .count  = (uint16_t)(sizeof(s_duck_notes) / sizeof(s_duck_notes[0])),
        .gap_ms = 1400,
    },
    {
        .name   = "Diu Shou Juan",
        .banner = "HANKY",
        .notes  = s_hanky_notes,
        .count  = (uint16_t)(sizeof(s_hanky_notes) / sizeof(s_hanky_notes[0])),
        .gap_ms = 1500,
    },
};

uint32_t piano_song_total(void)
{
    return (uint32_t)(sizeof(s_songs) / sizeof(s_songs[0]));
}

const piano_song_t *piano_song_get(uint32_t index)
{
    if (index >= piano_song_total()) {
        return NULL;
    }

    return &s_songs[index];
}
