#include "ui_screen_env.h"
#include "ui_theme.h"
#include "ui_status_bar.h"
#include "ui_data.h"        /* ui_data_get_trend / ui_trend_point_t */

#include <math.h>
#include <stdio.h>
#include <string.h>

/* =========================================================================
 * 环境页实现 (见 ui_screen_env.h)
 * - 控件句柄静态保存, 供 ui_screen_env_update() 定向刷新
 * - 显示格式化(拼接/取整/占位 "--")属于展示逻辑, 全部在本文件内完成
 * - 曲线数据按 ui_data_get_trend() 拉取; 无数据时曲线隐藏不画假波形
 * ========================================================================= */

#define ENV_PLACEHOLDER  "--"

/* 曲线纵向量程: 自适应 + 档位量化 (归一化后固定映射到 0~100)
 *   量程由"当前显示的有效点"的 min/max 决定, 并向外对齐到档位整数倍。
 *   因为图表 Y 轴恒为 0~100, 量程变化只影响归一化映射, 无需重建图表。
 *   量化保证了量程只在跨档时跳变, 不会随数据缓慢漂移。            */
#define ENV_T_STEP     2.0f    /* 温度档位: 2°C        */
#define ENV_T_MINSPAN  6.0f    /* 温度最小跨度: 6°C    */
#define ENV_H_STEP     5.0f    /* 湿度档位: 5%         */
#define ENV_H_MINSPAN 15.0f    /* 湿度最小跨度: 15%    */

#define ENV_TREND_N  UI_TREND_MAX   /* 曲线点数 (24) */

/* ------------------------- 私有句柄 ------------------------- */

/* 顶部三卡 */
static lv_obj_t *s_lbl_in_temp  = NULL;   /* 室内温度数值 */
static lv_obj_t *s_lbl_in_feel  = NULL;   /* 体感小字     */
static lv_obj_t *s_lbl_in_hum   = NULL;   /* 室内湿度     */
static lv_obj_t *s_lbl_in_press = NULL;   /* 气压数值     */

/* 趋势卡头部: 室外对比 + 温差 */
static lv_obj_t *s_lbl_out_wx   = NULL;   /* "室外 31° 晴" */
static lv_obj_t *s_lbl_out_diff = NULL;   /* "+4.5°"       */

/* 时间刻度 (动态生成) */
static lv_obj_t *s_lbl_time_scale = NULL;

/* 曲线 */
static lv_obj_t          *s_chart    = NULL;
static lv_chart_series_t *s_ser_temp = NULL;
static lv_chart_series_t *s_ser_hum  = NULL;

/* 缓存最近一次有效的室内温度, 供"温差"计算使用
 * (室外数据可能比室内先到, 此时需要上一次的室内温度参与运算) */
static float s_last_in_temp = 0.0f;
static bool  s_have_in_temp = false;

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

/* 钳制量程后取整/取一位小数 (LVGL 自带 fmt 未启用浮点, 且规避 format-truncation) */
static void fmt_0f(char *buf, size_t n, float v)
{
    if (v >  9999.0f) v =  9999.0f;
    if (v < -9999.0f) v = -9999.0f;
    snprintf(buf, n, "%d", (int)(v + (v >= 0.0f ? 0.5f : -0.5f)));
}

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

/* 带符号一位小数 (温差): "+4.5" / "-2.3" */
static void fmt_1f_signed(char *buf, size_t n, float v)
{
    char tmp[16];
    fmt_1f(tmp, sizeof(tmp), v);
    if (v >= 0.0f) {
        snprintf(buf, n, "+%s", tmp);
    } else {
        snprintf(buf, n, "%s", tmp);   /* 负值本身已带 '-' */
    }
}

/* 体感温度 (Apparent Temperature, 简化式):
 *   AT = T + 0.33*e - 4.0,   e = RH/100 * 6.105 * exp(17.27*T/(237.7+T))
 * 对常规室内环境误差很小, 无需额外传感器。
 * 健壮性: 公式在极端温度下会失控 (T=80°C 时可达 150°C+), 且 T≈-237.7
 *         会除零。传感器量程为 -40~80°C, 但读数异常时不应把离谱数值送上屏,
 *         故这里做量程钳制, 超出人体合理范围直接回退为实测温度。 */
