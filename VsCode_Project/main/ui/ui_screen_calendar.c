#include "ui_screen_calendar.h"
#include "ui_theme.h"
#include "ui_status_bar.h"
#include "ui_calendar_marks.h"
#include "ui_lunar.h"
#include "ui_screen_timer.h"

#include <stdio.h>
#include <string.h>

/* =========================================================================
 * 日历页 (竖屏 240x320, 0° 旋转)
 * 布局: 状态栏 -> 日期卡(年月在卡内顶部, 大字日期/星期居中, 农历卡内底部, flex 吃满高度)
 *       -> 节假日行(2 列暗蓝卡, 紧贴下方) -> 倒数行(2 列普通卡)
 * 节日标记: 今天=节日则第一格 "今日 / 中秋"; 否则 "距中秋 / 11天"
 * ========================================================================= */

#define CAL_PLACEHOLDER  "--"

/* ------------------------- 私有句柄 (接入真实时间后复用) ------------------------- */
static lv_obj_t *s_lbl_month = NULL;   /* "2026年 9月" */
static lv_obj_t *s_lbl_day   = NULL;   /* 大字日期 "14" */
static lv_obj_t *s_lbl_week  = NULL;   /* "星期一" (周末置红) */
static lv_obj_t *s_lbl_lunar = NULL;   /* "八月廿三" (卡内底部) */
static lv_obj_t *s_h1_title  = NULL;   /* 节假日卡1 标题 */
static lv_obj_t *s_h1_value  = NULL;   /* 节假日卡1 数值 */
static lv_obj_t *s_h2_title  = NULL;   /* 节假日卡2 标题 */
static lv_obj_t *s_h2_value  = NULL;   /* 节假日卡2 数值 */

/* 倒数卡 (2 格): 标题 + 数字 (单位固定为"天", 无需句柄) */
static lv_obj_t *s_c1_title = NULL;
static lv_obj_t *s_c1_num   = NULL;
static lv_obj_t *s_c2_title = NULL;
static lv_obj_t *s_c2_num   = NULL;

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

/* ------------------------- 内部工具 ------------------------- */
/* 文本差异更新 (避免无变化时触发控件失效重绘) */
static void label_set_if_diff(lv_obj_t *lbl, const char *text)
{
    if (lbl == NULL || text == NULL) return;
    const char *cur = lv_label_get_text(lbl);
    if (cur == NULL || strcmp(cur, text) != 0) {
        lv_label_set_text(lbl, text);
    }
}

/* ------------------------- 节假日卡 (暗蓝底 + 亮蓝字, 两行) ------------------------- */
static lv_obj_t *holiday_card(lv_obj_t *parent, const char *title, const char *value,
                              lv_obj_t **title_out, lv_obj_t **value_out)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_style_bg_color(card, UI_COL_HOL_BG, 0);
    lv_obj_set_style_border_color(card, UI_COL_HOL_BDR, 0);
    lv_obj_set_style_pad_top(card, 4, 0);
    lv_obj_set_style_pad_bottom(card, 4, 0);
    lv_obj_set_style_pad_left(card, 6, 0);
    lv_obj_set_style_pad_right(card, 6, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);

    *title_out = make_label(card, title, UI_FONT_CJK, UI_COL_HOL_TXT);
    *value_out = make_label(card, value, UI_FONT_CJK, UI_COL_HOL_TXT);
    return card;
}

