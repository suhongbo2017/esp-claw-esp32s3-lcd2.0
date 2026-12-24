/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "claw_paths.h"
#include "esp_check.h"
#include "esp_log.h"

/* Split-flap (flip clock) home layouts.
 *
 * CLAW_PATH_DATA/static/ui_style.txt selects the layout:
 *   "flip1" -> single row HH:MM:SS, all cards the same size
 *   "flip2" -> HH:MM cards larger, seconds cards smaller
 *   "face4" -> big HH:MM digits with a small seconds label (see home_screen.c)
 * Anything else falls back to the classic clock screen.
 *
 * CLAW_PATH_DATA/static/ui_theme.txt selects the colour theme (index into
 * s_themes). The canvas is always black; every content group draws its own
 * colour block and the text colour is picked for contrast.
 *
 * Runtime data files written by the Lua daemons:
 *   static/pir_state.txt -> "0" / "1"   (presence)
 *   static/climate.txt   -> "25.0,39.6" (temperature,humidity)
 */

#define FLIP_STYLE_NONE 0
#define FLIP_STYLE_ROW6 1
#define FLIP_STYLE_BIG4 2
#define FLIP_STYLE_FACE4 SYSTEM_UI_HOME_STYLE_FACE4   /* 大数字+小秒，由 home_screen.c 创建 */

#define FLIP_STYLE_FILE_REL "static/ui_style.txt"
#define FLIP_THEME_FILE_REL "static/ui_theme.txt"
#define FLIP_CLIMATE_FILE_REL "static/climate.txt"

#define FLIP_TICK_MS 1000
#define FLIP_ANIM_MS 220

#define FLIP_CARD_RADIUS 6
#define FLIP_CHIP_RADIUS 4
#define FLIP_GRAD_BANDS 2

/* Bottom network hint: AP setup when offline, STA IP when online. */
#define FLIP_HINT_Y 170
#define FLIP_HINT_H 68
#define FLIP_HINT_MARGIN 4

#define FLIP_NET_OFF_BG 0x1b1b1f
#define FLIP_NET_ON_FG 0x34d399
#define FLIP_NET_OFF_FG 0x6f6f78
#define FLIP_HINT_ON_FG 0x9aa0a6
#define FLIP_HINT_OFF_FG 0xf0a020

#define FLIP_FONT_NORMAL 0
#define FLIP_FONT_BIG 1
#define FLIP_FONT_SMALL 2

typedef struct {
    uint32_t clock_bg;   /* hour/minute cards */
    uint32_t sec_bg;     /* seconds cards */
    uint32_t year_bg;
    uint32_t date_bg;
    uint32_t week_bg;
    uint32_t lunar_bg;
    uint32_t temp_bg;
    uint32_t humi_bg;
    uint32_t net_bg;
    uint32_t pir_on_bg;
    uint32_t pir_off_bg;
    uint32_t colon;
} flip_theme_t;

#define FLIP_THEME_COUNT 5

