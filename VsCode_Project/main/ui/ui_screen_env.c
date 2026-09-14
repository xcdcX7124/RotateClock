#include "ui_screen_env.h"
#include "ui_theme.h"
#include <math.h>

/* =========================================================================
 * 环境页 (横屏 320x240, 立方体第三页, 由显示层旋转 270° 保持正立)
 * 布局:
 *   状态栏(时间+同步) -> 顶部三卡(室内温度/室内湿度/气压)
 *   -> 近24小时趋势卡(头部: 标题+室外对比/温差; 中部: 温度/湿度双折线; 底部: 图例+时间刻度)
 * 数据暂未接入: 三卡为演示值, 曲线为演示波形 (温度清晨低/午后高, 湿度与温度反相)
 * ========================================================================= */

/* ------------------------- 私有句柄 (数据接入后复用) ------------------------- */
static lv_obj_t          *s_chart    = NULL;   /* 趋势图          */
static lv_chart_series_t *s_ser_temp = NULL;   /* 温度曲线 (青蓝)  */
static lv_chart_series_t *s_ser_hum  = NULL;   /* 湿度曲线 (绿色)  */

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

/* ------------------------- 状态栏: 时间 + 同步 (与天气页同款) ------------------------- */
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

/* ------------------------- 顶部三卡 -------------------------
 * 单位放标题 ("室内温度"/"室内湿度"/"气压 hPa"), 数值大字只留数字:
 * 三卡宽度约 94px, 内容宽约 80px -> "室内温度 °C" 会溢出, "26.5°" 则可容纳
 * small 传入时追加第三行 (温度卡: 体感温度)
 */
static lv_obj_t *stat_card(lv_obj_t *parent, const char *title, const char *value, const char *small)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_style_pad_top(card, 4, 0);
    lv_obj_set_style_pad_bottom(card, 4, 0);
    lv_obj_set_style_pad_left(card, 6, 0);
    lv_obj_set_style_pad_right(card, 6, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);

    make_label(card, title, UI_FONT_CJK, UI_COL_DIM);
    make_label(card, value, UI_FONT_VALUE, UI_COL_TEXT);
    if (small) make_label(card, small, UI_FONT_CJK, UI_COL_DIM);

    return card;
}

/* ------------------------- 趋势图: 近24小时 温度/湿度 双折线 -------------------------
 * 演示数据: 温度 24.9~28.1°C (4时最低/16时最高), 湿度 52~64% (与温度反相)
 * 归一化到同一纵向量程: 温度按 18~33°C 映射, 湿度按 40~95% 映射
 * (接入真实数据后再按当天实际范围调整量程)
 */
