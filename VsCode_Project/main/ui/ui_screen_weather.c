#include "ui_screen_weather.h"
#include "ui_theme.h"
#include "ui_status_bar.h"

#include <stdio.h>
#include <string.h>

/* =========================================================================
 * 天气页实现 (见 ui_screen_weather.h)
 * - 所有控件句柄静态保存, 供 ui_screen_weather_update_* 定向刷新
 * - 显示格式化(拼接/取整/占位 "--")属于展示逻辑, 全部在本文件内完成
 * - 无效数据(is_valid=false)统一降级为 "--", 不残留旧值
 * - 预警卡无预警时隐藏且不占位
 * ========================================================================= */

#define WX_PLACEHOLDER  "--"

/* ------------------------- 私有句柄 ------------------------- */

/* 城市 + 现象 */
static lv_obj_t *s_lbl_city = NULL;
static lv_obj_t *s_lbl_text = NULL;

/* 温度 / 体感 两卡 */
static lv_obj_t *s_lbl_temp = NULL;
static lv_obj_t *s_lbl_feel = NULL;

/* 2x2 指标: 湿度 / 风力 / 气压 / 降水 */
static lv_obj_t *s_lbl_hum   = NULL;
static lv_obj_t *s_lbl_wind  = NULL;
static lv_obj_t *s_lbl_press = NULL;
static lv_obj_t *s_lbl_precip= NULL;

/* 明日预报 */
static lv_obj_t *s_lbl_fc_date = NULL;   /* "明天 · 9月14日" */
static lv_obj_t *s_lbl_fc_pop  = NULL;   /* "降水 40%"       */
static lv_obj_t *s_lbl_fc_temp = NULL;   /* "30° / 24°"      */
static lv_obj_t *s_lbl_fc_text = NULL;   /* "雷阵雨"          */
static lv_obj_t *s_lbl_fc_sun  = NULL;   /* "日出 05:59  日落 18:21" */

/* 预警卡 */
static lv_obj_t *s_alert_card = NULL;    /* 卡片本体 (用于显隐/换色) */
static lv_obj_t *s_lbl_alert_title = NULL;
static lv_obj_t *s_lbl_alert_time  = NULL;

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

/* 文本差异更新 (避免无变化时触发控件失效重绘) */
static void label_set_if_diff(lv_obj_t *lbl, const char *text)
{
    if (lbl == NULL || text == NULL) return;
    const char *cur = lv_label_get_text(lbl);
    if (cur == NULL || strcmp(cur, text) != 0) {
        lv_label_set_text(lbl, text);
    }
}

/* 取整 -> 文本 (钳制量程, 输出长度可控; LVGL 自带 fmt 未启用浮点) */
static void fmt_0f(char *buf, size_t n, float v)
{
    if (v >  9999.0f) v =  9999.0f;
    if (v < -9999.0f) v = -9999.0f;
    snprintf(buf, n, "%d", (int)(v + (v >= 0.0f ? 0.5f : -0.5f)));
}

/* 一位小数 -> 文本 (同上) */
static void fmt_1f(char *buf, size_t n, float v)
{
    if (v >  9999.0f) v =  9999.0f;
    if (v < -9999.0f) v = -9999.0f;
    int scaled = (int)(v * 10.0f + (v >= 0.0f ? 0.5f : -0.5f));
    int ip = scaled / 10;
    int fp = scaled % 10;
    if (fp < 0) fp = -fp;
    snprintf(buf, n, "%d.%d", ip, fp);
}

/* ---- 上半: 两行小卡 (温度/体感), 数值句柄回传 ---- */
static lv_obj_t *temp_card(lv_obj_t *parent, const char *title, const char *value, lv_obj_t **value_out)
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
    lv_obj_t *v = make_label(card, value, UI_FONT_NUM, UI_COL_TEXT);
    if (value_out != NULL) *value_out = v;
    return card;
}

/* ---- 上半: 2x2 指标, 数值句柄回传 ---- */
static lv_obj_t *stat_cell(lv_obj_t *parent, const char *title, const char *value, lv_obj_t **value_out)
{
    lv_obj_t *cell = make_card(parent);
    lv_obj_set_style_pad_top(cell, 3, 0);
    lv_obj_set_style_pad_bottom(cell, 3, 0);
    lv_obj_set_style_pad_left(cell, 8, 0);
    lv_obj_set_style_pad_right(cell, 8, 0);
    lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(cell, title, UI_FONT_CJK, UI_COL_DIM);
    lv_obj_t *v = make_label(cell, value, UI_FONT_NUM, UI_COL_TEXT);
    if (value_out != NULL) *value_out = v;
    return cell;
}