static const flip_theme_t s_themes[FLIP_THEME_COUNT] = {
    /* 0: amber clock */
    {
        .clock_bg = 0xf7b32b, .sec_bg = 0xf2f2f0,
        .year_bg = 0x1f4fd8, .date_bg = 0xd92b3a, .week_bg = 0x17a398,
        .lunar_bg = 0x6a3fd6, .temp_bg = 0xef6c2f, .humi_bg = 0x1a9bd8,
        .net_bg = 0x2a2a2e, .pir_on_bg = 0x0f8a4a, .pir_off_bg = 0x1b1b1e,
        .colon = 0xf7b32b,
    },
    /* 1: cool neon */
    {
        .clock_bg = 0x00d1b2, .sec_bg = 0xf5f5f5,
        .year_bg = 0xff3860, .date_bg = 0x3273dc, .week_bg = 0x23d160,
        .lunar_bg = 0x7a5cff, .temp_bg = 0xff9f1c, .humi_bg = 0x00b8d4,
        .net_bg = 0x2b2b31, .pir_on_bg = 0x1fa15c, .pir_off_bg = 0x1d1d22,
        .colon = 0x00d1b2,
    },
    /* 2: sunset */
    {
        .clock_bg = 0xff8c42, .sec_bg = 0xfff3e0,
        .year_bg = 0xc0392b, .date_bg = 0xe67e22, .week_bg = 0x8e44ad,
        .lunar_bg = 0x2c3e50, .temp_bg = 0x16a085, .humi_bg = 0x2980b9,
        .net_bg = 0x2a2422, .pir_on_bg = 0x1e8449, .pir_off_bg = 0x231e1c,
        .colon = 0xff8c42,
    },
    /* 3: mono red */
    {
        .clock_bg = 0xef4444, .sec_bg = 0xf5f5f5,
        .year_bg = 0x16161a, .date_bg = 0xef4444, .week_bg = 0xf5f5f5,
        .lunar_bg = 0x7f1d1d, .temp_bg = 0x16161a, .humi_bg = 0xf5f5f5,
        .net_bg = 0x1c1c20, .pir_on_bg = 0xdc2626, .pir_off_bg = 0x1c1c20,
        .colon = 0xef4444,
    },
    /* 4: night green */
    {
        .clock_bg = 0x0f7d4a, .sec_bg = 0xe8f5e9,
        .year_bg = 0x0b3d2e, .date_bg = 0x2e7d32, .week_bg = 0x9ccc65,
        .lunar_bg = 0x123f38, .temp_bg = 0xc0ca33, .humi_bg = 0x00897b,
        .net_bg = 0x161d1a, .pir_on_bg = 0x2ecc71, .pir_off_bg = 0x161d1a,
        .colon = 0x9ccc65,
    },
};

#define FLIP_GRAD_TOP 0x000000
#define FLIP_GRAD_BOTTOM 0x000000
#define FLIP_CARD_EDGE_DARK 0x101014
#define FLIP_INK_DARK 0x0a0a0c
#define FLIP_INK_LIGHT 0xffffff

typedef struct {
    lv_obj_t *back_label;   /* digit on the card body */
    lv_obj_t *flap;         /* top half that collapses on change */
    lv_obj_t *flap_label;   /* previous digit drawn on the flap */
    char current;
    int flap_h;
} flip_digit_t;

typedef struct {
    flip_digit_t digits[6];
    lv_obj_t *date_label;
    lv_obj_t *week_label;
    lv_obj_t *year_label;
    lv_obj_t *lunar_label;
    lv_obj_t *temp_label;
    lv_obj_t *humi_label;
    lv_obj_t *net_chip;
    lv_obj_t *net_icon;
    lv_obj_t *net_slash;
    lv_point_precise_t net_slash_pts[2];
    lv_obj_t *net_hint;
    char net_hint_last[160];
    lv_timer_t *timer;
    int style;
} system_ui_flip_state_t;

static system_ui_flip_state_t s_flip;
static const flip_theme_t *s_theme = &s_themes[0];

static const char *const s_weekday_cn[7] = {
    "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六",
};

static void flip_timer_cb(lv_timer_t *timer);
static esp_err_t flip_data_path(const char *rel, char *out, size_t out_size);

/* ---------- helpers ---------- */

static esp_err_t flip_data_path(const char *rel, char *out, size_t out_size)
{
    return claw_paths_join(CLAW_PATH_DATA, rel, out, out_size);
}

/* Perceived brightness: black text on light blocks, white text on dark blocks. */
static uint32_t flip_ink_for(uint32_t bg)
{
    uint32_t r = (bg >> 16) & 0xff;
    uint32_t g = (bg >> 8) & 0xff;
    uint32_t b = bg & 0xff;
    uint32_t luma = (r * 299 + g * 587 + b * 114) / 1000;
    return (luma >= 140) ? FLIP_INK_DARK : FLIP_INK_LIGHT;
}

static int flip_read_int_file(const char *rel, int fallback)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[16] = {0};
    FILE *fp;
    int value = fallback;

    if (flip_data_path(rel, path, sizeof(path)) != ESP_OK) {
        return fallback;
    }
    fp = fopen(path, "rb");
    if (!fp) {
        return fallback;
    }
    if (fread(buf, 1, sizeof(buf) - 1, fp) > 0) {
        value = atoi(buf);
    }
    fclose(fp);
    return value;
}

