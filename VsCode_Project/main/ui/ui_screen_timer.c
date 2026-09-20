#include "ui_screen_timer.h"
#include "ui_theme.h"

#include <stdio.h>
#include <string.h>

/* =========================================================================
 * 计时页实现 (见 ui_screen_timer.h)
 * 结构: 分段指示器(固定) + 横向轮播容器(三模式面板, 左右滑动切换)
 * ========================================================================= */

/* ------------------------- 布局常量 ------------------------- */
#define TIMER_PANE_W   212      /* 内容宽: 240 - 左右 14*2 */
#define TIMER_PANE_H   274      /* 轮播区高: 320 - 顶4 - 指示器28 - 间距6 - 底部留白8 */

#define TIMER_PLACEHOLDER  "--"

/* ------------------------- 私有句柄 ------------------------- */
static lv_obj_t *s_hcar   = NULL;                        /* 横向轮播容器 (三模式) */
static lv_obj_t *s_ind[3] = {NULL, NULL, NULL};          /* 分段指示器三格 */

/* ---- 模式① 闹钟 ---- */
static lv_obj_t *s_al_next_time = NULL;   /* "07 : 30" 下一个闹钟时刻 */
static lv_obj_t *s_al_next_info = NULL;   /* "工作日 · 还有 8 小时" */
static lv_obj_t *s_al_row[UI_ALARM_MAX] = {NULL, NULL, NULL}; /* 列表三行文字 */
static lv_obj_t *s_al_sw[UI_ALARM_MAX]  = {NULL, NULL, NULL}; /* 每行右侧开关 */
static bool      s_al_sw_guard = false;   /* 程序化改开关状态时屏蔽回调 */
static lv_obj_t *s_al_add_btn = NULL;   /* "＋ 添加闹钟" 按钮 (槽位满时置灰禁用) */

/* ---- 模式② 倒计时 ---- */
static lv_obj_t *s_cd_time  = NULL;   /* "10 : 00" 剩余时间 */
static lv_obj_t *s_cd_state = NULL;   /* "剩余时间" / "运行中" / "已暂停" */
static lv_obj_t *s_cd_arc   = NULL;   /* 进度环 */

/* ---- 模式③ 番茄钟 ---- */
static lv_obj_t *s_pm_time  = NULL;   /* "24 : 41" */
static lv_obj_t *s_pm_state = NULL;   /* "专注中" / "休息中" / "已暂停" */
static lv_obj_t *s_pm_dots[UI_TIMER_ROUNDS] = {NULL, NULL, NULL, NULL};
static lv_obj_t *s_pm_round = NULL;   /* "第 1 / 4 轮" */
static lv_obj_t *s_pm_done  = NULL;   /* "今日已完成 2 个番茄" */

/* ------------------------- 按钮回调前置声明 -------------------------
 * (回调实现放在文件后半部, 但 build_* 里绑定时需要先见到声明)
 * ------------------------------------------------------------------------- */
static void on_cd_preset(lv_event_t *e);
static void on_pm_preset(lv_event_t *e);
static void on_cd_custom(lv_event_t *e);
static void on_pm_custom(lv_event_t *e);
static void on_cd_start_pause(lv_event_t *e);
static void on_cd_reset(lv_event_t *e);
static void on_pm_start_pause(lv_event_t *e);
static void on_pm_skip(lv_event_t *e);
static void on_pm_reset(lv_event_t *e);
static void on_alarm_row_clicked(lv_event_t *e);
static void on_alarm_sw_changed(lv_event_t *e);
static void on_alarm_add(lv_event_t *e);

/* 弹窗相关前置声明
 * 弹窗的"打开"与"工具"函数实现都在文件后半部, 但前半部的
 * open_*_dialog_from_data() / build_* 会引用它们, 故必须先声明。 */
static void       dlg_close(void);
static lv_obj_t  *dlg_open(const char *title);
static lv_obj_t  *dlg_make_roller(lv_obj_t *parent, uint16_t max, uint8_t width, uint16_t sel);
static void       dlg_add_buttons(lv_obj_t *card, lv_event_cb_t cb_cancel, lv_event_cb_t cb_ok);
static void       dlg_open_alarm(int32_t idx, uint8_t hour, uint8_t minute, uint8_t rep);
static void       dlg_open_countdown(uint32_t total_s);
static void       dlg_open_pomodoro(uint8_t rounds, uint16_t work_min, uint16_t rest_min);
static void on_dlg_alarm_ok(lv_event_t *e);
static void on_dlg_alarm_cancel(lv_event_t *e);
static void on_dlg_alarm_delete(lv_event_t *e);
static void on_dlg_cd_ok(lv_event_t *e);
static void on_dlg_cd_cancel(lv_event_t *e);
static void on_dlg_pm_ok(lv_event_t *e);
static void on_dlg_pm_cancel(lv_event_t *e);
static void on_dlg_weekday_clicked(lv_event_t *e);
static void on_dlg_rep_quick(lv_event_t *e);
static void dlg_apply_rep(void);

/* ------------------------- 内部工具 ------------------------- */
static void label_set_if_diff(lv_obj_t *lbl, const char *text)
{
    if (lbl == NULL || text == NULL) return;
    const char *cur = lv_label_get_text(lbl);
    if (cur == NULL || strcmp(cur, text) != 0) {
        lv_label_set_text(lbl, text);
    }
}

/* 秒 -> "MM : SS" (超过 99:59 按上限显示, 避免撑破布局) */
static void fmt_mmss(char *buf, size_t n, uint32_t sec)
{
    if (sec > 99U * 60U + 59U) sec = 99U * 60U + 59U;
    snprintf(buf, n, "%02u : %02u", (unsigned)(sec / 60U), (unsigned)(sec % 60U));
}

/* 重复掩码 -> 短文本: "单次" / "每天" / "工作日" / "周一、三、五" */
static void fmt_repeat(char *buf, size_t n, uint8_t rep)
{
    if (n == 0U) return;
    if (rep == 0U)                  { snprintf(buf, n, "单次");   return; }
    if (rep == UI_ALARM_REP_ALL)    { snprintf(buf, n, "每天");   return; }
    if (rep == UI_ALARM_REP_WORKDAY){ snprintf(buf, n, "工作日"); return; }

    static const char *const nm[7] = { "一", "二", "三", "四", "五", "六", "日" };
    size_t used = 0;
    buf[0] = 0;
    for (uint8_t d = 0; d < 7U; d++) {
        if (!(rep & (1U << d))) continue;
        int w = snprintf(buf + used, n - used, "%s%s", used ? "、" : "", nm[d]);
        if (w <= 0) break;
        used += (size_t)w;
        if (used >= n) break;
    }
}

/* ------------------------- 交互状态 (仅 LVGL 任务访问) -------------------------
 * s_mode: 当前选中的模式 (0=闹钟 1=倒计时 2=番茄钟), 按钮回调据此决定发哪种动作。
 * s_cd_preset_s: 倒计时用户点过的预设时长, 点开始按钮时才带上。
 * s_pm_work_s / s_pm_rest_s / s_pm_rounds: 番茄钟最近一次设定的完整参数。
 * ------------------------------------------------------------------------- */
static uint8_t  s_mode        = 0;
static uint32_t s_cd_preset_s = 0;
/* 番茄钟"最近一次设定": 三项都要记住, 否则点"开始"时用户设的休息/轮次会丢失 */
static uint32_t s_pm_work_s   = 0;   /* 工作时长(秒); 0 = 尚未设定 */
static uint32_t s_pm_rest_s   = 5U * 60U;   /* 休息时长(秒), 默认 5 分钟 */
static uint8_t  s_pm_rounds   = UI_TIMER_ROUNDS;  /* 轮次, 默认 4 */
static bool     s_cd_running  = false;  /* 倒计时是否运行中 (由 update 同步) */
static bool     s_pm_running  = false;  /* 番茄钟是否运行中 (由 update 同步) */

/* 发送一个操作到队列 (交给中间层处理) */
static void send_action(ui_action_type_t t, int32_t a0, int32_t a1, int32_t a2)
{
    ui_data_post_action(t, a0, a1, a2);
}

/* 用"中间层推来的当前设定"打开番茄钟弹窗
 * 数据来源是 ui_data_get_timer() 的快照 (即中间层最近一次 set_timer 的值),
 * 而不是界面内部的静态变量 —— 这样两边看到的"设定值"始终一致。
 * 快照里 0 表示未设定, 此时退回默认值 (4 轮 / 25 分 / 5 分)。 */