#define ENV_AT_T_MIN   (-40.0f)   /* 公式有效温度下界 (°C) */
#define ENV_AT_T_MAX   (  60.0f)  /* 公式有效温度上界 (°C) */
#define ENV_AT_MAX_DIFF ( 25.0f)  /* 体感与实测最大允许偏差 (°C) */

static float calc_feels_like(float t, float rh)
{
    if (rh <= 0.0f || rh > 100.0f) return t;   /* 湿度无效: 直接返回实测温度 */
    if (t < ENV_AT_T_MIN || t > ENV_AT_T_MAX) return t;

    float e  = (rh / 100.0f) * 6.105f * expf(17.27f * t / (237.7f + t));
    float at = t + 0.33f * e - 4.0f;

    /* 偏差过大说明输入异常, 回退为实测温度, 避免屏幕上出现离谱数值 */
    float diff = at - t;
    if (diff > ENV_AT_MAX_DIFF || diff < -ENV_AT_MAX_DIFF) return t;
    if (at < -99.0f || at > 99.0f) return t;

    return at;
}

/* ------------------------- 自适应量程 -------------------------
 * 由数据的 min/max 推出量化后的显示量程:
 *   ① 数据跨度不足 min_span 时, 以中点为心撑到 min_span (避免平稳数据被放大)
 *   ② 上下界向外对齐到 step 的整数倍 (量化: 只在跨档时跳变)
 *   ③ 可选硬边界钳制 (如湿度 0~100%), 钳制后仍保证 min_span
 * 输出用于归一化: v_norm = (v - lo) / (hi - lo) * 100
 * ------------------------------------------------------------------------- */
static void make_range(float lo, float hi, float step, float min_span,
                       float hard_lo, float hard_hi, float *out_lo, float *out_hi)
{
    if (hi < lo) { float t = lo; lo = hi; hi = t; }

    /* ① 撑到最小跨度 */
    if (hi - lo < min_span) {
        float mid = (lo + hi) * 0.5f;
        lo = mid - min_span * 0.5f;
        hi = mid + min_span * 0.5f;
    }

    /* ② 向外对齐到档位 */
    lo = floorf(lo / step) * step;
    hi = ceilf(hi / step) * step;

    /* ③ 硬边界钳制 (边界无效时跳过钳制, 但仍要写出结果,
     *    避免调用方拿到未赋值的输出参数) */
    if (hard_lo <= hard_hi && hard_lo > -9999.0f && hard_hi < 9999.0f) {
        if (lo < hard_lo) lo = hard_lo;
        if (hi > hard_hi) hi = hard_hi;
        /* 钳制后若不满足最小跨度, 往另一侧补 (优先扩展下界) */
        if (hi - lo < min_span) {
            if (hi >= hard_hi - 0.001f) {
                lo = hi - min_span;
                if (lo < hard_lo) lo = hard_lo;
            } else {
                hi = lo + min_span;
                if (hi > hard_hi) hi = hard_hi;
            }
        }
    }

    *out_lo = lo;
    *out_hi = hi;
}

/* ------------------------- 顶部三卡 ------------------------- */
static lv_obj_t *stat_card(lv_obj_t *parent, const char *title,
                           lv_obj_t **value_out, lv_obj_t **small_out)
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
    lv_obj_t *v = make_label(card, ENV_PLACEHOLDER, UI_FONT_VALUE, UI_COL_TEXT);
    if (value_out != NULL) *value_out = v;

    lv_obj_t *s = NULL;
    if (small_out != NULL) {
        s = make_label(card, ENV_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);
        *small_out = s;
    }
    return card;
}

