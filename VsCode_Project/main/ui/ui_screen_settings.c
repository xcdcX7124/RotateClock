#include "ui_screen_settings.h"
#include "ui_theme.h"
#include "ui_status_bar.h"

#include <stdint.h>
#include <string.h>
#include <stdio.h>

/* =========================================================================
 * 设置页实现 (见 ui_screen_settings.h)
 * 布局 (320x240):
 *   状态栏(共享组件: 时间+同步) -> 双列卡片(左: 亮度/自动亮度/24小时制,
 *                             右: 静音模式/天气刷新/WiFi连接)
 *   -> 关于行(版本 + IP) -> 底部旋转提示
 * 注意: 所有普通 lv_obj 一律显式设置尺寸 (LVGL 默认 130x130, 防失控)
 *
 * 数据接入:
 *   - 显示值由 ui_data 层在 LVGL 任务中调用 ui_screen_settings_update() 下发
 *   - 用户操作经 ui_data_post_action() 沿既有操作通道回传中间层
 *   - 页面本地不保存权威状态, 控件最终显示以中间层投递的快照为准
 * ========================================================================= */

/* ------------------------- 布局常量 ------------------------- */
#define SET_ROW_H   34      /* 设置行高 */
#define SET_CARD_H  136     /* 卡片高: 3行*34 + 2*行距7 + 2*内边距8 */
#define SET_CARD_W  148     /* 卡片宽 */

/* ------------------------- 控件句柄 (供 update 定向刷新) ------------------------- */
static lv_obj_t *s_bright_sl   = NULL;   /* 亮度滑条         */
static lv_obj_t *s_bright_val  = NULL;   /* 亮度百分比文字   */
static lv_obj_t *s_sw_auto     = NULL;   /* 自动亮度开关     */
static lv_obj_t *s_sw_hour24   = NULL;   /* 24 小时制开关    */
static lv_obj_t *s_sw_mute     = NULL;   /* 静音模式开关     */
static lv_obj_t *s_weather_val = NULL;   /* 天气刷新周期文字 */
static lv_obj_t *s_wifi_dot    = NULL;   /* WiFi 状态圆点    */
static lv_obj_t *s_wifi_txt    = NULL;   /* WiFi 状态文字    */
static lv_obj_t *s_about_lbl   = NULL;   /* 关于行(版本/IP)  */
static bool      s_guard       = false;  /* 程序化改控件时屏蔽回调 */

/* ------------------------- 小工具 ------------------------- */
/* 文本差异更新: 内容相同则跳过 (lv_label_set_text 会触发控件失效重绘) */
static void label_set_if_diff(lv_obj_t *lbl, const char *text)
{
    if (lbl == NULL || text == NULL) return;
    const char *cur = lv_label_get_text(lbl);
    if (cur == NULL || strcmp(cur, text) != 0) {
        lv_label_set_text(lbl, text);
    }
}

static lv_obj_t *make_container(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    return o;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    return lbl;
}

static lv_obj_t *make_card(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_add_style(card, ui_theme_style_card(), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

/* 小圆点 (WiFi 状态) */
static lv_obj_t *make_dot(lv_obj_t *parent, lv_color_t color)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, 7, 7);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, color, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    return d;
}

