/**
 * @file app_piano.c
 * @brief Pixel piano rendering and BLE MIDI scan/connect UI.
 * @version 1.0.3
 * @date 2026-11-14
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */
#include "app_piano.h"
#include "ble_midi_common.h"
#include "ble_midi_in.h"
#include "board_pixel_api.h"
#include "piano_song.h"
#include "tdl_pixel_dev_manage.h"
#include "tdl_pixel_color_manage.h"
#include "tal_api.h"
#include <stdio.h>
#include <string.h>

#define COLOR_RESOLUTION         1000u
#define NOTE_BRIGHTNESS_5        0.05f
#define NOTE_BRIGHTNESS_FULL_3   0.03f
#define PERFORM_BRIGHTNESS_MAX   0.10f
#define SELF_TEST_DURATION_MS    4000u
#define SCAN_START_DELAY_MS      5000u
#define RENDER_INTERVAL_MS       16u
#define SELECT_ROTATE_MS         2500u
#define RAINBOW_TEXT_CHAR_PITCH  6
#define PRACTICE_TRAIL_MS        900u
#define PRACTICE_IDLE_RESUME_MS  20000u
#define TRAIL_TAIL_LEN             4u
#define PRACTICE_MAX_TRAILS      24u
#define AUTO_NOTE_INTERVAL_MS    300u
#define AUTO_NOTE_VELOCITY       90u
#define MODE_TEXT_MS             1200u
#define FIXED_TEXT_Y             12u
#define FIXED_TEXT_BORDER_TOP    6u
#define FIXED_TEXT_BORDER_BOTTOM 13u

typedef enum {
    APP_STATE_BOOT = 0,
    APP_STATE_SCANNING,
    APP_STATE_CONNECTED,
} app_state_t;

typedef enum {
    APP_MODE_PRACTICE = 0,
    APP_MODE_AUTO,
} app_mode_t;

typedef struct {
    uint8_t note;
    uint8_t velocity;
    uint16_t hue;
    uint32_t start_ms;
    bool active;
} practice_trail_t;

static const PIXEL_COLOR_ENUM_E s_rainbow_palette[] = {
    PIXEL_COLOR_RED,
    PIXEL_COLOR_ORANGE,
    PIXEL_COLOR_YELLOW,
    PIXEL_COLOR_GREEN,
    PIXEL_COLOR_CYAN,
    PIXEL_COLOR_BLUE,
    PIXEL_COLOR_MAGENTA,
    PIXEL_COLOR_PINK,
};

static PIXEL_HANDLE_T s_pixel = NULL;
static PIXEL_COLOR_T s_frame_colors[PIXEL_MATRIX_TOTAL];
static app_state_t s_state = APP_STATE_BOOT;
static app_mode_t s_mode = APP_MODE_PRACTICE;
static bool s_note_active[128];
static uint32_t s_note_until[128];
static uint32_t s_scroll_pos = 0;
static uint32_t s_flow_phase = 0;
static uint8_t s_selected = 0;
static uint32_t s_last_select_at = 0;
static uint32_t s_error_rescan_at = 0;
static uint32_t s_mode_text_until = 0;
static uint32_t s_auto_note_at = 0;
static uint32_t s_auto_note_off_at = 0;
static uint32_t s_auto_song_index = 0;
static uint16_t s_auto_note_index = 0;
static uint8_t s_auto_active_note = 0xFF;
static const piano_song_t *s_auto_song = NULL;
static uint32_t s_last_manual_ms = 0;
static uint8_t s_practice_trail_next = 0;
static practice_trail_t s_practice_trails[PRACTICE_MAX_TRAILS];
static char s_connected_name[BLE_MIDI_NAME_MAX] = {0};

static void __clear_pixels(void)
{
    memset(s_frame_colors, 0, sizeof(s_frame_colors));
}

static void __refresh(void)
{
    if (s_pixel == NULL) {
        return;
    }

    (void)tdl_pixel_set_multi_color(s_pixel, 0, PIXEL_MATRIX_TOTAL, s_frame_colors);
    (void)tdl_pixel_dev_refresh(s_pixel);
}

