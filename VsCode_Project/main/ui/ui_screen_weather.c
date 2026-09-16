#include "ui_screen_weather.h"
#include "ui_theme.h"

/* =========================================================================
 * 天气页 (竖屏 240x320, 立方体第二页, 由显示层旋转 90° 保持正立)
 * 布局: 上半=当前天气(城市/现象/温度/体感/湿度风力气压降水)
 *      下半=明日预报 + 预警(跑马灯)
 * ========================================================================= */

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

/* ---- 上半: 两行小卡 (温度/体感) ---- */
static lv_obj_t *temp_card(lv_obj_t *parent, const char *title, const char *value)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_style_pad_top(card, 3, 0);
    lv_obj_set_style_pad_bottom(card, 3, 0);
    lv_obj_set_style_pad_left(card, 10, 0);
    lv_obj_set_style_pad_right(card, 10, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);
    make_label(card, title, UI_FONT_CJK, UI_COL_DIM);
    make_label(card, value, UI_FONT_NUM,  UI_COL_TEXT);
    return card;
}

/* ---- 上半: 2x2 指标 (湿度/风力/气压/降水) ---- */
static lv_obj_t *stat_cell(lv_obj_t *parent, const char *title, const char *value)
{
    lv_obj_t *cell = make_card(parent);
    lv_obj_set_style_pad_top(cell, 3, 0);
    lv_obj_set_style_pad_bottom(cell, 3, 0);
    lv_obj_set_style_pad_left(cell, 8, 0);
    lv_obj_set_style_pad_right(cell, 8, 0);
    lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(cell, title, UI_FONT_CJK, UI_COL_DIM);
    make_label(cell, value, UI_FONT_NUM,  UI_COL_TEXT);
    return cell;
}

