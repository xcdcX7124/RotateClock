#ifndef __UI_DATA_H_
#define __UI_DATA_H_

/* =========================================================================
 * UI 数据接口 —— LVGL 前端对外(中间层/采集层)的唯一契约
 * -------------------------------------------------------------------------
 * 四通道设计, 全部线程安全; 内部仅用临界区做内存拷贝, 不含任何 lv_* 调用:
 *
 *   ① 状态: 中间层 -> UI     ui_data_post_*()       覆盖式快照 + 脏标记
 *   ② 事件: 中间层 -> UI     ui_data_post_event()   环形队列(边沿触发, 不覆盖)
 *   ③ 状态: UI -> 中间层     ui_data_get_ui_state() 镜像 + 版本号
 *   ④ 操作: UI -> 中间层     ui_data_poll_action()  环形队列
 *
 * 调用约定:
 *   - ui_data_post_*() / ui_data_post_event() / ui_data_post_action() /
 *     ui_data_poll_action() / ui_data_get_ui_state()
 *         可在任意任务调用 (跨任务安全)
 *   - ui_data_apply() 只能由 LVGL 任务(主循环)调用
 *   - 接口内部不做采集/网络/显示格式化, 不会阻塞调用者
 * ========================================================================= */

#include <stdint.h>
#include <stdbool.h>
#include <time.h>

#include "weather.h"       /* weather_storage_t / weather_daily_forecast_t / weather_alert_storage_t */
#include "temp_sensor.h"   /* temp_sensor_data_t */

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------- 容量常量 ------------------------- */
#define UI_TREND_MAX        24    /* 环境页趋势曲线点数 (近 24 小时) */
#define UI_EVENT_QUEUE_LEN   8    /* 中间层 -> UI 事件队列深度 */
#define UI_ACTION_QUEUE_LEN  8    /* UI -> 中间层 操作队列深度 */

/* ------------------------- 同步状态 ------------------------- */
typedef enum {
    UI_SYNC_NONE = 0,     /* 未同步        (灰点)   */
    UI_SYNC_WIFI_ONLY,    /* 仅连上 WiFi   (琥珀点) */
    UI_SYNC_OK            /* 数据已同步    (绿点)   */
} ui_sync_t;

/* ------------------------- 趋势点 (环境页曲线) ------------------------- */
typedef struct {
    float   temp;      /* 摄氏温度      */
    float   hum;       /* 相对湿度 %RH  */
    uint8_t hour;      /* 采样时刻 0~23 */
    bool    valid;     /* 该点是否有效  */
} ui_trend_point_t;

/* =========================================================================
 * 倒数日 (用户自定义日期, 如生日 / 发薪日 / 纪念日)
 * -------------------------------------------------------------------------
 * 固定两条, 与日历页底部的两个格子一一对应 (index 0 -> 左格, 1 -> 右格)。
 *
 * 两种重复模式 (repeat 字段):
 *   UI_CD_REPEAT_YEARLY  : 每年重复 —— month/day 都有效, 如生日、纪念日。
 *                          今年已过则自动顺延到明年。
 *   UI_CD_REPEAT_MONTHLY : 每月重复 —— 只用 day (month 忽略, 建议填 0),
 *                          如发薪日、还款日。本月已过则顺延到下月。
 *
 * "还有几天"由 UI 侧结合当天日期实时算出, 日期本身不含年份。
 * ========================================================================= */
#define UI_COUNTDOWN_MAX       2    /* 固定两条 (对应页面两个格子) */
#define UI_COUNTDOWN_LABEL_LEN 16   /* 名称文本长度上限 (含结尾 '\0') */

/* 倒数日重复模式 */
typedef enum {
    UI_CD_REPEAT_YEARLY = 0,   /* 每年重复 (默认): 需要 month + day */
    UI_CD_REPEAT_MONTHLY       /* 每月重复: 只用 day, month 忽略 */
} ui_countdown_repeat_t;

typedef struct {
    char    label[UI_COUNTDOWN_LABEL_LEN]; /* 名称, 如 "生日" / "发薪日" */
    uint8_t month;                         /* 公历月 1~12 (月重复时忽略) */
    uint8_t day;                           /* 公历日 1~31              */
    uint8_t repeat;                        /* ui_countdown_repeat_t    */
    bool    valid;                         /* 该项是否有效; false 则跳过 */
} ui_countdown_t;