static void __set_pixel_hsv(uint32_t x, uint32_t y, uint16_t hue, float brightness)
{
    uint32_t led = board_pixel_matrix_coord_to_led_index(x, y);

    if (led >= PIXEL_MATRIX_TOTAL) {
        return;
    }

    s_frame_colors[led] = board_pixel_hsv_to_pixel_color((float)hue, 1.0f, 1.0f,
                                                          brightness, COLOR_RESOLUTION);
}

static void __run_self_test(uint32_t boot_ms)
{
    int32_t col = 0;
    int32_t row = 31;
    uint16_t hue = 0;

    while ((tal_system_get_millisecond() - boot_ms) < SELF_TEST_DURATION_MS) {
        __clear_pixels();
        hue = (uint16_t)((col * 11u + (31u - (uint32_t)row) * 3u + s_flow_phase) % 360u);
        __set_pixel_hsv((uint32_t)col, (uint32_t)row, hue, NOTE_BRIGHTNESS_5);
        __refresh();

        tal_system_sleep(8);

        row--;
        if (row < 0) {
            row = 31;
            col = (col + 1) % PIXEL_MATRIX_WIDTH;
            s_flow_phase = (s_flow_phase + 2u) % 360u;
        }
    }
}

static uint8_t __picopixel_advance(char c)
{
    switch (c) {
    case ' ':
    case '!':
    case '.':
    case 'I':
    case 'i':
    case '|':
        return 2u;
    case '(':
    case ')':
    case ',':
    case '1':
    case ':':
    case ';':
    case '<':
    case '>':
    case '[':
    case ']':
    case '`':
    case 'f':
    case 'j':
    case 'l':
    case 'r':
    case 't':
        return 3u;
    case '&':
    case 'N':
    case '~':
        return 5u;
    case '#':
    case 'M':
    case 'W':
    case 'm':
    case 'w':
        return 6u;
    default:
        return 4u;
    }
}

static uint32_t __picopixel_text_width(const char *text)
{
    uint32_t width = 0;

    if (text == NULL) {
        return 0;
    }

    for (; *text != '\0'; text++) {
        width += __picopixel_advance(*text);
    }

    return width;
}

static void __fit_display_text(const char *text, char *out, size_t out_len)
{
    size_t len = 0;
    size_t head = 4u;
    size_t tail = 4u;

    if (out == NULL || out_len == 0) {
        return;
    }

    out[0] = '\0';
    if (text == NULL || text[0] == '\0') {
        return;
    }

    if (__picopixel_text_width(text) <= PIXEL_MATRIX_WIDTH) {
        snprintf(out, out_len, "%s", text);
        return;
    }

    len = strlen(text);
    while (head > 1u && tail > 1u && len > (head + tail + 1u)) {
        size_t offset = len - tail;
        snprintf(out, out_len, "%.*s*%s", (int)head, text, text + offset);
        if (__picopixel_text_width(out) <= PIXEL_MATRIX_WIDTH) {
            return;
        }
        head--;
        tail--;
        out[0] = '\0';
    }

    snprintf(out, out_len, "%.*s*%s", (int)head, text, text + (len - tail));
}

