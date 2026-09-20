#include "ui_screen_home.h"
#include "ui_theme.h"
#include "ui_status_bar.h"
#include "ui_calendar_marks.h"

#include <stdio.h>
#include <string.h>

/* =========================================================================
 * 主界面实现 (见 ui_screen_home.h)
 * - 所有控件句柄静态保存, 供 ui_screen_home_update_* 定向刷新
 * - 显示格式化(拼接/取整/占位 "--")属于展示逻辑, 全部在本文件内完成
 * - 无效数据(is_valid=false)统一降级为 "--", 不残留旧值
 * ========================================================================= */

#define HOME_PLACEHOLDER  "--"

/* ------------------------- 私有句柄 ------------------------- */
/* 状态栏 */
static lv_obj_t *s_status = NULL;

/* 时间 */
static lv_obj_t *s_lbl_h = NULL;
static lv_obj_t *s_lbl_m = NULL;
static lv_obj_t *s_lbl_s = NULL;
static lv_obj_t *s_lbl_ap = NULL;    /* AM/PM 小标签 (仅 12 小时制可见) */

/* 12/24 小时制 (由 ui_data 层下发; 默认 24 小时制, 与 ui_data.c 初值一致) */
static bool      s_hour24 = true;
static struct tm s_last_time;             /* 最近一次时间, 供切换制式时重刷 */
static bool      s_has_time = false;

/* 日期 / 倒数 */
static lv_obj_t *s_lbl_date = NULL;
static lv_obj_t *s_lbl_count = NULL;

/* 天气框 */
static lv_obj_t *s_lbl_wx_temp = NULL;
static lv_obj_t *s_lbl_wx_text = NULL;
static lv_obj_t *s_lbl_wx_feel = NULL;
static lv_obj_t *s_lbl_wx_wind = NULL;

/* 右侧三窄卡: 每卡 = 标题 + 数值 + (可选)小字 */
typedef struct {
    lv_obj_t *title;
    lv_obj_t *value;
    lv_obj_t *small;
} mini_card_t;

static mini_card_t s_card_env_temp;     /* 室内温度        */
static mini_card_t s_card_env_hum;      /* 湿度 / 气压     */
static mini_card_t s_card_forecast;     /* 明日            */

/* 预警胶囊 */
static lv_obj_t *s_alert_pill = NULL;
static lv_obj_t *s_alert_text = NULL;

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

/* 文本差异更新 (避免无变化时触发控件失效重绘) */
static void label_set_if_diff(lv_obj_t *lbl, const char *text)
{
    if (lbl == NULL || text == NULL) return;
    const char *cur = lv_label_get_text(lbl);
    if (cur == NULL || strcmp(cur, text) != 0) {
        lv_label_set_text(lbl, text);
    }
}

/* 浮点数值 -> 文本 (LVGL 自带 fmt 未启用浮点, 这里用 C 库 snprintf)
 * 说明: 直接 snprintf("%.1f") 时 GCC 按 float 最坏情况(约 310 字节)估算输出
 *       长度, 在 -Wformat-truncation 下必然告警。故先把量程钳制到 ±9999,
 *       再用整数方式组装 —— 输出长度完全可控(最多 8 字符), 告警消除,
 *       且实际不会发生截断。量程对本项目的气象/环境数据足够。 */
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

/* 取整数值 -> 文本 (同样钳制量程, 输出长度可控) */
static void fmt_0f(char *buf, size_t n, float v)
{
    if (v >  9999.0f) v =  9999.0f;
    if (v < -9999.0f) v = -9999.0f;
    int iv = (int)(v + (v >= 0.0f ? 0.5f : -0.5f));
    snprintf(buf, n, "%d", iv);
}