/* 纵向占位 (flex 无 margin, 用透明 spacer 控制间距) */
static lv_obj_t *make_vspacer(lv_obj_t *parent, lv_coord_t h)
{
    lv_obj_t *sp = lv_obj_create(parent);
    lv_obj_remove_style_all(sp);
    lv_obj_clear_flag(sp, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(sp, LV_PCT(100), h);
    return sp;
}

/* ------------------------- 开关控件 ------------------------- */
static lv_obj_t *make_switch(lv_obj_t *parent, bool checked)
{
    lv_obj_t *sw = lv_switch_create(parent);
    lv_obj_set_size(sw, 44, 24);
    /* 轨道 */
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x3A3F45), LV_PART_MAIN);   /* 关闭: 中性灰 */
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(sw, UI_COL_BORDER, LV_PART_MAIN);
    lv_obj_set_style_border_width(sw, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    /* 打开时的指示器 */
    lv_obj_set_style_bg_color(sw, UI_COL_ACCENT, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(sw, LV_OPA_TRANSP, LV_PART_INDICATOR);            /* 关闭: 指示器不可见 */
    lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    /* 滑块 */
    lv_obj_set_style_bg_color(sw, UI_COL_TEXT, LV_PART_KNOB | LV_STATE_CHECKED);   /* 开启: 白滑块 */
    lv_obj_set_style_bg_color(sw, lv_color_hex(0x8A93A0), LV_PART_KNOB);            /* 关闭: 灰滑块 */
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB);
    if (checked) lv_obj_add_state(sw, LV_STATE_CHECKED);
    return sw;
}

/* 程序化同步开关状态 (guard 屏蔽回调, 避免被当成用户操作) */
static void set_switch_state(lv_obj_t *sw, bool on)
{
    if (sw == NULL) return;
    s_guard = true;
    if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
    else    lv_obj_clear_state(sw, LV_STATE_CHECKED);
    s_guard = false;
}

/* ------------------------- 通用行容器 (显式尺寸, 主轴两端分布) ------------------------- */
static lv_obj_t *make_setting_row(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row, LV_PCT(100), SET_ROW_H);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return row;
}

/* ------------------------- 用户操作 (UI -> 中间层) -------------------------
 * 与计时页同一约定: 界面只表达意图, 落地由中间层 poll action 后处理。
 * ------------------------------------------------------------------------- */

/* 把当前控件值写入 UI 状态镜像 (ui_data.h 定义的"前端页面 -> UI 状态镜像"通道),
 * 供中间层用 ui_data_get_ui_state() 回读。与计时页 mirror_timer_state() 同一做法。
 * 说明: 只反映"用户在界面上的最新选择", 不代表中间层已落库;
 *       中间层若要反过来改界面, 走 ui_data_post_settings()。 */
static void mirror_settings(void)
{
    const uint8_t brightness = (s_bright_sl != NULL)
                             ? (uint8_t)lv_slider_get_value(s_bright_sl) : 0U;
    const bool auto_bright = (s_sw_auto   != NULL) && lv_obj_has_state(s_sw_auto,   LV_STATE_CHECKED);
    const bool hour24      = (s_sw_hour24 != NULL) && lv_obj_has_state(s_sw_hour24, LV_STATE_CHECKED);
    const bool mute        = (s_sw_mute   != NULL) && lv_obj_has_state(s_sw_mute,   LV_STATE_CHECKED);
    ui_data_ui_set_settings(brightness, auto_bright, hour24, mute);
}

/* 开关切换: 回传目标状态 (0/1); user_data = 对应的 ui_action_type_t */
static void on_switch_changed(lv_event_t *e)
{
    if (s_guard) return;
    lv_obj_t *sw = lv_event_get_target(e);
    if (sw == NULL) return;
    ui_action_type_t act = (ui_action_type_t)(intptr_t)lv_event_get_user_data(e);
    if (act == UI_ACTION_NONE) return;
    const bool on = lv_obj_has_state(sw, LV_STATE_CHECKED) ? true : false;
    mirror_settings();                       /* 本地镜像即时更新, 供中间层回读 */
    ui_data_post_action(act, on ? 1 : 0, 0, 0);
}

/* 亮度: 拖动过程只更新本地百分比文字, 松手时才回传动作
 * (拖动会连续产生 VALUE_CHANGED, 逐条发送会打满 8 深的动作队列) */