static void __draw_fixed_text_rainbow(const char *text, bool draw_border)
{
    PIXEL_FRAME_HANDLE_T frame = NULL;
    char display[BLE_MIDI_NAME_MAX + 4] = {0};
    uint32_t width = 0;
    uint32_t x = 0;
    uint32_t i = 0;
    uint32_t border_right = 0;
    uint32_t border_left = 0;

    if (text == NULL || text[0] == 0 || s_pixel == NULL) {
        return;
    }

    __fit_display_text(text, display, sizeof(display));
    width = __picopixel_text_width(display);
    if (width == 0) {
        return;
    }

    if (width < PIXEL_MATRIX_WIDTH) {
        x = (PIXEL_MATRIX_WIDTH - width) / 2u;
    }

    frame = board_pixel_frame_create();
    if (frame == NULL) {
        return;
    }

    (void)board_pixel_frame_clear(frame);
    for (i = 0; display[i] != '\0'; i++) {
        char ch[2] = {display[i], 0};
        PIXEL_COLOR_ENUM_E color = s_rainbow_palette[(i + (s_scroll_pos / 4u)) %
                                                     (sizeof(s_rainbow_palette) /
                                                      sizeof(s_rainbow_palette[0]))];

        (void)board_pixel_draw_text(frame, x, FIXED_TEXT_Y, ch, color, PIXEL_FONT_PICOPIXEL);
        x += __picopixel_advance(display[i]);
        if (x >= PIXEL_MATRIX_WIDTH) {
            break;
        }
    }

    if (draw_border) {
        border_left = ((PIXEL_MATRIX_WIDTH - width) / 2u > 0u) ?
                      ((PIXEL_MATRIX_WIDTH - width) / 2u - 1u) : 0u;
        border_right = border_left + width + 1u;
        if (border_right >= PIXEL_MATRIX_WIDTH) {
            border_right = PIXEL_MATRIX_WIDTH - 1u;
        }

        (void)board_pixel_draw_line(frame, border_left, FIXED_TEXT_BORDER_TOP,
                                    border_right, FIXED_TEXT_BORDER_TOP, PIXEL_COLOR_RED);
        (void)board_pixel_draw_line(frame, border_left, FIXED_TEXT_BORDER_BOTTOM,
                                    border_right, FIXED_TEXT_BORDER_BOTTOM, PIXEL_COLOR_RED);
        (void)board_pixel_draw_line(frame, border_left, FIXED_TEXT_BORDER_TOP,
                                    border_left, FIXED_TEXT_BORDER_BOTTOM, PIXEL_COLOR_RED);
        (void)board_pixel_draw_line(frame, border_right, FIXED_TEXT_BORDER_TOP,
                                    border_right, FIXED_TEXT_BORDER_BOTTOM, PIXEL_COLOR_RED);
    }

    (void)board_pixel_frame_render(frame);
    (void)board_pixel_frame_destroy(frame);
}

#define PIANO_LOW_NOTE  48
#define PIANO_HIGH_NOTE 84

static const uint8_t s_white_x[22] = {
    0,  1,  3,  4,  6,  7,  9,  10, 12, 13, 15,
    16, 17, 19, 20, 22, 23, 25, 26, 28, 29, 31,
};

static const int8_t s_pitch_to_white[12] = {
    0, -1, 1, -2, 2, 3, -4, 4, -5, 5, -6, 6,
};

static int32_t __note_to_column(uint8_t note)
{
    uint8_t rel = 0;
    uint8_t octave = 0;
    uint8_t pitch = 0;
    int8_t white = 0;
    int32_t left = 0;

    if (note < PIANO_LOW_NOTE) {
        return 0;
    }
    if (note > PIANO_HIGH_NOTE) {
        return PIXEL_MATRIX_WIDTH - 1;
    }

    rel = (uint8_t)(note - PIANO_LOW_NOTE);
    octave = (uint8_t)(rel / 12u);
    pitch = (uint8_t)(rel % 12u);
    white = s_pitch_to_white[pitch];

    if (white >= 0) {
        return (int32_t)s_white_x[(octave * 7u) + (uint8_t)white];
    }

    left = (int32_t)(octave * 7u) + (int32_t)(-white - 1);
    if (left >= 21) {
        return (int32_t)s_white_x[21];
    }
    if ((s_white_x[left + 1] - s_white_x[left]) <= 1u) {
        return (int32_t)s_white_x[left];
    }

    return ((int32_t)s_white_x[left] + (int32_t)s_white_x[left + 1]) / 2;
}

static bool __has_active_note(void)
{
    uint32_t i = 0;

    for (i = 0; i < PRACTICE_MAX_TRAILS; i++) {
        if (s_practice_trails[i].active) {
            return true;
        }
    }

    return false;
}

static float __velocity_gain(uint8_t velocity)
{
    if (velocity == 0u) {
        return 0.45f;
    }

    return 0.45f + (0.55f * (float)velocity / 127.0f);
}

static void __practice_trail_add(uint8_t note, uint8_t velocity, uint32_t now)
{
    practice_trail_t *trail = &s_practice_trails[s_practice_trail_next];

    trail->note = note;
    trail->velocity = velocity;
    trail->hue = (uint16_t)((uint32_t)tal_system_get_random(360));
    trail->start_ms = now;
    trail->active = true;
    s_practice_trail_next = (uint8_t)((s_practice_trail_next + 1u) % PRACTICE_MAX_TRAILS);
}

static void __practice_trail_expire(uint32_t now)
{
    uint8_t i = 0;

    for (i = 0; i < PRACTICE_MAX_TRAILS; i++) {
        practice_trail_t *trail = &s_practice_trails[i];

        if (trail->active && (now - trail->start_ms) >= PRACTICE_TRAIL_MS) {
            trail->active = false;
        }
    }
}

