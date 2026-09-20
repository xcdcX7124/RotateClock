#include "ui_status_bar.h"
#include "ui_theme.h"

#include <string.h>
#include <stdio.h>

/* =========================================================================
 * 公共状态栏实现 (见 ui_status_bar.h)
 * 布局: [左: 城市或时间]  ......  [右: 圆点 + 同步文字]
 * 刷新策略: 差异更新 (文本与当前一致则不写 label), 避免无效重绘。
 * ========================================================================= */

typedef struct {
    lv_obj_t *root;
    lv_obj_t *lbl_left;      /* 左侧文本 (城市 或 时间) */
    lv_obj_t *dot;           /* 同步圆点               */
    lv_obj_t *lbl_sync;      /* 同步文字               */
    ui_sb_left_t left_mode;
    bool      used;
} sb_inst_t;

static sb_inst_t s_sb[UI_STATUS_BAR_MAX];
static uint8_t   s_sb_n = 0;

/* 12/24 小时制 (由 ui_data 层下发; 默认 24 小时制, 与 ui_data.c 初值一致) */
static bool      s_hour24      = true;
static struct tm s_last_time;             /* 最近一次时间, 供切换制式时重刷 */
static bool      s_has_time    = false;

/* ------------------------- 小工具 ------------------------- */
static lv_obj_t *make_container(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    return o;
}

/* 文本差异更新: 内容相同则跳过 (LVGL set_text 会触发控件失效重绘) */
static void label_set_if_diff(lv_obj_t *lbl, const char *text)
{
    if (lbl == NULL || text == NULL) return;
    const char *cur = lv_label_get_text(lbl);
    if (cur == NULL || strcmp(cur, text) != 0) {
        lv_label_set_text(lbl, text);
    }
}

/* ------------------------- 公开接口 ------------------------- */
lv_obj_t *ui_status_bar_create(lv_obj_t *parent, ui_sb_left_t left_mode)
{
    if (parent == NULL || s_sb_n >= UI_STATUS_BAR_MAX) return NULL;

    lv_obj_t *root = make_container(parent);
    lv_obj_set_width(root, LV_PCT(100));
    lv_obj_set_height(root, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* ---------- 左侧: 城市 或 时间 ---------- */
    lv_obj_t *left = make_container(root);
    lv_obj_set_width(left, LV_SIZE_CONTENT);
    lv_obj_set_height(left, LV_SIZE_CONTENT);

    lv_obj_t *lbl_left = lv_label_create(left);
    lv_label_set_text(lbl_left, "--");
    /* 城市用中文字体(次级色), 时间用等宽数字字体(主文字色) */
    if (left_mode == UI_SB_LEFT_TIME) {
        lv_obj_set_style_text_font(lbl_left, UI_FONT_NUM, 0);
        lv_obj_set_style_text_color(lbl_left, UI_COL_TEXT, 0);
    } else {
        lv_obj_set_style_text_font(lbl_left, UI_FONT_CJK, 0);
        lv_obj_set_style_text_color(lbl_left, UI_COL_SUB, 0);
    }

    /* ---------- 右侧: 圆点 + 同步文字 ---------- */
    lv_obj_t *sync = make_container(root);
    lv_obj_set_width(sync, LV_SIZE_CONTENT);
    lv_obj_set_height(sync, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sync, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sync, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sync, 4, 0);

    lv_obj_t *dot = lv_obj_create(sync);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 7, 7);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, UI_COL_DIM, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

    lv_obj_t *lbl_sync = lv_label_create(sync);
    lv_label_set_text(lbl_sync, "未同步");
    lv_obj_set_style_text_font(lbl_sync, UI_FONT_CJK, 0);
    lv_obj_set_style_text_color(lbl_sync, UI_COL_DIM, 0);

    sb_inst_t *it = &s_sb[s_sb_n];
    it->root      = root;
    it->lbl_left  = lbl_left;
    it->dot       = dot;
    it->lbl_sync  = lbl_sync;
    it->left_mode = left_mode;
    it->used      = true;
    s_sb_n++;

    return root;
}

void ui_status_bar_set_sync_visible(lv_obj_t *bar, bool visible)
{
    for (uint8_t i = 0; i < s_sb_n; i++) {
        if (s_sb[i].root != bar) continue;
        if (visible) {
            lv_obj_clear_flag(s_sb[i].dot, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(s_sb[i].lbl_sync, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_sb[i].dot, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(s_sb[i].lbl_sync, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
}

/* 按 24/12 小时制格式化时间
 *   24 小时制 -> "HH:MM:SS"          (如 21:47:08)
 *   12 小时制 -> "H:MM:SS AM" / "PM" (如 9:47:08 PM)
 * 12 小时制的换算是标准 24->12: 0 点 = 12 AM, 12 点 = 12 PM,
 * 其余 13~23 点减去 12。小时不补前导零(12 小时制惯例)。 */
static void fmt_time(char *buf, size_t n, const struct tm *t)
{
    if (s_hour24) {
        snprintf(buf, n, "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec);
    } else {
        int h12 = t->tm_hour % 12;
        if (h12 == 0) h12 = 12;                  /* 0 点 -> 12 AM */
        const char *ap = (t->tm_hour < 12) ? "AM" : "PM";
        snprintf(buf, n, "%d:%02d:%02d %s", h12, t->tm_min, t->tm_sec, ap);
    }
}

void ui_status_bar_set_time(const struct tm *t)
{
    if (t == NULL) return;
    s_last_time = *t;        /* 缓存: 切换制式时据此重刷 */
    s_has_time  = true;

    char buf[40];   /* 需容纳 "12:34:56 PM" 等最坏输出 */
    fmt_time(buf, sizeof(buf), t);
    for (uint8_t i = 0; i < s_sb_n; i++) {
        if (!s_sb[i].used || s_sb[i].left_mode != UI_SB_LEFT_TIME) continue;
        label_set_if_diff(s_sb[i].lbl_left, buf);
    }
}

void ui_status_bar_set_hour24(bool hour24)
{
    if (s_hour24 == hour24) return;
    s_hour24 = hour24;
    if (s_has_time) ui_status_bar_set_time(&s_last_time);   /* 立即按新制式重刷 */
}

void ui_status_bar_set_city(const char *city)
{
    const char *txt = (city == NULL || city[0] == '\0') ? "--" : city;
    for (uint8_t i = 0; i < s_sb_n; i++) {
        if (!s_sb[i].used || s_sb[i].left_mode != UI_SB_LEFT_CITY) continue;
        label_set_if_diff(s_sb[i].lbl_left, txt);
    }
}

void ui_status_bar_set_sync(ui_sync_t st)
{
    lv_color_t col;
    const char *txt;
    switch (st) {
        case UI_SYNC_OK:        col = UI_COL_GOOD;     txt = "已同步";   break;
        case UI_SYNC_WIFI_ONLY: col = UI_COL_WARN_TXT; txt = "等待同步"; break;
        default:                col = UI_COL_DIM;      txt = "未同步";   break;
    }

    for (uint8_t i = 0; i < s_sb_n; i++) {
        if (!s_sb[i].used) continue;
        lv_obj_set_style_bg_color(s_sb[i].dot, col, 0);
        label_set_if_diff(s_sb[i].lbl_sync, txt);
        lv_obj_set_style_text_color(s_sb[i].lbl_sync, col, 0);
    }
}
