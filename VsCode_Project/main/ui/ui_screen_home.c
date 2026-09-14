#include "ui_screen_home.h"
#include "ui_theme.h"

/* ------------------------- 私有句柄 ------------------------- */
static lv_obj_t *s_lbl_h = NULL;      /* 时间-时 */
static lv_obj_t *s_lbl_m = NULL;      /* 时间-分 */
static lv_obj_t *s_lbl_s = NULL;      /* 时间-秒 */
static lv_obj_t *s_alert_pill  = NULL; /* 预警胶囊 */
static lv_obj_t *s_alert_text  = NULL; /* 预警文案 */

/* ------------------------- 小工具 ------------------------- */

/* 创建无样式透明容器 (用于 flex 排版) */
static lv_obj_t *make_container(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    return o;
}

/* 创建文本标签 */
static lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    return lbl;
}

/* 创建深色卡片 (统一卡片样式) */
static lv_obj_t *make_card(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_add_style(card, ui_theme_style_card(), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

/* 右侧窄卡: 标题 + 数值 (+可选小字) */
static void mini_card(lv_obj_t *parent, const char *title, const char *value, const char *small)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);          /* 三卡均分右侧高度 */
    lv_obj_set_style_pad_all(card, 4, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);

    make_label(card, title, UI_FONT_CJK, UI_COL_DIM);
    make_label(card, value, UI_FONT_NUM,  UI_COL_TEXT);
    if (small) {
        make_label(card, small, UI_FONT_CJK, UI_COL_DIM);
    }
}

/* ------------------------- 公开接口 ------------------------- */