/* ---- 下半: 预警卡 (色条 + 标题 + 跑马灯), 句柄回传 ---- */
static lv_obj_t *alert_card(lv_obj_t *parent, lv_color_t bar_color, lv_color_t border_color,
                            const char *title, const char *time,
                            lv_obj_t **card_out, lv_obj_t **title_out, lv_obj_t **time_out)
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

    lv_obj_t *t = make_label(info, title, UI_FONT_CJK, UI_COL_TEXT);

    lv_obj_t *time_lbl = make_label(info, time, UI_FONT_CJK, UI_COL_DIM);
    lv_obj_set_width(time_lbl, LV_PCT(100));
    lv_label_set_long_mode(time_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_anim_speed(time_lbl,
                                (uint32_t)(lv_disp_get_dpi(lv_obj_get_disp(time_lbl)) * 4 / 15), 0);

    if (card_out  != NULL) *card_out  = card;
    if (title_out != NULL) *title_out = t;
    if (time_out  != NULL) *time_out  = time_lbl;
    return card;
}

/* ------------------------- 公开接口 ------------------------- */

lv_obj_t *ui_screen_weather_create(void)
{
    /* 竖屏逻辑分辨率 240x320 (物理旋转 90° 由显示层处理) */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, 240, 320);
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* 整页: 垂直 flex, 左右 14px, 顶部 2px, 行距 2px, 交叉轴居中 */
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(scr, 14, 0);
    lv_obj_set_style_pad_right(scr, 14, 0);
    lv_obj_set_style_pad_top(scr, 2, 0);
    lv_obj_set_style_pad_row(scr, 2, 0);

    /* ---------- 状态栏: 时间 + 同步 (共享组件) ---------- */
    ui_status_bar_create(scr, UI_SB_LEFT_TIME);

    /* ---------- 城市 + 天气现象 (无边框, 顶部居中) ---------- */
    lv_obj_t *city_row = make_container(scr);
    lv_obj_set_width(city_row, LV_SIZE_CONTENT);
    lv_obj_set_height(city_row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(city_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(city_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(city_row, 8, 0);
    s_lbl_city = make_label(city_row, WX_PLACEHOLDER, UI_FONT_CJK_L, UI_COL_SUB);
    s_lbl_text = make_label(city_row, WX_PLACEHOLDER, UI_FONT_CJK_L, UI_COL_TEXT);

    /* ---------- 上半: 温度 / 体感 ---------- */
    lv_obj_t *temp_row = make_container(scr);
    lv_obj_set_width(temp_row, LV_PCT(100));
    lv_obj_set_height(temp_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(temp_row, 5, 0);
    static lv_coord_t t_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t t_rows[] = {45, LV_GRID_TEMPLATE_LAST};   /* 固定行高 */
    lv_obj_set_grid_dsc_array(temp_row, t_cols, t_rows);
    lv_obj_t *t_card = temp_card(temp_row, "温度", WX_PLACEHOLDER, &s_lbl_temp);
    lv_obj_set_grid_cell(t_card, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *f_card = temp_card(temp_row, "体感", WX_PLACEHOLDER, &s_lbl_feel);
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
    lv_obj_t *st1 = stat_cell(stats, "湿度", WX_PLACEHOLDER, &s_lbl_hum);
    lv_obj_set_grid_cell(st1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *st2 = stat_cell(stats, "风力", WX_PLACEHOLDER, &s_lbl_wind);
    lv_obj_set_grid_cell(st2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *st3 = stat_cell(stats, "气压", WX_PLACEHOLDER, &s_lbl_press);
    lv_obj_set_grid_cell(st3, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_t *st4 = stat_cell(stats, "降水", WX_PLACEHOLDER, &s_lbl_precip);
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
    s_lbl_fc_date = make_label(fr1, WX_PLACEHOLDER, UI_FONT_CJK, UI_COL_SUB);
    s_lbl_fc_pop  = make_label(fr1, WX_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    lv_obj_t *fr2 = make_container(fore2);
    lv_obj_set_width(fr2, LV_PCT(100));
    lv_obj_set_height(fr2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(fr2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fr2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fr2, 8, 0);
    s_lbl_fc_temp = make_label(fr2, WX_PLACEHOLDER, UI_FONT_MID, UI_COL_TEXT);
    s_lbl_fc_text = make_label(fr2, WX_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    s_lbl_fc_sun = make_label(fore2, WX_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    /* ---------- 下半: 预警卡 (跑马灯), 常驻显示 ----------
     * 无预警占位: 与其它数据框同配色(卡底/边框/灰蓝色条);
     * 有预警时由 ui_screen_weather_update_alert() 刷新为等级配色 */
    alert_card(scr, UI_COL_SUB, UI_COL_BORDER, "暂无预警", "今日暂无气象预警信息",
               &s_alert_card, &s_lbl_alert_title, &s_lbl_alert_time);
    /* 常驻显示: 不隐藏 */

    return scr;
}

/* ------------------------- 数据更新: 实时天气 ------------------------- */
void ui_screen_weather_update_weather(const weather_storage_t *wx)
{
    if (wx == NULL) return;

    if (!wx->is_valid) {
        label_set_if_diff(s_lbl_city,  WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_text,  WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_temp,  WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_feel,  WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_hum,   WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_wind,  WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_press, WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_precip,WX_PLACEHOLDER);
        return;
    }

    char buf[48];
    char num[16];

    /* 城市 / 现象 */
    label_set_if_diff(s_lbl_city, wx->city[0] ? wx->city : WX_PLACEHOLDER);
    label_set_if_diff(s_lbl_text, wx->text[0] ? wx->text : WX_PLACEHOLDER);

    /* 温度 / 体感: 取整 + ° */
    fmt_0f(num, sizeof(num), wx->temp);
    snprintf(buf, sizeof(buf), "%s°", num);
    label_set_if_diff(s_lbl_temp, buf);

    fmt_0f(num, sizeof(num), wx->feels_like);
    snprintf(buf, sizeof(buf), "%s°", num);
    label_set_if_diff(s_lbl_feel, buf);

    /* 湿度 */
    fmt_0f(num, sizeof(num), wx->humidity);
    snprintf(buf, sizeof(buf), "%s%%", num);
    label_set_if_diff(s_lbl_hum, buf);

    /* 风力 */
    fmt_0f(num, sizeof(num), wx->wind_speed);
    snprintf(buf, sizeof(buf), "%skm/h", num);
    label_set_if_diff(s_lbl_wind, buf);

    /* 气压 */
    fmt_0f(num, sizeof(num), wx->pressure);
    snprintf(buf, sizeof(buf), "%shPa", num);
    label_set_if_diff(s_lbl_press, buf);

    /* 降水 (保留一位小数) */
    fmt_1f(num, sizeof(num), wx->precip);
    snprintf(buf, sizeof(buf), "%smm", num);
    label_set_if_diff(s_lbl_precip, buf);
}

/* ------------------------- 数据更新: 明日预报 ------------------------- */
void ui_screen_weather_update_forecast(const weather_daily_forecast_t *fc)
{
    if (fc == NULL) return;

    if (!fc->is_valid) {
        label_set_if_diff(s_lbl_fc_date, WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_fc_pop,  WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_fc_temp, WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_fc_text, WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_fc_sun,  WX_PLACEHOLDER);
        return;
    }

    char buf[64];

    /* 日期: fx_date 为 "2026-09-14" 形式, 转成 "明天 · 9月14日" */
    if (fc->fx_date[0]) {
        int y = 0, m = 0, d = 0;
        if (sscanf(fc->fx_date, "%d-%d-%d", &y, &m, &d) == 3 && m >= 1 && m <= 12) {
            snprintf(buf, sizeof(buf), "明天 · %d月%d日", m, d);
        } else {
            snprintf(buf, sizeof(buf), "明天");
        }
    } else {
        snprintf(buf, sizeof(buf), "明天");
    }
    label_set_if_diff(s_lbl_fc_date, buf);

    /* 降水概率 */
    if (fc->pop[0]) {
        snprintf(buf, sizeof(buf), "降水 %s%%", fc->pop);
        label_set_if_diff(s_lbl_fc_pop, buf);
    } else {
        label_set_if_diff(s_lbl_fc_pop, WX_PLACEHOLDER);
    }

    /* 高低温: temp_max/temp_min 为字符串, 直接拼接 */
    {
        const char *tmax = fc->temp_max[0] ? fc->temp_max : "-";
        const char *tmin = fc->temp_min[0] ? fc->temp_min : "-";
        snprintf(buf, sizeof(buf), "%s° / %s°", tmax, tmin);
        label_set_if_diff(s_lbl_fc_temp, buf);
    }

    /* 现象: 白天优先, 回退夜间 */
    {
        const char *txt = fc->text_day[0] ? fc->text_day
                        : (fc->text_night[0] ? fc->text_night : WX_PLACEHOLDER);
        label_set_if_diff(s_lbl_fc_text, txt);
    }

    /* 日出日落 */
    if (fc->sunrise[0] || fc->sunset[0]) {
        snprintf(buf, sizeof(buf), "日出 %s   日落 %s",
                 fc->sunrise[0] ? fc->sunrise : "--",
                 fc->sunset[0]  ? fc->sunset  : "--");
        label_set_if_diff(s_lbl_fc_sun, buf);
    } else {
        label_set_if_diff(s_lbl_fc_sun, WX_PLACEHOLDER);
    }
}

/* ------------------------- 数据更新: 预警卡 ------------------------- */
void ui_screen_weather_update_alert(const weather_alert_storage_t *al)
{
    if (al == NULL) return;

    /* 无有效预警: 常驻显示占位, 保持下半布局稳定。
     * 区分两种语义 (避免把"取不到数据"误报成"没有预警"):
     *   is_valid == false -> 数据未同步 (断网/过期), 显示占位并提示
     *   is_valid == true 且 count == 0 -> 确实无预警 */
    if (!al->is_valid || al->count == 0U) {
        const bool synced = al->is_valid;

        if (synced) {
            label_set_if_diff(s_lbl_alert_title, "暂无预警");
            label_set_if_diff(s_lbl_alert_time,  "今日暂无气象预警信息");
        } else {
            label_set_if_diff(s_lbl_alert_title, "预警数据未同步");
            label_set_if_diff(s_lbl_alert_time,  "等待联网后自动获取");
        }

        /* 占位配色: 与其它数据框一致 (卡底/边框/灰蓝色条) */
        lv_obj_set_style_border_color(s_alert_card, UI_COL_BORDER, 0);
        lv_obj_set_style_text_color(s_lbl_alert_title, UI_COL_TEXT, 0);
        lv_obj_set_style_bg_color(s_alert_card, UI_COL_CARD, 0);

        lv_obj_t *bar = lv_obj_get_child(s_alert_card, 0);
        if (bar != NULL) lv_obj_set_style_bg_color(bar, UI_COL_SUB, 0);

        lv_obj_clear_flag(s_alert_card, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    const weather_alert_item_storage_t *it = &al->items[0];

    /* 标题: event_name 优先, 回退 headline */
    const char *title = it->event_name[0] ? it->event_name : it->headline;
    label_set_if_diff(s_lbl_alert_title, title[0] ? title : WX_PLACEHOLDER);

    /* 副标题: "16:48 发布 · 标题概要" (无发布时间时只显示概要) */
    char buf[192];
    const char *pub = it->pub_time[0] ? it->pub_time : NULL;
    const char *hd  = (it->headline[0] && it->headline != title) ? it->headline : NULL;

    if (pub != NULL && hd != NULL) {
        snprintf(buf, sizeof(buf), "%s 发布 · %s", pub, hd);
    } else if (pub != NULL) {
        snprintf(buf, sizeof(buf), "%s 发布", pub);
    } else if (hd != NULL) {
        snprintf(buf, sizeof(buf), "%s", hd);
    } else {
        buf[0] = '\0';
    }
    label_set_if_diff(s_lbl_alert_time, buf[0] ? buf : WX_PLACEHOLDER);

    /* 等级配色 (yellow/orange/red/blue, 大小写不敏感; 表驱动, 与主页共用) */
    ui_alert_colors_t ac;
    if (!ui_alert_color_get(it->color_code, &ac)) {
        ac.txt = UI_COL_WARN_TXT;
        ac.bg  = UI_COL_WARN_BG;
        ac.bdr = UI_COL_WARN_BDR;
    }

    lv_obj_set_style_border_color(s_alert_card, ac.bdr, 0);
    lv_obj_set_style_text_color(s_lbl_alert_title, ac.txt, 0);
    lv_obj_set_style_bg_color(s_alert_card, ac.bg, 0);

    /* 左侧色条同步换色 (卡内第一个子对象) */
    lv_obj_t *bar = lv_obj_get_child(s_alert_card, 0);
    if (bar != NULL) lv_obj_set_style_bg_color(bar, ac.txt, 0);

    lv_obj_clear_flag(s_alert_card, LV_OBJ_FLAG_HIDDEN);
}