static void build_chart(lv_obj_t *card)
{
    /* 头部: 标题(左) + 室外对比/温差(右) */
    lv_obj_t *hdr = make_container(card);
    lv_obj_set_width(hdr, LV_PCT(100));
    lv_obj_set_height(hdr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_label(hdr, "近24小时趋势", UI_FONT_CJK, UI_COL_SUB);

    lv_obj_t *wx = make_container(hdr);
    lv_obj_set_width(wx, LV_SIZE_CONTENT);
    lv_obj_set_height(wx, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wx, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wx, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wx, 4, 0);
    make_label(wx, "室外 31° 晴",  UI_FONT_CJK, UI_COL_TEXT);
    make_label(wx, "· 温差 ",     UI_FONT_CJK, UI_COL_DIM);
    make_label(wx, "+4.5°",             UI_FONT_CJK, UI_COL_ACCENT);

    /* 图表本体 */
    s_chart = lv_chart_create(card);
    lv_obj_set_width(s_chart, LV_PCT(100));
    lv_obj_set_flex_grow(s_chart, 1);              /* 吃满剩余高度 */
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_opa(s_chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(s_chart, 0, 0);
    lv_obj_set_style_pad_all(s_chart, 4, 0);

    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, 24);          /* 近24小时, 每小时1点 */
    lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(s_chart, 3, 0);     /* 3条横向网格线, 无纵向 */

    /* 网格线样式 (LV_PART_MAIN 的 line 样式) */
    lv_obj_set_style_line_color(s_chart, UI_COL_BORDER, LV_PART_MAIN);
    lv_obj_set_style_line_width(s_chart, 1, LV_PART_MAIN);

    /* 数据线样式 (LV_PART_ITEMS) */
    lv_obj_set_style_line_width(s_chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_rounded(s_chart, 1, LV_PART_ITEMS);
    /* 隐藏数据点 (圆点半径 = LV_PART_INDICATOR 宽度/2, 设 0 即不显示) */
    lv_obj_set_style_width(s_chart, 0, LV_PART_INDICATOR);

    s_ser_temp = lv_chart_add_series(s_chart, UI_COL_ACCENT, LV_CHART_AXIS_PRIMARY_Y);
    s_ser_hum  = lv_chart_add_series(s_chart, UI_COL_GOOD,   LV_CHART_AXIS_PRIMARY_Y);

    for (uint16_t i = 0; i < 24; i++) {
        float t = 26.5f + 1.6f * sinf((i - 10) * 3.14159265f / 12.0f);
        float h = 58.0f - 6.0f * sinf((i - 10) * 3.14159265f / 12.0f);
        lv_chart_set_value_by_id(s_chart, s_ser_temp, i, (lv_coord_t)((t - 18.0f) / 15.0f * 100.0f));
        lv_chart_set_value_by_id(s_chart, s_ser_hum,  i, (lv_coord_t)((h - 40.0f) / 55.0f * 100.0f));
    }
    lv_chart_refresh(s_chart);

    /* 底部: 图例(左) + 时间刻度(右) */
    lv_obj_t *meta = make_container(card);
    lv_obj_set_width(meta, LV_PCT(100));
    lv_obj_set_height(meta, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(meta, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(meta, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *legend = make_container(meta);
    lv_obj_set_width(legend, LV_SIZE_CONTENT);
    lv_obj_set_height(legend, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(legend, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(legend, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(legend, 8, 0);

    lv_obj_t *d1 = lv_obj_create(legend);
    lv_obj_remove_style_all(d1);
    lv_obj_set_size(d1, 7, 7);
    lv_obj_set_style_radius(d1, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d1, UI_COL_ACCENT, 0);
    lv_obj_set_style_bg_opa(d1, LV_OPA_COVER, 0);
    make_label(legend, "温度", UI_FONT_CJK, UI_COL_DIM);

    lv_obj_t *d2 = lv_obj_create(legend);
    lv_obj_remove_style_all(d2);
    lv_obj_set_size(d2, 7, 7);
    lv_obj_set_style_radius(d2, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d2, UI_COL_GOOD, 0);
    lv_obj_set_style_bg_opa(d2, LV_OPA_COVER, 0);
    make_label(legend, "湿度", UI_FONT_CJK, UI_COL_DIM);

    make_label(meta, "0时 6时 12时 18时 现在", UI_FONT_CJK, UI_COL_DIM);
}

/* ------------------------- 公开接口 ------------------------- */

lv_obj_t *ui_screen_env_create(void)
{
    /* 横屏逻辑分辨率 320x240 (物理旋转 270° 由显示层处理) */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, 320, 240);
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* 整页: 垂直 flex, 左右 14px, 顶部 4px, 行距 4px, 交叉轴居中 */
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(scr, 14, 0);
    lv_obj_set_style_pad_right(scr, 14, 0);
    lv_obj_set_style_pad_top(scr, 4, 0);
    lv_obj_set_style_pad_row(scr, 4, 0);

    build_status(scr);

    /* ---------- 顶部三卡 (横向均分) ---------- */
    lv_obj_t *cards_row = make_container(scr);
    lv_obj_set_width(cards_row, LV_PCT(100));
    lv_obj_set_height(cards_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(cards_row, 5, 0);
    static lv_coord_t c_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t c_rows[] = {86, LV_GRID_TEMPLATE_LAST};  /* 温度卡为3行(含体感), 固定行高统一三卡 */
    lv_obj_set_grid_dsc_array(cards_row, c_cols, c_rows);

    lv_obj_t *c1 = stat_card(cards_row, "室内温度", "26.5°", "体感 29°");
    lv_obj_set_grid_cell(c1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *c2 = stat_card(cards_row, "室内湿度", "58%", NULL);
    lv_obj_set_grid_cell(c2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *c3 = stat_card(cards_row, "气压 hPa", "1009", NULL);
    lv_obj_set_grid_cell(c3, LV_GRID_ALIGN_STRETCH, 2, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

    /* ---------- 近24小时趋势卡 (吃满剩余高度) ---------- */
    lv_obj_t *trend = make_card(scr);
    lv_obj_set_width(trend, LV_PCT(100));
    lv_obj_set_flex_grow(trend, 1);
    lv_obj_set_style_pad_top(trend, 4, 0);
    lv_obj_set_style_pad_bottom(trend, 4, 0);
    lv_obj_set_style_pad_left(trend, 10, 0);
    lv_obj_set_style_pad_right(trend, 10, 0);
    lv_obj_set_flex_flow(trend, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(trend, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(trend, 4, 0);

    build_chart(trend);

    return scr;
}

/* ------------------------- 数据刷新入口 (暂为空实现) ------------------------- */
void ui_screen_env_update_data(lv_obj_t *scr)
{
    (void)scr;
    /* TODO(数据接入): 后续从 Temp_Sensor_Data / Weather_Storage 刷新:
     *   - 三卡: 室内温度/湿度/气压 + 体感 (AT = T + 0.33*e - 4.0, e 由温湿度 Magnus 公式)
     *   - 头部: 室外 温度·现象 + 温差 = 室外 - 室内 (强调色)
     *   - 曲线: RAM 环形缓冲 24 点, 每小时追加, lv_chart_set_value_by_id + lv_chart_refresh
     */
}