static void flip_climate_read(char *temp_out, size_t temp_size, char *humi_out, size_t humi_size)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[40] = {0};
    FILE *fp;

    snprintf(temp_out, temp_size, "--°C");
    snprintf(humi_out, humi_size, "--%%");
    if (flip_data_path(FLIP_CLIMATE_FILE_REL, path, sizeof(path)) != ESP_OK) {
        return;
    }
    fp = fopen(path, "rb");
    if (!fp) {
        return;
    }
    if (fread(buf, 1, sizeof(buf) - 1, fp) > 0) {
        char *comma = strchr(buf, ',');
        if (comma) {
            *comma = '\0';
            const char *t = buf;
            const char *h = comma + 1;
            while (*t == ' ') {
                t++;
            }
            while (*h == ' ') {
                h++;
            }
            if (!(t[0] == '-' && t[1] == '-')) {
                snprintf(temp_out, temp_size, "%s°C", t);
            }
            if (!(h[0] == '-' && h[1] == '-')) {
                snprintf(humi_out, humi_size, "%s%%", h);
            }
        }
    }
    fclose(fp);
}

int system_ui_flip_style_from_disk(void)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[16] = {0};
    FILE *fp;
    int style = FLIP_STYLE_NONE;

    if (flip_data_path(FLIP_STYLE_FILE_REL, path, sizeof(path)) != ESP_OK) {
        return FLIP_STYLE_NONE;
    }
    fp = fopen(path, "rb");
    if (!fp) {
        return FLIP_STYLE_NONE;
    }
    if (fread(buf, 1, sizeof(buf) - 1, fp) > 0) {
        if (strstr(buf, "face4")) {
            style = FLIP_STYLE_FACE4;
        } else if (strstr(buf, "flip2")) {
            style = FLIP_STYLE_BIG4;
        } else if (strstr(buf, "flip1")) {
            style = FLIP_STYLE_ROW6;
        } else {
            for (int n = SYSTEM_UI_HOME_STYLE_NEW_COUNT; n >= 1; n--) {
                char token[12];
                snprintf(token, sizeof(token), "style%d", n);
                if (strstr(buf, token)) {
                    style = SYSTEM_UI_HOME_STYLE_1 + n - 1;
                    break;
                }
            }
        }
    }
    fclose(fp);
    ESP_LOGI(SYSTEM_UI_TAG, "flip clock style from disk: %d", style);
    return style;
}

static int flip_theme_index_from_disk(void)
{
    int index = flip_read_int_file(FLIP_THEME_FILE_REL, 0);
    if (index < 0 || index >= FLIP_THEME_COUNT) {
        index = 0;
    }
    return index;
}

esp_err_t system_ui_flip_set_theme(int index)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[16] = {0};
    FILE *fp;

    ESP_RETURN_ON_FALSE(index >= 0 && index < FLIP_THEME_COUNT, ESP_ERR_INVALID_ARG,
                        SYSTEM_UI_TAG, "theme index out of range");
    ESP_RETURN_ON_ERROR(flip_data_path(FLIP_THEME_FILE_REL, path, sizeof(path)),
                        SYSTEM_UI_TAG, "theme path failed");
    fp = fopen(path, "wb");
    ESP_RETURN_ON_FALSE(fp, ESP_FAIL, SYSTEM_UI_TAG, "theme file open failed");
    int len = snprintf(buf, sizeof(buf), "%d", index);
    fwrite(buf, 1, (size_t)len, fp);
    fclose(fp);
    ESP_LOGI(SYSTEM_UI_TAG, "flip clock theme set to %d", index);
    return ESP_OK;
}

int system_ui_flip_get_theme(void)
{
    return (int)(s_theme - s_themes);
}

esp_err_t system_ui_flip_next_theme(void)
{
    int next = (system_ui_flip_get_theme() + 1) % FLIP_THEME_COUNT;
    ESP_RETURN_ON_ERROR(system_ui_flip_set_theme(next), SYSTEM_UI_TAG, "set theme failed");
    return system_ui_reload_home();
}

esp_err_t system_ui_flip_prev_theme(void)
{
    int prev = (system_ui_flip_get_theme() + FLIP_THEME_COUNT - 1) % FLIP_THEME_COUNT;
    ESP_RETURN_ON_ERROR(system_ui_flip_set_theme(prev), SYSTEM_UI_TAG, "set theme failed");
    return system_ui_reload_home();
}