static void __render_practice_trails(uint32_t now, float base_brightness)
{
    const int32_t tail_len = TRAIL_TAIL_LEN;
    uint8_t i = 0;

    __clear_pixels();

    for (i = 0; i < PRACTICE_MAX_TRAILS; i++) {
        practice_trail_t *trail = &s_practice_trails[i];
        uint32_t age = 0;
        float progress = 0.0f;
        float velocity_gain = 1.0f;
        int32_t head_row = 0;
        int32_t col = 0;
        int32_t row = 0;

        if (!trail->active) {
            continue;
        }

        age = now - trail->start_ms;
        if (age >= PRACTICE_TRAIL_MS) {
            trail->active = false;
            continue;
        }

        col = __note_to_column(trail->note);
        progress = (float)age / (float)PRACTICE_TRAIL_MS;
        head_row = (int32_t)(31.0f - progress * (float)(PIXEL_MATRIX_HEIGHT - 1));
        velocity_gain = __velocity_gain(trail->velocity);

        for (row = 0; row < PIXEL_MATRIX_HEIGHT; row++) {
            int32_t dist = row - head_row;
            float fade = 0.0f;
            float brightness = 0.0f;
            uint16_t hue = 0;

            if (dist < 0 || dist >= tail_len) {
                continue;
            }

            fade = 1.0f - ((float)dist / (float)tail_len);
            brightness = base_brightness * fade * velocity_gain;
            if (brightness < 0.004f) {
                brightness = 0.004f;
            }

            hue = (uint16_t)((trail->hue + (uint16_t)(dist * 9)) % 360u);
            __set_pixel_hsv((uint32_t)col, (uint32_t)row, hue, brightness);
        }
    }

    __refresh();
}

static uint32_t __active_trail_column_count(void)
{
    bool columns[PIXEL_MATRIX_WIDTH] = {false};
    uint8_t i = 0;
    uint32_t count = 0;

    for (i = 0; i < PRACTICE_MAX_TRAILS; i++) {
        if (s_practice_trails[i].active) {
            columns[(uint32_t)__note_to_column(s_practice_trails[i].note)] = true;
        }
    }

    for (i = 0; i < PIXEL_MATRIX_WIDTH; i++) {
        if (columns[i]) {
            count++;
        }
    }

    return count;
}

static void __render_notes(void)
{
    uint32_t active_cols = __active_trail_column_count();
    float base_brightness = s_mode == APP_MODE_AUTO ? PERFORM_BRIGHTNESS_MAX : NOTE_BRIGHTNESS_5;

    if (s_mode == APP_MODE_AUTO && active_cols >= PIXEL_MATRIX_WIDTH) {
        base_brightness = NOTE_BRIGHTNESS_FULL_3;
    }

    __render_practice_trails(tal_system_get_millisecond(), base_brightness);
}

static void __build_scan_text(char *out, size_t out_len)
{
    ble_midi_status_t st = {0};
    uint8_t count = ble_midi_scan_count();
    ble_midi_scan_entry_t entry;

    if (out == NULL || out_len == 0) {
        return;
    }

    (void)ble_midi_get_status(&st);
    if (st.state == BLE_MIDI_ST_CONNECTING || st.state == BLE_MIDI_ST_ERROR) {
        snprintf(out, out_len, "%s", st.state == BLE_MIDI_ST_CONNECTING ? "Connect" : "Retry");
        return;
    }

    if (count == 0) {
        snprintf(out, out_len, "BLE scan");
        return;
    }

    if (s_selected >= count) {
        s_selected = 0;
    }

    if (ble_midi_scan_get(s_selected, &entry) != OPRT_OK) {
        snprintf(out, out_len, "MIDI");
        return;
    }

    snprintf(out, out_len, "%s", entry.name);
}