/* =========================================================================
 * 计时页 (闹钟 / 倒计时 / 番茄钟)
 * -------------------------------------------------------------------------
 * 三个模式共用一份数据, 由 ui_data_set_timer() 一次性同步 (同步函数风格,
 * 与 ui_data_set_countdown() 一致): index 0 -> 左格, 1 -> 右格。
 *
 * 职责划分:
 *   - 计时本身 (谁在数秒 / 何时到点) 由中间层负责;
 *     中间层周期调用 ui_data_set_timer() 把最新状态推给界面。
 *   - 界面只负责"显示", 并把用户操作经 ui_action 队列回传给中间层。
 *   - 闹钟的"还有多久"由界面结合当前时间算出 (需要传 struct tm)。
 * ========================================================================= */
#define UI_ALARM_MAX        3    /* 闹钟列表最多 3 条 (对应页面 3 行) */
#define UI_TIMER_ROUNDS     4    /* 番茄钟每轮段数 (对应页面 4 个圆点) */

/* 闹钟重复位掩码 (bit0=周一 ... bit6=周日); 0 表示"单次" */
#define UI_ALARM_REP_MON     (1u << 0)
#define UI_ALARM_REP_TUE     (1u << 1)
#define UI_ALARM_REP_WED     (1u << 2)
#define UI_ALARM_REP_THU     (1u << 3)
#define UI_ALARM_REP_FRI     (1u << 4)
#define UI_ALARM_REP_SAT     (1u << 5)
#define UI_ALARM_REP_SUN     (1u << 6)
#define UI_ALARM_REP_WORKDAY (UI_ALARM_REP_MON | UI_ALARM_REP_TUE | UI_ALARM_REP_WED | \
                              UI_ALARM_REP_THU | UI_ALARM_REP_FRI)
#define UI_ALARM_REP_ALL     (0x7Fu)

typedef struct {
    uint8_t hour;      /* 0~23                        */
    uint8_t minute;    /* 0~59                        */
    uint8_t repeat;    /* 重复位掩码; 0 = 仅一次        */
    bool    enabled;   /* 是否启用 (关闭的闹钟仍显示)   */
    bool    valid;     /* 该行是否有效; false 则显示占位 */
} ui_alarm_item_t;

typedef struct {
    /* ---------- 闹钟模式 ---------- */
    ui_alarm_item_t alarms[UI_ALARM_MAX]; /* 列表 (前 3 行) */

    /* ---------- 倒计时模式 ---------- */
    uint32_t cd_total_s;   /* 本次设定的总秒数 (0 = 未设定) */
    uint32_t cd_left_s;    /* 剩余秒                        */
    bool     cd_running;   /* 是否运行中                    */

    /* ---------- 番茄钟模式 ---------- */
    /* 本轮设定值 (与倒计时的 cd_total_s 语义对称):
     * 用于让中间层读到"当前设定的工作/休息时长", 也让弹窗能用推来的值预填。
     * 0 表示尚未设定; 此时界面回退到默认值 (工作 25 分 / 休息 5 分)。 */
    uint32_t pomo_work_s;  /* 工作时间 (秒)                 */
    uint32_t pomo_rest_s;  /* 休息时间 (秒)                 */
    uint32_t pomo_left_s;  /* 当前阶段剩余秒                */
    uint8_t  pomo_phase;   /* 0 = 工作, 1 = 休息            */
    uint8_t  pomo_round;   /* 当前第几段 (1 起; 0 视为 1)   */
    uint8_t  pomo_rounds;  /* 每轮总段数 (0 视为 4)         */
    uint8_t  pomo_done;    /* 今日已完成番茄数              */
    bool     pomo_running; /* 是否运行中                    */
} ui_timer_data_t;