lv_obj_t *ui_screen_home_create(void)
{
    /* 屏幕本体: 320x240 横屏逻辑分辨率 */
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_size(scr, 320, 240);
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);

    /* 整页: 垂直 flex, 左右 14px, 顶部 8px, 行距 5px */
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(scr, 14, 0);
    lv_obj_set_style_pad_right(scr, 14, 0);
    lv_obj_set_style_pad_top(scr, 8, 0);
    lv_obj_set_style_pad_row(scr, 5, 0);

    /* ---------- 状态栏: 城市 + 同步状态 ---------- */
    lv_obj_t *status = make_container(scr);
    lv_obj_set_width(status, LV_PCT(100));
    lv_obj_set_height(status, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_label(status, "深圳", UI_FONT_CJK, UI_COL_SUB);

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

    /* ---------- 预警胶囊: 默认隐藏, 无预警不占位 ---------- */
    s_alert_pill = make_container(scr);
    lv_obj_add_style(s_alert_pill, ui_theme_style_card(), 0);
    lv_obj_set_style_bg_color(s_alert_pill, UI_COL_WARN_BG, 0);
    lv_obj_set_style_border_color(s_alert_pill, UI_COL_WARN_BDR, 0);
    lv_obj_set_style_radius(s_alert_pill, 8, 0);
    lv_obj_set_style_pad_top(s_alert_pill, 3, 0);
    lv_obj_set_style_pad_bottom(s_alert_pill, 3, 0);
    lv_obj_set_style_pad_left(s_alert_pill, 12, 0);
    lv_obj_set_style_pad_right(s_alert_pill, 12, 0);
    lv_obj_set_flex_flow(s_alert_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_alert_pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_alert_pill, 6, 0);

    make_label(s_alert_pill, LV_SYMBOL_WARNING, UI_FONT_NUM, UI_COL_WARN_TXT);
    s_alert_text = make_label(s_alert_pill, "台风黄色预警", UI_FONT_CJK, UI_COL_WARN_TXT);
    lv_obj_add_flag(s_alert_pill, LV_OBJ_FLAG_HIDDEN);

    /* ---------- 主体: 左三框 + 右三窄卡 ---------- */
    lv_obj_t *body = make_container(scr);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(body, 8, 0);

    /* ================= 左侧三框 ================= */
    lv_obj_t *left = make_container(body);
    lv_obj_set_width(left, LV_PCT(100));
    lv_obj_set_height(left, LV_PCT(100));
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(left, 6, 0);

    /* 1) 时间框 (最上, 最大, 吃满剩余高度) */
    lv_obj_t *time_box = make_card(left);
    lv_obj_set_width(time_box, LV_PCT(100));
    lv_obj_set_flex_grow(time_box, 1);
    lv_obj_set_style_pad_all(time_box, 4, 0);
    lv_obj_set_flex_flow(time_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(time_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *time_row = make_container(time_box);
    lv_obj_set_width(time_row, LV_SIZE_CONTENT);
    lv_obj_set_height(time_row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(time_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* HH:MM:SS 等权重: 纯数字同字号同亮度, 冒号强调色点缀 */
    s_lbl_h = make_label(time_row, "00", UI_FONT_TIME, UI_COL_TEXT);
    make_label(time_row, ":",  UI_FONT_TIME, UI_COL_ACCENT);
    s_lbl_m = make_label(time_row, "00", UI_FONT_TIME, UI_COL_TEXT);
    make_label(time_row, ":",  UI_FONT_TIME, UI_COL_ACCENT);
    s_lbl_s = make_label(time_row, "00", UI_FONT_TIME, UI_COL_TEXT);

    /* 2) 日期框 */
    lv_obj_t *date_box = make_card(left);
    lv_obj_set_width(date_box, LV_PCT(100));
    lv_obj_set_height(date_box, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(date_box, 6, 0);
    lv_obj_set_style_pad_bottom(date_box, 6, 0);
    lv_obj_set_style_pad_left(date_box, 12, 0);
    lv_obj_set_style_pad_right(date_box, 12, 0);
    lv_obj_set_flex_flow(date_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(date_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);  /* 日期/倒数日水平居中 */
    lv_obj_set_style_pad_row(date_box, 2, 0);

    make_label(date_box, "9月13日 周日",      UI_FONT_CJK, UI_COL_TEXT);
    make_label(date_box, "距国庆还有 18 天",  UI_FONT_CJK, UI_COL_DIM);

    /* 3) 天气框 */
    lv_obj_t *wx_box = make_card(left);
    lv_obj_set_width(wx_box, LV_PCT(100));
    lv_obj_set_height(wx_box, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(wx_box, 6, 0);
    lv_obj_set_style_pad_bottom(wx_box, 6, 0);
    lv_obj_set_style_pad_left(wx_box, 12, 0);
    lv_obj_set_style_pad_right(wx_box, 12, 0);
    lv_obj_set_flex_flow(wx_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(wx_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);  /* 天气信息在框内上部居中 */
    lv_obj_set_style_pad_row(wx_box, 2, 0);

    lv_obj_t *wx1 = make_container(wx_box);
    lv_obj_set_width(wx1, LV_SIZE_CONTENT);
    lv_obj_set_height(wx1, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wx1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wx1, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wx1, 6, 0);
    make_label(wx1, "31°C", UI_FONT_NUM, UI_COL_TEXT);
    make_label(wx1, "晴",   UI_FONT_CJK, UI_COL_SUB);

    lv_obj_t *wx2 = make_container(wx_box);
    lv_obj_set_width(wx2, LV_SIZE_CONTENT);
    lv_obj_set_height(wx2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wx2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wx2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wx2, 3, 0);
    make_label(wx2, "体感 29", UI_FONT_CJK, UI_COL_DIM);
    make_label(wx2, "°C",      UI_FONT_NUM, UI_COL_DIM);   /* ° 由 Montserrat 提供 */
    make_label(wx2, "风 12 km/h", UI_FONT_CJK, UI_COL_DIM);

    /* ================= 右侧三窄卡 (贴右) ================= */
    lv_obj_t *right = make_container(body);
    lv_obj_set_width(right, 100);
    lv_obj_set_height(right, LV_PCT(100));
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(right, 6, 0);

    mini_card(right, "室内温度", "26.5°C",    NULL);
    mini_card(right, "湿度/气压", "58% / 1012", "hPa");
    mini_card(right, "明日",     "30° / 24°", "雷阵雨 40%");

    return scr;
}

/* 等权重时间更新: 三段标签 + 冒号(已静态创建, 高亮色) */
void ui_screen_home_set_time(lv_obj_t *scr, uint8_t h, uint8_t m, uint8_t s)
{
    (void)scr;
    char buf[8];
    lv_snprintf(buf, sizeof(buf), "%02u", (unsigned)h); lv_label_set_text(s_lbl_h, buf);
    lv_snprintf(buf, sizeof(buf), "%02u", (unsigned)m); lv_label_set_text(s_lbl_m, buf);
    lv_snprintf(buf, sizeof(buf), "%02u", (unsigned)s); lv_label_set_text(s_lbl_s, buf);
}

/* 预警: NULL 隐藏(不占位), 文本显示 */
void ui_screen_home_show_alert(lv_obj_t *scr, const char *event)
{
    (void)scr;
    if (event == NULL) {
        lv_obj_add_flag(s_alert_pill, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_label_set_text(s_alert_text, event);
        lv_obj_clear_flag(s_alert_pill, LV_OBJ_FLAG_HIDDEN);
    }
}