static void __draw_scan_list(uint8_t count)
{
    PIXEL_FRAME_HANDLE_T frame = NULL;
    uint8_t first = 0;
    uint8_t selected_row = 0;
    uint8_t row = 0;
    uint32_t y_offsets[4] = {5u, 12u, 19u, 26u};

    if (count == 0 || s_pixel == NULL) {
        return;
    }

    if (s_selected >= count) {
        s_selected = 0;
    }

    if (count > 4u) {
        if (s_selected >= 2u && (uint8_t)(s_selected + 2u) <= count) {
            first = (uint8_t)(s_selected - 2u);
        } else if ((uint8_t)(s_selected + 2u) > count) {
            first = (uint8_t)(count - 4u);
        }
        selected_row = (uint8_t)(s_selected - first);
    } else {
        selected_row = s_selected;
    }

    frame = board_pixel_frame_create();
    if (frame == NULL) {
        return;
    }
    (void)board_pixel_frame_clear(frame);

    for (row = 0; row < 4u && (uint8_t)(first + row) < count; row++) {
        ble_midi_scan_entry_t entry;
        char display[BLE_MIDI_NAME_MAX + 4] = {0};
        uint32_t x = 0;
        uint32_t i = 0;
        bool selected = (row == selected_row);

        if (ble_midi_scan_get((uint8_t)(first + row), &entry) != OPRT_OK) {
            continue;
        }

        __fit_display_text(entry.name, display, sizeof(display));
        for (i = 0; display[i] != '\0'; i++) {
            char ch[2] = {display[i], 0};
            PIXEL_COLOR_ENUM_E color = s_rainbow_palette[(i + row + (s_scroll_pos / 4u)) %
                                                         (sizeof(s_rainbow_palette) /
                                                          sizeof(s_rainbow_palette[0]))];

            (void)board_pixel_draw_text(frame, x, y_offsets[row], ch, color, PIXEL_FONT_PICOPIXEL);
            x += __picopixel_advance(display[i]);
            if (x >= PIXEL_MATRIX_WIDTH) {
                break;
            }
        }

        if (selected) {
            uint32_t width = __picopixel_text_width(display);
            uint32_t right = width < PIXEL_MATRIX_WIDTH ? width : PIXEL_MATRIX_WIDTH - 1u;
            uint32_t top = y_offsets[row] >= 5u ? y_offsets[row] - 5u : 0u;
            uint32_t bottom = y_offsets[row] + 1u;

            (void)board_pixel_draw_line(frame, 0, top, right, top, PIXEL_COLOR_RED);
            (void)board_pixel_draw_line(frame, 0, bottom, right, bottom, PIXEL_COLOR_RED);
            (void)board_pixel_draw_line(frame, 0, top, 0, bottom, PIXEL_COLOR_RED);
            (void)board_pixel_draw_line(frame, right, top, right, bottom, PIXEL_COLOR_RED);
        }
    }

    (void)board_pixel_frame_render(frame);
    (void)board_pixel_frame_destroy(frame);
}

static void __render_scan(void)
{
    char text[BLE_MIDI_NAME_MAX + 8] = {0};
    uint8_t count = ble_midi_scan_count();
    ble_midi_status_t st = {0};

    (void)ble_midi_get_status(&st);

    if (st.state == BLE_MIDI_ST_CONNECTING || st.state == BLE_MIDI_ST_ERROR) {
        __build_scan_text(text, sizeof(text));
        __draw_fixed_text_rainbow(text, false);
        return;
    }

    if (count > 1u) {
        __draw_scan_list(count);
        return;
    }

    __build_scan_text(text, sizeof(text));
    __draw_fixed_text_rainbow(text, count > 0 && st.state == BLE_MIDI_ST_SCANNING);
}

static void __render_connected(void)
{
    if (__has_active_note()) {
        __render_notes();
        return;
    }

    if (s_mode_text_until != 0 &&
        tal_system_get_millisecond() < s_mode_text_until) {
        __draw_fixed_text_rainbow(s_mode == APP_MODE_AUTO ? "AUTO" : "PRACTICE", false);
        return;
    }

    s_mode_text_until = 0;
    __clear_pixels();
    __refresh();
}

static uint32_t __random_song_index(uint32_t avoid)
{
    uint32_t total = piano_song_total();
    uint32_t index = 0;

    if (total == 0u) {
        return 0u;
    }

    index = (uint32_t)tal_system_get_random(total);
    if (index >= total) {
        index = 0u;
    }

    if (total > 1u && index == avoid) {
        index = (index + 1u) % total;
    }

    return index;
}