static void on_bright_changed(lv_event_t *e)
{
    if (s_guard) return;
    lv_obj_t *sl = lv_event_get_target(e);
    if (sl == NULL || s_bright_val == NULL) return;
    char buf[8];
    snprintf(buf, sizeof(buf), "%d%%", (int)lv_slider_get_value(sl));
    label_set_if_diff(s_bright_val, buf);
}

static void on_bright_released(lv_event_t *e)
{
    if (s_guard) return;
    lv_obj_t *sl = lv_event_get_target(e);
    if (sl == NULL) return;
    mirror_settings();                       /* 本地镜像即时更新, 供中间层回读 */
    ui_data_post_action(UI_ACTION_SET_BRIGHTNESS, (int32_t)lv_slider_get_value(sl), 0, 0);
}

/* ------------------------- 各设置行 ------------------------- */

/* 开关行: 标题(左) + 开关(右) */
static void switch_row(lv_obj_t *parent, const char *title, ui_action_type_t act, lv_obj_t **out)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, title, UI_FONT_CJK, UI_COL_TEXT);
    lv_obj_t *sw = make_switch(row, false);
    lv_obj_add_event_cb(sw, on_switch_changed, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)act);
    if (out != NULL) *out = sw;
}

/* 亮度行: 标题 + 滑条 + 百分比 (初值为占位, 等中间层下发真实值) */
static void brightness_row(lv_obj_t *parent)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, "亮度", UI_FONT_CJK, UI_COL_TEXT);

    lv_obj_t *sl = lv_slider_create(row);
    lv_obj_set_size(sl, 68, 14);
    lv_slider_set_range(sl, 0, 100);
    lv_slider_set_value(sl, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, lv_color_hex(0x3A3F45), LV_PART_MAIN);
    lv_obj_set_style_radius(sl, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, UI_COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, UI_COL_TEXT, LV_PART_KNOB);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_KNOB);

    lv_obj_add_event_cb(sl, on_bright_changed,  LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(sl, on_bright_released, LV_EVENT_RELEASED,      NULL);

    s_bright_sl  = sl;
    s_bright_val = make_label(row, "--", UI_FONT_NUM, UI_COL_SUB);
}

/* 天气刷新行: 周期是"分钟数"而非开关, 故用文字呈现真实值 */
static void weather_row(lv_obj_t *parent)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, "天气刷新", UI_FONT_CJK, UI_COL_TEXT);
    s_weather_val = make_label(row, "--", UI_FONT_NUM, UI_COL_SUB);
}

/* WiFi 行: "WiFi" + 状态点 + 状态文字 */
static void wifi_row(lv_obj_t *parent)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, "WiFi", UI_FONT_CJK, UI_COL_TEXT);

    lv_obj_t *right = make_container(row);
    lv_obj_set_size(right, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right, 4, 0);

    s_wifi_dot = make_dot(right, UI_COL_DIM);
    s_wifi_txt = make_label(right, "--", UI_FONT_CJK, UI_COL_SUB);
}

/* ------------------------- 数据更新 (ui_data -> 界面) ------------------------- */
void ui_screen_settings_update(const ui_settings_data_t *s)
{
    if (s == NULL) return;

    /* ---- 亮度 ---- */
    if (s_bright_sl != NULL) {
        s_guard = true;
        lv_slider_set_value(s_bright_sl, s->brightness, LV_ANIM_OFF);
        s_guard = false;
    }
    if (s_bright_val != NULL) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", (int)s->brightness);
        label_set_if_diff(s_bright_val, buf);
    }

    /* ---- 三个开关 ---- */
    set_switch_state(s_sw_auto,   s->auto_bright);
    set_switch_state(s_sw_hour24, s->hour24);
    set_switch_state(s_sw_mute,   s->mute);

    /* ---- 天气刷新周期 (0 视为未设定) ---- */
    if (s_weather_val != NULL) {
        char buf[16];
        if (s->refresh_min > 0U) snprintf(buf, sizeof(buf), "%u 分钟", (unsigned)s->refresh_min);
        else                     snprintf(buf, sizeof(buf), "--");
        label_set_if_diff(s_weather_val, buf);
    }

    /* ---- WiFi: 圆点 + 文字 ---- */
    if (s_wifi_dot != NULL) {
        lv_obj_set_style_bg_color(s_wifi_dot, s->wifi_ok ? UI_COL_GOOD : UI_COL_DIM, 0);
    }
    if (s_wifi_txt != NULL) {
        label_set_if_diff(s_wifi_txt, s->wifi_ok ? "已连接" : "未连接");
        lv_obj_set_style_text_color(s_wifi_txt, s->wifi_ok ? UI_COL_SUB : UI_COL_DIM, 0);
    }

    /* ---- 关于行: 版本(固定文字) + IP(由中间层下发, 空则占位) ---- */
    if (s_about_lbl != NULL) {
        char buf[48];
        const char *ip = (s->ip[0] != '\0') ? s->ip : "--";
        snprintf(buf, sizeof(buf), "版本 v0.1  ·  IP %s", ip);
        label_set_if_diff(s_about_lbl, buf);
    }
}