/* ---- 下半: 预警卡 (色条 + 标题 + 跑马灯) ---- */
static void alert_card(lv_obj_t *parent, lv_color_t bar_color, lv_color_t border_color,
                       const char *title, const char *time)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_style_border_color(card, border_color, 0);
    lv_obj_set_style_pad_top(card, 2, 0);
    lv_obj_set_style_pad_bottom(card, 2, 0);
    lv_obj_set_style_pad_left(card, 10, 0);
    lv_obj_set_style_pad_right(card, 10, 0);
    lv_obj_set_style_radius(card, 8, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(card, 8, 0);

    lv_obj_t *bar = lv_obj_create(card);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 3, 24);
    lv_obj_set_style_radius(bar, 2, 0);
    lv_obj_set_style_bg_color(bar, bar_color, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);

    lv_obj_t *info = make_container(card);
    lv_obj_set_width(info, LV_PCT(100));
    lv_obj_set_height(info, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(info, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(info, 0, 0);

    make_label(info, title, UI_FONT_CJK, UI_COL_TEXT);

    lv_obj_t *time_lbl = make_label(info, time, UI_FONT_CJK, UI_COL_DIM);
    lv_obj_set_width(time_lbl, LV_PCT(100));
    lv_label_set_long_mode(time_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_anim_speed(time_lbl,
                                (uint32_t)(lv_disp_get_dpi(lv_obj_get_disp(time_lbl)) * 4 / 15), 0);
}

lv_obj_t *ui_screen_weather_create(void)
{
    /* 竖屏逻辑分辨率 240x320 (物理旋转 90° 由显示层处理) */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, 240, 320);
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* 整页: 垂直 flex, 左右 14px, 顶部 4px, 行距 3px, 交叉轴居中 */
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(scr, 14, 0);
    lv_obj_set_style_pad_right(scr, 14, 0);
    lv_obj_set_style_pad_top(scr, 2, 0);
    lv_obj_set_style_pad_row(scr, 2, 0);

    /* ---------- 状态栏: 时间 + 同步 ---------- */
    lv_obj_t *status = make_container(scr);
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

    /* ---------- 城市 + 天气现象 (无边框, 顶部居中) ---------- */
    lv_obj_t *city_row = make_container(scr);
    lv_obj_set_width(city_row, LV_SIZE_CONTENT);
    lv_obj_set_height(city_row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(city_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(city_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(city_row, 8, 0);
    make_label(city_row, "深圳", UI_FONT_CJK_L, UI_COL_SUB);
    make_label(city_row, "晴",   UI_FONT_CJK_L, UI_COL_TEXT);

    /* ---------- 上半: 温度 / 体感 ---------- */
    lv_obj_t *temp_row = make_container(scr);
    lv_obj_set_width(temp_row, LV_PCT(100));
    lv_obj_set_height(temp_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(temp_row, 5, 0);
    static lv_coord_t t_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t t_rows[] = {45, LV_GRID_TEMPLATE_LAST};   /* 固定行高 */
    lv_obj_set_grid_dsc_array(temp_row, t_cols, t_rows);
    lv_obj_t *t_card = temp_card(temp_row, "温度", "31°");
    lv_obj_set_grid_cell(t_card, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *f_card = temp_card(temp_row, "体感", "29°");
    lv_obj_set_grid_cell(f_card, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

    /* ---------- 上半: 2x2 指标 ---------- */
    lv_obj_t *stats = make_container(scr);
    lv_obj_set_width(stats, LV_PCT(100));
    lv_obj_set_height(stats, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_row(stats, 2, 0);
    lv_obj_set_style_pad_column(stats, 5, 0);
    static lv_coord_t s_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t s_rows[] = {45, 45, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(stats, s_cols, s_rows);
    lv_obj_t *st1 = stat_cell(stats, "湿度", "58%");
    lv_obj_set_grid_cell(st1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *st2 = stat_cell(stats, "风力", "12km/h");
    lv_obj_set_grid_cell(st2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *st3 = stat_cell(stats, "气压", "1009hPa");
    lv_obj_set_grid_cell(st3, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_t *st4 = stat_cell(stats, "降水", "0.0mm");
    lv_obj_set_grid_cell(st4, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);

    /* ---------- 下半: 明日预报 (全宽) ---------- */
    lv_obj_t *fore2 = make_card(scr);
    lv_obj_set_width(fore2, LV_PCT(100));
    lv_obj_set_height(fore2, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(fore2, 3, 0);
    lv_obj_set_style_pad_bottom(fore2, 3, 0);
    lv_obj_set_style_pad_left(fore2, 12, 0);
    lv_obj_set_style_pad_right(fore2, 12, 0);
    lv_obj_set_flex_flow(fore2, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(fore2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(fore2, 1, 0);

    lv_obj_t *fr1 = make_container(fore2);
    lv_obj_set_width(fr1, LV_PCT(100));
    lv_obj_set_height(fr1, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(fr1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fr1, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(fr1, "明天 · 9月14日", UI_FONT_CJK, UI_COL_SUB);
    make_label(fr1, "降水 40%",       UI_FONT_CJK, UI_COL_DIM);

    lv_obj_t *fr2 = make_container(fore2);
    lv_obj_set_width(fr2, LV_PCT(100));
    lv_obj_set_height(fr2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(fr2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fr2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fr2, 8, 0);
    make_label(fr2, "30° / 24°", UI_FONT_MID, UI_COL_TEXT);
    make_label(fr2, "雷阵雨",     UI_FONT_CJK, UI_COL_DIM);

    make_label(fore2, "日出 05:59   日落 18:21", UI_FONT_CJK, UI_COL_DIM);

    /* ---------- 下半: 预警卡 (跑马灯) ----------
     * 占位阶段: 与"台风黄色预警"文案一致的黄色配色(取自公共表);
     * 接入数据后改用真实 color_code 调用 ui_alert_color_get() 即可 */
    ui_alert_colors_t ac;
    if (!ui_alert_color_get("yellow", &ac)) {
        ac.txt = UI_COL_WARN_TXT;
        ac.bdr = UI_COL_WARN_BDR;
    }
    alert_card(scr, ac.txt, ac.bdr,
               "台风黄色预警", "16:48 发布 · 明后天沿海大风降雨");

    return scr;
}


