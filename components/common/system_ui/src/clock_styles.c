/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "claw_paths.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

/* Ten selectable home clock styles: style1..style10.
 *
 * style1 delegates to the existing animated flip clock. The other styles are
 * lightweight LVGL compositions so only the active style is instantiated.
 * Glass panels are simulated with layered translucent objects + highlights;
 * there is no per-frame software blur.
 */

#define CS_STYLE_FILE_REL "static/ui_style.txt"
#define CS_CLIMATE_FILE_REL "static/climate.txt"
#define CS_TICK_MS 1000
#define CS_DOT_MATRIX_W 204
#define CS_DOT_MATRIX_H 44
#define CS_FONT_CAPTION 0
#define CS_FONT_SMALL 1
#define CS_FONT_DEFAULT 2
#define CS_FONT_MEDIUM 3
#define CS_FONT_CLOCK 4
#define CS_FONT_BIG 5

typedef struct {
    int style;
    lv_timer_t *timer;

    lv_obj_t *net_label;
    lv_obj_t *net_right;
    lv_obj_t *net_dot;

    lv_obj_t *time_label;
    lv_obj_t *time_glow;
    lv_obj_t *sec_label;
    lv_obj_t *sec_glow;
    lv_obj_t *date_label;
    lv_obj_t *week_label;
    lv_obj_t *year_label;
    lv_obj_t *lunar_label;
    lv_obj_t *temp_label;
    lv_obj_t *humi_label;

    /* style 5: analog face hands */
    lv_obj_t *hand_hour;
    lv_obj_t *hand_min;
    lv_obj_t *hand_sec;
    lv_point_precise_t hour_pts[2];
    lv_point_precise_t min_pts[2];
    lv_point_precise_t sec_pts[2];
    int face_center;
    int face_radius;

    /* style 7: seven-segment digits */
    lv_obj_t *seg[6][7];
    uint32_t seg_on;
    uint32_t seg_off;

    /* style 8: dot-matrix canvas */
    lv_obj_t *canvas;
    uint8_t *canvas_buf;
    uint16_t *canvas_pixels;
    uint32_t canvas_stride;
    uint16_t canvas_on;

    char net_text_last[128];
    char net_right_last[32];
} clock_style_state_t;

static clock_style_state_t s_cs;

static const char *const s_cs_weekday_cn[7] = {
    "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六",
};

/* ---------- generic helpers ---------- */

static void cs_apply_font(lv_obj_t *obj, int kind)
{
    switch (kind) {
    case CS_FONT_CAPTION:
        system_ui_apply_caption_font(obj);
        break;
    case CS_FONT_SMALL:
        system_ui_apply_small_font(obj);
        break;
    case CS_FONT_MEDIUM:
        system_ui_apply_medium_font(obj);
        break;
    case CS_FONT_CLOCK:
        system_ui_apply_clock_font(obj);
        break;
    case CS_FONT_BIG:
        system_ui_apply_big_clock_font(obj);
        break;
    default:
        system_ui_apply_font(obj);
        break;
    }
}

