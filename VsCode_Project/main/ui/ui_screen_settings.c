#include "ui_screen_settings.h"
#include "ui_theme.h"

/* =========================================================================
 * 设置页实现 (见 ui_screen_settings.h)
 * 布局 (320x240):
 *   状态栏(时间+同步) -> 双列卡片(左: 亮度/自动亮度/24小时制,
 *                             右: 静音模式/天气刷新/WiFi连接)
 *   -> 关于行 -> 底部旋转提示
 * 注意: 所有普通 lv_obj 一律显式设置尺寸 (LVGL 默认 130x130, 防失控)
 * ========================================================================= */

/* ------------------------- 布局常量 ------------------------- */
#define SET_ROW_H   34      /* 设置行高 */
#define SET_CARD_H  136     /* 卡片高: 3行*34 + 2*行距7 + 2*内边距8 */
#define SET_CARD_W  148     /* 卡片宽 */

/* ------------------------- 小工具 ------------------------- */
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

/* 小圆点 (同步状态/WiFi 状态) */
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

/* ------------------------- 状态栏: 时间 + 同步 (与其他页同款) ------------------------- */
static void build_status(lv_obj_t *parent)
{
    lv_obj_t *status = make_container(parent);
    lv_obj_set_size(status, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_label(status, "21:47", UI_FONT_NUM, UI_COL_TEXT);

    lv_obj_t *sync = make_container(status);
    lv_obj_set_size(sync, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sync, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sync, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sync, 4, 0);

    make_dot(sync, UI_COL_GOOD);
    make_label(sync, "已同步", UI_FONT_CJK, UI_COL_DIM);
}

/* ------------------------- 开关控件 (占位, 不接功能) ------------------------- */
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

/* 开关行: 标题(左) + 开关(右) */
static void switch_row(lv_obj_t *parent, const char *title, bool checked)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, title, UI_FONT_CJK, UI_COL_TEXT);
    make_switch(row, checked);
}

/* 亮度行: 标题 + 滑条 + 百分比 */
static void brightness_row(lv_obj_t *parent, uint8_t value)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, "亮度", UI_FONT_CJK, UI_COL_TEXT);

    lv_obj_t *sl = lv_slider_create(row);
    lv_obj_set_size(sl, 68, 14);
    lv_slider_set_range(sl, 0, 100);
    lv_slider_set_value(sl, value, LV_ANIM_OFF);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, lv_color_hex(0x3A3F45), LV_PART_MAIN);
    lv_obj_set_style_radius(sl, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, UI_COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, UI_COL_TEXT, LV_PART_KNOB);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_KNOB);

    char buf[8];
    lv_snprintf(buf, sizeof(buf), "%d%%", value);
    make_label(row, buf, UI_FONT_NUM, UI_COL_SUB);
}

/* WiFi 行: "WiFi" + 绿点 + "已连接" */
static void wifi_row(lv_obj_t *parent)
{
    lv_obj_t *row = make_setting_row(parent);
    make_label(row, "WiFi", UI_FONT_CJK, UI_COL_TEXT);

    lv_obj_t *right = make_container(row);
    lv_obj_set_size(right, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right, 4, 0);

    make_dot(right, UI_COL_GOOD);
    make_label(right, "已连接", UI_FONT_CJK, UI_COL_SUB);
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

    build_status(scr);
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

    brightness_row(left, 78);
    switch_row(left, "自动亮度", true);
    switch_row(left, "24小时制", false);

    /* 右卡: 声音/网络 */
    lv_obj_t *right = make_card(cards_row);
    lv_obj_set_size(right, SET_CARD_W, SET_CARD_H);
    lv_obj_set_style_pad_all(right, 8, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(right, 7, 0);

    switch_row(right, "静音模式", false);
    switch_row(right, "天气刷新", true);
    wifi_row(right);

    make_vspacer(scr, 10);   /* 版本/IP 与卡片拉开间距(下移) */
    /* ---------- 关于行 ---------- */
    make_label(scr, "版本 v0.1  ·  IP 192.168.4.1 (占位)", UI_FONT_CJK, UI_COL_DIM);
    make_vspacer(scr, 6);

    /* ---------- 底部旋转提示 ---------- */
    lv_obj_t *hint = make_container(scr);
    lv_obj_set_size(hint, LV_PCT(100), 18);
    lv_obj_set_flex_flow(hint, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hint, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(hint, "左 / 右旋转退出设置", UI_FONT_CJK, UI_COL_SUB);

    return scr;
}


