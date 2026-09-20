#include "ui_screen_alert.h"
#include "ui_theme.h"

#include <stdio.h>

/* =========================================================================
 * 提示层实现 (见 ui_screen_alert.h)
 * 结构: 全屏半透明遮罩(拦截触摸) -> 居中卡片(标题/大字/副文本/按钮行)
 * ========================================================================= */

/* ------------------------- 私有句柄 ------------------------- */
static lv_obj_t *s_overlay  = NULL;   /* 全屏半透明遮罩 (拦截触摸) */
static lv_obj_t *s_card     = NULL;   /* 居中卡片 */
static lv_obj_t *s_title    = NULL;   /* 顶部小标签 (来源) */
static lv_obj_t *s_main     = NULL;   /* 大字行 (时间/数字) */
static lv_obj_t *s_sub      = NULL;   /* 副文本 */
static lv_obj_t *s_btn1     = NULL;   /* 按钮1 (主/填充) */
static lv_obj_t *s_btn2     = NULL;   /* 按钮2 (次/描边) */
static lv_obj_t *s_btn1_lbl = NULL;
static lv_obj_t *s_btn2_lbl = NULL;

static ui_alert_kind_t  s_kind         = UI_ALERT_KIND_NONE;
static ui_action_type_t s_btn1_action  = UI_ACTION_NONE;
static ui_action_type_t s_btn2_action  = UI_ACTION_NONE;
static int32_t          s_btn1_arg     = 0;
static int32_t          s_btn2_arg     = 0;

/* 来源 -> 标题配色 (闹钟蓝 / 倒计时绿 / 番茄琥珀) */
static lv_color_t kind_color(ui_alert_kind_t k)
{
    switch (k) {
    case UI_ALERT_KIND_ALARM:     return UI_COL_HOL_TXT;   /* 亮蓝 */
    case UI_ALERT_KIND_COUNTDOWN: return UI_COL_GOOD;      /* 亮绿 */
    case UI_ALERT_KIND_POMO:      return UI_COL_WARN_TXT;  /* 琥珀 */
    default:                      return UI_COL_ACCENT;    /* 青蓝 */
    }
}

/* 创建按钮; 标签句柄经 lbl_out 返回 (show() 里改动文案用) */
static lv_obj_t *make_btn(lv_obj_t *parent, const char *label, bool primary, lv_obj_t **lbl_out)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_height(btn, 40);
    lv_obj_set_width(btn, LV_PCT(45));
    lv_obj_set_style_radius(btn, 20, 0);
    lv_obj_set_style_pad_left(btn, 10, 0);
    lv_obj_set_style_pad_right(btn, 10, 0);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_TRANSP, 0);

    if (primary) {
        lv_obj_set_style_bg_color(btn, UI_COL_ACCENT, 0);
        lv_obj_set_style_bg_color(btn, lv_color_darken(UI_COL_ACCENT, LV_OPA_20), LV_STATE_PRESSED);
    }
    else {
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, UI_COL_BORDER, 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_COVER, 0);
    }

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, label);
    lv_obj_set_style_text_font(lbl, UI_FONT_CJK, 0);
    lv_obj_set_style_text_color(lbl, primary ? UI_COL_BG : UI_COL_SUB, 0);
    lv_obj_center(lbl);

    if (lbl_out) *lbl_out = lbl;
    return btn;
}

/* 按钮点击: 关闭提示 + 沿操作通道上报 (UI_ACTION_NONE 只关闭) */
static void on_btn_clicked(lv_event_t *e)
{
    lv_obj_t        *btn = lv_event_get_target(e);
    ui_action_type_t act = (btn == s_btn1) ? s_btn1_action : s_btn2_action;
    int32_t          arg = (btn == s_btn1) ? s_btn1_arg   : s_btn2_arg;

    ui_alert_hide();
    if (act != UI_ACTION_NONE) {
        ui_data_post_action(act, arg, 0, 0);
    }
}