static void __set_mode_internal(app_mode_t mode, bool restart_auto)
{
    uint32_t now = tal_system_get_millisecond();

    if (s_auto_active_note != 0xFF) {
        (void)ble_midi_send_note(0, s_auto_active_note, 0, false);
        s_note_active[s_auto_active_note] = false;
        s_auto_active_note = 0xFF;
    }

    memset(s_note_active, 0, sizeof(s_note_active));
    memset(s_note_until, 0, sizeof(s_note_until));
    memset(s_practice_trails, 0, sizeof(s_practice_trails));
    s_practice_trail_next = 0;
    s_auto_note_off_at = 0;
    s_last_manual_ms = 0;

    if (mode == APP_MODE_AUTO) {
        if (restart_auto || s_auto_song == NULL) {
            s_auto_song_index = __random_song_index(0xFFFFFFFFu);
            s_auto_song = piano_song_get(s_auto_song_index);
            s_auto_note_index = 0;
        }
        s_auto_note_at = now + AUTO_NOTE_INTERVAL_MS;
        PR_NOTICE("[PIANO] Auto demo%s: %s", restart_auto ? "" : " resumed",
                  s_auto_song != NULL ? s_auto_song->name : "none");
    } else {
        s_auto_note_at = 0;
    }

    s_mode = mode;
    s_mode_text_until = now + MODE_TEXT_MS;
}

static void __set_mode(app_mode_t mode)
{
    __set_mode_internal(mode, true);
}

static void __resume_auto_playback(uint32_t now)
{
    if (s_mode != APP_MODE_PRACTICE || s_last_manual_ms == 0) {
        return;
    }

    if (ble_midi_is_connected() != TRUE) {
        return;
    }

    if ((uint32_t)(now - s_last_manual_ms) < PRACTICE_IDLE_RESUME_MS) {
        return;
    }

    __set_mode_internal(APP_MODE_AUTO, false);
    PR_NOTICE("[PIANO] No key for %u ms: auto demo resumed",
              (unsigned)PRACTICE_IDLE_RESUME_MS);
}

static void __expire_practice_notes(uint32_t now)
{
    __practice_trail_expire(now);
}

static void __run_auto_notes(uint32_t now)
{
    const piano_song_note_t *note = NULL;
    uint32_t on_ms = 0;

    if (s_mode != APP_MODE_AUTO || ble_midi_is_connected() != TRUE) {
        return;
    }

    if (s_auto_active_note != 0xFF && (int32_t)(now - s_auto_note_off_at) >= 0) {
        (void)ble_midi_send_note(0, s_auto_active_note, 0, false);
        s_note_active[s_auto_active_note] = false;
        s_auto_active_note = 0xFF;
    }

    if (s_auto_song == NULL) {
        s_auto_song_index = __random_song_index(0xFFFFFFFFu);
        s_auto_song = piano_song_get(s_auto_song_index);
        s_auto_note_index = 0;
        s_auto_note_at = now + AUTO_NOTE_INTERVAL_MS;
        return;
    }

    if ((int32_t)(now - s_auto_note_at) < 0) {
        return;
    }

    if (s_auto_note_index >= s_auto_song->count) {
        uint32_t next = __random_song_index(s_auto_song_index);

        s_auto_song_index = next;
        s_auto_song = piano_song_get(next);
        s_auto_note_index = 0;
        s_auto_note_at = now + (s_auto_song != NULL ? s_auto_song->gap_ms : AUTO_NOTE_INTERVAL_MS);
        if (s_auto_song != NULL) {
            PR_NOTICE("[PIANO] Auto demo: %s", s_auto_song->name);
        }
        return;
    }

    note = &s_auto_song->notes[s_auto_note_index];
    s_auto_note_index++;

    if (note->note != 0) {
        on_ms = note->duration_ms;
        (void)ble_midi_send_note(0, (uint8_t)note->note, AUTO_NOTE_VELOCITY, true);
        s_note_active[note->note] = true;
        s_auto_active_note = (uint8_t)note->note;
        if (on_ms > 80u) {
            on_ms -= 40u;
        }
        s_auto_note_off_at = now + on_ms;
        __practice_trail_add((uint8_t)note->note, AUTO_NOTE_VELOCITY, now);
    }

    s_auto_note_at = now + note->duration_ms;
}

