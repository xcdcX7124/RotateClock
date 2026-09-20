#ifndef __UI_SCREEN_ALERT_H_
#define __UI_SCREEN_ALERT_H_

#include <stdbool.h>
#include "lvgl.h"
#include "ui_data.h"   /* ui_action_type_t: 按钮动作沿用 UI->中间层 操作通道 */

/* 贪睡默认分钟 (闹钟响铃"再睡"动作的默认 arg) */
#define UI_ALERT_SNOOZE_DEFAULT_MIN   5

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * 提示层 (闹钟 / 倒计时 / 番茄钟 响起后的全屏提示)
 * -------------------------------------------------------------------------
 * - 独立于 4 页与设置叠加层, 建在 LVGL 顶层 (lv_layer_top), 覆盖任意页面
 * - 纯展示: 标题/大字/副文本由触发方传入; 按钮点击后自动关闭提示, 并把
 *   动作经 ui_data_post_action() 沿既有操作通道上报 (与计时页操作风格一致)
 * - 触发方(数据层)后续接入点: 在 ui_data_apply() 消费到
 *   UI_EVENT_ALARM_RING / UI_EVENT_COUNTDOWN_END / UI_EVENT_POMO_END 等事件后,
 *   按需组装内容与按钮动作调用 ui_alert_show() 即可。示例:
 *
 *     闹钟  ui_alert_show(UI_ALERT_KIND_ALARM, "闹钟", "07 : 30", "工作日 · 起床啦",
 *                         "再睡 5 分", UI_ACTION_ALARM_SNOOZE, UI_ALERT_SNOOZE_DEFAULT_MIN,
 *                         "停止",     UI_ACTION_ALARM_STOP,    alarm_index);
 *     倒计时 ui_alert_show(UI_ALERT_KIND_COUNTDOWN, "倒计时", "00 : 00", "时间到",
 *                         "知道了", UI_ACTION_NONE, 0, NULL, UI_ACTION_NONE, 0); (单确认按钮)
 *     番茄钟 阶段切换: 中间层自动开始下一阶段, 弹窗仅提醒、不等待操作;
 *            ui_alert_show(UI_ALERT_KIND_POMO, "番茄钟", "05 : 00", "开始休息",
 *                           "知道了", UI_ACTION_NONE, 0, NULL, UI_ACTION_NONE, 0);
 *            整轮完成仅提示结束:
 *            ui_alert_show(UI_ALERT_KIND_POMO, "番茄钟", "完成", "今日已完成 4 个番茄",
 *                           "知道了", UI_ACTION_NONE, 0, NULL, UI_ACTION_NONE, 0);
 * ========================================================================= */

typedef enum {
    UI_ALERT_KIND_NONE = 0,
    UI_ALERT_KIND_ALARM,      /* 闹钟响铃   */
    UI_ALERT_KIND_COUNTDOWN,  /* 倒计时结束 */
    UI_ALERT_KIND_POMO        /* 番茄钟阶段/整轮结束 */
} ui_alert_kind_t;

/* 初始化提示层 (ui_manager_init 里调用一次; 建在顶层, 默认隐藏) */
void ui_alert_init(void);

/* 弹出提示 (不自动收起; 由按钮或数据层主动 ui_alert_hide())
 *   kind            来源类型 (决定标题配色: 闹钟-蓝 / 倒计时-绿 / 番茄-琥珀)
 *   title           顶部小标签, 如 "闹钟" / "倒计时" / "番茄钟" (中文走全量 14px 字库)
 *   main            大字行, 建议为时间/数字文本 (Montserrat 48; 中文勿放此处)
 *   sub             副文本 (弱化小字)
 *   btn1_label      按钮1 文案; 传 NULL 隐藏该按钮
 *   btn1_action     按钮1 点击 -> ui_data_post_action(btn1_action, btn1_arg, 0, 0)
 *                   UI_ACTION_NONE = 仅关闭提示, 不发操作
 *   btn1_arg        按钮1 参数 (如闹钟索引、贪睡分钟)
 *   btn2_*          同按钮1 (次按钮)
 */
void ui_alert_show(ui_alert_kind_t kind,
                   const char *title, const char *main, const char *sub,
                   const char *btn1_label, ui_action_type_t btn1_action, int32_t btn1_arg,
                   const char *btn2_label, ui_action_type_t btn2_action, int32_t btn2_arg);

/* 关闭提示 (按钮点击后自动调用; 数据层也可主动调用) */
void ui_alert_hide(void);

/* =========================================================================
 * 三种提示的专用弹出接口 (按需选用, 不要都用通用 ui_alert_show)
 * -------------------------------------------------------------------------
 * 分开提供的原因: 三者的按钮与参数语义不同 ——
 *   闹钟   : 两个按钮, 且都需要带参数 (停止=索引 / 贪睡=分钟)
 *   倒计时 : 一个确认按钮, 无参数
 *   番茄钟 : 一个确认按钮, 无参数; 且分为"阶段切换"与"整轮完成"两种文案
 * 这样中间层调用时不会被通用接口的一堆可选参数干扰。
 *
 * 用户点击按钮后, 都会经 ui_data_post_action() 上报给你:
 *   闹钟   -> UI_ACTION_ALARM_STOP   (arg0 = 闹钟索引)
 *             UI_ACTION_ALARM_SNOOZE (arg0 = 贪睡分钟)
 *   倒计时 -> UI_ACTION_COUNTDOWN_DISMISS
 *   番茄钟 -> UI_ACTION_POMO_DISMISS
 * ========================================================================= */

/* 闹钟响铃: "再睡 snooze_min 分" + "停止"
 *   alarm_index : 哪个闹钟 (原样回传给 UI_ACTION_ALARM_STOP 的 arg0)
 *   snooze_min  : 贪睡分钟 (回传给 UI_ACTION_ALARM_SNOOZE 的 arg0)
 *                 <= 0 时用 UI_ALERT_SNOOZE_DEFAULT_MIN
 *   time_text   : 大字行, 如 "07 : 30" (可传 NULL 保持上次内容)
 *   sub_text    : 副文本, 如 "工作日 · 起床啦" (可传 NULL) */
void ui_alert_show_alarm(const char *time_text, const char *sub_text,
                         int32_t alarm_index, int32_t snooze_min);

/* 倒计时结束: 单个"知道了"按钮, 点击上报 UI_ACTION_COUNTDOWN_DISMISS
 *   time_text : 大字行, 一般传 "00 : 00" (可传 NULL)
 *   sub_text  : 副文本, 如 "时间到" (可传 NULL) */
void ui_alert_show_countdown(const char *time_text, const char *sub_text);

/* 番茄钟"阶段切换": 提醒用户进入下一阶段 (工作<->休息)
 *   time_text : 下一阶段的时长或剩余, 如 "05 : 00" (可传 NULL)
 *   sub_text  : 副文本, 如 "开始休息" / "继续专注" (可传 NULL) */
void ui_alert_show_pomo_phase(const char *time_text, const char *sub_text);

/* 番茄钟"整轮完成": 提示今日成果
 *   done_count : 今日已完成番茄数 (>0 时自动生成 "今日已完成 N 个番茄")
 *   sub_text   : 自定义副文本; 传 NULL 则用上面自动生成的文案 */
void ui_alert_show_pomo_done(uint8_t done_count, const char *sub_text);

/* 当前是否显示 */
bool ui_alert_is_visible(void);

#ifdef __cplusplus
}
#endif

#endif /* __UI_SCREEN_ALERT_H_ */