/* =========================================================================
 * 计时页同步 (中间层 -> UI, 任意任务可调)
 * -------------------------------------------------------------------------
 * 调用示例:
 *     ui_timer_data_t td = {0};
 *     td.alarms[0] = (ui_alarm_item_t){ 7, 30, UI_ALARM_REP_WORKDAY, true, true };
 *     td.cd_total_s = 600; td.cd_left_s = 420; td.cd_running = true;
 *     td.pomo_work_s = 1500; td.pomo_rest_s = 300;    设定: 25 分 / 5 分 
 *     td.pomo_left_s = 1481; td.pomo_phase = 0; td.pomo_round = 1;
 *     td.pomo_rounds = 4; td.pomo_done = 2; td.pomo_running = true;
 *     ui_data_set_timer(&td);
 *
 * 规则:
 *   - data == NULL 表示"本次不更新" (界面保持原样)
 *   - 结构体是一次性全量同步; 不想改的字段请沿用上次的值
 *   - hour/minute 越界 / valid=false 的闹钟行显示占位 "--"
 *   - 倒计时未设定 (cd_total_s == 0 且 cd_left_s == 0) 时显示占位
 * ========================================================================= */
void ui_data_set_timer(const ui_timer_data_t *data);

/* 计时数据读取 (仅 LVGL 任务内部使用, 与 set 对称)
 * 用途: 编辑弹窗打开时用当前值预填 (如点某条闹钟时带出它的时间与重复日) */
void ui_data_get_timer(ui_timer_data_t *out);

/* ------------------------- 设置项 ------------------------- */
typedef struct {
    uint8_t  brightness;    /* 亮度 0~100                     */
    bool     auto_bright;   /* 自动亮度                       */
    bool     hour24;        /* true=24 小时制, false=12 小时制 */
    bool     mute;          /* 静音                           */
    uint16_t refresh_min;   /* 天气刷新周期 (分钟)             */
    bool     wifi_ok;       /* WiFi 是否已连接                 */
    char     ip[16];        /* IP 文本, 如 "192.168.1.20"      */
} ui_settings_data_t;

/* ------------------------- ② 中间层 -> UI : 事件 -------------------------
 * 事件是"边沿"语义, 队列保存不会被覆盖 (与状态投递不同)。
 * 不携带指针 (中间层投递后其内存可能被复用)。
 * ------------------------------------------------------------------------- */
typedef enum {
    UI_EVENT_NONE = 0,
    UI_EVENT_ALARM_RING,        /* 闹钟响铃       arg0 = 闹钟索引 */
    UI_EVENT_ALARM_SNOOZE,      /* 贪睡           arg0 = 贪睡分钟 */
    UI_EVENT_ALARM_STOP,        /* 闹钟关闭       arg0 = 闹钟索引 */
    UI_EVENT_COUNTDOWN_START,   /* 倒计时开始     arg0 = 总秒数   */
    UI_EVENT_COUNTDOWN_PAUSE,   /* 倒计时暂停                    */
    UI_EVENT_COUNTDOWN_END,     /* 倒计时结束                    */
    UI_EVENT_POMO_PHASE,        /* 番茄钟阶段切换 arg0 = 0工作/1休息, arg1 = 轮次 */
    UI_EVENT_POMO_END,          /* 番茄钟整轮结束                */
    UI_EVENT_ALERT_NEW,         /* 出现新预警     arg0 = 级别 0~4 */
    UI_EVENT_ALERT_UPGRADE,     /* 预警级别升高   arg0 = 新级别   */
    UI_EVENT_SYNC_LOST,         /* 数据同步丢失                  */
    UI_EVENT_SYNC_RESTORED,     /* 数据同步恢复                  */
    UI_EVENT_MAX
} ui_event_type_t;

typedef struct {
    ui_event_type_t type;
    int32_t         arg0;
    int32_t         arg1;
    int32_t         arg2;
} ui_event_t;

