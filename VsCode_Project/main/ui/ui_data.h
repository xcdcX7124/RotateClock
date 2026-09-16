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
    UI_ACTION_POMO_START,
    UI_ACTION_POMO_PAUSE,
    UI_ACTION_POMO_RESET,
    UI_ACTION_POMO_SKIP,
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
    uint8_t  pomo_phase;        /* 0=工作 1=休息             */
    uint8_t  pomo_round;        /* 已完成轮次                */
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
                          uint8_t pomo_phase, uint8_t pomo_round, uint32_t pomo_left_s,
                          bool pomo_running);

/* 前端页面 -> 中间层 (用户操作入队) */
void ui_data_post_action(ui_action_type_t type, int32_t arg0, int32_t arg1, int32_t arg2);

#ifdef __cplusplus
}
#endif

#endif /* __UI_DATA_H_ */