/* ---------- LVGL widgets ---------- */

static lv_obj_t *flip_box(lv_obj_t *parent, int x, int y, int w, int h,
                          uint32_t bg, uint32_t border, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    if (!obj) {
        return NULL;
    }
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, system_ui_color(bg), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_border_width(obj, border ? 1 : 0, 0);
    if (border) {
        lv_obj_set_style_border_color(obj, system_ui_color(border), 0);
    }
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *flip_label(lv_obj_t *parent, const char *text, uint32_t color, int font_mode)
{
    lv_obj_t *label = lv_label_create(parent);
    if (!label) {
        return NULL;
    }
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, system_ui_color(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    if (font_mode == FLIP_FONT_BIG) {
        system_ui_apply_clock_font(label);
        lv_obj_set_style_text_outline_stroke_color(label, system_ui_color(color), 0);
        lv_obj_set_style_text_outline_stroke_width(label, 2, 0);
        lv_obj_set_style_text_outline_stroke_opa(label, LV_OPA_COVER, 0);
    } else if (font_mode == FLIP_FONT_SMALL) {
        system_ui_apply_small_font(label);
    } else {
        system_ui_apply_font(label);
    }
    lv_obj_center(label);
    return label;
}

static esp_err_t flip_create_gradient(lv_obj_t *parent)
{
    int band_h = (int)(s_ui.height / FLIP_GRAD_BANDS) + 1;
    for (int i = 0; i < FLIP_GRAD_BANDS; i++) {
        uint32_t t = (FLIP_GRAD_BANDS > 1) ? (uint32_t)i * 255U / (FLIP_GRAD_BANDS - 1) : 0;
        uint8_t r = (uint8_t)((((FLIP_GRAD_TOP >> 16) & 0xff) * (255 - t) +
                               ((FLIP_GRAD_BOTTOM >> 16) & 0xff) * t) / 255);
        uint8_t g = (uint8_t)((((FLIP_GRAD_TOP >> 8) & 0xff) * (255 - t) +
                               ((FLIP_GRAD_BOTTOM >> 8) & 0xff) * t) / 255);
        uint8_t b = (uint8_t)(((FLIP_GRAD_TOP & 0xff) * (255 - t) +
                               (FLIP_GRAD_BOTTOM & 0xff) * t) / 255);
        uint32_t color = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        if (!flip_box(parent, 0, i * band_h, (int)s_ui.width, band_h, color, 0, 0)) {
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

static void flap_anim_cb(void *var, int32_t value)
{
    lv_obj_set_height((lv_obj_t *)var, value);
}

static esp_err_t flip_card(lv_obj_t *parent, int x, int y, int w, int h,
                           uint32_t bg, uint32_t ink, flip_digit_t *out)
{
    lv_obj_t *card = flip_box(parent, x, y, w, h, bg, FLIP_CARD_EDGE_DARK, FLIP_CARD_RADIUS);
    if (!card) {
        return ESP_ERR_NO_MEM;
    }
    int hh = h / 2;

    out->back_label = flip_label(card, "0", ink, FLIP_FONT_BIG);
    if (!out->back_label) {
        return ESP_ERR_NO_MEM;
    }
    if (!flip_box(card, 2, hh - 1, w - 4, 2, FLIP_CARD_EDGE_DARK, 0, 0)) {
        return ESP_ERR_NO_MEM;
    }
    out->flap = flip_box(card, 0, 0, w, hh, bg, 0, FLIP_CARD_RADIUS);
    if (!out->flap) {
        return ESP_ERR_NO_MEM;
    }
    out->flap_label = lv_label_create(out->flap);
    if (!out->flap_label) {
        return ESP_ERR_NO_MEM;
    }
    lv_label_set_text(out->flap_label, "0");
    lv_obj_set_style_text_color(out->flap_label, system_ui_color(ink), 0);
    lv_obj_set_style_text_align(out->flap_label, LV_TEXT_ALIGN_CENTER, 0);
    system_ui_apply_clock_font(out->flap_label);
    lv_obj_set_style_text_outline_stroke_color(out->flap_label, system_ui_color(ink), 0);
    lv_obj_set_style_text_outline_stroke_width(out->flap_label, 2, 0);
    lv_obj_set_style_text_outline_stroke_opa(out->flap_label, LV_OPA_COVER, 0);
    /* full card height so the flap clips exactly the upper half of the glyph */
    lv_obj_set_size(out->flap_label, w, h);
    lv_obj_set_pos(out->flap_label, 0, 0);
    lv_obj_add_flag(out->flap, LV_OBJ_FLAG_HIDDEN);

    out->current = '0';
    out->flap_h = hh;
    return ESP_OK;
}

static void flip_digit_set(flip_digit_t *digit, char value)
{
    if (!digit->back_label || digit->current == value) {
        return;
    }
    char text[2] = {value, 0};
    char old_text[2] = {digit->current, 0};

    lv_label_set_text(digit->back_label, text);
    if (digit->flap && digit->flap_label) {
        lv_label_set_text(digit->flap_label, old_text);
        lv_obj_set_height(digit->flap, digit->flap_h);
        lv_obj_clear_flag(digit->flap, LV_OBJ_FLAG_HIDDEN);

        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, digit->flap);
        lv_anim_set_exec_cb(&anim, flap_anim_cb);
        lv_anim_set_values(&anim, digit->flap_h, 0);
        lv_anim_set_time(&anim, FLIP_ANIM_MS);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_in);
        lv_anim_start(&anim);
    }
    digit->current = value;
}

static lv_obj_t *flip_chip_label(lv_obj_t *parent, int x, int y, int w, int h,
                                 uint32_t bg, const char *text, int font_mode)
{
    lv_obj_t *chip = flip_box(parent, x, y, w, h, bg, 0, FLIP_CHIP_RADIUS);
    if (!chip) {
        return NULL;
    }
    return flip_label(chip, text, flip_ink_for(bg), font_mode);
}

static void flip_dots(lv_obj_t *parent, int x, int y, int card_h)
{
    for (int i = 0; i < 2; i++) {
        if (!flip_box(parent, x, y + card_h / 3 + i * 18, 6, 6, s_theme->colon, 0, LV_RADIUS_CIRCLE)) {
            return;
        }
    }
}

/* Shared info rows: year/date/weekday/wifi, then lunar/temperature/humidity. */
static esp_err_t flip_info_rows(lv_obj_t *parent, int y1, int y2)
{
    s_flip.year_label = flip_chip_label(parent, 10, y1, 86, 30, s_theme->year_bg,
                                        "----", FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.year_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "year chip failed");
    s_flip.date_label = flip_chip_label(parent, 102, y1, 80, 30, s_theme->date_bg,
                                        "-- --", FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.date_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "date chip failed");
    s_flip.week_label = flip_chip_label(parent, 188, y1, 78, 30, s_theme->week_bg,
                                        "星期", FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.week_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "week chip failed");
    s_flip.net_chip = flip_box(parent, 272, y1, 38, 30, s_theme->net_bg, 0, FLIP_CHIP_RADIUS);
    ESP_RETURN_ON_FALSE(s_flip.net_chip, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "net chip failed");
    s_flip.net_icon = flip_label(s_flip.net_chip, LV_SYMBOL_WIFI, FLIP_INK_LIGHT, FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.net_icon, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "net icon failed");

    s_flip.net_slash_pts[0].x = 7;
    s_flip.net_slash_pts[0].y = 7;
    s_flip.net_slash_pts[1].x = 31;
    s_flip.net_slash_pts[1].y = 23;
    s_flip.net_slash = lv_line_create(s_flip.net_chip);
    ESP_RETURN_ON_FALSE(s_flip.net_slash, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "net slash failed");
    lv_line_set_points(s_flip.net_slash, s_flip.net_slash_pts, 2);
    lv_obj_set_pos(s_flip.net_slash, 0, 0);
    lv_obj_set_size(s_flip.net_slash, 38, 30);
    lv_obj_set_style_line_width(s_flip.net_slash, 2, 0);
    lv_obj_set_style_line_color(s_flip.net_slash, system_ui_color(FLIP_NET_OFF_FG), 0);
    lv_obj_add_flag(s_flip.net_slash, LV_OBJ_FLAG_HIDDEN);

    s_flip.lunar_label = flip_chip_label(parent, 10, y2, 136, 30, s_theme->lunar_bg,
                                         "农历 --", FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.lunar_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "lunar chip failed");
    s_flip.temp_label = flip_chip_label(parent, 152, y2, 86, 30, s_theme->temp_bg,
                                        "--°C", FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.temp_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "temp chip failed");
    s_flip.humi_label = flip_chip_label(parent, 244, y2, 66, 30, s_theme->humi_bg,
                                        "--%", FLIP_FONT_SMALL);
    ESP_RETURN_ON_FALSE(s_flip.humi_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "humi chip failed");
    return ESP_OK;
}

static void flip_update_time_locked(void)
{
    time_t now = time(NULL);
    struct tm tm_now = {0};
    char digits[8] = "--0000";
    char year[16] = "----";
    char date[16] = "-- --";
    char lunar[32] = "农历 --";
    const char *weekday = s_weekday_cn[0];

    if (now > 0 && localtime_r(&now, &tm_now)) {
        snprintf(digits, sizeof(digits), "%02d%02d%02d", tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
        snprintf(year, sizeof(year), "%d", tm_now.tm_year + 1900);
        snprintf(date, sizeof(date), "%02d %02d", tm_now.tm_mon + 1, tm_now.tm_mday);
        if (tm_now.tm_wday >= 0 && tm_now.tm_wday < 7) {
            weekday = s_weekday_cn[tm_now.tm_wday];
        }
        system_ui_lunar_format(tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
                               lunar, sizeof(lunar));
    }

    for (int i = 0; i < 6; i++) {
        flip_digit_set(&s_flip.digits[i], digits[i]);
    }
    if (s_flip.date_label) {
        lv_label_set_text(s_flip.date_label, date);
    }
    if (s_flip.week_label) {
        lv_label_set_text(s_flip.week_label, weekday);
    }
    if (s_flip.year_label) {
        lv_label_set_text(s_flip.year_label, year);
    }
    if (s_flip.lunar_label) {
        lv_label_set_text(s_flip.lunar_label, lunar);
    }
}

void system_ui_flip_network_update_locked(void)
{
    if (!s_flip.net_chip) {
        return; /* flip layout not active */
    }

    bool online = s_ui.sta_connected;
    lv_obj_set_style_bg_color(s_flip.net_chip,
                              system_ui_color(online ? s_theme->net_bg : FLIP_NET_OFF_BG), 0);

    if (s_flip.net_icon) {
        lv_obj_set_style_text_color(s_flip.net_icon,
                                    system_ui_color(online ? FLIP_NET_ON_FG : FLIP_NET_OFF_FG), 0);
        lv_obj_set_style_text_opa(s_flip.net_icon, online ? LV_OPA_COVER : LV_OPA_70, 0);
    }
    if (s_flip.net_slash) {
        if (online) {
            lv_obj_add_flag(s_flip.net_slash, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(s_flip.net_slash, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (!s_flip.net_hint) {
        return;
    }

    char hint[160];
    if (online) {
        snprintf(hint, sizeof(hint), "IP  %s", s_ui.sta_ip[0] ? s_ui.sta_ip : "--");
    } else if (s_ui.ap_ssid[0]) {
        snprintf(hint, sizeof(hint), "配网：连接 %s\n浏览器打开 %s",
                 s_ui.ap_ssid, SYSTEM_UI_AP_FALLBACK_IP);
    } else {
        snprintf(hint, sizeof(hint), "Wi-Fi 未连接\n请通过串口配置网络");
    }
    if (strcmp(hint, s_flip.net_hint_last) != 0) {
        strlcpy(s_flip.net_hint_last, hint, sizeof(s_flip.net_hint_last));
        ESP_LOGI(SYSTEM_UI_TAG, "flip net hint: %s", hint);
    }
    lv_label_set_text(s_flip.net_hint, hint);
    lv_obj_set_style_text_color(s_flip.net_hint,
                                system_ui_color(online ? FLIP_HINT_ON_FG : FLIP_HINT_OFF_FG), 0);
}

void system_ui_flip_tick_locked(void)
{
    flip_update_time_locked();

    char temp_text[16] = {0};
    char humi_text[12] = {0};
    flip_climate_read(temp_text, sizeof(temp_text), humi_text, sizeof(humi_text));
    if (s_flip.temp_label) {
        lv_label_set_text(s_flip.temp_label, temp_text);
    }
    if (s_flip.humi_label) {
        lv_label_set_text(s_flip.humi_label, humi_text);
    }

    system_ui_flip_network_update_locked();
}

void system_ui_flip_delete_locked(void)
{
    if (s_flip.timer) {
        lv_timer_delete(s_flip.timer);
        s_flip.timer = NULL;
    }
    memset(&s_flip, 0, sizeof(s_flip));
}

esp_err_t system_ui_flip_create_theme_locked(lv_obj_t *parent, int style, int theme_index)
{
    memset(&s_flip, 0, sizeof(s_flip));
    s_flip.style = style;
    if (theme_index < 0 || theme_index >= FLIP_THEME_COUNT) {
        theme_index = 0;
    }
    s_theme = &s_themes[theme_index];
    ESP_LOGI(SYSTEM_UI_TAG, "flip clock theme: %d", theme_index);

    ESP_RETURN_ON_ERROR(flip_create_gradient(parent), SYSTEM_UI_TAG, "flip gradient failed");

    bool big = (style == FLIP_STYLE_BIG4);
    int card_w = big ? 50 : 42;
    int card_h = big ? 76 : 80;
    int sec_w = big ? 30 : card_w;
    int sec_h = big ? 44 : card_h;
    int gap = 4;
    int colon_w = big ? 14 : 14;
    int y = big ? 14 : 16;
    int sec_y = big ? (y + (card_h - sec_h) / 2) : y;

    /* 6 cards + 2 colon slots + 4 gaps, centred horizontally */
    int total = 4 * card_w + 2 * sec_w + 4 * gap + 2 * colon_w;
    int x = (int)((s_ui.width - (uint32_t)total) / 2);
    if (x < 6) {
        x = 6;
    }

    for (int i = 0; i < 6; i++) {
        bool is_sec = (i >= 4);
        int w = is_sec ? sec_w : card_w;
        int h = is_sec ? sec_h : card_h;
        int cy = is_sec ? sec_y : y;
        uint32_t bg = is_sec ? s_theme->sec_bg : s_theme->clock_bg;
        ESP_RETURN_ON_ERROR(flip_card(parent, x, cy, w, h, bg, flip_ink_for(bg), &s_flip.digits[i]),
                            SYSTEM_UI_TAG, "flip card failed");
        x += w;
        /* HH:MM and MM:SS separators, so the seconds group lines up with the rest */
        if (i == 1 || i == 3) {
            flip_dots(parent, x + (colon_w - 6) / 2, y, card_h);
            x += colon_w;
        } else if (i != 5) {
            x += gap;
        }
    }

    int info_y1 = big ? 96 : 100;
    int info_y2 = big ? 130 : 134;
    ESP_RETURN_ON_ERROR(flip_info_rows(parent, info_y1, info_y2), SYSTEM_UI_TAG, "info rows failed");

    s_flip.net_hint = lv_label_create(parent);
    ESP_RETURN_ON_FALSE(s_flip.net_hint, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "net hint failed");
    lv_obj_set_pos(s_flip.net_hint, FLIP_HINT_MARGIN, FLIP_HINT_Y);
    lv_obj_set_size(s_flip.net_hint, (int32_t)s_ui.width - 2 * FLIP_HINT_MARGIN, FLIP_HINT_H);
    lv_label_set_long_mode(s_flip.net_hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(s_flip.net_hint, LV_TEXT_ALIGN_CENTER, 0);
    system_ui_apply_small_font(s_flip.net_hint);

    flip_update_time_locked();
    s_flip.timer = lv_timer_create(flip_timer_cb, FLIP_TICK_MS, NULL);
    ESP_RETURN_ON_FALSE(s_flip.timer, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "flip timer failed");
    system_ui_flip_tick_locked();
    return ESP_OK;
}

static void flip_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    system_ui_flip_tick_locked();
}

esp_err_t system_ui_flip_create_locked(lv_obj_t *parent, int style)
{
    return system_ui_flip_create_theme_locked(parent, style, flip_theme_index_from_disk());
}
