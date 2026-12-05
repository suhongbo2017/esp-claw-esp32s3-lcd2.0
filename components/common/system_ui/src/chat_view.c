/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_check.h"

/* Conversation view.
 *
 * A white-background message list rendered on lv_layer_top above the home
 * screen. Only final answers are shown; reasoning / stage events are ignored
 * by the caller.
 *
 *  - user messages  : light grey bubble, right aligned, role "你"
 *  - agent answers  : white bubble with black outline, left aligned, role "ESP-Claw"
 *  - each bubble carries a HH:MM timestamp in its role line
 *  - the list scrolls to the newest message and auto-hides after idle
 *  - the hardware button scrolls one page; pressing at the bottom closes the view
 */

#define CHAT_COLOR_BG 0xffffff
#define CHAT_COLOR_INK 0x101014
#define CHAT_COLOR_MUTED 0x74747c
#define CHAT_COLOR_LINE 0xd8d8dc
/* WeChat-style green bubbles: own messages solid green, answers pale green. */
#define CHAT_COLOR_USER_BG 0x95ec69
#define CHAT_COLOR_USER_EDGE 0x95ec69
#define CHAT_COLOR_AGENT_BG 0xf2fbf0
#define CHAT_COLOR_AGENT_EDGE 0x9bda9b
#define CHAT_COLOR_PENDING 0x2f6fd0

#define CHAT_HEADER_H 28
#define CHAT_FOOTER_H 20
#define CHAT_PAD_X 10
#define CHAT_BUBBLE_MAX_PCT 88   /* % of usable width */
#define CHAT_MAX_BUBBLES 6
#define CHAT_HIDE_AFTER_MS (30 * 1000)
#define CHAT_PAGE_STEP_MIN 40

typedef struct {
    lv_obj_t *row;
} chat_bubble_t;

typedef struct {
    lv_obj_t *root;
    lv_obj_t *title;
    lv_obj_t *list;
    lv_obj_t *footer;
    lv_timer_t *hide_timer;
    chat_bubble_t bubbles[CHAT_MAX_BUBBLES];
    int bubble_count;
    bool visible;
} system_ui_chat_state_t;

static system_ui_chat_state_t s_chat;

static void chat_clock_text(char *out, size_t out_size)
{
    time_t now = time(NULL);
    struct tm tm_now = {0};
    if (now > 0 && localtime_r(&now, &tm_now)) {
        snprintf(out, out_size, "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
    } else {
        snprintf(out, out_size, "--:--");
    }
}

static void chat_hide_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    if (s_chat.root) {
        lv_obj_add_flag(s_chat.root, LV_OBJ_FLAG_HIDDEN);
    }
    s_chat.visible = false;
}

static void chat_restart_hide_timer_locked(void)
{
    if (!s_chat.hide_timer) {
        return;
    }
    lv_timer_set_period(s_chat.hide_timer, CHAT_HIDE_AFTER_MS);
    lv_timer_reset(s_chat.hide_timer);
    lv_timer_resume(s_chat.hide_timer);
}

static void chat_scroll_to_bottom_locked(void)
{
    if (!s_chat.list || s_chat.bubble_count == 0) {
        return;
    }
    lv_obj_t *last = s_chat.bubbles[s_chat.bubble_count - 1].row;
    if (last) {
        lv_obj_scroll_to_view(last, LV_ANIM_OFF);
    }
}

static void chat_drop_oldest_locked(void)
{
    if (s_chat.bubble_count < CHAT_MAX_BUBBLES) {
        return;
    }
    lv_obj_t *oldest = s_chat.bubbles[0].row;
    if (oldest) {
        lv_obj_delete(oldest);
    }
    for (int i = 1; i < s_chat.bubble_count; i++) {
        s_chat.bubbles[i - 1] = s_chat.bubbles[i];
    }
    s_chat.bubble_count--;
}