/* ------------------------- ④ UI -> 中间层 : 操作 ------------------------- */
typedef enum {
    UI_ACTION_NONE = 0,
    UI_ACTION_ALARM_TOGGLE,        /* arg0 = 索引, arg1 = 0关/1开            */
    UI_ACTION_ALARM_SET,           /* arg0 = 索引, arg1 = 距 0 点分钟数, arg2 = 重复位掩码 */
    UI_ACTION_ALARM_DELETE,        /* arg0 = 索引                            */
    UI_ACTION_COUNTDOWN_SET,       /* arg0 = 秒                              */
    UI_ACTION_COUNTDOWN_START,
    UI_ACTION_COUNTDOWN_PAUSE,
    UI_ACTION_COUNTDOWN_RESET,
    UI_ACTION_COUNTDOWN_DISMISS,   /* 倒计时结束提示: 用户确认关闭 (arg0 = 预留, 传 0)  */
    UI_ACTION_ALARM_STOP,          /* 闹钟响铃提示: 停止 (arg0 = 闹钟索引)                     */
    UI_ACTION_ALARM_SNOOZE,        /* 闹钟响铃提示: 再睡 N 分钟 (arg0 = 贪睡分钟)               */
    UI_ACTION_POMO_START,         /* arg0 = 工作时长(秒), arg1 = 休息时长(秒), arg2 = 本轮总段数
                                   *   语义: 一次点击 = "设定参数并立即开始一轮新番茄"
                                   *         (相当于把倒计时的 SET + START 合并成一条动作)
                                   *   三处发送点 (ui_screen_timer.c 已核对):
                                   *     预设 chip    -> arg0 = 1500/2700/3600, arg1 = 300, arg2 = 4
                                   *     弹窗"确定"   -> arg0 = 0~3600, arg1 = 0~1800, arg2 = 1~4 (= UI_TIMER_ROUNDS, 与页面圆点数一致)
                                   *     开始/暂停键  -> arg0 = 界面保存的工作秒数(此处 >0), arg1/arg2 沿用上次设定
                                   *   注意: 弹窗允许把工作/休息时长选成 0 分, 故 arg0 / arg1 可能为 0,
                                   *         中间层需要自行兜底 (建议回退 25 分 / 5 分) */
    UI_ACTION_POMO_PAUSE,         /* 无参数 (arg0~arg2 传 0)                */
    UI_ACTION_POMO_RESET,         /* 无参数 (arg0~arg2 传 0): 中止本轮并回到未开始 */
    UI_ACTION_POMO_SKIP,          /* 无参数 (arg0~arg2 传 0): 跳到下一阶段   */
    UI_ACTION_POMO_DISMISS,        /* 番茄钟提示: 用户确认收起 (arg0 = 预留, 传 0)      */
    UI_ACTION_SET_BRIGHTNESS,      /* arg0 = 0~100                           */
    UI_ACTION_TOGGLE_AUTO_BRIGHT,  /* arg0 = 0/1                             */
    UI_ACTION_TOGGLE_HOUR24,       /* arg0 = 0/1                             */
    UI_ACTION_TOGGLE_MUTE,         /* arg0 = 0/1                             */
    UI_ACTION_MAX
} ui_action_type_t;

typedef struct {
    ui_action_type_t type;
    int32_t          arg0;
    int32_t          arg1;
    int32_t          arg2;
} ui_action_t;

/* ------------------------- ③ UI 状态镜像 (供中间层回读) -------------------------
 * 由前端在用户操作发生时写入, 中间层只读。配合版本号使用:
 * 版本号未变 = UI 状态无变化, 可比对后跳过处理。
 * ------------------------------------------------------------------------ */
typedef struct {
    uint8_t  page;              /* 当前显示页面索引 0~3      */
    bool     in_settings;       /* 是否正显示设置叠加层      */

    uint8_t  brightness;        /* 0~100                    */
    bool     auto_bright;
    bool     hour24;
    bool     mute;

    uint8_t  timer_mode;        /* 计时页模式 0=闹钟 1=倒计时 2=番茄钟 */
    uint32_t countdown_left_s;  /* 倒计时剩余秒              */
    bool     countdown_running; /* 倒计时是否运行中          */
    uint32_t pomo_work_s;       /* 本次设定: 工作时长 (秒)    */
    uint32_t pomo_rest_s;       /* 本次设定: 休息时长 (秒)    */
    uint8_t  pomo_rounds;       /* 本次设定: 每轮总段数       */
    uint8_t  pomo_phase;        /* 0=工作 1=休息             */
    uint8_t  pomo_round;        /* 当前第几段 (1 起)          */
    uint32_t pomo_left_s;       /* 当前阶段剩余秒            */
    bool     pomo_running;
} ui_state_t;

/* =======================================================================
 * 初始化 (由前端在 LVGL 初始化阶段调用一次)
 * ======================================================================= */
void ui_data_init(void);

/* =======================================================================
 * ① 状态投递 (中间层 -> UI)
 * 传 NULL 表示忽略本次投递。数据会被拷入内部快照, 函数返回后调用方可
 * 立即复用/释放入参内存。500ms 周期投递即可, 内部按"值变化"决定是否重绘。
 * ======================================================================= */
