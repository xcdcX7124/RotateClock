#include "ui_screen_calendar.h"
#include "ui_theme.h"
#include "ui_calendar_marks.h"
#include "ui_screen_timer.h"

/* =========================================================================
 * 日历页 (竖屏 240x320, 0° 旋转)
 * 布局: 状态栏 -> 日期卡(年月在卡内顶部, 大字日期/星期居中, 农历卡内底部, flex 吃满高度)
 *       -> 节假日行(2 列暗蓝卡, 紧贴下方) -> 倒数行(2 列普通卡)
 * 节日标记: 今天=节日则第一格 "今日 / 中秋"; 否则 "距中秋 / 11天"
 * ========================================================================= */

/* ------------------------- 私有句柄 (接入真实时间后复用) ------------------------- */
static lv_obj_t *s_lbl_month = NULL;   /* "2026年 9月" */
static lv_obj_t *s_lbl_day   = NULL;   /* 大字日期 "14" */
static lv_obj_t *s_lbl_week  = NULL;   /* "星期一" (周末置红) */
static lv_obj_t *s_lbl_lunar = NULL;   /* "八月廿三" (卡内底部) */
static lv_obj_t *s_h1_title  = NULL;   /* 节假日卡1 标题 */
static lv_obj_t *s_h1_value  = NULL;   /* 节假日卡1 数值 */
static lv_obj_t *s_h2_title  = NULL;   /* 节假日卡2 标题 */
static lv_obj_t *s_h2_value  = NULL;   /* 节假日卡2 数值 */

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

/* ------------------------- 状态栏: 时间 + 同步 (与其他页同款) ------------------------- */
static void build_status(lv_obj_t *parent)
{
    lv_obj_t *status = make_container(parent);
    lv_obj_set_width(status, LV_PCT(100));
    lv_obj_set_height(status, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_label(status, "21:47:08", UI_FONT_NUM, UI_COL_TEXT);

    lv_obj_t *sync = make_container(status);
    lv_obj_set_width(sync, LV_SIZE_CONTENT);
    lv_obj_set_height(sync, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sync, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sync, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(sync, 4, 0);

    lv_obj_t *dot = lv_obj_create(sync);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 7, 7);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, UI_COL_GOOD, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

    make_label(sync, "已同步", UI_FONT_CJK, UI_COL_DIM);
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

/* ------------------------- 倒数小卡 (数字 + 单位) ------------------------- */
static lv_obj_t *mini_card(lv_obj_t *parent, const char *title, const char *num, const char *unit)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_style_pad_top(card, 5, 0);
    lv_obj_set_style_pad_bottom(card, 5, 0);
    lv_obj_set_style_pad_left(card, 6, 0);
    lv_obj_set_style_pad_right(card, 6, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);

    make_label(card, title, UI_FONT_CJK, UI_COL_DIM);

    lv_obj_t *vr = make_container(card);
    lv_obj_set_width(vr, LV_SIZE_CONTENT);
    lv_obj_set_height(vr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(vr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(vr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(vr, 3, 0);
    make_label(vr, num,  UI_FONT_MID, UI_COL_TEXT);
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

    build_status(parent);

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
    s_lbl_month = make_label(date_card, "2026年 9月", UI_FONT_CJK_L, UI_COL_SUB);  /* 16px (字库已补日历字) */

    /* 卡内主体: 大字日期, 在剩余空间内垂直居中 (去掉字距假粗, 恢复原样) */
    lv_obj_t *core = make_container(date_card);
    lv_obj_set_width(core, LV_PCT(100));
    lv_obj_set_flex_grow(core, 1);
    lv_obj_set_flex_flow(core, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(core, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    s_lbl_day = make_label(core, "14", UI_FONT_GIANT, UI_COL_TEXT);

    /* 星期: 移到农历正上方, 紧贴农历 */
    s_lbl_week = make_label(date_card, "星期一", UI_FONT_CJK_L, UI_COL_SUB);  /* 16px */

    /* 农历: 卡内底部 */
    s_lbl_lunar = make_label(date_card, "八月廿三", UI_FONT_CJK_L, UI_COL_DIM);  /* 16px */

    /* ---------- 节假日行 (2 列暗蓝卡, 紧贴倒数行) ---------- */
    lv_obj_t *holi_row = make_container(parent);
    lv_obj_set_width(holi_row, LV_PCT(100));
    lv_obj_set_height(holi_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(holi_row, 5, 0);
    static lv_coord_t h_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t h_rows[] = {44, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(holi_row, h_cols, h_rows);

    /* 演示日期 2026-09-14 -> 距中秋 11天 / 距国庆 17天 */
    cal_holiday_item_t marks[2];
    uint8_t n = cal_marks_get(9, 14, marks);

    char t1[16], v1[16], t2[16], v2[16];
    if (n >= 1) {
        if (marks[0].days_until == 0) {
            lv_snprintf(t1, sizeof(t1), "今日");
            lv_snprintf(v1, sizeof(v1), "%s", marks[0].name);
        }
        else {
            lv_snprintf(t1, sizeof(t1), "距%s", marks[0].name);
            lv_snprintf(v1, sizeof(v1), "%d天", (int)marks[0].days_until);
        }
        lv_obj_t *h1 = holiday_card(holi_row, t1, v1, &s_h1_title, &s_h1_value);
        lv_obj_set_grid_cell(h1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    }
    if (n >= 2) {
        if (marks[1].days_until == 0) {
            lv_snprintf(t2, sizeof(t2), "今日");
            lv_snprintf(v2, sizeof(v2), "%s", marks[1].name);
        }
        else {
            lv_snprintf(t2, sizeof(t2), "距%s", marks[1].name);
            lv_snprintf(v2, sizeof(v2), "%d天", (int)marks[1].days_until);
        }
        lv_obj_t *h2 = holiday_card(holi_row, t2, v2, &s_h2_title, &s_h2_value);
        lv_obj_set_grid_cell(h2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    }
    if (n == 0) { /* 不会发生, 防御 */
        lv_obj_t *h1 = lv_obj_create(holi_row);
        lv_obj_add_flag(h1, LV_OBJ_FLAG_HIDDEN);
    }

    /* ---------- 倒数行 (2 列普通卡) ---------- */
    lv_obj_t *card_row = make_container(parent);
    lv_obj_set_width(card_row, LV_PCT(100));
    lv_obj_set_height(card_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(card_row, 5, 0);
    static lv_coord_t c_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t c_rows[] = {44, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(card_row, c_cols, c_rows);

    lv_obj_t *c1 = mini_card(card_row, "距生日",   "32", "天");
    lv_obj_set_grid_cell(c1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *c2 = mini_card(card_row, "距发薪日", "5",  "天");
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
/* ------------------------- 数据刷新入口 (暂为空实现) ------------------------- */
void ui_screen_calendar_update_data(lv_obj_t *scr)
{
    (void)scr;
    /* TODO(数据接入): 用本地时间刷新 月份/大字日期/星期/农历,
     * 并用 cal_marks_get() 重算节假日两卡 (今天=节日 -> 标题"今日"/值"名称");
     * 周末时 s_lbl_week 置 UI_COL_HOLIDAY
     */
}