static void open_pomodoro_dialog_from_data(void)
{
    ui_timer_data_t cur;
    ui_data_get_timer(&cur);

    (void)cur;   /* 设定值统一以界面本地 s_pm_* 为准 (它在 update 里跟随中间层更新) */
    uint8_t  rounds = (s_pm_rounds >= 1U && s_pm_rounds <= UI_TIMER_ROUNDS)
                      ? s_pm_rounds : UI_TIMER_ROUNDS;
    uint16_t work_m = (s_pm_work_s > 0U) ? (uint16_t)(s_pm_work_s / 60U) : 25U;
    uint16_t rest_m = (s_pm_rest_s > 0U) ? (uint16_t)(s_pm_rest_s / 60U) : 5U;

    /* 弹窗 roller 的量程是 工作0~60 / 休息0~30, 超出时钳制以免选中项越界 */
    if (work_m > 60U) work_m = 60U;
    if (rest_m > 30U) rest_m = 30U;

    dlg_open_pomodoro(rounds, work_m, rest_m);
}

/* 把当前模式与运行状态镜像给中间层 (供其回读) */
static void mirror_timer_state(const ui_timer_data_t *td)
{
    if (td == NULL) return;
    /* 番茄钟的"设定值"必须用界面侧保存的 s_pm_* :
     * td->pomo_*_s 是"中间层推给界面的值", 若原样写回镜像, 中间层读到的
     * 就只是自己刚推的值, 拿不到用户在弹窗里的选择。
     * 运行态(阶段/剩余/是否运行)则来自 td, 因为那是中间层在计时的。 */
    ui_data_ui_set_timer(s_mode,
                         td->cd_left_s, td->cd_running,
                         s_pm_work_s, s_pm_rest_s, s_pm_rounds,
                         td->pomo_phase, td->pomo_round, td->pomo_left_s,
                         td->pomo_running);
}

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

/* 小圆点 (轮次/状态指示) */
static lv_obj_t *make_dot(lv_obj_t *parent, lv_color_t color)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, 8, 8);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, color, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    return d;
}

/* 文字胶囊 (预设/按钮占位): 直接基于 label 实现,
 * 尺寸 = 文本 + 内边距 + 边框, 完全不受 flex/布局引擎影响, 不会失控变大 */