void ui_data_post_time(const struct tm *t);
void ui_data_post_sync(ui_sync_t st);
void ui_data_post_weather(const weather_storage_t *wx);
void ui_data_post_forecast(const weather_daily_forecast_t *fc);
void ui_data_post_alert(const weather_alert_storage_t *al);
void ui_data_post_env(const temp_sensor_data_t *env);  //环境（温湿度传感器）
void ui_data_post_trend(const ui_trend_point_t *pts, uint8_t count);
void ui_data_post_settings(const ui_settings_data_t *s);

/* 倒数日同步 (一步到位, 与 ui_data_post_* 同风格的直接设置接口)
 * -------------------------------------------------------------------------
 * 固定两条, 参数顺序与页面格子一致: index 0 -> 左格, index 1 -> 右格。
 * 每条按 repeat 字段决定重复方式 (每年 / 每月), 详见 ui_countdown_t 注释。
 *
 * 调用示例:
 *     ui_countdown_t cd[UI_COUNTDOWN_MAX] = {
 *         { { "生日" },   9, 25, UI_CD_REPEAT_YEARLY,  true },
 *         { { "发薪日" }, 0, 15, UI_CD_REPEAT_MONTHLY, true },
 *     };
 *     ui_data_set_countdown(cd);
 *
 * 规则:
 *   - items == NULL 表示"本次不更新" (界面保持原样)
 *   - 传入空名称 / valid=false 的项, 该格显示占位 "--"
 *   - 月/日越界会被内部置为无效项, 调用方无需预先校验
 *   - 任意任务均可调用 (内部只有内存拷贝 + 置脏标记)
 * ========================================================================= */
void ui_data_set_countdown(const ui_countdown_t items[UI_COUNTDOWN_MAX]);

/* 倒数日读取 (仅 LVGL 任务内部使用): 固定拷出两条, 与 set 对称。
 * 界面据此算"还有几天"; 未设置过时两条均为 valid=false (显示占位)。 */
void ui_data_get_countdown(ui_countdown_t out[UI_COUNTDOWN_MAX]);

/* =======================================================================
 * ② 事件投递 (中间层 -> UI)
 * 队列满时丢弃并累计, 可用 ui_data_event_dropped() 观察(调试用)。
 * ======================================================================= */
void     ui_data_post_event(ui_event_type_t type, int32_t arg0, int32_t arg1, int32_t arg2);
uint32_t ui_data_event_dropped(void);

/* =======================================================================
 * ③ 状态回读 (UI -> 中间层)
 * 返回版本号; out 可为 NULL (仅取版本号)。
 * ======================================================================= */
uint32_t ui_data_get_ui_state(ui_state_t *out);

/* =======================================================================
 * ④ 操作回读 (UI -> 中间层)
 * 取出一个待处理操作, 无操作返回 false。中间层按自身周期轮询即可。
 * ======================================================================= */
bool     ui_data_poll_action(ui_action_t *out);
uint32_t ui_data_action_dropped(void);

/* =======================================================================
 * 前端内部接口 (仅限 LVGL 任务调用)
 * ======================================================================= */

/* 读取趋势快照 (供环境页曲线使用; 仅 LVGL 任务调用) */
uint8_t ui_data_get_trend(ui_trend_point_t *out, uint8_t max);
/* 由主循环调用: 消费脏标记刷新界面 + 分发事件 */
void ui_data_apply(void);

/* 置位全部脏标记, 使下次 ui_data_apply() 全量刷新 (切页时调用, 保证数据最新) */
void ui_data_refresh_all(void);

/* 前端页面 -> UI 状态镜像 (用户操作后调用, 供中间层回读) */
void ui_data_ui_set_page(uint8_t page, bool in_settings);
void ui_data_ui_set_settings(uint8_t brightness, bool auto_bright, bool hour24, bool mute);
void ui_data_ui_set_timer(uint8_t mode, uint32_t countdown_left_s, bool countdown_running,
                          uint32_t pomo_work_s, uint32_t pomo_rest_s, uint8_t pomo_rounds,
                          uint8_t pomo_phase, uint8_t pomo_round, uint32_t pomo_left_s,
                          bool pomo_running);

/* 前端页面 -> 中间层 (用户操作入队) */
void ui_data_post_action(ui_action_type_t type, int32_t arg0, int32_t arg1, int32_t arg2);

#ifdef __cplusplus
}
#endif

#endif /* __UI_DATA_H_ */