/* ------------------------- 公开接口 ------------------------- */
lv_obj_t *ui_screen_settings_create(void)
{
    /* 横屏逻辑分辨率 320x240 (物理 90° 旋转由显示层处理, 与主页同方向) */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, 320, 240);
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* 整页: 垂直 flex, 左右 8px, 顶部 6px, 底部贴屏边; 元素间距用 make_vspacer 控制 */
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(scr, 8, 0);
    lv_obj_set_style_pad_right(scr, 8, 0);
    lv_obj_set_style_pad_top(scr, 6, 0);
    lv_obj_set_style_pad_bottom(scr, 0, 0);
    lv_obj_set_style_pad_row(scr, 0, 0);

    /* 状态栏: 与其他页共用同一组件 (时间/同步由 ui_data 层统一刷新) */
    ui_status_bar_create(scr, UI_SB_LEFT_TIME);
    make_vspacer(scr, 4);

    /* ---------- 双列卡片 ---------- */
    lv_obj_t *cards_row = make_container(scr);
    lv_obj_set_size(cards_row, LV_PCT(100), SET_CARD_H);
    lv_obj_set_flex_flow(cards_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cards_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(cards_row, 8, 0);

    /* 左卡: 显示相关 */
    lv_obj_t *left = make_card(cards_row);
    lv_obj_set_size(left, SET_CARD_W, SET_CARD_H);
    lv_obj_set_style_pad_all(left, 8, 0);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(left, 7, 0);

    brightness_row(left);
    switch_row(left, "自动亮度", UI_ACTION_TOGGLE_AUTO_BRIGHT, &s_sw_auto);
    switch_row(left, "24小时制", UI_ACTION_TOGGLE_HOUR24,      &s_sw_hour24);

    /* 右卡: 声音/网络 */
    lv_obj_t *right = make_card(cards_row);
    lv_obj_set_size(right, SET_CARD_W, SET_CARD_H);
    lv_obj_set_style_pad_all(right, 8, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(right, 7, 0);

    switch_row(right, "静音模式", UI_ACTION_TOGGLE_MUTE, &s_sw_mute);
    weather_row(right);
    wifi_row(right);

    make_vspacer(scr, 10);   /* 版本/IP 与卡片拉开间距(下移) */
    /* ---------- 关于行 ---------- */
    s_about_lbl = make_label(scr, "版本 v0.1  ·  IP --", UI_FONT_CJK, UI_COL_DIM);
    make_vspacer(scr, 6);

    /* ---------- 底部旋转提示 ---------- */
    lv_obj_t *hint = make_container(scr);
    lv_obj_set_size(hint, LV_PCT(100), 18);
    lv_obj_set_flex_flow(hint, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hint, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(hint, "左 / 右旋转退出设置", UI_FONT_CJK, UI_COL_SUB);

    return scr;
}