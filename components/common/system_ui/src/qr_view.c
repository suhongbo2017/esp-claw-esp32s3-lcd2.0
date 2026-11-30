/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdio.h>
#include <string.h>

#include "esp_check.h"

/* LAN management page QR code.
 *
 * Shown on lv_layer_top as a full-screen page (320x240 is too small to embed a
 * scannable code in the clock layout). Content is "http://<ip>/" so a phone on
 * the same network can open the built-in management UI.
 *
 * Reached by long-pressing the hardware button, or automatically once when the
 * device boots in provisioning AP mode. Auto-hides after 30 s.
 */

#define QR_HIDE_AFTER_MS (30 * 1000)
#define QR_SIZE 120              /* vertical layout: title / QR / IP / hint */
#define QR_TITLE_Y 4
#define QR_IMAGE_Y 32
#define QR_IP_Y 156
#define QR_HINT_Y 186
#define QR_COLOR_BG 0xffffff
#define QR_COLOR_INK 0x101014
#define QR_COLOR_MUTED 0x6c6c74
#define QR_COLOR_ACCENT 0x1f7a3f
#define QR_AP_FALLBACK_IP "192.168.4.1"

typedef struct {
    lv_obj_t *root;
    lv_obj_t *qr;
    lv_obj_t *ip_label;
    lv_obj_t *hint_label;
    lv_obj_t *footer;
    lv_timer_t *hide_timer;
    bool visible;
} system_ui_qr_state_t;

static system_ui_qr_state_t s_qr;

static void qr_hide_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (s_qr.root) {
        lv_obj_add_flag(s_qr.root, LV_OBJ_FLAG_HIDDEN);
    }
    s_qr.visible = false;
    ESP_LOGI(SYSTEM_UI_TAG, "qr view: hidden (idle)");
}

static esp_err_t qr_ensure_created_locked(void)
{
    if (s_qr.root) {
        return ESP_OK;
    }

    lv_obj_t *root = lv_obj_create(lv_layer_top());
    ESP_RETURN_ON_FALSE(root, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "qr root failed");
    lv_obj_set_size(root, (int32_t)s_ui.width, (int32_t)s_ui.height);
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_style_bg_color(root, system_ui_color(QR_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
    system_ui_apply_font(root);
    s_qr.root = root;

    /* title line */
    s_qr.hint_label = lv_label_create(root);
    ESP_RETURN_ON_FALSE(s_qr.hint_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "qr title failed");
    lv_label_set_text(s_qr.hint_label, "扫码打开管理页");
    lv_obj_set_style_text_color(s_qr.hint_label, system_ui_color(QR_COLOR_ACCENT), 0);
    lv_obj_set_width(s_qr.hint_label, (int32_t)s_ui.width);
    lv_obj_set_style_text_align(s_qr.hint_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_qr.hint_label, LV_LABEL_LONG_CLIP);
    system_ui_apply_small_font(s_qr.hint_label);
    lv_obj_set_pos(s_qr.hint_label, 0, QR_TITLE_Y);

    s_qr.qr = lv_qrcode_create(root);
    ESP_RETURN_ON_FALSE(s_qr.qr, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "qr widget failed");
    lv_qrcode_set_size(s_qr.qr, QR_SIZE);
    lv_qrcode_set_dark_color(s_qr.qr, system_ui_color(QR_COLOR_INK));
    lv_qrcode_set_light_color(s_qr.qr, system_ui_color(QR_COLOR_BG));
    lv_qrcode_set_quiet_zone(s_qr.qr, true);
    lv_obj_set_pos(s_qr.qr, ((int32_t)s_ui.width - QR_SIZE) / 2, QR_IMAGE_Y);

    s_qr.ip_label = lv_label_create(root);
    ESP_RETURN_ON_FALSE(s_qr.ip_label, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "qr ip label failed");
    lv_label_set_text(s_qr.ip_label, "192.168.4.1");
    lv_obj_set_style_text_color(s_qr.ip_label, system_ui_color(QR_COLOR_INK), 0);
    lv_obj_set_width(s_qr.ip_label, (int32_t)s_ui.width);
    lv_obj_set_style_text_align(s_qr.ip_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_qr.ip_label, LV_LABEL_LONG_CLIP);
    system_ui_apply_font(s_qr.ip_label);
    lv_obj_set_pos(s_qr.ip_label, 0, QR_IP_Y);

    s_qr.footer = lv_label_create(root);
    ESP_RETURN_ON_FALSE(s_qr.footer, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "qr footer failed");
    lv_label_set_text(s_qr.footer, "");
    lv_obj_set_style_text_color(s_qr.footer, system_ui_color(QR_COLOR_MUTED), 0);
    lv_obj_set_width(s_qr.footer, (int32_t)s_ui.width);
    lv_obj_set_style_text_align(s_qr.footer, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_qr.footer, LV_LABEL_LONG_WRAP);
    system_ui_apply_small_font(s_qr.footer);
    lv_obj_set_pos(s_qr.footer, 0, QR_HINT_Y);

    s_qr.hide_timer = lv_timer_create(qr_hide_timer_cb, QR_HIDE_AFTER_MS, NULL);
    ESP_RETURN_ON_FALSE(s_qr.hide_timer, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "qr timer failed");
    lv_timer_pause(s_qr.hide_timer);
    return ESP_OK;
}

void system_ui_qr_delete_locked(void)
{
    if (s_qr.hide_timer) {
        lv_timer_delete(s_qr.hide_timer);
        s_qr.hide_timer = NULL;
    }
    s_qr.root = NULL;
    s_qr.qr = NULL;
    s_qr.ip_label = NULL;
    s_qr.hint_label = NULL;
    s_qr.footer = NULL;
    s_qr.visible = false;
}

esp_err_t system_ui_qr_show_locked(void)
{
    ESP_RETURN_ON_ERROR(qr_ensure_created_locked(), SYSTEM_UI_TAG, "qr create failed");

    const char *ip = s_ui.sta_ip[0] ? s_ui.sta_ip : QR_AP_FALLBACK_IP;
    char url[48];
    snprintf(url, sizeof(url), "http://%s/", ip);

    if (lv_qrcode_update(s_qr.qr, url, (uint32_t)strlen(url)) != LV_RESULT_OK) {
        ESP_LOGW(SYSTEM_UI_TAG, "qr encode failed: %s", url);
        return ESP_FAIL;
    }
    lv_label_set_text(s_qr.ip_label, ip);
    lv_label_set_text(s_qr.footer,
                      s_ui.sta_ip[0] ? "同一 Wi-Fi 下访问" : "先连热点再扫码");

    lv_obj_clear_flag(s_qr.root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_qr.root);
    if (s_qr.hide_timer) {
        lv_timer_reset(s_qr.hide_timer);
        lv_timer_resume(s_qr.hide_timer);
    }
    s_qr.visible = true;
    ESP_LOGI(SYSTEM_UI_TAG, "qr view: %s", url);
    return ESP_OK;
}

void system_ui_qr_hide_locked(void)
{
    if (s_qr.root) {
        lv_obj_add_flag(s_qr.root, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_qr.hide_timer) {
        lv_timer_pause(s_qr.hide_timer);
    }
    s_qr.visible = false;
}

bool system_ui_qr_is_visible(void)
{
    return s_qr.visible;
}