void ui_alert_init(void)
{
    if (s_overlay != NULL) return;

    /* 遮罩: 全屏半透明黑, 拦截下层触摸 (CLICKABLE 且无回调 = 吞掉触摸) */
    s_overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_70, 0);
    lv_obj_set_style_radius(s_overlay, 0, 0);
    lv_obj_set_style_border_opa(s_overlay, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(s_overlay, 0, 0);
    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    /* 居中卡片 */
    s_card = lv_obj_create(s_overlay);
    lv_obj_add_style(s_card, ui_theme_style_card(), 0);
    lv_obj_set_size(s_card, LV_PCT(78), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(s_card, 14, 0);
    lv_obj_set_style_pad_all(s_card, 16, 0);
    lv_obj_set_style_pad_row(s_card, 10, 0);
    lv_obj_clear_flag(s_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(s_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    s_title = lv_label_create(s_card);
    lv_obj_set_style_text_font(s_title, UI_FONT_CJK, 0);
    lv_obj_set_style_text_color(s_title, UI_COL_SUB, 0);

    s_main = lv_label_create(s_card);
    lv_obj_set_style_text_font(s_main, UI_FONT_GIANT, 0);
    lv_obj_set_style_text_color(s_main, UI_COL_TEXT, 0);

    s_sub = lv_label_create(s_card);
    lv_obj_set_style_text_font(s_sub, UI_FONT_CJK, 0);
    lv_obj_set_style_text_color(s_sub, UI_COL_DIM, 0);

    /* 按钮行 */
    lv_obj_t *btns = lv_obj_create(s_card);
    lv_obj_remove_style_all(btns);
    lv_obj_set_width(btns, LV_PCT(100));
    lv_obj_set_height(btns, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btns, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btns, 8, 0);

    s_btn1 = make_btn(btns, "", true,  &s_btn1_lbl);
    lv_obj_add_event_cb(s_btn1, on_btn_clicked, LV_EVENT_CLICKED, NULL);
    s_btn2 = make_btn(btns, "", false, &s_btn2_lbl);
    lv_obj_add_event_cb(s_btn2, on_btn_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_align(s_card, LV_ALIGN_CENTER, 0, 0);
}

void ui_alert_show(ui_alert_kind_t kind,
                   const char *title, const char *main, const char *sub,
                   const char *btn1_label, ui_action_type_t btn1_action, int32_t btn1_arg,
                   const char *btn2_label, ui_action_type_t btn2_action, int32_t btn2_arg)
{
    if (s_overlay == NULL) return;

    s_kind = kind;
    lv_obj_set_style_text_color(s_title, kind_color(kind), 0);

    if (title != NULL) lv_label_set_text(s_title, title);
    if (main  != NULL) lv_label_set_text(s_main,  main);
    if (sub   != NULL) lv_label_set_text(s_sub,   sub);

    s_btn1_action = btn1_action; s_btn1_arg = btn1_arg;
    s_btn2_action = btn2_action; s_btn2_arg = btn2_arg;

    if (btn1_label != NULL) {
        lv_label_set_text(s_btn1_lbl, btn1_label);
        lv_obj_clear_flag(s_btn1, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_add_flag(s_btn1, LV_OBJ_FLAG_HIDDEN);
    }
    if (btn2_label != NULL) {
        lv_label_set_text(s_btn2_lbl, btn2_label);
        lv_obj_clear_flag(s_btn2, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_add_flag(s_btn2, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_overlay);
}

/* =========================================================================
 * 三种提示的专用弹出接口 (声明与说明见 ui_screen_alert.h)
 * 内部统一转调 ui_alert_show(), 好处是调用方不必记一长串可选参数,
 * 也不会把"哪个动作带什么参数"写错 —— 这些细节都收敛在这里。
 * ========================================================================= */

/* 闹钟响铃: 主按钮"再睡 N 分"(贪睡), 次按钮"停止" */
void ui_alert_show_alarm(const char *time_text, const char *sub_text,
                         int32_t alarm_index, int32_t snooze_min)
{
    if (snooze_min <= 0) snooze_min = UI_ALERT_SNOOZE_DEFAULT_MIN;

    char snooze_label[24];
    snprintf(snooze_label, sizeof(snooze_label), "再睡 %d 分", (int)snooze_min);

    /* 主按钮放"贪睡"(大多数场景下用户想再睡一会儿), 次按钮放"停止" */
    ui_alert_show(UI_ALERT_KIND_ALARM,
                  "闹钟",
                  time_text, sub_text,
                  snooze_label, UI_ACTION_ALARM_SNOOZE, snooze_min,
                  "停止",       UI_ACTION_ALARM_STOP,   alarm_index);
}

/* 倒计时结束: 单个"知道了"按钮 */
void ui_alert_show_countdown(const char *time_text, const char *sub_text)
{
    ui_alert_show(UI_ALERT_KIND_COUNTDOWN,
                  "倒计时",
                  time_text, sub_text,
                  "知道了", UI_ACTION_COUNTDOWN_DISMISS, 0,
                  NULL,     UI_ACTION_NONE,              0);
}

/* 番茄钟阶段切换: 提醒进入下一阶段 (中间层已自动开始下一阶段)
 * 注意: 本提示**只做通知**, 按钮为纯关闭 (UI_ACTION_NONE), 不上报任何动作。
 *       原因是阶段切换发生在"运行中", 若上报 POMO_DISMISS, 中间层会清空
 *       工作/休息/轮次等字段, 把正在跑的番茄钟直接终止。
 *       整轮结束提示 (ui_alert_show_pomo_done) 不受影响, 仍上报 POMO_DISMISS。 */
void ui_alert_show_pomo_phase(const char *time_text, const char *sub_text)
{
    ui_alert_show(UI_ALERT_KIND_POMO,
                  "番茄钟",
                  time_text, sub_text,
                  "知道了", UI_ACTION_NONE, 0,
                  NULL,     UI_ACTION_NONE, 0);
}

/* 番茄钟整轮完成 */
void ui_alert_show_pomo_done(uint8_t done_count, const char *sub_text)
{
    /* 未自定义副文本时, 用完成数自动生成一句 */
    char auto_sub[40];
    const char *sub = sub_text;
    if (sub == NULL) {
        snprintf(auto_sub, sizeof(auto_sub), "今日已完成 %u 个番茄", (unsigned)done_count);
        sub = auto_sub;
    }

    ui_alert_show(UI_ALERT_KIND_POMO,
                  "番茄钟",
                  "完成", sub,
                  "知道了", UI_ACTION_POMO_DISMISS, 0,
                  NULL,     UI_ACTION_NONE,         0);
}

void ui_alert_hide(void)
{
    if (s_overlay != NULL) lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
}

bool ui_alert_is_visible(void)
{
    return (s_overlay != NULL) ? !lv_obj_has_flag(s_overlay, LV_OBJ_FLAG_HIDDEN) : false;
}