static esp_err_t chat_ensure_created_locked(void)
{
    if (s_chat.root) {
        return ESP_OK;
    }

    lv_obj_t *root = lv_obj_create(lv_layer_top());
    ESP_RETURN_ON_FALSE(root, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "chat root failed");
    lv_obj_set_size(root, (int32_t)s_ui.width, (int32_t)s_ui.height);
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_style_bg_color(root, system_ui_color(CHAT_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
    system_ui_apply_font(root);
    s_chat.root = root;

    /* header */
    lv_obj_t *header = lv_obj_create(root);
    ESP_RETURN_ON_FALSE(header, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "chat header failed");
    lv_obj_set_size(header, (int32_t)s_ui.width, CHAT_HEADER_H);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_bg_color(header, system_ui_color(CHAT_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(header, 1, 0);
    lv_obj_set_style_border_color(header, system_ui_color(CHAT_COLOR_LINE), 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    s_chat.title = lv_label_create(header);
    ESP_RETURN_ON_FALSE(s_chat.title, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "chat title failed");
    lv_label_set_text(s_chat.title, "ESP-Claw");
    lv_obj_set_style_text_color(s_chat.title, system_ui_color(CHAT_COLOR_INK), 0);
    system_ui_apply_font(s_chat.title);
    lv_obj_align(s_chat.title, LV_ALIGN_LEFT_MID, CHAT_PAD_X, 0);

    /* message list viewport */
    s_chat.list = lv_obj_create(root);
    ESP_RETURN_ON_FALSE(s_chat.list, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "chat list failed");
    lv_obj_set_size(s_chat.list, (int32_t)s_ui.width - CHAT_PAD_X * 2,
                    (int32_t)s_ui.height - CHAT_HEADER_H - CHAT_FOOTER_H);
    lv_obj_set_pos(s_chat.list, CHAT_PAD_X, CHAT_HEADER_H);
    lv_obj_set_style_bg_color(s_chat.list, system_ui_color(CHAT_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_chat.list, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_chat.list, 0, 0);
    lv_obj_set_style_radius(s_chat.list, 0, 0);
    lv_obj_set_style_pad_all(s_chat.list, 0, 0);
    lv_obj_set_style_pad_row(s_chat.list, 6, 0);
    lv_obj_set_flex_flow(s_chat.list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_chat.list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollbar_mode(s_chat.list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(s_chat.list, LV_OBJ_FLAG_SCROLLABLE);

    /* footer status */
    s_chat.footer = lv_label_create(root);
    ESP_RETURN_ON_FALSE(s_chat.footer, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "chat footer failed");
    lv_label_set_text(s_chat.footer, "");
    lv_obj_set_style_text_color(s_chat.footer, system_ui_color(CHAT_COLOR_MUTED), 0);
    system_ui_apply_small_font(s_chat.footer);
    lv_obj_align(s_chat.footer, LV_ALIGN_BOTTOM_LEFT, CHAT_PAD_X, -3);

    s_chat.hide_timer = lv_timer_create(chat_hide_timer_cb, CHAT_HIDE_AFTER_MS, NULL);
    ESP_RETURN_ON_FALSE(s_chat.hide_timer, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "chat timer failed");
    lv_timer_pause(s_chat.hide_timer);
    return ESP_OK;
}

void system_ui_chat_delete_locked(void)
{
    if (s_chat.hide_timer) {
        lv_timer_delete(s_chat.hide_timer);
        s_chat.hide_timer = NULL;
    }
    s_chat.root = NULL;
    s_chat.title = NULL;
    s_chat.list = NULL;
    s_chat.footer = NULL;
    s_chat.bubble_count = 0;
    s_chat.visible = false;
}

/* Append one message bubble. role is "你" or "ESP-Claw". */
static void chat_add_bubble_locked(const char *role, const char *text, bool from_user)
{
    if (chat_ensure_created_locked() != ESP_OK || !text || !text[0]) {
        return;
    }
    chat_drop_oldest_locked();

    char stamp[8] = {0};
    chat_clock_text(stamp, sizeof(stamp));

    int32_t usable = (int32_t)s_ui.width - CHAT_PAD_X * 2;
    int32_t max_w = usable * CHAT_BUBBLE_MAX_PCT / 100;

    lv_obj_t *row = lv_obj_create(s_chat.list);
    if (!row) {
        return;
    }
    lv_obj_set_width(row, usable);
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                          from_user ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    /* role + timestamp line */
    char role_line[32];
    snprintf(role_line, sizeof(role_line), "%s  %s", role, stamp);
    lv_obj_t *role_label = lv_label_create(row);
    if (!role_label) {
        lv_obj_delete(row);
        return;
    }
    lv_label_set_text(role_label, role_line);
    lv_obj_set_style_text_color(role_label, system_ui_color(CHAT_COLOR_MUTED), 0);
    system_ui_apply_small_font(role_label);

    /* bubble */
    lv_obj_t *bubble = lv_obj_create(row);
    if (!bubble) {
        lv_obj_delete(row);
        return;
    }
    lv_obj_set_width(bubble, max_w);
    lv_obj_set_height(bubble, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(bubble,
                              system_ui_color(from_user ? CHAT_COLOR_USER_BG : CHAT_COLOR_AGENT_BG), 0);
    lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bubble, 8, 0);
    lv_obj_set_style_pad_all(bubble, 7, 0);
    lv_obj_set_style_border_width(bubble, 1, 0);
    lv_obj_set_style_border_color(bubble,
                                  system_ui_color(from_user ? CHAT_COLOR_USER_EDGE
                                                            : CHAT_COLOR_AGENT_EDGE), 0);
    lv_obj_clear_flag(bubble, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *body = lv_label_create(bubble);
    if (!body) {
        lv_obj_delete(row);
        return;
    }
    lv_obj_set_width(body, max_w - 14);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_label_set_text(body, text);
    lv_obj_set_style_text_color(body, system_ui_color(CHAT_COLOR_INK), 0);
    system_ui_apply_font(body);
    lv_obj_set_pos(body, 0, 0);

    s_chat.bubbles[s_chat.bubble_count].row = row;
    s_chat.bubble_count++;

    lv_obj_clear_flag(s_chat.root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_chat.root);
    s_chat.visible = true;

    lv_obj_update_layout(row);
    chat_scroll_to_bottom_locked();
    chat_restart_hide_timer_locked();
}

void system_ui_chat_add_user_locked(const char *text)
{
    chat_add_bubble_locked("你", text, true);
    if (s_chat.footer) {
        lv_label_set_text(s_chat.footer, "思考中…");
        lv_obj_set_style_text_color(s_chat.footer, system_ui_color(CHAT_COLOR_PENDING), 0);
    }
    ESP_LOGI(SYSTEM_UI_TAG, "chat: user message queued");
}

void system_ui_chat_add_reply_locked(const char *text)
{
    chat_add_bubble_locked("ESP-Claw", text, false);
    if (s_chat.footer) {
        lv_label_set_text(s_chat.footer, "");
    }
    ESP_LOGI(SYSTEM_UI_TAG, "chat: reply %d bytes", (int)strlen(text));
}

/* Button: scroll one page; at the bottom close the view. */
bool system_ui_chat_page_down_locked(void)
{
    if (!s_chat.visible || !s_chat.list) {
        return false;
    }
    int32_t view_h = lv_obj_get_height(s_chat.list);
    int32_t content_h = lv_obj_get_self_height(s_chat.list);
    int32_t y = lv_obj_get_scroll_y(s_chat.list);
    int32_t step = view_h - CHAT_PAGE_STEP_MIN;
    if (step < CHAT_PAGE_STEP_MIN) {
        step = CHAT_PAGE_STEP_MIN;
    }
    if (y + view_h >= content_h - 4) {
        lv_obj_add_flag(s_chat.root, LV_OBJ_FLAG_HIDDEN);
        if (s_chat.hide_timer) {
            lv_timer_pause(s_chat.hide_timer);
        }
        s_chat.visible = false;
        ESP_LOGI(SYSTEM_UI_TAG, "chat: closed by button");
        return true;
    }
    int32_t target = y + step;
    if (target > content_h - view_h) {
        target = content_h - view_h;
    }
    lv_obj_scroll_to_y(s_chat.list, target, LV_ANIM_ON);
    chat_restart_hide_timer_locked();
    return true;
}

bool system_ui_chat_page_up_locked(void)
{
    if (!s_chat.visible || !s_chat.list) {
        return false;
    }
    int32_t view_h = lv_obj_get_height(s_chat.list);
    int32_t y = lv_obj_get_scroll_y(s_chat.list);
    if (y <= 0) {
        return false;
    }
    int32_t step = view_h - CHAT_PAGE_STEP_MIN;
    if (step < CHAT_PAGE_STEP_MIN) {
        step = CHAT_PAGE_STEP_MIN;
    }
    int32_t target = y - step;
    if (target < 0) {
        target = 0;
    }
    lv_obj_scroll_to_y(s_chat.list, target, LV_ANIM_ON);
    chat_restart_hide_timer_locked();
    return true;
}

bool system_ui_chat_is_visible(void)
{
    return s_chat.visible;
}

void system_ui_chat_hide_locked(void)
{
    if (s_chat.root) {
        lv_obj_add_flag(s_chat.root, LV_OBJ_FLAG_HIDDEN);
    }
    if (s_chat.hide_timer) {
        lv_timer_pause(s_chat.hide_timer);
    }
    s_chat.visible = false;
}