static lv_obj_t *make_pill(lv_obj_t *parent, const char *txt, bool accent)
{
    lv_obj_t *p = lv_label_create(parent);
    lv_label_set_text(p, txt);
    lv_obj_set_style_text_font(p, UI_FONT_CJK, 0);
    lv_obj_set_style_text_color(p, accent ? UI_COL_ACCENT : UI_COL_SUB, 0);
    lv_obj_set_style_pad_top(p, 5, 0);
    lv_obj_set_style_pad_bottom(p, 5, 0);
    lv_obj_set_style_pad_left(p, 14, 0);
    lv_obj_set_style_pad_right(p, 14, 0);
    lv_obj_set_style_radius(p, 12, 0);
    lv_obj_set_style_border_width(p, 1, 0);
    lv_obj_set_style_border_color(p, accent ? UI_COL_ACCENT : UI_COL_SUB, 0);
    lv_obj_set_style_border_side(p, LV_BORDER_SIDE_FULL, 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    return p;
}

/* 三模式面板公共容器 */
static lv_obj_t *build_mode_pane(lv_obj_t *parent)
{
    lv_obj_t *mp = lv_obj_create(parent);
    lv_obj_remove_style_all(mp);
    lv_obj_clear_flag(mp, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(mp, TIMER_PANE_W, TIMER_PANE_H);
    lv_obj_set_style_pad_left(mp, 4, 0);
    lv_obj_set_style_pad_right(mp, 4, 0);
    lv_obj_set_style_pad_top(mp, 8, 0);
    lv_obj_set_flex_flow(mp, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(mp, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(mp, 8, 0);
    return mp;
}

/* ------------------------- 模式① 闹钟 ------------------------- */
static void build_alarm(lv_obj_t *mp)
{
    make_label(mp, "下一个闹钟", UI_FONT_CJK, UI_COL_DIM);
    s_al_next_time = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_TIME, UI_COL_TEXT);
    s_al_next_info = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    lv_obj_t *line = lv_obj_create(mp);
    lv_obj_remove_style_all(line);
    lv_obj_set_width(line, LV_PCT(100));
    lv_obj_set_height(line, 1);
    lv_obj_set_style_bg_color(line, UI_COL_BORDER, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);

    /* 列表三行: 每行 = 左侧文字(点开编辑) + 右侧开关(启停) */
    for (uint8_t i = 0; i < UI_ALARM_MAX; i++) {
        lv_obj_t *row = make_container(mp);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        /* 主轴两端分布: 文字靠左, 开关靠右 */
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        /* 左侧: 时刻 + 重复方式 (点击进入编辑弹窗) */
        s_al_row[i] = make_label(row, TIMER_PLACEHOLDER, UI_FONT_CJK, UI_COL_SUB);
        lv_obj_add_flag(s_al_row[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_pad_top(s_al_row[i], 3, 0);
        lv_obj_set_style_pad_bottom(s_al_row[i], 3, 0);
        lv_obj_add_event_cb(s_al_row[i], on_alarm_row_clicked, LV_EVENT_CLICKED,
                           (void *)(intptr_t)i);

        /* 右侧: 启用开关 (仅切换启停, 不打开编辑) */
        lv_obj_t *sw = lv_switch_create(row);
        lv_obj_set_size(sw, 40, 22);
        /* 轨道 */
        lv_obj_set_style_bg_color(sw, lv_color_hex(0x3A3F45), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(sw, UI_COL_BORDER, LV_PART_MAIN);
        lv_obj_set_style_border_width(sw, 1, LV_PART_MAIN);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        /* 开启时的指示器 */
        lv_obj_set_style_bg_color(sw, UI_COL_ACCENT, LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(sw, LV_OPA_TRANSP, LV_PART_INDICATOR);
        lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        /* 滑块 */
        lv_obj_set_style_bg_color(sw, UI_COL_TEXT, LV_PART_KNOB | LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(sw, lv_color_hex(0x8A93A0), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB);
        s_al_sw[i] = sw;
        lv_obj_add_event_cb(sw, on_alarm_sw_changed, LV_EVENT_VALUE_CHANGED,
                            (void *)(intptr_t)i);
    }

    /* "＋ 添加闹钟": 三个槽位占满时置灰并禁用点击 (状态由 update 判定) */
    lv_obj_t *add_btn = make_pill(mp, "+ 添加闹钟", false);
    lv_obj_set_style_text_color(add_btn, UI_COL_DIM, LV_STATE_DISABLED);
    lv_obj_set_style_border_color(add_btn, UI_COL_BORDER, LV_STATE_DISABLED);
    lv_obj_add_flag(add_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(add_btn, on_alarm_add, LV_EVENT_CLICKED, NULL);
    s_al_add_btn = add_btn;
}

/* ------------------------- 模式② 倒计时 ------------------------- */
static void build_countdown(lv_obj_t *mp)
{
    s_cd_time  = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_TIME, UI_COL_TEXT);
    s_cd_state = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_CJK, UI_COL_SUB);

    /* 进度环 (隐藏旋钮); 数值由 update 按剩余比例设置 */
    lv_obj_t *arc = lv_arc_create(mp);
    lv_obj_set_size(arc, 64, 64);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_value(arc, 0);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, UI_COL_BORDER, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, UI_COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_border_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    s_cd_arc = arc;

    /* 预设 chips (单行 1/5/10 分; 更长的时长用下方"自定义时间") */
    {
        lv_obj_t *row = make_container(mp);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 10, 0);
        static const char *const cd_lbl[3] = { "1分", "5分", "10分" };
        static const uint16_t cd_min[3]    = { 1, 5, 10 };
        for (uint8_t i = 0; i < 3; i++) {
            lv_obj_t *chip = make_pill(row, cd_lbl[i], false);
            lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(chip, on_cd_preset, LV_EVENT_CLICKED,
                               (void *)(uintptr_t)(cd_min[i] * 60u));
        }
    }

    /* 自定义: 打开时间选择弹窗, 可选分/秒并直接启动 */
    lv_obj_t *cru = make_container(mp);
    lv_obj_set_width(cru, LV_PCT(100));
    lv_obj_set_height(cru, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(cru, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cru, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *cb = make_pill(cru, "自定义时间", false);
    lv_obj_add_flag(cb, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cb, on_cd_custom, LV_EVENT_CLICKED, NULL);

    /* 操作按钮 */
    lv_obj_t *btns = make_container(mp);
    lv_obj_set_width(btns, LV_PCT(100));
    lv_obj_set_height(btns, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btns, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btns, 12, 0);
        lv_obj_t *b1 = make_pill(btns, "开始", true);
        lv_obj_add_flag(b1, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b1, on_cd_start_pause, LV_EVENT_CLICKED, NULL);
        lv_obj_set_flex_grow(b1, 1);
        lv_obj_set_style_text_align(b1, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *b2 = make_pill(btns, "重置", false);
        lv_obj_add_flag(b2, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(b2, on_cd_reset, LV_EVENT_CLICKED, NULL);
        lv_obj_set_flex_grow(b2, 1);
        lv_obj_set_style_text_align(b2, LV_TEXT_ALIGN_CENTER, 0);
}

/* ------------------------- 模式③ 番茄钟 ------------------------- */
static void build_pomodoro(lv_obj_t *mp)
{
    s_pm_time  = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_TIME, UI_COL_TEXT);
    s_pm_state = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_CJK, UI_COL_ACCENT);

    /* 轮次圆点 (颜色由 update 按当前段号刷新) */
    lv_obj_t *dots = make_container(mp);
    lv_obj_set_width(dots, LV_SIZE_CONTENT);
    lv_obj_set_height(dots, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dots, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(dots, 6, 0);

    for (uint8_t i = 0; i < UI_TIMER_ROUNDS; i++) {
        s_pm_dots[i] = make_dot(dots, UI_COL_DIM);
    }

    /* 专注时长预设 (点"开始"时通过 action 带上) */
    lv_obj_t *pm_row = make_container(mp);
    lv_obj_set_width(pm_row, LV_PCT(100));
    lv_obj_set_height(pm_row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(pm_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pm_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pm_row, 10, 0);
    static const char *const pm_lbl[3] = {"25分", "45分", "60分"};
    static const uint16_t pm_min[3]      = {25, 45, 60};
    for (uint8_t i = 0; i < 3; i++) {
        lv_obj_t *c = make_pill(pm_row, pm_lbl[i], false);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, on_pm_preset, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)(pm_min[i] * 60u));
    }

    /* 自定义: 打开番茄钟设置弹窗 (轮次 / 工作时长 / 休息时长) */
    lv_obj_t *pc = make_pill(mp, "自定义设置", false);
    lv_obj_add_flag(pc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pc, on_pm_custom, LV_EVENT_CLICKED, NULL);

    s_pm_round = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);
    s_pm_done  = make_label(mp, TIMER_PLACEHOLDER, UI_FONT_CJK, UI_COL_DIM);

    /* 操作按钮: 开始 / 跳过 / 重置 (合并为一行, 避免超出页面高度) */
    lv_obj_t *btns = make_container(mp);
    lv_obj_set_width(btns, LV_PCT(100));
    lv_obj_set_height(btns, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btns, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btns, 8, 0);

    lv_obj_t *b1 = make_pill(btns, "开始", true);
    lv_obj_add_flag(b1, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b1, on_pm_start_pause, LV_EVENT_CLICKED, NULL);
    lv_obj_set_flex_grow(b1, 1);
    lv_obj_set_style_text_align(b1, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *b2 = make_pill(btns, "跳过", false);
    lv_obj_add_flag(b2, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b2, on_pm_skip, LV_EVENT_CLICKED, NULL);
    lv_obj_set_flex_grow(b2, 1);
    lv_obj_set_style_text_align(b2, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *b3 = make_pill(btns, "重置", false);
    lv_obj_add_flag(b3, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b3, on_pm_reset, LV_EVENT_CLICKED, NULL);
    lv_obj_set_flex_grow(b3, 1);
    lv_obj_set_style_text_align(b3, LV_TEXT_ALIGN_CENTER, 0);
}

/* =========================================================================
 * 编辑弹窗 (闹钟 / 倒计时 / 番茄钟)
 * -------------------------------------------------------------------------
 * 实现要点: 弹窗挂在 lv_layer_top() 上, 是独立于页面的一层,
 *          因此添加/删除弹窗完全不会影响原页面的 flex 布局。
 * 同时弹窗自带半透明遮罩并拦截点击, 避免误触下层按钮。
 * ========================================================================= */

#define DLG_W          232   /* 弹窗宽度 (屏幕宽 240, 左右各留 4px 余量) */

static lv_obj_t *s_dlg_mask = NULL;      /* 遮罩 + 容器 (非 NULL 表示有弹窗打开) */

/* ---- 闹钟编辑: 控件句柄 + 编辑中的临时值 ---- */
static lv_obj_t *s_dlg_ok_btn   = NULL;  /* 确认按钮 (复用于三种弹窗) */
static lv_obj_t *s_dlg_cd_roller = NULL; /* 倒计时: 时间 roller */
static lv_obj_t *s_dlg_pm_roll[3] = {NULL, NULL, NULL}; /* 番茄钟: 轮次/工作/休息 */

/* 闹钟: 时/分 roller 与星期选择 */
static lv_obj_t *s_dlg_ah = NULL;        /* 小时 roller */
static lv_obj_t *s_dlg_am = NULL;        /* 分钟 roller */
static lv_obj_t *s_dlg_wd[7] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL}; /* 周一~周日 */
static uint8_t   s_dlg_rep = 0;          /* 编辑中的重复掩码 */
static int32_t   s_dlg_alarm_idx = -1; /* 编辑中的闹钟索引; -1 = 新增(不是编辑已有项) */
static lv_obj_t *s_dlg_del_btn = NULL; /* 删除按钮 (仅"编辑已有闹钟"时显示) */
static lv_obj_t *s_dlg_qk[3] = {NULL, NULL, NULL}; /* 快捷: 工作日/每天/单次 */

/* ------------------------- 弹窗通用工具 ------------------------- */

/* 关闭当前弹窗 (删掉整个遮罩对象即可, 页面布局不受影响) */
static void dlg_close(void)
{
    if (s_dlg_mask != NULL) {
        lv_obj_del(s_dlg_mask);
        s_dlg_mask = NULL;
    }
    /* 清空句柄, 避免下次误用已删除的对象 */
    s_dlg_ok_btn  = NULL;
    s_dlg_del_btn = NULL;
    s_dlg_alarm_idx = -1;
    s_dlg_cd_roller = NULL;
    s_dlg_ah = NULL;
    s_dlg_am = NULL;
    for (uint8_t i = 0; i < 7U; i++)    s_dlg_wd[i] = NULL;
    for (uint8_t i = 0; i < 3U; i++)    s_dlg_qk[i] = NULL;
    for (uint8_t i = 0; i < 3U; i++)    s_dlg_pm_roll[i] = NULL;
}

/* 创建遮罩 + 白色卡片, 返回卡片对象; 已有弹窗时先关掉再开 */
static lv_obj_t *dlg_open(const char *title)
{
    dlg_close();

    /* 遮罩: 铺满全屏, 半透明深色, 可点击 (吃掉下层点击) */
    lv_obj_t *mask = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(mask);
    lv_obj_clear_flag(mask, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(mask, LV_PCT(100), LV_PCT(100));
    lv_obj_center(mask);
    lv_obj_set_style_bg_color(mask, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(mask, LV_OPA_60, 0);
    lv_obj_add_flag(mask, LV_OBJ_FLAG_CLICKABLE);   /* 拦截下层点击 */
    s_dlg_mask = mask;

    /* 卡片 */
    lv_obj_t *card = lv_obj_create(mask);
    lv_obj_remove_style_all(card);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(card, DLG_W);
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, UI_COL_CARD, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, UI_COL_BORDER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_pad_all(card, 12, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(card, 10, 0);

    make_label(card, title, UI_FONT_CJK_L, UI_COL_TEXT);
    return card;
}

/* 在一行里并排创建两个按钮: 取消 / 确认 */
static void dlg_add_buttons(lv_obj_t *card,
                            lv_event_cb_t cb_cancel, lv_event_cb_t cb_ok)
{
    lv_obj_t *row = make_container(card);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);

    lv_obj_t *bc = make_pill(row, "取消", false);
    lv_obj_set_flex_grow(bc, 1);
    lv_obj_set_style_text_align(bc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(bc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bc, cb_cancel, LV_EVENT_CLICKED, NULL);

    lv_obj_t *bo = make_pill(row, "确定", true);
    lv_obj_set_flex_grow(bo, 1);
    lv_obj_set_style_text_align(bo, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(bo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bo, cb_ok, LV_EVENT_CLICKED, NULL);
    s_dlg_ok_btn = bo;
}

/* 生成 roller 的选项文本: "0\n1\n...\nmax" */
static void dlg_fill_number_options(char *buf, size_t n, uint16_t max, uint8_t width)
{
    size_t used = 0;
    buf[0] = 0;
    for (uint16_t v = 0; v <= max; v++) {
        int w = snprintf(buf + used, n - used, "%s%0*u",
                         (v == 0) ? "" : "\n", (int)width, (unsigned)v);
        if (w <= 0) break;
        used += (size_t)w;
        if (used >= n) break;
    }
}

/* 创建一个数字 roller (固定高度, 居中显示选中项) */
static lv_obj_t *dlg_make_roller(lv_obj_t *parent, uint16_t max, uint8_t width, uint16_t sel)
{
    lv_obj_t *r = lv_roller_create(parent);
    lv_obj_set_size(r, 56, 84);
    lv_obj_set_style_text_font(r, UI_FONT_NUM, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_text_color(r, UI_COL_TEXT, 0);
    lv_obj_set_style_text_line_space(r, 6, 0);
    /* 选中项: 强调色 + 高亮条 */
    lv_obj_set_style_text_color(r, UI_COL_ACCENT, LV_PART_SELECTED);
    lv_obj_set_style_bg_color(r, UI_COL_BORDER, LV_PART_SELECTED);
    lv_obj_set_style_bg_opa(r, LV_OPA_50, LV_PART_SELECTED);
    lv_obj_set_style_radius(r, 6, LV_PART_SELECTED);

    char opts[256];
    dlg_fill_number_options(opts, sizeof(opts), max, width);
    lv_roller_set_options(r, opts, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(r, 3);
    if (sel > max) sel = max;
    lv_roller_set_selected(r, sel, LV_ANIM_OFF);
    return r;
}
/* ------------------------- 弹窗① 闹钟编辑 -------------------------
 * 可选: 时 / 分 / 一周重复日; 确定后通过 ALARM_SET 交给中间层落库。
 * ------------------------------------------------------------------------- */
/* 打开闹钟编辑弹窗
 *   idx: 正在编辑的闹钟索引 (0 ~ UI_ALARM_MAX-1);
 *        传 -1 表示"新增", 此时不显示删除按钮 */
static void dlg_open_alarm(int32_t idx, uint8_t hour, uint8_t minute, uint8_t rep)
{
    lv_obj_t *card = dlg_open("编辑闹钟");
    s_dlg_rep      = (uint8_t)(rep & UI_ALARM_REP_ALL);
    s_dlg_alarm_idx = idx;

    /* ---- 时 : 分 ---- */
    lv_obj_t *tr = make_container(card);
    lv_obj_set_width(tr, LV_PCT(100));
    lv_obj_set_height(tr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(tr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tr, 6, 0);

    s_dlg_ah = dlg_make_roller(tr, 23, 2, hour);
    make_label(tr, ":", UI_FONT_MID, UI_COL_SUB);
    s_dlg_am = dlg_make_roller(tr, 59, 2, minute);

    /* ---- 重复日: 周一~周日 7 个可点的方块 ---- */
    make_label(card, "重复", UI_FONT_CJK, UI_COL_DIM);
    lv_obj_t *wr = make_container(card);
    lv_obj_set_width(wr, LV_PCT(100));
    lv_obj_set_height(wr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wr, 4, 0);

    static const char *const wd_txt[7] = { "一", "二", "三", "四", "五", "六", "日" };
    for (uint8_t i = 0; i < 7U; i++) {
        lv_obj_t *b = lv_label_create(wr);
        lv_label_set_text(b, wd_txt[i]);
        lv_obj_set_style_text_font(b, UI_FONT_CJK, 0);
        lv_obj_set_style_pad_all(b, 5, 0);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_border_side(b, LV_BORDER_SIDE_FULL, 0);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        s_dlg_wd[i] = b;
        lv_obj_add_event_cb(b, on_dlg_weekday_clicked, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)i);
    }

    /* 快捷: 工作日 / 每天 / 单次 */
    lv_obj_t *qr = make_container(card);
    lv_obj_set_width(qr, LV_PCT(100));
    lv_obj_set_height(qr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(qr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(qr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(qr, 8, 0);
    /* 三个快捷按钮: 点击后直接改写上方 7 个方块的状态 */
    static const char *const qk_txt[3] = { "工作日", "每天", "单次" };
    for (uint8_t i = 0; i < 3U; i++) {
        lv_obj_t *qk = make_pill(qr, qk_txt[i], false);
        lv_obj_add_flag(qk, LV_OBJ_FLAG_CLICKABLE);
        s_dlg_qk[i] = qk;
        lv_obj_add_event_cb(qk, on_dlg_rep_quick, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)i);
    }

    /* ---- 底部按钮: 取消 / 删除 / 确定 (同一行, 不增加卡片高度) ----
     * 删除按钮只在"编辑已有闹钟"时创建; 新增时没有可删对象。
     * 三个按钮同排是刻意的: 独立成行会让卡片超出屏幕高度。      */
    lv_obj_t *brow = make_container(card);
    lv_obj_set_width(brow, LV_PCT(100));
    lv_obj_set_height(brow, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(brow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(brow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(brow, 8, 0);

    lv_obj_t *bc = make_pill(brow, "取消", false);
    lv_obj_set_flex_grow(bc, 1);
    lv_obj_set_style_text_align(bc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(bc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bc, on_dlg_alarm_cancel, LV_EVENT_CLICKED, NULL);

    if (s_dlg_alarm_idx >= 0) {
        lv_obj_t *bd = make_pill(brow, "删除", false);
        lv_obj_set_flex_grow(bd, 1);
        lv_obj_set_style_text_align(bd, LV_TEXT_ALIGN_CENTER, 0);
        /* 危险操作: 用节日红区分于"确定", 降低误触概率 */
        lv_obj_set_style_text_color(bd, UI_COL_HOLIDAY, 0);
        lv_obj_set_style_border_color(bd, UI_COL_HOLIDAY, 0);
        lv_obj_add_flag(bd, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(bd, on_dlg_alarm_delete, LV_EVENT_CLICKED, NULL);
        s_dlg_del_btn = bd;
    }

    lv_obj_t *bo = make_pill(brow, "确定", true);
    lv_obj_set_flex_grow(bo, 1);
    lv_obj_set_style_text_align(bo, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(bo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bo, on_dlg_alarm_ok, LV_EVENT_CLICKED, NULL);
    s_dlg_ok_btn = bo;

    dlg_apply_rep();   /* 按 s_dlg_rep 初始化方块与快捷按钮外观 */
}

/* 按 s_dlg_rep 刷新: 7 个星期方块 + 3 个快捷按钮的高亮状态 */
static void dlg_apply_rep(void)
{
    for (uint8_t i = 0; i < 7U; i++) {
        if (s_dlg_wd[i] == NULL) continue;
        const bool on = (s_dlg_rep & (1U << i)) ? true : false;
        lv_obj_set_style_bg_color(s_dlg_wd[i], on ? UI_COL_ACCENT : UI_COL_BG, 0);
        lv_obj_set_style_bg_opa(s_dlg_wd[i], on ? LV_OPA_30 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(s_dlg_wd[i], on ? UI_COL_ACCENT : UI_COL_SUB, 0);
        lv_obj_set_style_text_color(s_dlg_wd[i], on ? UI_COL_ACCENT : UI_COL_SUB, 0);
    }

    /* 快捷按钮高亮: 命中对应组合时点亮, 仅作视觉反馈 */
    const uint8_t match[3] = { (uint8_t)UI_ALARM_REP_WORKDAY, (uint8_t)UI_ALARM_REP_ALL, 0U };
    for (uint8_t i = 0; i < 3U; i++) {
        if (s_dlg_qk[i] == NULL) continue;
        const bool on = (s_dlg_rep == match[i]) ? true : false;
        lv_obj_set_style_text_color(s_dlg_qk[i], on ? UI_COL_ACCENT : UI_COL_SUB, 0);
        lv_obj_set_style_border_color(s_dlg_qk[i], on ? UI_COL_ACCENT : UI_COL_SUB, 0);
        lv_obj_set_style_bg_color(s_dlg_qk[i], UI_COL_ACCENT, 0);
        lv_obj_set_style_bg_opa(s_dlg_qk[i], on ? LV_OPA_30 : LV_OPA_TRANSP, 0);
    }
}

/* 点击星期方块 -> 切换该位 (刷新交给 dlg_apply_rep, 保证快捷按钮高亮同步) */
static void on_dlg_weekday_clicked(lv_event_t *e)
{
    const uint8_t i = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (i >= 7U) return;
    s_dlg_rep ^= (uint8_t)(1U << i);
    dlg_apply_rep();
}

/* 快捷按钮: 0=工作日  1=每天  2=单次 */
static void on_dlg_rep_quick(lv_event_t *e)
{
    const uint8_t which = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    switch (which) {
        case 0: s_dlg_rep = (uint8_t)UI_ALARM_REP_WORKDAY; break;   /* 周一~周五 */
        case 1: s_dlg_rep = (uint8_t)UI_ALARM_REP_ALL;     break;   /* 全选七天 */
        case 2: s_dlg_rep = 0U;                            break;   /* 清空=单次 */
        default: return;
    }
    dlg_apply_rep();
}

/* 确定: 读取 roller 与星期掩码, 发出 ALARM_SET */
static void on_dlg_alarm_ok(lv_event_t *e)
{
    (void)e;
    uint8_t hh = 0, mm = 0;
    if (s_dlg_ah != NULL) hh = (uint8_t)lv_roller_get_selected(s_dlg_ah);
    if (s_dlg_am != NULL) mm = (uint8_t)lv_roller_get_selected(s_dlg_am);

    /* arg0 = 要写的位置:
     *   >= 0  编辑已有闹钟 (弹窗打开时记下的 s_dlg_alarm_idx)
     *   -1    新增 (具体槽位由中间层决定)
     * arg1 = 距 0 点的分钟数; arg2 = 重复掩码
     * 注意: 早先这里写死 -1, 导致"编辑已有闹钟"被当成新增,
     *       既改不到原条目, 槽位满时还会静默失败。 */
    send_action(UI_ACTION_ALARM_SET, s_dlg_alarm_idx,
                (int32_t)hh * 60 + (int32_t)mm, (int32_t)s_dlg_rep);
    dlg_close();
}

static void on_dlg_alarm_cancel(lv_event_t *e)
{
    (void)e;
    dlg_close();
}

/* 删除: 把当前编辑的这条闹钟交给中间层移除
 * 索引由弹窗打开时记录 (s_dlg_alarm_idx), 新增态(<0)不会创建删除按钮,
 * 这里再做一次防御, 避免异常路径下发出无效索引。 */
static void on_dlg_alarm_delete(lv_event_t *e)
{
    (void)e;
    if (s_dlg_alarm_idx < 0) { dlg_close(); return; }   /* 新增态: 无对象可删 */
    send_action(UI_ACTION_ALARM_DELETE, s_dlg_alarm_idx, 0, 0);
    dlg_close();
}

/* ------------------------- 弹窗② 倒计时设置 -------------------------
 * 两个 roller: 分 (0~99) 和 秒 (0~59); 确定后直接设定并启动。
 * ------------------------------------------------------------------------- */
static void dlg_open_countdown(uint32_t total_s)
{
    lv_obj_t *card = dlg_open("设置倒计时");

    lv_obj_t *tr = make_container(card);
    lv_obj_set_width(tr, LV_PCT(100));
    lv_obj_set_height(tr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(tr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tr, 6, 0);

    /* 初始值: 由传入的总秒数拆成 分/秒 */
    uint16_t mm = (total_s > 99U * 60U) ? 99U : (uint16_t)(total_s / 60U);
    uint16_t ss = (total_s > 99U * 60U) ? 0U : (uint16_t)(total_s % 60U);

    s_dlg_pm_roll[0] = dlg_make_roller(tr, 99, 2, mm);   /* 借用同一数组存两个 roller */
    make_label(tr, ":", UI_FONT_MID, UI_COL_SUB);
    s_dlg_pm_roll[1] = dlg_make_roller(tr, 59, 2, ss);
    s_dlg_cd_roller = s_dlg_pm_roll[0];                  /* 标记这是倒计时弹窗 */

    make_label(card, "分          秒", UI_FONT_CJK, UI_COL_DIM);
    dlg_add_buttons(card, on_dlg_cd_cancel, on_dlg_cd_ok);
}

/* 确定: 设定并启动倒计时 */
static void on_dlg_cd_ok(lv_event_t *e)
{
    (void)e;
    uint16_t mm = 0, ss = 0;
    if (s_dlg_pm_roll[0] != NULL) mm = (uint16_t)lv_roller_get_selected(s_dlg_pm_roll[0]);
    if (s_dlg_pm_roll[1] != NULL) ss = (uint16_t)lv_roller_get_selected(s_dlg_pm_roll[1]);

    uint32_t total = (uint32_t)mm * 60U + (uint32_t)ss;
    if (total == 0U) { dlg_close(); return; }   /* 0 秒无意义, 直接忽略 */

    s_cd_preset_s = total;
    send_action(UI_ACTION_COUNTDOWN_SET,   (int32_t)total, 0, 0);
    send_action(UI_ACTION_COUNTDOWN_START, (int32_t)total, 0, 0);
    dlg_close();
}

static void on_dlg_cd_cancel(lv_event_t *e)
{
    (void)e;
    dlg_close();
}

/* ------------------------- 弹窗③ 番茄钟设置 -------------------------
 * 三个 roller: 轮次 (1~8) / 工作时长 (分钟) / 休息时长 (分钟)。
 * ------------------------------------------------------------------------- */
static void dlg_open_pomodoro(uint8_t rounds, uint16_t work_min, uint16_t rest_min)
{
    lv_obj_t *card = dlg_open("番茄钟设置");

    /* ---- 轮次 ---- */
    lv_obj_t *rr = make_container(card);
    lv_obj_set_width(rr, LV_PCT(100));
    lv_obj_set_height(rr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(rr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(rr, "轮次", UI_FONT_CJK, UI_COL_TEXT);
    /* 轮次上限 = UI_TIMER_ROUNDS (4, 与页面圆点数一致)
     * roller 索引 0 ~ UI_TIMER_ROUNDS-1, 显示值 = 索引 + 1 */
    uint16_t sel = (rounds >= 1U && rounds <= UI_TIMER_ROUNDS)
                 ? (uint16_t)(rounds - 1U) : (uint16_t)(UI_TIMER_ROUNDS - 1U);
    s_dlg_pm_roll[0] = dlg_make_roller(rr, (uint16_t)(UI_TIMER_ROUNDS - 1U), 1, sel);

    /* ---- 工作时长 ---- */
    lv_obj_t *wr = make_container(card);
    lv_obj_set_width(wr, LV_PCT(100));
    lv_obj_set_height(wr, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(wr, "工作时长", UI_FONT_CJK, UI_COL_TEXT);
    s_dlg_pm_roll[1] = dlg_make_roller(wr, 60, 2, (work_min <= 60U) ? work_min : 25U);
    make_label(wr, "分", UI_FONT_CJK, UI_COL_DIM);

    /* ---- 休息时长 ---- */
    lv_obj_t *er = make_container(card);
    lv_obj_set_width(er, LV_PCT(100));
    lv_obj_set_height(er, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(er, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(er, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    make_label(er, "休息时长", UI_FONT_CJK, UI_COL_TEXT);
    s_dlg_pm_roll[2] = dlg_make_roller(er, 30, 2, (rest_min <= 30U) ? rest_min : 5U);
    make_label(er, "分", UI_FONT_CJK, UI_COL_DIM);

    dlg_add_buttons(card, on_dlg_pm_cancel, on_dlg_pm_ok);
}

/* 确定: 把三项设置交给中间层 (与倒计时共用 START, 具体时长由中间层解释) */
static void on_dlg_pm_ok(lv_event_t *e)
{
    (void)e;
    uint16_t rounds = 0, work_m = 0, rest_m = 0;
    if (s_dlg_pm_roll[0] != NULL) rounds = (uint16_t)(lv_roller_get_selected(s_dlg_pm_roll[0]) + 1U);
    if (s_dlg_pm_roll[1] != NULL) work_m = (uint16_t)lv_roller_get_selected(s_dlg_pm_roll[1]);
    if (s_dlg_pm_roll[2] != NULL) rest_m = (uint16_t)lv_roller_get_selected(s_dlg_pm_roll[2]);

    /* 用 START 动作携带参数: arg0 = 工作秒数, arg1 = 休息秒数, arg2 = 轮次 */
    send_action(UI_ACTION_POMO_START,
                (int32_t)work_m * 60, (int32_t)rest_m * 60, (int32_t)rounds);
    /* 保存完整三元组, 供后续点"开始"时原样复用 */
    s_pm_work_s = (uint32_t)work_m * 60U;
    s_pm_rest_s = (uint32_t)rest_m * 60U;
    s_pm_rounds = (uint8_t)((rounds >= 1U && rounds <= UI_TIMER_ROUNDS) ? rounds : UI_TIMER_ROUNDS);
    dlg_close();
}

static void on_dlg_pm_cancel(lv_event_t *e)
{
    (void)e;
    dlg_close();
}

/* ------------------------- 分段指示器联动 ------------------------- */
static void ind_set_active(uint8_t idx)
{
    if (idx > 2) idx = 2;
    s_mode = idx;   /* 记录当前模式, 按钮回调据此决定动作 */
    for (uint8_t i = 0; i < 3; i++) {
        if (s_ind[i] == NULL) continue;
        bool act = (i == idx);
        lv_obj_set_style_bg_opa(s_ind[i], act ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(s_ind[i], act ? UI_COL_CARD : UI_COL_BG, 0);
        lv_obj_set_style_border_color(s_ind[i], act ? UI_COL_ACCENT : UI_COL_SUB, 0);
        lv_obj_t *lbl = lv_obj_get_child(s_ind[i], 0);
        if (lbl) {
            lv_obj_set_style_text_color(lbl, act ? UI_COL_ACCENT : UI_COL_SUB, 0);
        }
    }
}

/* 点击指示器格 -> 跳到对应模式 (动画暂关) */
static void on_ind_clicked(lv_event_t *e)
{
    lv_obj_t *cell = lv_event_get_target(e);
    /* 命中可能是格内文字, 沿父链找到指示器格 */
    while (cell != NULL && cell != s_ind[0] && cell != s_ind[1] && cell != s_ind[2]) {
        cell = lv_obj_get_parent(cell);
    }
    if (cell == NULL) return;
    if (s_hcar == NULL) return;
    for (uint8_t i = 0; i < 3; i++) {
        if (s_ind[i] == cell) {
            lv_obj_scroll_to_x(s_hcar, (lv_coord_t)i * TIMER_PANE_W, LV_ANIM_OFF);
            ind_set_active(i);
            return;
        }
    }
}

/* 轮播滚动结束 -> 同步指示器 */
static void on_hcar_scroll_end(lv_event_t *e)
{
    lv_obj_t *cont = lv_event_get_target(e);
    lv_coord_t idx = lv_obj_get_scroll_x(cont) / TIMER_PANE_W;
    if (idx < 0) idx = 0;
    if (idx > 2) idx = 2;
    ind_set_active((uint8_t)idx);
}

/* ------------------------- 公开接口 ------------------------- */
lv_obj_t *ui_screen_timer_create_pane(lv_obj_t *parent)
{
    lv_obj_t *pane = lv_obj_create(parent);
    lv_obj_remove_style_all(pane);
    lv_obj_clear_flag(pane, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(pane, 240, 320);
    lv_obj_set_style_bg_color(pane, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(pane, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(pane, 0, 0);

    /* ---- 分段指示器 (固定, 不随轮播滚动) ---- */
    lv_obj_t *ind = make_container(pane);
    lv_obj_set_pos(ind, 14, 4);
    lv_obj_set_size(ind, TIMER_PANE_W, 28);
    lv_obj_set_flex_flow(ind, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ind, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ind, 6, 0);

    static const char *const names[3] = {"闹钟", "倒计时", "番茄钟"};
    for (uint8_t i = 0; i < 3; i++) {
        lv_obj_t *cell = lv_obj_create(ind);
        lv_obj_remove_style_all(cell);
        lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_grow(cell, 1);
        lv_obj_set_style_pad_top(cell, 2, 0);
        lv_obj_set_style_pad_bottom(cell, 2, 0);
        lv_obj_set_style_radius(cell, 6, 0);
        lv_obj_set_style_border_width(cell, 1, 0);
        lv_obj_set_style_border_side(cell, LV_BORDER_SIDE_FULL, 0);
        lv_obj_set_height(cell, 26);   /* 固定高度, 保证四边框完整可见 */
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        s_ind[i] = cell;
        make_label(cell, names[i], UI_FONT_CJK, UI_COL_SUB);
        lv_obj_add_event_cb(cell, on_ind_clicked, LV_EVENT_CLICKED, NULL);
    }
    ind_set_active(0);

    /* ---- 横向轮播: 三模式, 左右滑动切换 ---- */
    lv_obj_t *hcar = lv_obj_create(pane);
    lv_obj_remove_style_all(hcar);
    lv_obj_set_pos(hcar, 14, 38);
    lv_obj_set_size(hcar, TIMER_PANE_W, TIMER_PANE_H);

    lv_obj_set_scroll_dir(hcar, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(hcar, LV_SCROLL_SNAP_START);
    lv_obj_clear_flag(hcar, LV_OBJ_FLAG_SCROLL_MOMENTUM | LV_OBJ_FLAG_SCROLL_ELASTIC);   /* 去甩动惯性/弹性: 松手即停 */
    lv_obj_set_scrollbar_mode(hcar, LV_SCROLLBAR_MODE_OFF);
    s_hcar = hcar;
    lv_obj_add_event_cb(hcar, on_hcar_scroll_end, LV_EVENT_SCROLL_END, NULL);

    lv_obj_t *mp0 = build_mode_pane(hcar);
    lv_obj_set_pos(mp0, 0, 0);
    build_alarm(mp0);

    lv_obj_t *mp1 = build_mode_pane(hcar);
    lv_obj_set_pos(mp1, TIMER_PANE_W, 0);
    build_countdown(mp1);

    lv_obj_t *mp2 = build_mode_pane(hcar);
    lv_obj_set_pos(mp2, TIMER_PANE_W * 2, 0);
    build_pomodoro(mp2);

    return pane;
}

/* ------------------------- 按钮回调 -------------------------
 * 界面只负责"表达了什么意图", 具体业务(计时/存储)由中间层处理:
 * 这里把动作排入 ui_data 的 action 队列, 中间层用 ui_data_poll_action() 取走。
 * ------------------------------------------------------------------------- */

/* 倒计时预设 chip: 一键"设定并启动"
 * 与"自定义时间"弹窗行为保持一致, 连发两条动作:
 *   SET   -> 设定总时长 (中间层应把 cd_total_s 置为 arg0)
 *   START -> 立即开始计时 (中间层应把 cd_left_s 置为总时长并 running=true)
 * 两条都发是因为中间层的 SET 处理只记录总时长, 不负责填充剩余时间;
 * 单独发 SET 会导致界面仍显示旧的剩余时间(通常为 00:00), 看起来像没生效。 */
static void on_cd_preset(lv_event_t *e)
{
    const uint32_t sec = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    s_cd_preset_s = sec;
    send_action(UI_ACTION_COUNTDOWN_SET,   (int32_t)sec, 0, 0);
    send_action(UI_ACTION_COUNTDOWN_START, (int32_t)sec, 0, 0);
}

/* 番茄钟预设 chip: 一键"设定并启动"
 * 预设只给出工作时长, 轮次与休息时长沿用默认值 (与弹窗打开时的默认一致):
 *   轮次 = 4, 休息 = 5 分钟
 * 若用户先在弹窗里设过自定义值, 这里仍按默认值发起一轮新的番茄, 避免状态残留。
 * 参数约定 (与弹窗"确定"完全一致):
 *   POMO_START arg0 = 工作时长(秒), arg1 = 休息时长(秒), arg2 = 轮次 */
static void on_pm_preset(lv_event_t *e)
{
    const uint32_t work_s = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    /* 预设只定义工作时长; 休息与轮次回到默认, 避免沿用上次自定义值造成误解 */
    s_pm_work_s = work_s;
    s_pm_rest_s = 5U * 60U;
    s_pm_rounds = UI_TIMER_ROUNDS;
    send_action(UI_ACTION_POMO_START,
                (int32_t)work_s,        /* 工作时长(秒) */
                (int32_t)(5U * 60U),    /* 休息时长(秒): 默认 5 分钟 */
                (int32_t)UI_TIMER_ROUNDS); /* 轮次: 默认 4 */
}

/* 倒计时"自定义时间": 打开时间选择弹窗 (分/秒) */
static void on_cd_custom(lv_event_t *e)
{
    (void)e;
    dlg_open_countdown(s_cd_preset_s);   /* 带上已选值做初值 */
}

/* 番茄钟"自定义设置": 打开弹窗 (轮次 / 工作时长 / 休息时长) */
static void on_pm_custom(lv_event_t *e)
{
    (void)e;
    open_pomodoro_dialog_from_data();   /* 用中间层推来的设定预填 */
}

/* 倒计时: 开始 / 暂停 (按当前运行状态自动切换) */
static void on_cd_start_pause(lv_event_t *e)
{
    (void)e;
    if (s_cd_running) {
        send_action(UI_ACTION_COUNTDOWN_PAUSE, 0, 0, 0);
    } else {
        if (s_cd_preset_s == 0U) {
            /* 还没选过时长 -> 弹出设置窗口 */
            dlg_open_countdown(0);
        } else {
            send_action(UI_ACTION_COUNTDOWN_START, (int32_t)s_cd_preset_s, 0, 0);
        }
    }
}

/* 倒计时: 重置 */
static void on_cd_reset(lv_event_t *e)
{
    (void)e;
    send_action(UI_ACTION_COUNTDOWN_RESET, 0, 0, 0);
}

/* 番茄钟: 开始 / 暂停 */
static void on_pm_start_pause(lv_event_t *e)
{
    (void)e;
    if (s_pm_running) {
        send_action(UI_ACTION_POMO_PAUSE, 0, 0, 0);
    } else {
        if (s_pm_work_s == 0U) {
            /* 还没设置过 -> 弹出番茄钟设置窗口 (默认 4 轮 / 25 分 / 5 分) */
            open_pomodoro_dialog_from_data();   /* 用中间层推来的设定预填 */
        } else {
            /* 参数与弹窗约定一致: arg0 = 工作(秒), arg1 = 休息(秒), arg2 = 轮次
             * 用保存的完整三元组, 保证用户在弹窗里设的休息/轮次不丢失 */
            send_action(UI_ACTION_POMO_START,
                        (int32_t)s_pm_work_s,
                        (int32_t)s_pm_rest_s,
                        (int32_t)s_pm_rounds);
        }
    }
}

/* 番茄钟: 跳过当前阶段 */
static void on_pm_skip(lv_event_t *e)
{
    (void)e;
    send_action(UI_ACTION_POMO_SKIP, 0, 0, 0);
}

/* 番茄钟: 重置 */
static void on_pm_reset(lv_event_t *e)
{
    (void)e;
    send_action(UI_ACTION_POMO_RESET, 0, 0, 0);
}

/* 闹钟列表某一行被点击 -> 切换该闹钟的启用状态
 * 行索引由 user_data 传入; 目标状态取反, 由中间层落库 */
static void on_alarm_row_clicked(lv_event_t *e)
{
    const int32_t row = (int32_t)(intptr_t)lv_event_get_user_data(e);

    /* 默认值: 新增一条 (07:30 / 工作日) */
    uint8_t hh = 7, mm = 30, rp = UI_ALARM_REP_WORKDAY;

    /* 先读快照, 判断这一行是否真的有闹钟 */
    int32_t edit_idx = -1;                       /* -1 = 新增 */
    if (row >= 0 && row < UI_ALARM_MAX) {
        ui_timer_data_t cur;
        ui_data_get_timer(&cur);
        const ui_alarm_item_t *a = &cur.alarms[row];
        if (a->valid) {
            /* 该行有闹钟 -> 编辑它, 并用它的值预填 */
            edit_idx = row;
            hh = a->hour;
            mm = a->minute;
            rp = a->repeat;
        }
        /* 空行: edit_idx 保持 -1, 按新增处理 (不显示删除按钮) */
    }

    dlg_open_alarm(edit_idx, hh, mm, rp);   /* 编辑态才会出现删除按钮 */
    /* 注意: 这里只负责"打开编辑弹窗", 不再发 TOGGLE。
     * 启停由该行右侧的开关单独负责 (见 on_alarm_sw_changed),
     * 否则点文字会既开弹窗又误改启停状态。 */
}

/* 添加闹钟按钮: 新增一条 (索引用 -1 表示"追加", 具体位置由中间层决定) */
static void on_alarm_add(lv_event_t *e)
{
    (void)e;
    /* idx = -1: 新增, 弹窗不显示"删除" */
    dlg_open_alarm(-1, 7, 30, UI_ALARM_REP_WORKDAY);   /* 默认 07:30 / 工作日, 可在弹窗里改 */
}

/* 开关切换: 仅切换该闹钟的启用状态 (不打开编辑弹窗)
 * 由 user_data 传入行索引; 明确给出目标状态 (0/1), 便于中间层直接落库 */
static void on_alarm_sw_changed(lv_event_t *e)
{
    /* 由 update 程序化同步开关状态时不该发出动作, 用 guard 屏蔽 */
    if (s_al_sw_guard) return;

    const int32_t idx = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= UI_ALARM_MAX) return;

    lv_obj_t *sw = s_al_sw[idx];
    if (sw == NULL) return;

    const bool on = lv_obj_has_state(sw, LV_STATE_CHECKED) ? true : false;
    send_action(UI_ACTION_ALARM_TOGGLE, idx, on ? 1 : 0, 0);   /* 明确 0/1 */
}

/* ------------------------- 数据更新 ------------------------- */
/* 闹钟重复掩码是否命中给定星期 (tm_wday: 0=周日) */
static bool alarm_hits(uint8_t rep, int tm_wday)
{
    if (rep == 0U) return true;                 /* 单次: 视为每天都命中 */
    int d = tm_wday - 1;                        /* 转成 0=周一 ... 6=周日 */
    if (d < 0) d = 6;
    return (rep & (1U << d)) ? true : false;
}

/* 距下一次该闹钟还有多少分钟 (仅按当天/次日估算, 用于显示提示) */
static int32_t alarm_minutes_left(uint8_t hour, uint8_t minute, const struct tm *t)
{
    int32_t now_m  = (int32_t)t->tm_hour * 60 + t->tm_min;
    int32_t tgt_m  = (int32_t)hour * 60 + minute;
    int32_t left   = tgt_m - now_m;
    if (left < 0) left += 24 * 60;              /* 跨到次日 */
    return left;
}

void ui_screen_timer_update(const ui_timer_data_t *td, const struct tm *t)
{
    char buf[64];

    /* ================= 模式① 闹钟 ================= */
    if (td != NULL) {
        /* 找出"最近的下一个"启用的闹钟, 用于顶部大字 */
        int      best_idx = -1;
        int32_t  best_min = 0;
        uint8_t  used     = 0;   /* 有效闹钟条数 (判断槽位是否已满) */

        for (uint8_t i = 0; i < UI_ALARM_MAX; i++) {
            const ui_alarm_item_t *a = &td->alarms[i];
            if (a->valid) used++;

            /* --- 列表行文本: "07:30  工作日" (启停状态改由右侧开关表达) --- */
            if (s_al_row[i] != NULL) {
                if (!a->valid) {
                    label_set_if_diff(s_al_row[i], TIMER_PLACEHOLDER);
                } else {
                    char rp[32];
                    fmt_repeat(rp, sizeof(rp), a->repeat);
                    snprintf(buf, sizeof(buf), "%02u:%02u  %s",
                             (unsigned)a->hour, (unsigned)a->minute, rp);
                    label_set_if_diff(s_al_row[i], buf);
                    /* 关闭的闹钟文字弱化, 与开关状态呼应 */
                    lv_obj_set_style_text_color(s_al_row[i],
                                                a->enabled ? UI_COL_SUB : UI_COL_DIM, 0);
                }
            }

            /* --- 右侧开关: 同步启用状态 ---
             * 用 guard 屏蔽回调, 避免程序化改状态被误当成用户操作 */
            if (s_al_sw[i] != NULL) {
                s_al_sw_guard = true;
                if (a->valid && a->enabled) {
                    lv_obj_add_state(s_al_sw[i], LV_STATE_CHECKED);
                } else {
                    lv_obj_clear_state(s_al_sw[i], LV_STATE_CHECKED);
                }
                /* 无效行(空位)禁用开关, 避免用户点了没意义 */
                if (a->valid) lv_obj_clear_state(s_al_sw[i], LV_STATE_DISABLED);
                else          lv_obj_add_state(s_al_sw[i], LV_STATE_DISABLED);
                s_al_sw_guard = false;
            }

            /* --- 选出最近的启用闹钟 --- */
            if (a->valid && a->enabled && t != NULL) {
                if (!alarm_hits(a->repeat, t->tm_wday)) continue;
                int32_t left = alarm_minutes_left(a->hour, a->minute, t);
                if (best_idx < 0 || left < best_min) {
                    best_idx = (int)i;
                    best_min = left;
                }
            }
        }

        /* 槽位满(3 条全部有效)时禁用"＋ 添加闹钟": 中间层已无空槽可放,
         * 此时点"确定"会被静默丢弃, 置灰可避免用户误以为新增成功。
         * 编辑已有闹钟不受影响 (编辑弹窗由列表行点击打开)。 */
        if (s_al_add_btn != NULL) {
            if (used >= UI_ALARM_MAX) lv_obj_add_state(s_al_add_btn, LV_STATE_DISABLED);
            else                      lv_obj_clear_state(s_al_add_btn, LV_STATE_DISABLED);
        }

        if (best_idx >= 0) {
            const ui_alarm_item_t *b = &td->alarms[best_idx];
            char rp[32];
            fmt_repeat(rp, sizeof(rp), b->repeat);

            snprintf(buf, sizeof(buf), "%02u : %02u", (unsigned)b->hour, (unsigned)b->minute);
            label_set_if_diff(s_al_next_time, buf);

            /* "工作日 · 还有 8 小时" (不足 1 小时显示分钟) */
            if (best_min >= 60) {
                snprintf(buf, sizeof(buf), "%s · 还有 %d 小时", rp, (int)(best_min / 60));
            } else if (best_min > 0) {
                snprintf(buf, sizeof(buf), "%s · 还有 %d 分钟", rp, (int)best_min);
            } else {
                snprintf(buf, sizeof(buf), "%s · 即将响铃", rp);
            }
            label_set_if_diff(s_al_next_info, buf);
        } else {
            label_set_if_diff(s_al_next_time, TIMER_PLACEHOLDER);
            label_set_if_diff(s_al_next_info, t ? "暂无启用的闹钟" : TIMER_PLACEHOLDER);
        }
    }

    /* ================= 模式② 倒计时 ================= */
    if (td != NULL) {
        const bool set = (td->cd_total_s > 0U || td->cd_left_s > 0U);
        s_cd_running = td->cd_running;      /* 供"开始/暂停"按钮判定 */
        if (set) {
            fmt_mmss(buf, sizeof(buf), td->cd_left_s);
            label_set_if_diff(s_cd_time, buf);
            label_set_if_diff(s_cd_state,
                              td->cd_running ? "剩余时间"
                                             : ((td->cd_left_s == 0U) ? "已结束" : "已暂停"));

            /* 进度环: 剩余 / 总时长 (总时长为 0 时视为无进度) */
            if (s_cd_arc != NULL) {
                int32_t pct = 0;
                if (td->cd_total_s > 0U) {
                    pct = (int32_t)((uint64_t)td->cd_left_s * 100U / td->cd_total_s);
                }
                if (pct < 0)   pct = 0;
                if (pct > 100) pct = 100;
                lv_arc_set_value(s_cd_arc, pct);
            }
        } else {
            label_set_if_diff(s_cd_time, TIMER_PLACEHOLDER);
            label_set_if_diff(s_cd_state, "未设定");
            if (s_cd_arc != NULL) lv_arc_set_value(s_cd_arc, 0);
        }
    }

    /* ================= 模式③ 番茄钟 ================= */
    if (td != NULL) {
        s_pm_running = td->pomo_running;    /* 供"开始/暂停"按钮判定 */

        /* 采纳中间层的设定值 (中间层是唯一权威):
         * 中间层改过设定(如切换场景)时, 界面本地值随之更新,
         * 之后弹窗预填/开始按钮/镜像三者都用这份值, 不会各说各话。
         * set_timer 已把 0 归一为默认值(25分/5分), 故这里不会是 0。 */
        s_pm_work_s = td->pomo_work_s;
        s_pm_rest_s = td->pomo_rest_s;
        if (td->pomo_rounds >= 1U && td->pomo_rounds <= UI_TIMER_ROUNDS) {
            s_pm_rounds = td->pomo_rounds;
        }
        fmt_mmss(buf, sizeof(buf), td->pomo_left_s);
        label_set_if_diff(s_pm_time, buf);

        /* 状态文案: 工作中 / 休息中, 未运行时补"已暂停" */
        if (td->pomo_phase == 0U) {
            label_set_if_diff(s_pm_state, td->pomo_running ? "专注中" : "专注 · 已暂停");
        } else {
            label_set_if_diff(s_pm_state, td->pomo_running ? "休息中" : "休息 · 已暂停");
        }

        /* 轮次圆点: 已完成的段用强调色, 当前段高亮, 其余弱化 */
        uint8_t rounds = td->pomo_rounds ? td->pomo_rounds : UI_TIMER_ROUNDS;
        if (rounds > UI_TIMER_ROUNDS) rounds = UI_TIMER_ROUNDS;
        for (uint8_t i = 0; i < UI_TIMER_ROUNDS; i++) {
            if (s_pm_dots[i] == NULL) continue;
            lv_color_t c = UI_COL_DIM;
            if (i + 1U < td->pomo_round)      c = UI_COL_ACCENT;  /* 已完成 */
            else if (i + 1U == td->pomo_round) c = UI_COL_GOOD;    /* 当前段 */
            lv_obj_set_style_bg_color(s_pm_dots[i], c, 0);
            /* 超出总段数的圆点隐藏 */
            if (i + 1U > rounds) lv_obj_add_flag(s_pm_dots[i], LV_OBJ_FLAG_HIDDEN);
            else                 lv_obj_clear_flag(s_pm_dots[i], LV_OBJ_FLAG_HIDDEN);
        }

        snprintf(buf, sizeof(buf), "第 %u / %u 轮",
                 (unsigned)td->pomo_round, (unsigned)rounds);
        label_set_if_diff(s_pm_round, buf);

        snprintf(buf, sizeof(buf), "今日已完成 %u 个番茄", (unsigned)td->pomo_done);
        label_set_if_diff(s_pm_done, buf);
    }
    mirror_timer_state(td);
}

/* 为响铃提示层生成闹钟文案 (声明见 ui_screen_timer.h)
 * 复用本文件已有的 fmt_repeat(), 保证提示层的文案与卡片列表完全一致。 */
void ui_screen_timer_format_alarm_prompt(int32_t alarm_index,
                                         char *time_out, uint32_t time_size,
                                         char *sub_out,  uint32_t sub_size)
{
    /* 输出缓冲防御: 大小为 0 或指针为空时直接返回 */
    if (time_out == NULL || time_size == 0U) return;

    /* 默认文案: 索引无效时给占位, 避免提示层显示空行 */
    snprintf(time_out, time_size, "-- : --");
    if (sub_out != NULL && sub_size > 0U) sub_out[0] = 0;

    if (alarm_index < 0 || alarm_index >= UI_ALARM_MAX) return;

    /* 读快照取该闹钟的时刻与重复方式 */
    ui_timer_data_t cur;
    ui_data_get_timer(&cur);
    const ui_alarm_item_t *a = &cur.alarms[alarm_index];
    if (!a->valid) return;

    snprintf(time_out, time_size, "%02u : %02u",
             (unsigned)a->hour, (unsigned)a->minute);

    if (sub_out != NULL && sub_size > 0U) {
        fmt_repeat(sub_out, (size_t)sub_size, a->repeat);
    }
}