static lv_obj_t *cs_panel(lv_obj_t *parent, int x, int y, int w, int h,
                          uint32_t bg, lv_opa_t bg_opa, int radius,
                          uint32_t border, lv_opa_t border_opa, int border_w)
{
    lv_obj_t *obj = lv_obj_create(parent);
    if (!obj) {
        return NULL;
    }
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, system_ui_color(bg), 0);
    lv_obj_set_style_bg_opa(obj, bg_opa, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_border_width(obj, border_w, 0);
    lv_obj_set_style_border_color(obj, system_ui_color(border), 0);
    lv_obj_set_style_border_opa(obj, border_opa, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *cs_box(lv_obj_t *parent, int x, int y, int w, int h,
                        uint32_t bg, lv_opa_t bg_opa, int radius)
{
    return cs_panel(parent, x, y, w, h, bg, bg_opa, radius, 0, LV_OPA_TRANSP, 0);
}

static lv_obj_t *cs_gradient(lv_obj_t *parent, int x, int y, int w, int h,
                             uint32_t top, uint32_t bottom, lv_grad_dir_t dir)
{
    lv_obj_t *obj = cs_box(parent, x, y, w, h, top, LV_OPA_COVER, 0);
    if (!obj) {
        return NULL;
    }
    lv_obj_set_style_bg_grad_color(obj, system_ui_color(bottom), 0);
    lv_obj_set_style_bg_grad_dir(obj, dir, 0);
    return obj;
}

static lv_obj_t *cs_orb(lv_obj_t *parent, int x, int y, int w, int h,
                        uint32_t color, lv_opa_t opa)
{
    lv_obj_t *obj = cs_box(parent, x, y, w, h, color, opa, LV_RADIUS_CIRCLE);
    return obj;
}

static lv_obj_t *cs_label(lv_obj_t *parent, const char *text, int x, int y,
                          int w, int h, uint32_t color, int font_kind,
                          lv_text_align_t align)
{
    lv_obj_t *obj = lv_label_create(parent);
    if (!obj) {
        return NULL;
    }
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_text_color(obj, system_ui_color(color), 0);
    lv_obj_set_style_text_align(obj, align, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
    cs_apply_font(obj, font_kind);
    if (font_kind == CS_FONT_BIG || font_kind == CS_FONT_CLOCK ||
            font_kind == CS_FONT_MEDIUM) {
        /* The bundled CJK font only has a Regular face; a same-color outline
         * thickens the digits to match the bold clock designs. */
        lv_obj_set_style_text_outline_stroke_color(obj, system_ui_color(color), 0);
        lv_obj_set_style_text_outline_stroke_width(obj, 2, 0);
        lv_obj_set_style_text_outline_stroke_opa(obj, LV_OPA_COVER, 0);
    }
    lv_label_set_text(obj, text ? text : "");
    return obj;
}

static lv_obj_t *cs_glass(lv_obj_t *parent, int x, int y, int w, int h, int radius,
                          lv_opa_t bg_opa, lv_opa_t border_opa)
{
    lv_obj_t *obj = cs_panel(parent, x, y, w, h, 0xffffff, bg_opa, radius,
                             0xffffff, border_opa, 1);
    return obj;
}

static esp_err_t cs_data_path(const char *rel, char *out, size_t out_size)
{
    return claw_paths_join(CLAW_PATH_DATA, rel, out, out_size);
}

static void cs_read_climate(char *temp_out, size_t temp_size,
                            char *humi_out, size_t humi_size)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[40] = {0};
    FILE *fp;

    snprintf(temp_out, temp_size, "--°C");
    snprintf(humi_out, humi_size, "--%%");
    if (cs_data_path(CS_CLIMATE_FILE_REL, path, sizeof(path)) != ESP_OK) {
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

/* ---------- style 7: seven-segment digit decoding ---------- */

static const uint8_t s_seg_bits[10] = {
    0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f,
};

static void cs_seg_set(int digit_index, char ch)
{
    int d = (ch >= '0' && ch <= '9') ? (ch - '0') : -1;
    uint8_t bits = d >= 0 ? s_seg_bits[d] : 0;
    for (int s = 0; s < 7; s++) {
        lv_obj_t *seg = s_cs.seg[digit_index][s];
        if (!seg) {
            continue;
        }
        uint32_t color = (bits & (1U << s)) ? s_cs.seg_on : s_cs.seg_off;
        lv_obj_set_style_bg_color(seg, system_ui_color(color), 0);
    }
}

/* ---------- style 8: 5x7 dot matrix ---------- */

static const uint8_t s_dot_font[10][7] = {
    {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e}, /* 0 */
    {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}, /* 1 */
    {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f}, /* 2 */
    {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e}, /* 3 */
    {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02}, /* 4 */
    {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e}, /* 5 */
    {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e}, /* 6 */
    {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, /* 7 */
    {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}, /* 8 */
    {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c}, /* 9 */
};

static void cs_dot_block(int x, int y, int size)
{
    if (!s_cs.canvas_pixels) {
        return;
    }
    int stride_px = (int)(s_cs.canvas_stride / 2);
    for (int dy = 0; dy < size; dy++) {
        int py = y + dy;
        if (py < 0 || py >= CS_DOT_MATRIX_H) {
            continue;
        }
        for (int dx = 0; dx < size; dx++) {
            int px = x + dx;
            if (px < 0 || px >= CS_DOT_MATRIX_W) {
                continue;
            }
            s_cs.canvas_pixels[py * stride_px + px] = s_cs.canvas_on;
        }
    }
}

static void cs_dot_clear(void)
{
    if (!s_cs.canvas_pixels) {
        return;
    }
    int stride_px = (int)(s_cs.canvas_stride / 2);
    for (int y = 0; y < CS_DOT_MATRIX_H; y++) {
        for (int x = 0; x < stride_px; x++) {
            s_cs.canvas_pixels[y * stride_px + x] = 0;
        }
    }
}

static void cs_dot_draw_digit(int digit_index, int x0, char ch)
{
    static const int start_x[6] = {2, 32, 72, 102, 142, 172};
    int d = (ch >= '0' && ch <= '9') ? (ch - '0') : -1;
    if (d < 0) {
        return;
    }
    int x = x0 + start_x[digit_index];
    for (int row = 0; row < 7; row++) {
        uint8_t bits = s_dot_font[d][row];
        for (int col = 0; col < 5; col++) {
            if (bits & (1U << (4 - col))) {
                cs_dot_block(x + col * 6, 1 + row * 6, 5);
            }
        }
    }
}

static void cs_dot_matrix_update(const char *digits)
{
    if (!s_cs.canvas || !s_cs.canvas_pixels) {
        return;
    }
    cs_dot_clear();
    for (int i = 0; i < 6; i++) {
        cs_dot_draw_digit(i, 0, digits[i]);
    }
    /* Two colons between HH:MM and MM:SS. */
    cs_dot_block(64, 11, 5);
    cs_dot_block(64, 27, 5);
    cs_dot_block(134, 11, 5);
    cs_dot_block(134, 27, 5);
    lv_obj_invalidate(s_cs.canvas);
}

/* ---------- style 5: analog hands ---------- */

static void cs_hand_endpoint(lv_obj_t *line, lv_point_precise_t pts[2],
                             int cx, int cy, int length, float degrees)
{
    float rad = degrees * 0.01745329252f;
    pts[0].x = cx;
    pts[0].y = cy;
    pts[1].x = cx + (int)(sinf(rad) * (float)length);
    pts[1].y = cy - (int)(cosf(rad) * (float)length);
    lv_line_set_points(line, pts, 2);
}

/* ---------- shared time/data update ---------- */

static void cs_update_labels_locked(void)
{
    time_t now = time(NULL);
    struct tm tm_now = {0};
    bool has_time = now > 0 && localtime_r(&now, &tm_now);
    char time_text[16] = "--:--";
    char sec_text[8] = "--";
    char date_full[80] = "---- · --.-- · ---";
    char date_short[16] = "--.--";
    char date_iso[48] = "---- -- --";
    char year_text[16] = "----";
    char week_text[16] = "---";
    char lunar_text[64] = "农历 --";
    char lunar_core[40] = "--";
    char temp_text[16];
    char humi_text[16];

    cs_read_climate(temp_text, sizeof(temp_text), humi_text, sizeof(humi_text));

    if (has_time) {
        snprintf(time_text, sizeof(time_text), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
        snprintf(sec_text, sizeof(sec_text), "%02d", tm_now.tm_sec);
        snprintf(date_short, sizeof(date_short), "%02d.%02d", tm_now.tm_mon + 1, tm_now.tm_mday);
        snprintf(date_iso, sizeof(date_iso), "%04d-%02d-%02d",
                 tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday);
        snprintf(year_text, sizeof(year_text), "%04d", tm_now.tm_year + 1900);
        if (tm_now.tm_wday >= 0 && tm_now.tm_wday < 7) {
            strlcpy(week_text, s_cs_weekday_cn[tm_now.tm_wday], sizeof(week_text));
        }
        snprintf(date_full, sizeof(date_full), "%04d · %02d.%02d · %s",
                 tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday, week_text);
        system_ui_lunar_format(tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
                               lunar_core, sizeof(lunar_core));
        if (strncmp(lunar_core, "农历 ", 7) == 0) {
            strlcpy(lunar_text, lunar_core, sizeof(lunar_text));
        } else {
            snprintf(lunar_text, sizeof(lunar_text), "农历 %s", lunar_core);
        }
    }

    if (s_cs.style == SYSTEM_UI_HOME_STYLE_6) {
        char hour_text[4];
        char min_text[4];
        snprintf(hour_text, sizeof(hour_text), "%.2s", time_text);
        snprintf(min_text, sizeof(min_text), "%.2s", time_text + 3);
        if (s_cs.time_label) {
            lv_label_set_text(s_cs.time_label, has_time ? hour_text : "--");
        }
        if (s_cs.time_glow) {
            lv_label_set_text(s_cs.time_glow, has_time ? min_text : "--");
        }
    } else {
        if (s_cs.time_label) {
            lv_label_set_text(s_cs.time_label, time_text);
        }
        if (s_cs.time_glow) {
            lv_label_set_text(s_cs.time_glow, time_text);
        }
    }
    if (s_cs.sec_label) {
        if (s_cs.style == SYSTEM_UI_HOME_STYLE_3 ||
                s_cs.style == SYSTEM_UI_HOME_STYLE_5) {
            char sec_line[16];
            snprintf(sec_line, sizeof(sec_line), "SEC %s", sec_text);
            lv_label_set_text(s_cs.sec_label, sec_line);
            if (s_cs.sec_glow) {
                lv_label_set_text(s_cs.sec_glow, sec_line);
            }
        } else {
            lv_label_set_text(s_cs.sec_label, sec_text);
            if (s_cs.sec_glow) {
                lv_label_set_text(s_cs.sec_glow, sec_text);
            }
        }
    }
    if (s_cs.date_label) {
        if (s_cs.style == SYSTEM_UI_HOME_STYLE_9 || s_cs.style == SYSTEM_UI_HOME_STYLE_5) {
            lv_label_set_text(s_cs.date_label, date_short);
        } else if (s_cs.style == SYSTEM_UI_HOME_STYLE_6 ||
                s_cs.style == SYSTEM_UI_HOME_STYLE_7) {
            lv_label_set_text(s_cs.date_label, date_iso);
        } else {
            lv_label_set_text(s_cs.date_label, date_full);
        }
    }
    if (s_cs.week_label) {
        if (s_cs.style == SYSTEM_UI_HOME_STYLE_5) {
            char week_line[48];
            snprintf(week_line, sizeof(week_line), "%s · %s", year_text, week_text);
            lv_label_set_text(s_cs.week_label, week_line);
        } else {
            lv_label_set_text(s_cs.week_label, week_text);
        }
    }
    if (s_cs.year_label) {
        lv_label_set_text(s_cs.year_label, year_text);
    }
    if (s_cs.lunar_label) {
        lv_label_set_text(s_cs.lunar_label,
                          s_cs.style == SYSTEM_UI_HOME_STYLE_9 ? lunar_core : lunar_text);
    }
    if (s_cs.temp_label) {
        lv_label_set_text(s_cs.temp_label, temp_text);
    }
    if (s_cs.humi_label) {
        lv_label_set_text(s_cs.humi_label, humi_text);
    }

    if (s_cs.style == SYSTEM_UI_HOME_STYLE_5 && has_time && s_cs.hand_hour) {
        float sec_deg = (float)tm_now.tm_sec * 6.0f;
        float min_deg = ((float)tm_now.tm_min + (float)tm_now.tm_sec / 60.0f) * 6.0f;
        float hour_deg = (float)(tm_now.tm_hour % 12) * 30.0f + (float)tm_now.tm_min * 0.5f;
        cs_hand_endpoint(s_cs.hand_hour, s_cs.hour_pts, s_cs.face_center,
                         s_cs.face_center, s_cs.face_radius / 3, hour_deg);
        cs_hand_endpoint(s_cs.hand_min, s_cs.min_pts, s_cs.face_center,
                         s_cs.face_center, s_cs.face_radius * 55 / 100, min_deg);
        cs_hand_endpoint(s_cs.hand_sec, s_cs.sec_pts, s_cs.face_center,
                         s_cs.face_center, s_cs.face_radius * 72 / 100, sec_deg);
    }

    if (s_cs.style == SYSTEM_UI_HOME_STYLE_7) {
        char digits[8] = "--0000";
        if (has_time) {
            snprintf(digits, sizeof(digits), "%02d%02d%02d",
                     tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
        }
        for (int i = 0; i < 6; i++) {
            cs_seg_set(i, digits[i]);
        }
    }

    if (s_cs.style == SYSTEM_UI_HOME_STYLE_8) {
        char digits[8] = "--0000";
        if (has_time) {
            snprintf(digits, sizeof(digits), "%02d%02d%02d",
                     tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
        }
        cs_dot_matrix_update(digits);
    }
}

static void cs_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    cs_update_labels_locked();
    system_ui_clock_style_network_update_locked();
}

void system_ui_clock_style_network_update_locked(void)
{
    if (s_cs.style == SYSTEM_UI_HOME_STYLE_1 || s_cs.style == 0) {
        return;
    }
    bool online = s_ui.sta_connected;
    char text[128];
    if (online) {
        snprintf(text, sizeof(text), "IP %s", s_ui.sta_ip[0] ? s_ui.sta_ip : "--");
    } else if (s_ui.ap_ssid[0]) {
        snprintf(text, sizeof(text), "配网 AP %s", s_ui.ap_ssid);
    } else {
        snprintf(text, sizeof(text), "Wi-Fi 未连接");
    }

    if (s_cs.net_label && strcmp(text, s_cs.net_text_last) != 0) {
        strlcpy(s_cs.net_text_last, text, sizeof(s_cs.net_text_last));
        lv_label_set_text(s_cs.net_label, text);
    }
    if (s_cs.net_dot) {
        lv_obj_set_style_bg_color(s_cs.net_dot,
                                  system_ui_color(online ? 0x34d399 : 0xf0a020), 0);
    }
    if (s_cs.net_right) {
        const char *right = online ? "ONLINE" : "OFFLINE";
        if (s_cs.style == SYSTEM_UI_HOME_STYLE_7) {
            right = online ? "已连接" : "配网";
        }
        if (strcmp(right, s_cs.net_right_last) != 0) {
            strlcpy(s_cs.net_right_last, right, sizeof(s_cs.net_right_last));
            lv_label_set_text(s_cs.net_right, right);
        }
        lv_obj_set_style_text_color(s_cs.net_right,
                                    system_ui_color(online ? 0x34d399 : 0xf0a020), 0);
    }
}

/* ---------- style 2: minimal typography ---------- */

static esp_err_t cs_create_style2(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x17140f, 0x050506, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style2 bg");
    cs_orb(parent, -50, -40, 150, 130, 0xf7b32b, LV_OPA_10);
    cs_orb(parent, 230, 110, 130, 110, 0x1e8f8a, LV_OPA_10);

    s_cs.date_label = cs_label(parent, "---- · --.-- · ---", 0, 22, 320, 30,
                               0xd6d2c4, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.time_label = cs_label(parent, "--:--", 18, 60, 200, 82,
                               0xffffff, CS_FONT_BIG, LV_TEXT_ALIGN_LEFT);
    s_cs.sec_label = cs_label(parent, "--", 236, 86, 66, 52,
                              0xf7b32b, CS_FONT_MEDIUM, LV_TEXT_ALIGN_RIGHT);
    cs_box(parent, 140, 150, 40, 2, 0xf7b32b, LV_OPA_70, 1);
    s_cs.temp_label = cs_label(parent, "--°C", 84, 158, 76, 32,
                               0xf7b32b, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.humi_label = cs_label(parent, "--%", 168, 158, 70, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.net_label = cs_label(parent, "IP --", 0, 198, 320, 32,
                              0x8d8b84, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    return ESP_OK;
}

/* ---------- style 3: left big time + right sidebar ---------- */

static esp_err_t cs_create_style3(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x0b1424, 0x06131a, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style3 bg");
    cs_orb(parent, -40, -40, 150, 130, 0x3b82f6, LV_OPA_20);

    s_cs.date_label = cs_label(parent, "---- · --.-- · ---", 12, 12, 198, 24,
                               0xa9bbd3, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.time_label = cs_label(parent, "--:--", 10, 40, 200, 82,
                               0xffffff, CS_FONT_BIG, LV_TEXT_ALIGN_LEFT);
    s_cs.sec_label = cs_label(parent, "SEC --", 12, 124, 190, 32,
                              0x35e0d0, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.lunar_label = cs_label(parent, "农历 --", 12, 160, 198, 24,
                                0xc9d6e6, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);

    lv_obj_t *side = cs_glass(parent, 214, 12, 94, 216, 8, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(side, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style3 side");
    cs_label(side, "温度", 6, 14, 82, 24, 0x9fb2c9, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.temp_label = cs_label(side, "--°C", 6, 38, 82, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    cs_label(side, "湿度", 6, 80, 82, 24, 0x9fb2c9, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.humi_label = cs_label(side, "--%", 6, 104, 82, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.net_dot = cs_box(side, 44, 148, 6, 6, 0x34d399, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    s_cs.net_right = cs_label(side, "ONLINE", 4, 158, 86, 24,
                              0x35e0d0, CS_FONT_CAPTION, LV_TEXT_ALIGN_CENTER);
    s_cs.net_label = cs_label(parent, "IP --", 12, 198, 196, 24,
                              0x8fa3bb, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    return ESP_OK;
}

/* ---------- style 4: single glass panel ---------- */

static esp_err_t cs_create_style4(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x2a1b4e, 0x09282c, LV_GRAD_DIR_HOR);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style4 bg");
    cs_orb(parent, -60, -50, 180, 150, 0xb06bff, LV_OPA_20);
    cs_orb(parent, 190, 90, 180, 170, 0x19c6c0, LV_OPA_20);

    lv_obj_t *panel = cs_glass(parent, 10, 10, 300, 220, 18, LV_OPA_10, LV_OPA_30);
    ESP_RETURN_ON_FALSE(panel, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style4 panel");
    s_cs.net_dot = cs_box(panel, 280, 18, 6, 6, 0x34d399, LV_OPA_COVER, LV_RADIUS_CIRCLE);

    s_cs.date_label = cs_label(panel, "---- · --.-- · ---", 12, 14, 264, 30,
                               0xcbd5e1, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.time_label = cs_label(panel, "--:--", 22, 48, 200, 82,
                               0xffffff, CS_FONT_BIG, LV_TEXT_ALIGN_CENTER);
    s_cs.sec_label = cs_label(panel, "--", 224, 78, 58, 52,
                              0xfbbf24, CS_FONT_MEDIUM, LV_TEXT_ALIGN_RIGHT);
    s_cs.lunar_label = cs_label(panel, "农历 --", 12, 143, 132, 24,
                                0xcbd5e1, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.temp_label = cs_label(panel, "--°C", 146, 136, 76, 32,
                               0xfbbf24, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.humi_label = cs_label(panel, "--%", 224, 136, 64, 32,
                               0x67e8f9, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.net_label = cs_label(panel, "IP --", 0, 184, 300, 32,
                              0xaebed2, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    return ESP_OK;
}

/* ---------- style 5: analog face + digital readout ---------- */

static esp_err_t cs_create_style5(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x07130f, 0x020504, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style5 bg");

    lv_obj_t *face = cs_panel(parent, 12, 42, 132, 132, 0x0c1c18, LV_OPA_COVER,
                              LV_RADIUS_CIRCLE, 0x254d43, LV_OPA_COVER, 2);
    ESP_RETURN_ON_FALSE(face, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style5 face");
    int cx = 66;
    int cy = 66;
    s_cs.face_center = 66;
    s_cs.face_radius = 58;

    for (int i = 0; i < 12; i++) {
        float rad = (float)i * 30.0f * 0.01745329252f;
        int x = cx + (int)(sinf(rad) * 57.0f) - 1;
        int y = cy - (int)(cosf(rad) * 57.0f) - 1;
        cs_box(face, x, y, 3, 3, 0x86b3a7, LV_OPA_80, LV_RADIUS_CIRCLE);
    }

    s_cs.hand_hour = lv_line_create(face);
    s_cs.hand_min = lv_line_create(face);
    s_cs.hand_sec = lv_line_create(face);
    ESP_RETURN_ON_FALSE(s_cs.hand_hour && s_cs.hand_min && s_cs.hand_sec,
                        ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style5 hands");
    for (int i = 0; i < 3; i++) {
        lv_obj_t *hand = i == 0 ? s_cs.hand_hour : (i == 1 ? s_cs.hand_min : s_cs.hand_sec);
        lv_obj_set_pos(hand, 0, 0);
        lv_obj_set_size(hand, 132, 132);
        lv_obj_set_style_bg_opa(hand, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(hand, 0, 0);
        lv_obj_set_style_line_rounded(hand, true, 0);
        lv_obj_set_style_line_color(hand, system_ui_color(i == 0 ? 0xf3f4f0 :
                                  (i == 1 ? 0xf3f4f0 : 0x35e0d0)), 0);
        lv_obj_set_style_line_width(hand, i == 0 ? 4 : (i == 1 ? 3 : 2), 0);
    }
    lv_point_precise_t *hp = s_cs.hour_pts;
    lv_point_precise_t *mp = s_cs.min_pts;
    lv_point_precise_t *sp = s_cs.sec_pts;
    for (int i = 0; i < 2; i++) {
        hp[i].x = 66; hp[i].y = 66;
        mp[i].x = 66; mp[i].y = 66;
        sp[i].x = 66; sp[i].y = 66;
    }
    lv_line_set_points(s_cs.hand_hour, hp, 2);
    lv_line_set_points(s_cs.hand_min, mp, 2);
    lv_line_set_points(s_cs.hand_sec, sp, 2);
    cs_box(face, 64, 64, 4, 4, 0x35e0d0, LV_OPA_COVER, LV_RADIUS_CIRCLE);

    s_cs.time_label = cs_label(parent, "--:--", 158, 10, 150, 52,
                               0xffffff, CS_FONT_MEDIUM, LV_TEXT_ALIGN_LEFT);
    s_cs.sec_label = cs_label(parent, "SEC --", 158, 58, 150, 32,
                              0x35e0d0, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.date_label = cs_label(parent, "--.--", 158, 88, 150, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.week_label = cs_label(parent, "---- · ---", 158, 118, 150, 24,
                               0x8fa79e, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.temp_label = cs_label(parent, "--°C", 158, 144, 150, 32,
                               0xfbbf24, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.humi_label = cs_label(parent, "--%", 158, 174, 150, 32,
                               0x35e0d0, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.net_label = cs_label(parent, "IP --", 12, 210, 296, 24,
                              0x7f9d92, CS_FONT_CAPTION, LV_TEXT_ALIGN_CENTER);
    return ESP_OK;
}

/* ---------- style 6: stacked typography ---------- */

static esp_err_t cs_create_style6(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x16120d, 0x050505, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style6 bg");
    cs_orb(parent, -70, 40, 180, 160, 0xf7b32b, LV_OPA_10);

    /* Hour and minute are separate stacked labels; cs_update_labels_locked
     * splits HH:MM into time_label (hour) and time_glow (minute). */
    s_cs.time_label = cs_label(parent, "--", 18, 8, 170, 84,
                               0xf5f1e6, CS_FONT_BIG, LV_TEXT_ALIGN_LEFT);
    s_cs.time_glow = cs_label(parent, "--", 18, 94, 170, 84,
                              0xf5f1e6, CS_FONT_BIG, LV_TEXT_ALIGN_LEFT);
    s_cs.temp_label = cs_label(parent, "--°C", 18, 182, 86, 32,
                               0xfbbf24, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.humi_label = cs_label(parent, "--%", 108, 182, 80, 32,
                               0x67e8f9, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);

    s_cs.sec_label = cs_label(parent, "--", 190, 10, 112, 52,
                              0xfbbf24, CS_FONT_MEDIUM, LV_TEXT_ALIGN_RIGHT);
    cs_label(parent, "SEC", 190, 62, 112, 24,
             0x9d9485, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);
    s_cs.date_label = cs_label(parent, "---- -- --", 190, 88, 112, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_RIGHT);
    s_cs.week_label = cs_label(parent, "---", 190, 122, 112, 24,
                               0xd6d2c4, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);
    s_cs.lunar_label = cs_label(parent, "农历 --", 190, 146, 112, 24,
                                0xd6d2c4, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);
    s_cs.net_label = cs_label(parent, "IP --", 18, 212, 284, 24,
                              0x8d8b84, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    return ESP_OK;
}

/* ---------- style 7: retro seven-segment LCD ---------- */

static void cs_seg_digit_create(lv_obj_t *parent, int index, int x, int y)
{
    const int w = 32;
    const int h = 54;
    lv_obj_t *segs[7];
    segs[0] = cs_box(parent, x + 7, y, w - 14, 5, s_cs.seg_off, LV_OPA_COVER, 2);          /* A */
    segs[1] = cs_box(parent, x + w - 5, y + 6, 5, h / 2 - 8, s_cs.seg_off, LV_OPA_COVER, 2); /* B */
    segs[2] = cs_box(parent, x + w - 5, y + h / 2 + 2, 5, h / 2 - 8, s_cs.seg_off, LV_OPA_COVER, 2); /* C */
    segs[3] = cs_box(parent, x + 7, y + h - 5, w - 14, 5, s_cs.seg_off, LV_OPA_COVER, 2);   /* D */
    segs[4] = cs_box(parent, x, y + h / 2 + 2, 5, h / 2 - 8, s_cs.seg_off, LV_OPA_COVER, 2); /* E */
    segs[5] = cs_box(parent, x, y + 6, 5, h / 2 - 8, s_cs.seg_off, LV_OPA_COVER, 2);         /* F */
    segs[6] = cs_box(parent, x + 7, y + h / 2 - 2, w - 14, 5, s_cs.seg_off, LV_OPA_COVER, 2); /* G */
    for (int i = 0; i < 7; i++) {
        s_cs.seg[index][i] = segs[i];
    }
}

static esp_err_t cs_create_style7(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_box(parent, 0, 0, 320, 240, 0x0e120d, LV_OPA_COVER, 0);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style7 bg");
    lv_obj_t *lcd = cs_panel(parent, 10, 10, 300, 220, 0xb8c977, LV_OPA_COVER, 6,
                             0x4b5a31, LV_OPA_COVER, 2);
    ESP_RETURN_ON_FALSE(lcd, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style7 lcd");

    s_cs.seg_on = 0x1a280f;
    s_cs.seg_off = 0xa6b970;
    s_cs.date_label = cs_label(lcd, "---- -- --", 12, 8, 150, 24,
                               0x1b2a12, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.week_label = cs_label(lcd, "---", 170, 8, 70, 24,
                               0x1b2a12, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);
    s_cs.net_right = cs_label(lcd, "已连接", 240, 8, 48, 24,
                              0x1b2a12, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);

    const int xs[6] = {40, 75, 124, 159, 208, 243};
    for (int i = 0; i < 6; i++) {
        cs_seg_digit_create(lcd, i, xs[i], 38);
    }
    cs_box(lcd, 110, 54, 5, 5, 0x1a280f, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    cs_box(lcd, 110, 72, 5, 5, 0x1a280f, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    cs_box(lcd, 194, 54, 5, 5, 0x1a280f, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    cs_box(lcd, 194, 72, 5, 5, 0x1a280f, LV_OPA_COVER, LV_RADIUS_CIRCLE);

    cs_box(lcd, 12, 106, 276, 1, 0x41502b, LV_OPA_COVER, 0);
    s_cs.lunar_label = cs_label(lcd, "农历 --", 8, 112, 148, 32,
                                0x1b2a12, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.temp_label = cs_label(lcd, "--°C", 158, 112, 74, 32,
                               0x1b2a12, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.humi_label = cs_label(lcd, "--%", 234, 112, 58, 32,
                               0x1b2a12, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    cs_label(lcd, "ESP-Claw 桌面终端", 12, 152, 160, 24,
             0x1b2a12, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.net_label = cs_label(lcd, "IP --", 12, 188, 190, 24,
                              0x1b2a12, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    cs_label(lcd, "STABLE", 212, 188, 76, 24,
             0x1b2a12, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);
    return ESP_OK;
}

/* ---------- style 8: dot-matrix LED ---------- */

static esp_err_t cs_create_style8(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x0a0805, 0x050403, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style8 bg");

    s_cs.date_label = cs_label(parent, "---- · --.-- · ---", 0, 12, 320, 32,
                               0xd7c7a5, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);

    s_cs.canvas = lv_canvas_create(parent);
    ESP_RETURN_ON_FALSE(s_cs.canvas, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style8 canvas");
    lv_obj_set_pos(s_cs.canvas, (320 - CS_DOT_MATRIX_W) / 2, 48);
    lv_obj_set_size(s_cs.canvas, CS_DOT_MATRIX_W, CS_DOT_MATRIX_H);
    uint32_t stride = lv_draw_buf_width_to_stride(CS_DOT_MATRIX_W, LV_COLOR_FORMAT_RGB565);
    size_t buf_size = (size_t)stride * CS_DOT_MATRIX_H + 64;
    s_cs.canvas_buf = heap_caps_aligned_alloc(64, buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_cs.canvas_buf) {
        s_cs.canvas_buf = heap_caps_aligned_alloc(64, buf_size, MALLOC_CAP_8BIT);
    }
    ESP_RETURN_ON_FALSE(s_cs.canvas_buf, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style8 buffer");
    lv_canvas_set_buffer(s_cs.canvas, s_cs.canvas_buf, CS_DOT_MATRIX_W, CS_DOT_MATRIX_H,
                         LV_COLOR_FORMAT_RGB565);
    lv_draw_buf_t *db = lv_canvas_get_draw_buf(s_cs.canvas);
    ESP_RETURN_ON_FALSE(db && db->data, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style8 draw buf");
    s_cs.canvas_pixels = (uint16_t *)db->data;
    s_cs.canvas_stride = db->header.stride;
    s_cs.canvas_on = lv_color_to_u16(system_ui_color(0xfbbf24));

    s_cs.temp_label = cs_label(parent, "--°C", 18, 108, 110, 32,
                               0xfbbf24, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.humi_label = cs_label(parent, "--%", 192, 108, 110, 32,
                               0x35e0d0, CS_FONT_SMALL, LV_TEXT_ALIGN_RIGHT);
    s_cs.net_label = cs_label(parent, "IP --", 18, 144, 190, 24,
                              0xc7bda9, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.net_right = cs_label(parent, "ONLINE", 214, 144, 88, 24,
                              0x35e0d0, CS_FONT_CAPTION, LV_TEXT_ALIGN_RIGHT);
    cs_label(parent, "ESP-CLAW · ONLINE", 0, 190, 320, 32,
             0x7e776a, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    return ESP_OK;
}

/* ---------- style 9: bento glass tiles ---------- */

static esp_err_t cs_create_style9(lv_obj_t *parent)
{
    lv_obj_t *bg = cs_gradient(parent, 0, 0, 320, 240, 0x0b1628, 0x06131a, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(bg, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 bg");
    cs_orb(parent, -50, 110, 170, 150, 0x1e88c9, LV_OPA_20);
    cs_orb(parent, 210, -40, 150, 140, 0x3b5bdb, LV_OPA_20);

    lv_obj_t *time_tile = cs_glass(parent, 12, 10, 196, 104, 10, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(time_tile, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 time");
    s_cs.time_label = cs_label(time_tile, "--:--", 8, 18, 138, 52,
                               0xffffff, CS_FONT_MEDIUM, LV_TEXT_ALIGN_LEFT);
    s_cs.sec_label = cs_label(time_tile, "--", 144, 18, 48, 52,
                              0xfbbf24, CS_FONT_MEDIUM, LV_TEXT_ALIGN_RIGHT);

    lv_obj_t *date_tile = cs_glass(parent, 216, 10, 92, 104, 10, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(date_tile, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 date");
    s_cs.date_label = cs_label(date_tile, "--.--", 6, 0, 80, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.week_label = cs_label(date_tile, "---", 6, 32, 80, 24,
                               0xcbd5e1, CS_FONT_CAPTION, LV_TEXT_ALIGN_CENTER);
    s_cs.year_label = cs_label(date_tile, "----", 6, 56, 80, 24,
                               0x8fa3bb, CS_FONT_CAPTION, LV_TEXT_ALIGN_CENTER);
    s_cs.net_right = cs_label(date_tile, "ONLINE", 6, 80, 80, 24,
                              0x35e0d0, CS_FONT_CAPTION, LV_TEXT_ALIGN_CENTER);

    lv_obj_t *temp_tile = cs_glass(parent, 12, 118, 94, 56, 8, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(temp_tile, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 temp");
    cs_label(temp_tile, "温度", 6, 0, 82, 24, 0x9fb2c9, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.temp_label = cs_label(temp_tile, "--°C", 6, 24, 82, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);

    lv_obj_t *humi_tile = cs_glass(parent, 114, 118, 94, 56, 8, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(humi_tile, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 humi");
    cs_label(humi_tile, "湿度", 6, 0, 82, 24, 0x9fb2c9, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.humi_label = cs_label(humi_tile, "--%", 6, 24, 82, 32,
                               0xffffff, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);

    lv_obj_t *lunar_tile = cs_glass(parent, 216, 118, 92, 56, 8, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(lunar_tile, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 lunar");
    cs_label(lunar_tile, "农历", 6, 0, 80, 24, 0x9fb2c9, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);
    s_cs.lunar_label = cs_label(lunar_tile, "--", 6, 28, 80, 24,
                                0xffffff, CS_FONT_CAPTION, LV_TEXT_ALIGN_LEFT);

    lv_obj_t *bar = cs_glass(parent, 12, 178, 296, 48, 10, LV_OPA_10, LV_OPA_20);
    ESP_RETURN_ON_FALSE(bar, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style9 bar");
    s_cs.net_label = cs_label(bar, "IP --", 0, 8, 296, 32,
                              0xd6e0ed, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    return ESP_OK;
}

/* ---------- style 10: dark top + amber split band ---------- */

static esp_err_t cs_create_style10(lv_obj_t *parent)
{
    lv_obj_t *top = cs_gradient(parent, 0, 0, 320, 144, 0x20242d, 0x0d1015, LV_GRAD_DIR_VER);
    ESP_RETURN_ON_FALSE(top, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style10 top");
    lv_obj_t *bottom = cs_gradient(parent, 0, 144, 320, 96, 0xfbbf24, 0xf97316, LV_GRAD_DIR_HOR);
    ESP_RETURN_ON_FALSE(bottom, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "style10 bottom");
    cs_box(parent, 0, 0, 6, 144, 0xfbbf24, LV_OPA_COVER, 0);

    s_cs.date_label = cs_label(parent, "---- · --.-- · ---", 22, 10, 282, 30,
                               0xd3d8e2, CS_FONT_SMALL, LV_TEXT_ALIGN_LEFT);
    s_cs.time_label = cs_label(parent, "--:--", 22, 36, 214, 82,
                               0xffffff, CS_FONT_BIG, LV_TEXT_ALIGN_LEFT);
    s_cs.sec_label = cs_label(parent, "--", 246, 68, 52, 52,
                              0xfbbf24, CS_FONT_MEDIUM, LV_TEXT_ALIGN_RIGHT);

    s_cs.temp_label = cs_label(parent, "--°C", 12, 158, 76, 30,
                               0x2a1607, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.humi_label = cs_label(parent, "--%", 102, 158, 64, 30,
                               0x2a1607, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    s_cs.lunar_label = cs_label(parent, "农历 --", 180, 158, 128, 30,
                                0x2a1607, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    cs_box(parent, 16, 194, 288, 1, 0x7c2d12, LV_OPA_30, 0);
    s_cs.net_label = cs_label(parent, "IP --", 16, 200, 288, 30,
                              0x2a1607, CS_FONT_SMALL, LV_TEXT_ALIGN_CENTER);
    return ESP_OK;
}

/* ---------- create/delete/cycle ---------- */

esp_err_t system_ui_clock_style_create_locked(lv_obj_t *parent, int style)
{
    memset(&s_cs, 0, sizeof(s_cs));
    s_cs.style = style;

    if (style == SYSTEM_UI_HOME_STYLE_1) {
        esp_err_t flip_err = system_ui_flip_create_theme_locked(parent, 1, 0);
        if (flip_err == ESP_OK) {
            ESP_LOGI(SYSTEM_UI_TAG, "clock style 1 active");
        }
        return flip_err;
    }

    esp_err_t err = ESP_ERR_INVALID_ARG;
    switch (style) {
    case SYSTEM_UI_HOME_STYLE_2:
        err = cs_create_style2(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_3:
        err = cs_create_style3(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_4:
        err = cs_create_style4(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_5:
        err = cs_create_style5(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_6:
        err = cs_create_style6(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_7:
        err = cs_create_style7(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_8:
        err = cs_create_style8(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_9:
        err = cs_create_style9(parent);
        break;
    case SYSTEM_UI_HOME_STYLE_10:
        err = cs_create_style10(parent);
        break;
    default:
        break;
    }
    ESP_RETURN_ON_ERROR(err, SYSTEM_UI_TAG, "clock style create failed");

    cs_update_labels_locked();
    system_ui_clock_style_network_update_locked();
    s_cs.timer = lv_timer_create(cs_timer_cb, CS_TICK_MS, NULL);
    ESP_RETURN_ON_FALSE(s_cs.timer, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "clock style timer");
    ESP_LOGI(SYSTEM_UI_TAG, "clock style %d active", style - SYSTEM_UI_HOME_STYLE_1 + 1);
    return ESP_OK;
}

void system_ui_clock_style_delete_locked(void)
{
    if (s_cs.timer) {
        lv_timer_delete(s_cs.timer);
        s_cs.timer = NULL;
    }
    if (s_cs.canvas_buf) {
        heap_caps_free(s_cs.canvas_buf);
        s_cs.canvas_buf = NULL;
    }
    memset(&s_cs, 0, sizeof(s_cs));
}

static esp_err_t cs_write_style_file(int style_index)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[16] = {0};
    FILE *fp;

    ESP_RETURN_ON_ERROR(cs_data_path(CS_STYLE_FILE_REL, path, sizeof(path)),
                        SYSTEM_UI_TAG, "style path failed");
    fp = fopen(path, "wb");
    ESP_RETURN_ON_FALSE(fp, ESP_FAIL, SYSTEM_UI_TAG, "style file open failed");
    int len = snprintf(buf, sizeof(buf), "style%d", style_index);
    fwrite(buf, 1, (size_t)len, fp);
    fclose(fp);
    return ESP_OK;
}

esp_err_t system_ui_clock_style_cycle(int delta)
{
    int style = system_ui_flip_style_from_disk();
    int index = 0;
    if (style >= SYSTEM_UI_HOME_STYLE_1 &&
            style < SYSTEM_UI_HOME_STYLE_1 + SYSTEM_UI_HOME_STYLE_NEW_COUNT) {
        index = style - SYSTEM_UI_HOME_STYLE_1;
    }
    index = (index + delta) % SYSTEM_UI_HOME_STYLE_NEW_COUNT;
    if (index < 0) {
        index += SYSTEM_UI_HOME_STYLE_NEW_COUNT;
    }
    ESP_RETURN_ON_ERROR(cs_write_style_file(index + 1), SYSTEM_UI_TAG, "write style failed");
    ESP_LOGI(SYSTEM_UI_TAG, "clock style next: style%d", index + 1);
    return system_ui_reload_home();
}