/* 右侧窄卡: 标题 + 数值 (+可选小字), 句柄回传 */
static void mini_card(lv_obj_t *parent, const char *title, const char *value, const char *small,
                      mini_card_t *out)
{
    lv_obj_t *card = make_card(parent);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);          /* 三卡均分右侧高度 */
    lv_obj_set_style_pad_all(card, 4, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 2, 0);

    lv_obj_t *t = make_label(card, title, UI_FONT_CJK, UI_COL_DIM);
    lv_obj_t *v = make_label(card, value, UI_FONT_NUM,  UI_COL_TEXT);
    lv_obj_t *s = NULL;
    if (small != NULL) {
        s = make_label(card, small, UI_FONT_CJK, UI_COL_DIM);
    }

    if (out != NULL) {
        out->title = t;
        out->value = v;
        out->small = s;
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

    /* ---------- 状态栏: 城市(左) + 同步(右) ---------- */
    s_status = ui_status_bar_create(scr, UI_SB_LEFT_CITY);

    /* ---------- 预警胶囊: 浮动层, 默认隐藏不占位 ---------- */
    s_alert_pill = make_container(scr);
    lv_obj_add_style(s_alert_pill, ui_theme_style_card(), 0);
    lv_obj_set_style_bg_color(s_alert_pill, UI_COL_WARN_BG, 0);
    lv_obj_set_style_border_color(s_alert_pill, UI_COL_WARN_BDR, 0);
    lv_obj_set_style_radius(s_alert_pill, LV_RADIUS_CIRCLE, 0);  /* 真胶囊圆角 */
    lv_obj_set_style_border_width(s_alert_pill, 2, 0);           /* 边框加粗, 等级色由 update_alert 设置 */
    lv_obj_set_style_pad_top(s_alert_pill, 1, 0);
    lv_obj_set_style_pad_bottom(s_alert_pill, 1, 0);
    lv_obj_set_style_pad_left(s_alert_pill, 8, 0);
    lv_obj_set_style_pad_right(s_alert_pill, 8, 0);
    lv_obj_set_flex_flow(s_alert_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_alert_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    /* 固定尺寸 120x22: 宽≠高且写死, 必然为枕头形胶囊, 绝不可能是圆形 */
    lv_obj_set_size(s_alert_pill, 120, 25);
    lv_obj_set_style_pad_column(s_alert_pill, 4, 0);

    make_label(s_alert_pill, LV_SYMBOL_WARNING, UI_FONT_NUM, UI_COL_WARN_TXT);
    s_alert_text = make_label(s_alert_pill, "", UI_FONT_CJK, UI_COL_WARN_TXT);
    /* 固定文本宽84(~6汉字)+居中+单行截断: 胶囊总宽≈120px, 高≈23px, 远小于时间框 */
    lv_obj_set_width(s_alert_text, 84);
    lv_obj_set_style_text_align(s_alert_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_alert_text, LV_LABEL_LONG_CLIP);

    /* 浮动层(方案A): 不参与 flex 布局, 显示/隐藏不会挤压其他元素;
     * 悬浮于顶部状态栏条带中央, 并置顶显示盖住下层 */
    lv_obj_add_flag(s_alert_pill, LV_OBJ_FLAG_FLOATING);
    lv_obj_align(s_alert_pill, LV_ALIGN_TOP_MID, 0, -4);
    lv_obj_move_foreground(s_alert_pill);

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

    /* HH:MM:SS 等权重: 纯数字同字号同亮度, 冒号强调色点缀
     * 关键1: Montserrat 数字非等宽, 内容宽度标签会使时间每秒整体平移 -> 固定字位宽度+居中
     * 关键2: 40号时时间行总宽190px > 左列可用174px, 超容器后文本异常换行竖排;
     *       改用 32 号(总宽~156px)正好容纳, 再显式 CLIP 强制禁止标签内换行(双保险)
     * 注意: 量宽用 lv_txt_get_width, 不能用 lv_txt_get_size(max_width=0) 会退化成单字符宽 */
    lv_coord_t digit_w = lv_txt_get_width("88", 2, UI_FONT_TIME, 0, LV_TEXT_FLAG_NONE);   /* 两位数最宽格宽 */
    lv_coord_t colon_w = lv_txt_get_width(":", 1, UI_FONT_TIME, 0, LV_TEXT_FLAG_NONE) + 8; /* 冒号格宽(左右各留4px) */

    s_lbl_h = make_label(time_row, "--", UI_FONT_TIME, UI_COL_TEXT);
    lv_obj_set_width(s_lbl_h, digit_w);
    lv_obj_set_style_text_align(s_lbl_h, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_lbl_h, LV_LABEL_LONG_CLIP);   /* 禁止标签内换行 */
    lv_obj_set_style_flex_grow(s_lbl_h, 0, 0);
    lv_obj_t *colon1 = make_label(time_row, ":", UI_FONT_TIME, UI_COL_ACCENT);
    lv_obj_set_width(colon1, colon_w);
    lv_obj_set_style_text_align(colon1, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(colon1, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_flex_grow(colon1, 0, 0);
    s_lbl_m = make_label(time_row, "--", UI_FONT_TIME, UI_COL_TEXT);
    lv_obj_set_width(s_lbl_m, digit_w);
    lv_obj_set_style_text_align(s_lbl_m, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_lbl_m, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_flex_grow(s_lbl_m, 0, 0);
    lv_obj_t *colon2 = make_label(time_row, ":", UI_FONT_TIME, UI_COL_ACCENT);
    lv_obj_set_width(colon2, colon_w);
    lv_obj_set_style_text_align(colon2, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(colon2, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_flex_grow(colon2, 0, 0);
    s_lbl_s = make_label(time_row, "--", UI_FONT_TIME, UI_COL_TEXT);
    lv_obj_set_width(s_lbl_s, digit_w);
    lv_obj_set_style_text_align(s_lbl_s, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_lbl_s, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_flex_grow(s_lbl_s, 0, 0);

    /* AM/PM 小标签: 仅 12 小时制显示。
     * 加 LV_OBJ_FLAG_FLOATING 让它完全不参与 flex 布局 (lv_flex.c 会跳过),
     * 因此既不会挤动时间行、也不改变 time_box 的高度;
     * 位置用对齐方式贴在卡片右上角, 与时间行同在一张卡片内。 */
    s_lbl_ap = make_label(time_box, "PM", UI_FONT_NUM, UI_COL_SUB);
    lv_obj_add_flag(s_lbl_ap, LV_OBJ_FLAG_FLOATING);
    lv_obj_align(s_lbl_ap, LV_ALIGN_TOP_RIGHT, -8, 2);
    lv_obj_add_flag(s_lbl_ap, LV_OBJ_FLAG_HIDDEN);   /* 默认 24 小时制: 隐藏 */

    /* 2) 日期框 */
    lv_obj_t *date_box = make_card(left);
    lv_obj_set_width(date_box, LV_PCT(100));
    lv_obj_set_height(date_box, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(date_box, 6, 0);
    lv_obj_set_style_pad_bottom(date_box, 6, 0);
    lv_obj_set_style_pad_left(date_box, 12, 0);
    lv_obj_set_style_pad_right(date_box, 12, 0);
    lv_obj_set_flex_flow(date_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(date_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(date_box, 2, 0);

    s_lbl_date = make_label(date_box, HOME_PLACEHOLDER, UI_FONT_CJK, UI_COL_TEXT);
    s_lbl_count = make_label(date_box, HOME_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    /* 3) 天气框 */
    lv_obj_t *wx_box = make_card(left);
    lv_obj_set_width(wx_box, LV_PCT(100));
    lv_obj_set_height(wx_box, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(wx_box, 6, 0);
    lv_obj_set_style_pad_bottom(wx_box, 6, 0);
    lv_obj_set_style_pad_left(wx_box, 12, 0);
    lv_obj_set_style_pad_right(wx_box, 12, 0);
    lv_obj_set_flex_flow(wx_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(wx_box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(wx_box, 2, 0);

    lv_obj_t *wx1 = make_container(wx_box);
    lv_obj_set_width(wx1, LV_SIZE_CONTENT);
    lv_obj_set_height(wx1, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wx1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wx1, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wx1, 6, 0);
    s_lbl_wx_temp = make_label(wx1, HOME_PLACEHOLDER, UI_FONT_NUM, UI_COL_TEXT);
    s_lbl_wx_text = make_label(wx1, HOME_PLACEHOLDER, UI_FONT_CJK, UI_COL_SUB);

    lv_obj_t *wx2 = make_container(wx_box);
    lv_obj_set_width(wx2, LV_SIZE_CONTENT);
    lv_obj_set_height(wx2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wx2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wx2, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wx2, 3, 0);
    s_lbl_wx_feel = make_label(wx2, HOME_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);
    s_lbl_wx_wind = make_label(wx2, HOME_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    /* ================= 右侧三窄卡 ================= */
    lv_obj_t *right = make_container(body);
    lv_obj_set_width(right, 100);
    lv_obj_set_height(right, LV_PCT(100));
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(right, 6, 0);

    mini_card(right, "室内温度", HOME_PLACEHOLDER, NULL,     &s_card_env_temp);
    mini_card(right, "湿度/气压", HOME_PLACEHOLDER, "hPa",   &s_card_env_hum);
    mini_card(right, "明日",     HOME_PLACEHOLDER, HOME_PLACEHOLDER, &s_card_forecast);   /* 小字=明日现象+降水概率 */

    return scr;
}

/* ------------------------- 数据更新: 时间 ------------------------- */
/* 时间框 + 日期行 + 周末红 + 节假日倒数 */
void ui_screen_home_update_time(const struct tm *t)
{
    if (t == NULL) return;

    /* 缓存时间: 切换 12/24 制式时据此重刷 (见 ui_screen_home_set_hour24) */
    s_last_time = *t;
    s_has_time  = true;

    /* 时间三段 (HH / MM / SS 等权重)
     *   24 小时制 -> 小时取 tm_hour, 隐藏 AM/PM
     *   12 小时制 -> 小时换算为 1~12, 并显示 AM/PM 小标签
     * 12 制的换算是标准 24->12: 0 点 = 12 AM, 12 点 = 12 PM,
     * 其余 13~23 点减去 12 */
    int hh = t->tm_hour;
    if (!s_hour24) {
        hh = t->tm_hour % 12;
        if (hh == 0) hh = 12;
    }

    char buf[16];      /* 需容纳 %02d 的最坏输出(11 字节) */
    snprintf(buf, sizeof(buf), "%02d", hh);         label_set_if_diff(s_lbl_h, buf);
    snprintf(buf, sizeof(buf), "%02d", t->tm_min);  label_set_if_diff(s_lbl_m, buf);
    snprintf(buf, sizeof(buf), "%02d", t->tm_sec);  label_set_if_diff(s_lbl_s, buf);

    /* AM/PM 小标签: 仅 12 小时制显示 (FLOATING, 不占布局空间) */
    if (s_lbl_ap != NULL) {
        label_set_if_diff(s_lbl_ap, (t->tm_hour < 12) ? "AM" : "PM");
        if (s_hour24) lv_obj_add_flag(s_lbl_ap, LV_OBJ_FLAG_HIDDEN);
        else          lv_obj_clear_flag(s_lbl_ap, LV_OBJ_FLAG_HIDDEN);
    }

    /* 日期行: "9月13日 周日" */
    static const char *const wd[7] = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" };
    int w = t->tm_wday;
    if (w < 0 || w > 6) w = 0;

    char dbuf[48];
    snprintf(dbuf, sizeof(dbuf), "%d月%d日 %s", t->tm_mon + 1, t->tm_mday, wd[w]);
    label_set_if_diff(s_lbl_date, dbuf);

    /* 周末用节日红, 工作日恢复主文字色 */
    lv_obj_set_style_text_color(s_lbl_date,
                                (w == 0 || w == 6) ? UI_COL_HOLIDAY : UI_COL_TEXT, 0);

    /* 倒数行: 复用 ui_calendar_marks 的节日算法 (最多取 2 条, 主页只显示第一条) */
    cal_holiday_item_t marks[2];
    uint8_t n = cal_marks_get((uint8_t)(t->tm_mon + 1), (uint8_t)t->tm_mday, marks);
    if (n >= 1) {
        char cbuf[96];
        if (marks[0].days_until == 0) {
            snprintf(cbuf, sizeof(cbuf), "今日 · %s", marks[0].name);
        } else {
            snprintf(cbuf, sizeof(cbuf), "距%s还有 %d 天", marks[0].name, (int)marks[0].days_until);
        }
        label_set_if_diff(s_lbl_count, cbuf);
    } else {
        label_set_if_diff(s_lbl_count, HOME_PLACEHOLDER);
    }
}

/* 设置 12/24 小时制 (供 ui_data 层在设置变化时下发)
 *   hour24 : true = 24 小时制, false = 12 小时制
 * 制式变化时用缓存的时间立即重刷一次 (数字与 AM/PM 一并更新);
 * 时间尚未就绪(未收到过 tm)时只记录设置, 等 update_time 首次调用时生效。 */
void ui_screen_home_set_hour24(bool hour24)
{
    if (s_hour24 == hour24) return;
    s_hour24 = hour24;
    if (s_has_time) ui_screen_home_update_time(&s_last_time);
}

/* ------------------------- 数据更新: 天气 ------------------------- */
void ui_screen_home_update_weather(const weather_storage_t *wx)
{
    if (wx == NULL) return;

    if (!wx->is_valid) {
        label_set_if_diff(s_lbl_wx_temp, HOME_PLACEHOLDER);
        label_set_if_diff(s_lbl_wx_text, HOME_PLACEHOLDER);
        label_set_if_diff(s_lbl_wx_feel, HOME_PLACEHOLDER);
        label_set_if_diff(s_lbl_wx_wind, HOME_PLACEHOLDER);
        return;
    }

    char buf[48];
    char num[16];

    /* 温度: 取整 + °C */
    fmt_0f(num, sizeof(num), wx->temp);
    snprintf(buf, sizeof(buf), "%s°C", num);
    label_set_if_diff(s_lbl_wx_temp, buf);

    /* 现象 */
    label_set_if_diff(s_lbl_wx_text, wx->text[0] ? wx->text : HOME_PLACEHOLDER);

    /* 体感: "体感 29°" */
    fmt_0f(num, sizeof(num), wx->feels_like);
    snprintf(buf, sizeof(buf), "体感 %s°", num);
    label_set_if_diff(s_lbl_wx_feel, buf);

    /* 风: "风 12 km/h" */
    fmt_0f(num, sizeof(num), wx->wind_speed);
    snprintf(buf, sizeof(buf), "风 %s km/h", num);
    label_set_if_diff(s_lbl_wx_wind, buf);
}

/* ------------------------- 数据更新: 室内环境 ------------------------- */
void ui_screen_home_update_env(const temp_sensor_data_t *env)
{
    if (env == NULL) return;

    if (!env->is_valid) {
        label_set_if_diff(s_card_env_temp.value, HOME_PLACEHOLDER);
        label_set_if_diff(s_card_env_hum.value,  HOME_PLACEHOLDER);
        return;
    }

    char buf[48];   /* 需容纳 "%s%% / %s" 的最坏组合 */
    char num[16];

    /* 卡1: 室内温度 (保留一位小数) -> "26.5°C" */
    fmt_1f(num, sizeof(num), env->temperature);
    snprintf(buf, sizeof(buf), "%s°C", num);
    label_set_if_diff(s_card_env_temp.value, buf);

    /* 卡2: 湿度 / 气压 -> "58% / 1012" (气压取整) */
    char hum[16];
    char pre[16];
    fmt_0f(hum, sizeof(hum), env->humidity);
    fmt_0f(pre, sizeof(pre), env->pressure);
    snprintf(buf, sizeof(buf), "%s%% / %s", hum, pre);
    label_set_if_diff(s_card_env_hum.value, buf);
}

/* ------------------------- 数据更新: 明日预报 ------------------------- */
void ui_screen_home_update_forecast(const weather_daily_forecast_t *fc)
{
    if (fc == NULL) return;

    if (!fc->is_valid) {
        label_set_if_diff(s_card_forecast.value, HOME_PLACEHOLDER);
        if (s_card_forecast.small != NULL) {
            label_set_if_diff(s_card_forecast.small, HOME_PLACEHOLDER);
        }
        return;
    }

    /* 数值: "30° / 24°" —— temp_max/temp_min 是字符串, 直接拼接 */
    char buf[48];
    const char *tmax = fc->temp_max[0] ? fc->temp_max : "-";
    const char *tmin = fc->temp_min[0] ? fc->temp_min : "-";
    snprintf(buf, sizeof(buf), "%s° / %s°", tmax, tmin);
    label_set_if_diff(s_card_forecast.value, buf);

    /* 小字: "雷阵雨 40%" */
    if (s_card_forecast.small != NULL) {
        const char *txt = fc->text_day[0] ? fc->text_day : "-";
        const char *pop = fc->pop[0] ? fc->pop : "--";
        snprintf(buf, sizeof(buf), "%s %s%%", txt, pop);
        label_set_if_diff(s_card_forecast.small, buf);
    }
}

/* ------------------------- 数据更新: 预警胶囊 ------------------------- */
void ui_screen_home_update_alert(const weather_alert_storage_t *al)
{
    if (al == NULL) return;

    /* 无有效预警: 隐藏且不占位 */
    if (!al->is_valid || al->count == 0U) {
        lv_obj_add_flag(s_alert_pill, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    /* 取第一条预警的标题 (event_name 优先, 回退 headline) */
    const weather_alert_item_storage_t *it = &al->items[0];
    const char *txt = it->event_name[0] ? it->event_name : it->headline;

    /* 预警级别 -> 配色 (yellow/orange/red/blue, 大小写不敏感; 表驱动, 与天气页共用) */
    ui_alert_colors_t ac;
    if (!ui_alert_color_get(it->color_code, &ac)) {
        /* 未知等级: 回退默认琥珀 */
        ac.txt = UI_COL_WARN_TXT;
        ac.bg  = UI_COL_WARN_BG;
        ac.bdr = UI_COL_WARN_BDR;
    }
    lv_color_t txt_col = ac.txt;
    lv_color_t bg_col  = ac.bg;
    lv_color_t bdr_col = ac.bdr;

    lv_obj_set_style_bg_color(s_alert_pill, bg_col, 0);
    lv_obj_set_style_border_color(s_alert_pill, bdr_col, 0);

    /* 全部子标签一起换色 (图标 + 文字) */
    uint32_t nchild = lv_obj_get_child_cnt(s_alert_pill);
    for (uint32_t i = 0; i < nchild; i++) {
        lv_obj_t *ch = lv_obj_get_child(s_alert_pill, i);
        if (ch != NULL) lv_obj_set_style_text_color(ch, txt_col, 0);
    }

    label_set_if_diff(s_alert_text, txt[0] ? txt : HOME_PLACEHOLDER);
    /* 显示时再次置顶并钉位: 悬浮于屏幕顶端空隙, 不受布局影响, 且确保盖在下层之上 */
    lv_obj_move_foreground(s_alert_pill);
    lv_obj_align(s_alert_pill, LV_ALIGN_TOP_MID, 0, -4);
    lv_obj_clear_flag(s_alert_pill, LV_OBJ_FLAG_HIDDEN);
}