/* ------------------------- 倒数小卡 (标题 + 数字 + 单位, 句柄回传) ------------------------- */
static lv_obj_t *mini_card(lv_obj_t *parent, const char *title, const char *num, const char *unit,
                           lv_obj_t **title_out, lv_obj_t **num_out)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_style_pad_top(card, 5, 0);
    lv_obj_set_style_pad_bottom(card, 5, 0);
    lv_obj_set_style_pad_left(card, 6, 0);
    lv_obj_set_style_pad_right(card, 6, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);

    lv_obj_t *t = make_label(card, title, UI_FONT_CJK, UI_COL_DIM);
    if (title_out != NULL) *title_out = t;

    lv_obj_t *vr = make_container(card);
    lv_obj_set_width(vr, LV_SIZE_CONTENT);
    lv_obj_set_height(vr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(vr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(vr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(vr, 3, 0);
    lv_obj_t *n = make_label(vr, num,  UI_FONT_MID, UI_COL_TEXT);
    if (num_out != NULL) *num_out = n;
    make_label(vr, unit, UI_FONT_CJK, UI_COL_DIM);
    return card;
}

static lv_obj_t *build_calendar_pane(lv_obj_t *parent)
{
    /* 竖屏逻辑分辨率 240x320 (0° 旋转, 无软件旋转) */
    lv_obj_set_size(parent, 240, 320);
    lv_obj_set_style_bg_color(parent, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(parent, 0, 0);

    /* 整页: 垂直 flex, 左右 20px, 顶部 4px, 底部 14px, 行距 4px */
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(parent, 20, 0);
    lv_obj_set_style_pad_right(parent, 20, 0);
    lv_obj_set_style_pad_top(parent, 4, 0);
    lv_obj_set_style_pad_bottom(parent, 14, 0);
    lv_obj_set_style_pad_row(parent, 4, 0);

    /* 状态栏: 时间 + 同步 (共享组件, 由 ui_data 层统一刷新) */
    ui_status_bar_create(parent, UI_SB_LEFT_TIME);

    /* ---------- 中间主体: 月份 + 日期卡(吃满剩余高度) ---------- */
    lv_obj_t *main = make_container(parent);
    lv_obj_set_width(main, LV_PCT(100));
    lv_obj_set_flex_grow(main, 1);
    lv_obj_set_flex_flow(main, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(main, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(main, 4, 0);

    /* 日期卡: 暗蓝灰 1px 描边 (与全项目卡片一致), 圆角 14, 吃满剩余高度 */
    lv_obj_t *date_card = make_card(main);
    lv_obj_set_width(date_card, LV_PCT(100));
    lv_obj_set_flex_grow(date_card, 1);
    lv_obj_set_style_radius(date_card, 14, 0);
    lv_obj_set_style_pad_top(date_card, 8, 0);
    lv_obj_set_style_pad_bottom(date_card, 8, 0);
    lv_obj_set_style_pad_left(date_card, 10, 0);
    lv_obj_set_style_pad_right(date_card, 10, 0);
    lv_obj_set_flex_flow(date_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(date_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(date_card, 6, 0);

    /* 卡内顶部: 年 + 月 */
    s_lbl_month = make_label(date_card, CAL_PLACEHOLDER, UI_FONT_CJK_L, UI_COL_SUB);  /* 16px */

    /* 卡内主体: 大字日期, 在剩余空间内垂直居中 (去掉字距假粗, 恢复原样) */
    lv_obj_t *core = make_container(date_card);
    lv_obj_set_width(core, LV_PCT(100));
    lv_obj_set_flex_grow(core, 1);
    lv_obj_set_flex_flow(core, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(core, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    s_lbl_day = make_label(core, CAL_PLACEHOLDER, UI_FONT_GIANT, UI_COL_TEXT);

    /* 星期: 移到农历正上方, 紧贴农历 */
    s_lbl_week = make_label(date_card, CAL_PLACEHOLDER, UI_FONT_CJK_L, UI_COL_SUB);  /* 16px */

    /* 农历: 卡内底部 */
    s_lbl_lunar = make_label(date_card, CAL_PLACEHOLDER, UI_FONT_CJK_L, UI_COL_DIM);  /* 16px */

    /* ---------- 节假日行 (2 列暗蓝卡, 紧贴倒数行) ---------- */
    lv_obj_t *holi_row = make_container(parent);
    lv_obj_set_width(holi_row, LV_PCT(100));
    lv_obj_set_height(holi_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(holi_row, 5, 0);
    static lv_coord_t h_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t h_rows[] = {44, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(holi_row, h_cols, h_rows);

    /* 两格节日卡: 内容由 ui_screen_calendar_update() 按当天日期填充 */
    lv_obj_t *h1 = holiday_card(holi_row, CAL_PLACEHOLDER, CAL_PLACEHOLDER, &s_h1_title, &s_h1_value);
    lv_obj_set_grid_cell(h1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *h2 = holiday_card(holi_row, CAL_PLACEHOLDER, CAL_PLACEHOLDER, &s_h2_title, &s_h2_value);
    lv_obj_set_grid_cell(h2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

    /* ---------- 倒数行 (2 列普通卡) ---------- */
    lv_obj_t *card_row = make_container(parent);
    lv_obj_set_width(card_row, LV_PCT(100));
    lv_obj_set_height(card_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(card_row, 5, 0);
    static lv_coord_t c_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t c_rows[] = {44, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(card_row, c_cols, c_rows);

    /* 内容由 ui_screen_calendar_update() 依据倒数日数据填充 */
    lv_obj_t *c1 = mini_card(card_row, CAL_PLACEHOLDER, CAL_PLACEHOLDER, "天",
                             &s_c1_title, &s_c1_num);
    lv_obj_set_grid_cell(c1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *c2 = mini_card(card_row, CAL_PLACEHOLDER, CAL_PLACEHOLDER, "天",
                             &s_c2_title, &s_c2_num);
    lv_obj_set_grid_cell(c2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

    return parent;
}


/* ------------------------- 子页栈状态 (0=日历, 1=计时) ------------------------- */
static lv_obj_t *s_vcont     = NULL;   /* 垂直滚动栈容器 */
static uint8_t   s_sub       = 0;      /* 当前子页: 0=日历, 1=计时 */
static lv_obj_t *s_dot_cal   = NULL;   /* 左侧导轨上点 (日历) */
static lv_obj_t *s_dot_timer = NULL;   /* 左侧导轨下点 (计时) */

/* 左侧竖向两点导轨刷新 */
static void update_dots(void)
{
    if (s_dot_cal == NULL || s_dot_timer == NULL) return;
    lv_obj_set_style_bg_color(s_dot_cal,   (s_sub == 0) ? UI_COL_ACCENT : UI_COL_DIM, 0);
    lv_obj_set_style_bg_color(s_dot_timer, (s_sub == 1) ? UI_COL_ACCENT : UI_COL_DIM, 0);
    lv_obj_set_size(s_dot_cal,   (s_sub == 0) ? 9 : 6, (s_sub == 0) ? 9 : 6);
    lv_obj_set_size(s_dot_timer, (s_sub == 1) ? 9 : 6, (s_sub == 1) ? 9 : 6);
}

/* 垂直栈滚动结束 -> 记录子页并刷新导轨 */
static void on_vscroll_end(lv_event_t *e)
{
    lv_obj_t *cont = lv_event_get_target(e);
    s_sub = (lv_obj_get_scroll_y(cont) >= 160) ? 1 : 0;
    update_dots();
}

/* 导轨小圆点 (纯视觉, 不拦截触摸) */
static lv_obj_t *make_dot(lv_obj_t *parent)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, 6, 6);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE);
    return d;
}

/* ------------------------- 公开接口 ------------------------- */

lv_obj_t *ui_screen_calendar_create(void)
{
    /* 竖屏 240x320 (0° 旋转): 日历(第1层) + 计时(第2层) 垂直滚动栈 */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, 240, 320);
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* ---- 垂直栈: 上滑进计时 / 下滑回日历 ---- */
    lv_obj_t *vcont = lv_obj_create(scr);
    lv_obj_remove_style_all(vcont);
    lv_obj_set_size(vcont, 240, 320);
    lv_obj_set_pos(vcont, 0, 0);
    lv_obj_set_scroll_dir(vcont, LV_DIR_VER);
    lv_obj_set_scroll_snap_y(vcont, LV_SCROLL_SNAP_START);
    lv_obj_clear_flag(vcont, LV_OBJ_FLAG_SCROLL_MOMENTUM | LV_OBJ_FLAG_SCROLL_ELASTIC);   /* 去甩动惯性/弹性: 松手即停 */
    lv_obj_set_scrollbar_mode(vcont, LV_SCROLLBAR_MODE_OFF);
    s_vcont = vcont;
    lv_obj_add_event_cb(vcont, on_vscroll_end, LV_EVENT_SCROLL_END, NULL);

    lv_obj_t *pane_cal = lv_obj_create(vcont);
    lv_obj_remove_style_all(pane_cal);
    lv_obj_clear_flag(pane_cal, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(pane_cal, 240, 320);
    lv_obj_set_pos(pane_cal, 0, 0);
    build_calendar_pane(pane_cal);

    lv_obj_t *pane_timer = ui_screen_timer_create_pane(vcont);
    lv_obj_set_pos(pane_timer, 0, 320);

    /* ---- 左侧竖向两点导轨 (悬浮于栈之上) ---- */
    s_dot_cal   = make_dot(scr);
    s_dot_timer = make_dot(scr);
    lv_obj_set_pos(s_dot_cal,   4, 148);
    lv_obj_set_pos(s_dot_timer, 4, 172);
    update_dots();

    return scr;
}

/* 翻回本面时恢复上次子页 (0=日历, 1=计时) */
void ui_screen_calendar_restore_sub(void)
{
    if (s_vcont == NULL) return;
    lv_obj_scroll_to_y(s_vcont, (lv_coord_t)s_sub * 320, LV_ANIM_OFF);
    update_dots();
}
/* ------------------------- 数据更新 ------------------------- */
/* 用本地时间刷新: 年月 / 大字日期 / 星期 / 农历 / 节假日两卡 */
void ui_screen_calendar_update(const struct tm *t)
{
    if (t == NULL) return;

    const int year  = t->tm_year + 1900;
    const int month = t->tm_mon + 1;
    const int day   = t->tm_mday;
    int wday = t->tm_wday;
    if (wday < 0 || wday > 6) wday = 0;

    char buf[64];
    char vt[32];      /* 供节假日卡与倒数卡复用 */

    /* ---- 1) 年月: "2026年 9月" ---- */
    snprintf(buf, sizeof(buf), "%d年 %d月", year, month);
    label_set_if_diff(s_lbl_month, buf);

    /* ---- 2) 大字日期 ---- */
    snprintf(buf, sizeof(buf), "%d", day);
    label_set_if_diff(s_lbl_day, buf);

    /* ---- 3) 星期 (周末置红) ---- */
    static const char *const wd[7] = { "星期日", "星期一", "星期二", "星期三",
                                       "星期四", "星期五", "星期六" };
    label_set_if_diff(s_lbl_week, wd[wday]);
    lv_obj_set_style_text_color(s_lbl_week,
                                (wday == 0 || wday == 6) ? UI_COL_HOLIDAY : UI_COL_SUB, 0);

    /* ---- 4) 农历 (查表换算, 超出 1900~2100 时显示占位) ---- */
    lunar_date_t ld;
    if (lunar_from_solar(year, month, day, &ld) && ld.valid) {
        lunar_format(&ld, buf, sizeof(buf));
        label_set_if_diff(s_lbl_lunar, buf);
    } else {
        label_set_if_diff(s_lbl_lunar, CAL_PLACEHOLDER);
    }

    /* ---- 5) 节假日两卡: 复用 cal_marks_get (含"今日=节日"与跨年顺延) ---- */
    cal_holiday_item_t marks[2];
    uint8_t n = cal_marks_get((uint8_t)month, (uint8_t)day, marks);

    /* 第 1 格 */
    if (n >= 1) {
        if (marks[0].days_until == 0U) {
            snprintf(vt, sizeof(vt), "今日");
            label_set_if_diff(s_h1_title, vt);
            label_set_if_diff(s_h1_value, marks[0].name);
        } else {
            snprintf(vt, sizeof(vt), "距%s", marks[0].name);
            label_set_if_diff(s_h1_title, vt);
            snprintf(vt, sizeof(vt), "%d天", (int)marks[0].days_until);
            label_set_if_diff(s_h1_value, vt);
        }
    } else {
        label_set_if_diff(s_h1_title, CAL_PLACEHOLDER);
        label_set_if_diff(s_h1_value, CAL_PLACEHOLDER);
    }

    /* 第 2 格 */
    if (n >= 2) {
        if (marks[1].days_until == 0U) {
            snprintf(vt, sizeof(vt), "今日");
            label_set_if_diff(s_h2_title, vt);
            label_set_if_diff(s_h2_value, marks[1].name);
        } else {
            snprintf(vt, sizeof(vt), "距%s", marks[1].name);
            label_set_if_diff(s_h2_title, vt);
            snprintf(vt, sizeof(vt), "%d天", (int)marks[1].days_until);
            label_set_if_diff(s_h2_value, vt);
        }
    } else {
        label_set_if_diff(s_h2_title, CAL_PLACEHOLDER);
        label_set_if_diff(s_h2_value, CAL_PLACEHOLDER);
    }

    /* ---- 6) 倒数卡: 按重复模式算出距今天数 ----
     *   UI_CD_REPEAT_YEARLY  : 今年已过 -> 顺延到明年
     *   UI_CD_REPEAT_MONTHLY : 本月已过 -> 顺延到下月 (自动跨年)      */
    ui_countdown_t cd[UI_COUNTDOWN_MAX];
    ui_data_get_countdown(cd);

    lv_obj_t *ct[UI_COUNTDOWN_MAX] = { s_c1_title, s_c2_title };
    lv_obj_t *cv[UI_COUNTDOWN_MAX] = { s_c1_num,   s_c2_num   };

    const int32_t today = lunar_solar_daynum(year, month, day);

    for (uint8_t i = 0; i < UI_COUNTDOWN_MAX; i++) {
        /* 默认占位; 下面算出结果再覆盖 */
        const char *title = CAL_PLACEHOLDER;
        const char *value = CAL_PLACEHOLDER;
        char  vbuf[16];

        if (cd[i].valid && today != LUNAR_DAYNUM_INVALID) {
            int32_t tgt = LUNAR_DAYNUM_INVALID;

            if (cd[i].repeat == UI_CD_REPEAT_MONTHLY) {
                /* --- 每月重复: 本月该日 -> 已过则下月 --- */
                tgt = lunar_solar_daynum(year, month, cd[i].day);
                if (tgt == LUNAR_DAYNUM_INVALID) {
                    /* 本月没有该日 (如 31 号遇小月), 顺延到下个月再试 */
                    int ny = year, nm = month + 1;
                    if (nm > 12) { nm = 1; ny++; }
                    tgt = lunar_solar_daynum(ny, nm, cd[i].day);
                }
                if (tgt != LUNAR_DAYNUM_INVALID && tgt < today) {
                    int ny = year, nm = month + 1;
                    if (nm > 12) { nm = 1; ny++; }
                    tgt = lunar_solar_daynum(ny, nm, cd[i].day);
                }
            } else {
                /* --- 每年重复: 今年该日 -> 已过则明年 --- */
                tgt = lunar_solar_daynum(year, cd[i].month, cd[i].day);
                if (tgt != LUNAR_DAYNUM_INVALID && tgt < today) {
                    tgt = lunar_solar_daynum(year + 1, cd[i].month, cd[i].day);
                }
            }

            /* 日期在对应周期里不存在 (如平年的 2/29) -> 保持占位 */
            if (tgt != LUNAR_DAYNUM_INVALID) {
                const int32_t days = tgt - today;
                title = cd[i].label[0] ? cd[i].label : CAL_PLACEHOLDER;
                if (days == 0) {
                    value = "今天";
                } else {
                    snprintf(vbuf, sizeof(vbuf), "%d", (int)days);
                    value = vbuf;
                }
            }
        }

        label_set_if_diff(ct[i], title);
        label_set_if_diff(cv[i], value);
    }
}