/* ------------------------- 趋势图 ------------------------- */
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
    s_lbl_out_wx   = make_label(wx, ENV_PLACEHOLDER, UI_FONT_CJK, UI_COL_TEXT);
    make_label(wx, "· 温差 ", UI_FONT_CJK, UI_COL_DIM);
    s_lbl_out_diff = make_label(wx, ENV_PLACEHOLDER, UI_FONT_CJK, UI_COL_ACCENT);

    /* 图表本体 */
    s_chart = lv_chart_create(card);
    lv_obj_set_width(s_chart, LV_PCT(100));
    lv_obj_set_flex_grow(s_chart, 1);              /* 吃满剩余高度 */
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_opa(s_chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(s_chart, 0, 0);
    lv_obj_set_style_pad_all(s_chart, 4, 0);

    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, ENV_TREND_N);
    lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(s_chart, 3, 0);     /* 3条横向网格线, 无纵向 */

    /* 网格线样式 (LV_PART_MAIN 的 line 样式) */
    lv_obj_set_style_line_color(s_chart, UI_COL_BORDER, LV_PART_MAIN);
    lv_obj_set_style_line_width(s_chart, 1, LV_PART_MAIN);

    /* 数据线样式 (LV_PART_ITEMS) */
    lv_obj_set_style_line_width(s_chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_rounded(s_chart, 1, LV_PART_ITEMS);
    /* 数据点尺寸: 必须 > 0, 否则"只有单个点"时 LVGL 不会绘制任何图形
     * (见 lv_chart.c: 绘制点要求 point_w && point_h 非 0)。
     * 这里用 3x3 的小圆点, 平时被折线覆盖几乎看不出, 但单个点时可见。*/
    lv_obj_set_style_width(s_chart, 3, LV_PART_INDICATOR);
    lv_obj_set_style_height(s_chart, 3, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_chart, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_chart, LV_OPA_COVER, LV_PART_INDICATOR);

    s_ser_temp = lv_chart_add_series(s_chart, UI_COL_ACCENT, LV_CHART_AXIS_PRIMARY_Y);
    s_ser_hum  = lv_chart_add_series(s_chart, UI_COL_GOOD,   LV_CHART_AXIS_PRIMARY_Y);

    /* 初始全部置为"无点", 等真实数据到达再画 (不显示假波形) */
    lv_chart_set_all_value(s_chart, s_ser_temp, LV_CHART_POINT_NONE);
    lv_chart_set_all_value(s_chart, s_ser_hum,  LV_CHART_POINT_NONE);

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

    /* 时间刻度: 由第一个有效点的采样时刻动态生成 (见 update) */
    s_lbl_time_scale = make_label(meta, ENV_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);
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

    /* ---------- 状态栏: 时间 + 同步 (共享组件) ---------- */
    ui_status_bar_create(scr, UI_SB_LEFT_TIME);

    /* ---------- 顶部三卡 (横向均分) ---------- */
    lv_obj_t *cards_row = make_container(scr);
    lv_obj_set_width(cards_row, LV_PCT(100));
    lv_obj_set_height(cards_row, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(cards_row, 5, 0);
    static lv_coord_t c_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static lv_coord_t c_rows[] = {86, LV_GRID_TEMPLATE_LAST};  /* 温度卡为3行(含体感), 固定行高统一三卡 */
    lv_obj_set_grid_dsc_array(cards_row, c_cols, c_rows);

    lv_obj_t *c1 = stat_card(cards_row, "室内温度", &s_lbl_in_temp,  &s_lbl_in_feel);
    lv_obj_set_grid_cell(c1, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *c2 = stat_card(cards_row, "室内湿度", &s_lbl_in_hum,   NULL);
    lv_obj_set_grid_cell(c2, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);
    lv_obj_t *c3 = stat_card(cards_row, "气压 hPa", &s_lbl_in_press, NULL);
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

/* ------------------------- 数据更新 ------------------------- */
void ui_screen_env_update(const temp_sensor_data_t *env, const weather_storage_t *wx)
{
    char buf[64];
    char num[16];

    /* ================= 顶部三卡 (室内) ================= */
    if (env != NULL) {
        if (!env->is_valid) {
            label_set_if_diff(s_lbl_in_temp,  ENV_PLACEHOLDER);
            label_set_if_diff(s_lbl_in_feel,  ENV_PLACEHOLDER);
            label_set_if_diff(s_lbl_in_hum,   ENV_PLACEHOLDER);
            label_set_if_diff(s_lbl_in_press, ENV_PLACEHOLDER);
            s_have_in_temp = false;
        } else {
            /* 温度 (一位小数) + 体感小字 */
            fmt_1f(num, sizeof(num), env->temperature);
            snprintf(buf, sizeof(buf), "%s°", num);
            label_set_if_diff(s_lbl_in_temp, buf);

            float feel = calc_feels_like(env->temperature, env->humidity);
            fmt_0f(num, sizeof(num), feel);
            snprintf(buf, sizeof(buf), "体感 %s°", num);
            label_set_if_diff(s_lbl_in_feel, buf);

            /* 湿度 (取整 + %) */
            fmt_0f(num, sizeof(num), env->humidity);
            snprintf(buf, sizeof(buf), "%s%%", num);
            label_set_if_diff(s_lbl_in_hum, buf);

            /* 气压 (取整) */
            fmt_0f(num, sizeof(num), env->pressure);
            label_set_if_diff(s_lbl_in_press, num);

            s_last_in_temp = env->temperature;
            s_have_in_temp = true;
        }
    }

    /* ================= 头部: 室外对比 + 温差 ================= */
    if (wx != NULL) {
        if (!wx->is_valid) {
            label_set_if_diff(s_lbl_out_wx,   ENV_PLACEHOLDER);
            label_set_if_diff(s_lbl_out_diff, ENV_PLACEHOLDER);
        } else {
            /* "室外 31° 晴" (现象为空则只显示温度) */
            fmt_0f(num, sizeof(num), wx->temp);
            if (wx->text[0]) {
                snprintf(buf, sizeof(buf), "室外 %s° %s", num, wx->text);
            } else {
                snprintf(buf, sizeof(buf), "室外 %s°", num);
            }
            label_set_if_diff(s_lbl_out_wx, buf);

            /* 温差 = 室外 - 室内 (需要室内温度参与) */
            if (s_have_in_temp) {
                fmt_1f_signed(num, sizeof(num), wx->temp - s_last_in_temp);
                snprintf(buf, sizeof(buf), "%s°", num);
                label_set_if_diff(s_lbl_out_diff, buf);
            } else {
                label_set_if_diff(s_lbl_out_diff, ENV_PLACEHOLDER);
            }
        }
    }

    /* ================= 趋势曲线 =================
     * 曲线完全由 trend 数据驱动 (中间层投递), 不使用传感器实时读数 —— 
     * 实时值跳动频繁, 直接画进曲线会显得毛糙; 采样点由中间层按自己的
     * 节奏整理后再投递, 曲线因此平滑且位置稳定。
     *
     * 落格规则: 横轴固定 24 格 = 最近 24 小时 (最右格 = 最新采样时刻)。
     *           每个点按自己的 hour 字段决定落在哪一格, 而不是按数组
     *           顺序紧挨着排 —— 中途缺采样的时段会留出真正的空档。
     *              slot = (N-1) - ((newest_hour - hour + 24) % 24)
     *           要求投递数组按"由旧到新"排列, 最新点放最后。
     *
     * 量程自适应: 先扫一遍所有有效点求 min/max, 再量化出显示量程,
     *             最后归一化。纯算术, 24 点量级开销可忽略。           */
    {
        static ui_trend_point_t pts[ENV_TREND_N];
        uint8_t n = ui_data_get_trend(pts, ENV_TREND_N);

        const uint8_t last = (uint8_t)(ENV_TREND_N - 1);   /* 最右格 (供刻度用) */

        /* ---- 0) 求最新采样时刻 (最后一个有效点的 hour) ---- */
        bool  have_newest = false;
        uint8_t newest_hour = 0;
        for (uint8_t i = n; i > 0; i--) {
            if (pts[i - 1].valid) {
                newest_hour = (uint8_t)(pts[i - 1].hour % 24u);
                have_newest = true;
                break;
            }
        }

        /* 点 -> 格位; 无采样时刻信息时退化为"按顺序紧排" */
        #define ENV_SLOT_OF(idx)                                                   \
            ((uint8_t)((ENV_TREND_N - 1) - (have_newest                           \
                ? (int)((newest_hour + 24 - (int)(pts[idx].hour % 24u)) % 24u)     \
                : (int)(n - 1u - (idx)))))

        /* ---- ① 扫描有效点求 min/max ---- */
        float t_lo = 0.0f, t_hi = 0.0f, h_lo = 0.0f, h_hi = 0.0f;
        uint16_t cnt_t = 0, cnt_h = 0;

        for (uint8_t i = 0; i < n; i++) {
            if (!pts[i].valid) continue;
            if (cnt_t == 0) { t_lo = t_hi = pts[i].temp; }
            else { if (pts[i].temp < t_lo) t_lo = pts[i].temp;
                   if (pts[i].temp > t_hi) t_hi = pts[i].temp; }
            cnt_t++;

            if (cnt_h == 0) { h_lo = h_hi = pts[i].hum; }
            else { if (pts[i].hum < h_lo) h_lo = pts[i].hum;
                   if (pts[i].hum > h_hi) h_hi = pts[i].hum; }
            cnt_h++;
        }


        /* ---- ② 量化出量程 (湿度硬钳制 0~100%; 温度不限) ---- */
        float t0 = 0.0f, t1 = 1.0f, h0 = 0.0f, h1 = 1.0f;
        if (cnt_t > 0) {
            make_range(t_lo, t_hi, ENV_T_STEP, ENV_T_MINSPAN,
                       -99999.0f, 99999.0f, &t0, &t1);
        }
        if (cnt_h > 0) {
            make_range(h_lo, h_hi, ENV_H_STEP, ENV_H_MINSPAN,
                       0.0f, 100.0f, &h0, &h1);
        }
        float t_span = (t1 > t0) ? (t1 - t0) : 1.0f;   /* 防除零 */
        float h_span = (h1 > h0) ? (h1 - h0) : 1.0f;

        /* ---- ③ 归一化辅助: 物理量 -> 0~100 并钳制 ---- */
        #define ENV_NORM(v, lo, span)                          \
            do {                                               \
                float _tmp = ((v) - (lo)) / (span) * 100.0f;   \
                if (_tmp < 0.0f)   _tmp = 0.0f;                \
                if (_tmp > 100.0f) _tmp = 100.0f;              \
                (v) = _tmp;                                    \
            } while (0)

        /* ---- ④ 先算出两条曲线每个格位的取值 (只算, 先不动控件) ----
         * 空档格统一 LV_CHART_POINT_NONE, 保证缺采样的时段留空 */
        lv_coord_t val_t[ENV_TREND_N];
        lv_coord_t val_h[ENV_TREND_N];
        for (uint8_t i = 0; i < ENV_TREND_N; i++) {
            val_t[i] = LV_CHART_POINT_NONE;
            val_h[i] = LV_CHART_POINT_NONE;
        }

        uint8_t filled = 0;                 /* 已落格的历史点数 (供刻度用) */
        int8_t  left_slot = -1;             /* 最左有效格 */

        for (uint8_t i = 0; i < n; i++) {
            if (!pts[i].valid) continue;

            uint8_t slot = ENV_SLOT_OF(i);
            if (slot >= ENV_TREND_N) continue;      /* 超出 24 小时窗口: 丢弃 */

            float tv = pts[i].temp;
            float hv = pts[i].hum;
            ENV_NORM(tv, t0, t_span);
            ENV_NORM(hv, h0, h_span);
            val_t[slot] = (lv_coord_t)(tv + 0.5f);
            val_h[slot] = (lv_coord_t)(hv + 0.5f);

            filled++;
            if (left_slot < 0 || slot < (uint8_t)left_slot) left_slot = (int8_t)slot;
        }

        /* ---- ⑤ 取值与上次一致就整块跳过, 只有真变了才写控件 + 重绘 ----
         * 趋势数据由中间层每小时才更新一次 (info_push.c: Last_Hour 判据),
         * 而本函数被 500ms 的环境数据节奏调用。此前每次都"清空 48 格 + 重填
         * + lv_chart_refresh()", 而 lv_chart_refresh() 就是
         * lv_obj_invalidate(chart) 整块失效 (约 30k px / 30ms), 于是在环境页
         * 停留时每 0.5s 固定卡一下。这里比对"归一化后的格位取值", 相同即跳过。 */
        static lv_coord_t last_t[ENV_TREND_N];
        static lv_coord_t last_h[ENV_TREND_N];
        static bool       last_valid = false;

        bool chart_same = last_valid;
        if (chart_same) {
            for (uint8_t i = 0; i < ENV_TREND_N; i++) {
                if (val_t[i] != last_t[i] || val_h[i] != last_h[i]) {
                    chart_same = false;
                    break;
                }
            }
        }

        if (!chart_same) {
            for (uint8_t i = 0; i < ENV_TREND_N; i++) {
                lv_chart_set_value_by_id(s_chart, s_ser_temp, i, val_t[i]);
                lv_chart_set_value_by_id(s_chart, s_ser_hum,  i, val_h[i]);
                last_t[i] = val_t[i];
                last_h[i] = val_h[i];
            }
            last_valid = true;
            lv_chart_refresh(s_chart);
        }

        #undef ENV_SLOT_OF
        #undef ENV_NORM

        /* ---- ⑥ 时间刻度: 按数据实际覆盖范围动态生成 ----
         * 最左有效格 -> "最左格 / 1/3 / 2/3 / 现在" 四段, 中间按真实时刻推算 */
        if (s_lbl_time_scale != NULL) {
            if (!have_newest && filled == 0) {
                label_set_if_diff(s_lbl_time_scale, ENV_PLACEHOLDER);
            } else {
                int8_t ls = (left_slot >= 0) ? left_slot : (int8_t)last;
                int span = (int)last - (int)ls;
                if (span <= 0) {
                    /* 只有一个点: 左侧显示它的时刻, 右侧是"现在" */
                    char b1[24];
                    if (have_newest) {
                        snprintf(b1, sizeof(b1), "%d时", (int)(newest_hour));
                    } else {
                        snprintf(b1, sizeof(b1), "%s", ENV_PLACEHOLDER);
                    }
                    char full[64];
                    snprintf(full, sizeof(full), "%s      现在", b1);
                    label_set_if_diff(s_lbl_time_scale, full);
                } else {
                    /* 格位 -> 采样时刻: 每往左一格回溯 1 小时 (跨零点自动回绕) */
                    #define ENV_HOUR_AT(back)  (((int)newest_hour - (back) + 24) % 24)

                    /* 按跨度决定刻度密度, 避免小跨度时出现重复时刻 */
                    char full[96];
                    if (span >= 12) {
                        snprintf(full, sizeof(full), "%d时  %d时  %d时  现在",
                                 ENV_HOUR_AT(span),
                                 ENV_HOUR_AT(span - span / 3),
                                 ENV_HOUR_AT(span - (span * 2) / 3));
                    } else if (span >= 4) {
                        snprintf(full, sizeof(full), "%d时  %d时  现在",
                                 ENV_HOUR_AT(span),
                                 ENV_HOUR_AT(span / 2));
                    } else {
                        /* 跨度很小 (2~3 格): 只标最左格与"现在" */
                        snprintf(full, sizeof(full), "%d时  现在", ENV_HOUR_AT(span));
                    }
                    label_set_if_diff(s_lbl_time_scale, full);

                    #undef ENV_HOUR_AT
                }
            }
        }
    }
}