void app_piano_note_event(uint8_t note, uint8_t velocity, bool active)
{
    uint32_t now = 0;

    if (note >= 128 || active == false) {
        return;
    }

    now = tal_system_get_millisecond();
    if (s_mode != APP_MODE_PRACTICE) {
        __set_mode(APP_MODE_PRACTICE);
        PR_NOTICE("[PIANO] Manual key: auto demo stopped, practice mode");
    }

    s_last_manual_ms = now;
    __practice_trail_add(note, velocity, now);
}

void app_piano_button_a(void)
{
    uint8_t count = ble_midi_scan_count();

    if (ble_midi_is_connected() != TRUE && count > 1u) {
        s_selected = (uint8_t)((s_selected + count - 1u) % count);
        s_last_select_at = tal_system_get_millisecond();
        return;
    }

    __set_mode(APP_MODE_PRACTICE);
}

void app_piano_button_b(void)
{
    uint8_t count = ble_midi_scan_count();

    if (ble_midi_is_connected() != TRUE && count > 1u) {
        s_selected = (uint8_t)((s_selected + 1u) % count);
        s_last_select_at = tal_system_get_millisecond();
        return;
    }

    __set_mode(APP_MODE_AUTO);
}

void app_piano_button_ok(void)
{
    uint8_t count = 0;
    uint32_t now = tal_system_get_millisecond();

    if (ble_midi_is_connected() == TRUE) {
        __set_mode(APP_MODE_PRACTICE);
        (void)ble_midi_disconnect();
        s_connected_name[0] = 0;
        s_state = APP_STATE_SCANNING;
        return;
    }

    count = ble_midi_scan_count();
    if (count == 0) {
        s_state = APP_STATE_SCANNING;
        s_selected = 0;
        s_last_select_at = now;
        s_error_rescan_at = 0;
        (void)ble_midi_rescan();
        return;
    }

    if (s_selected >= count) {
        s_selected = 0;
    }

    s_error_rescan_at = 0;
    (void)ble_midi_connect_index(s_selected);
}

void app_piano_disconnect(void)
{
    if (ble_midi_is_connected() == TRUE) {
        __set_mode(APP_MODE_PRACTICE);
        (void)ble_midi_disconnect();
        s_connected_name[0] = 0;
        s_state = APP_STATE_SCANNING;
    }
}

void app_piano_init(void)
{
    (void)board_pixel_get_handle(&s_pixel);
    (void)ble_midi_pipe_init();
    (void)ble_midi_init();
}

void app_piano_run(void)
{
    uint32_t boot_ms = tal_system_get_millisecond();

    __run_self_test(boot_ms);

    while ((tal_system_get_millisecond() - boot_ms) < SCAN_START_DELAY_MS) {
        tal_system_sleep(20);
    }

    (void)ble_midi_start();
    s_state = APP_STATE_SCANNING;
    s_last_select_at = tal_system_get_millisecond();

    while (1) {
        ble_midi_status_t st = {0};
        uint32_t now = tal_system_get_millisecond();

        (void)ble_midi_get_status(&st);
        __expire_practice_notes(now);

        if (ble_midi_is_connected() == TRUE) {
            if (s_state != APP_STATE_CONNECTED) {
                __set_mode(APP_MODE_AUTO);
                PR_NOTICE("[PIANO] BLE MIDI connected: auto demo started");
            }
            s_state = APP_STATE_CONNECTED;
            s_error_rescan_at = 0;
        } else {
            if (s_state == APP_STATE_CONNECTED) {
                __set_mode(APP_MODE_PRACTICE);
                PR_NOTICE("[PIANO] BLE MIDI disconnected");
            }
            s_state = APP_STATE_SCANNING;
            if (st.state == BLE_MIDI_ST_ERROR) {
                if (s_error_rescan_at == 0) {
                    s_error_rescan_at = now + 500;
                } else if ((now - s_error_rescan_at) < 0x80000000UL &&
                           now >= s_error_rescan_at) {
                    s_error_rescan_at = 0;
                    (void)ble_midi_rescan();
                }
            } else {
                s_error_rescan_at = 0;
            }
        }

        __resume_auto_playback(now);
        __run_auto_notes(now);

        if (s_state == APP_STATE_CONNECTED) {
            __render_connected();
        } else {
            __render_scan();
        }

        s_scroll_pos++;
        tal_system_sleep(RENDER_INTERVAL_MS);
    }
}
