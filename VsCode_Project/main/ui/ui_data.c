#include "ui_data.h"
#include "ui_status_bar.h"
#include "ui_screen_home.h"
#include "ui_screen_weather.h"
#include "ui_screen_env.h"
#include "ui_screen_calendar.h"
#include "ui_screen_timer.h"
#include "ui_screen_alert.h"
#include "ui_screen_settings.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "esp_log.h"

#include <string.h>
#include <stdio.h>

/* =========================================================================
 * UI 数据层实现 (见 ui_data.h)
 * -------------------------------------------------------------------------
 * 线程模型:
 *   ① 状态快照 s_xxx    : 中间层写(临界区) / LVGL任务读(临界区)
 *   ② 事件队列 s_evq    : 中间层写(临界区) / LVGL任务读(临界区)
 *   ③ 状态镜像 s_uistate: LVGL任务写(临界区) / 中间层读(临界区)
 *   ④ 操作队列 s_actq   : LVGL任务写(临界区) / 中间层读(临界区)
 *
 *   s_tmp_xxx 为 LVGL 任务独占的临时拷贝, 不入锁:
 *   锁内只做 memcpy, 锁外再调用 lv_* 接口, 避免"持锁做界面操作"。
 * ========================================================================= */

static const char *TAG = "ui_data";

/* ------------------------- 锁 ------------------------- */
static SemaphoreHandle_t s_lock_data   = NULL;   /* 快照 + 脏标记 */
static SemaphoreHandle_t s_lock_event  = NULL;   /* 事件队列      */
static SemaphoreHandle_t s_lock_state  = NULL;   /* 状态镜像      */
static SemaphoreHandle_t s_lock_action = NULL;   /* 操作队列      */

#define LOCK(l)   do { if ((l) != NULL) (void)xSemaphoreTake((l), portMAX_DELAY); } while (0)
#define UNLOCK(l) do { if ((l) != NULL) (void)xSemaphoreGive((l)); } while (0)

/* ------------------------- ① 状态快照 (中间层 -> UI) ------------------------- */
typedef struct {
    bool time;
    bool sync;
    bool weather;
    bool forecast;
    bool alert;
    bool env;
    bool trend;
    bool settings;
    bool countdown;
    bool timer;
} ui_dirty_t;

static ui_dirty_t s_dirty;

static struct tm                s_time;
static bool                     s_time_valid = false;   /* 收到过真实时间才允许刷新 */
static ui_sync_t                s_sync;
static weather_storage_t        s_weather;
static weather_daily_forecast_t s_forecast;
static weather_alert_storage_t  s_alert;
static temp_sensor_data_t       s_env;
static ui_trend_point_t         s_trend[UI_TREND_MAX];
static uint8_t                  s_trend_n;
static ui_settings_data_t       s_settings;
static ui_countdown_t           s_countdown[UI_COUNTDOWN_MAX];
static ui_timer_data_t          s_timer_data;
static bool                     s_timer_valid;   /* 收到过 timer 数据才允许刷新 */

/* LVGL 任务独占的临时拷贝 (锁外使用) */
static struct tm                s_tmp_time;
static ui_sync_t                s_tmp_sync;
static weather_storage_t        s_tmp_weather;
static weather_daily_forecast_t s_tmp_forecast;
static weather_alert_storage_t  s_tmp_alert;
static temp_sensor_data_t       s_tmp_env;
static ui_timer_data_t          s_tmp_timer;
static ui_settings_data_t       s_tmp_settings;

/* ------------------------- ② 事件队列 (中间层 -> UI) ------------------------- */
static ui_event_t s_evq[UI_EVENT_QUEUE_LEN];
static uint8_t    s_ev_head;
static uint8_t    s_ev_tail;
static uint8_t    s_ev_count;
static uint32_t   s_ev_dropped;

/* ------------------------- ④ 操作队列 (UI -> 中间层) ------------------------- */
static ui_action_t s_actq[UI_ACTION_QUEUE_LEN];
static uint8_t     s_act_head;
static uint8_t     s_act_tail;
static uint8_t     s_act_count;
static uint32_t    s_act_dropped;

/* ------------------------- ③ 状态镜像 (UI -> 中间层) ------------------------- */
static ui_state_t s_uistate;
static uint32_t   s_uistate_ver;

/* ------------------------- 当前可见页 (刷新策略 B) -------------------------
 * 仅由 LVGL 任务写入/读取 (ui_data_ui_set_page 与 ui_data_apply 都在主循环),
 * 因此无需加锁。ui_data_apply() 只在页面对应位可见时刷新其控件, 避免
 * 非当前页也重绘造成的无效开销; 切页时 ui_manager 会调 refresh_all()
 * 重新置位脏标记, 保证新页面立刻拿到最新数据。
 * ------------------------------------------------------------------------- */
static uint8_t s_cur_page        = 0;     /* 当前页索引 (0~3)   */
static bool    s_cur_in_settings = false; /* 是否显示设置叠加层 */

/* ------------------------- 内部工具 ------------------------- */

/* 强制字符串末尾结束符: 防止调用方传入未终止的定长数组导致越界读取 */
static void str_guard(char *s, size_t n)
{
    if (s != NULL && n > 0U) s[n - 1U] = '\0';
}

/* -------------------------------------------------------------------------
 * 初始化
 * ------------------------------------------------------------------------- */
void ui_data_init(void)
{
    if (s_lock_data != NULL) return;   /* 幂等: 重复调用直接返回 */

    s_lock_data   = xSemaphoreCreateMutex();
    s_lock_event  = xSemaphoreCreateMutex();
    s_lock_state  = xSemaphoreCreateMutex();
    s_lock_action = xSemaphoreCreateMutex();

    memset(&s_uistate, 0, sizeof(s_uistate));
    s_uistate.hour24 = true;           /* 默认 24 小时制 */
    s_uistate.page   = 0;

    s_sync        = UI_SYNC_NONE;
    s_dirty.sync  = true;              /* 开机先显示"未同步" */

    /* 设置快照初值: 取代码中既有事实, 而非臆造 ——
     *   亮度 50   : Brightness_Ctrl_Init() 的 LEDC 初始占空比 512/1024 = 50%
     *   24 小时制 : 与下方镜像 s_uistate.hour24 的既有默认保持同一取值, 避免两处互相矛盾
     * 其余字段留给中间层投递 (refresh_min=0 / ip 为空时界面显示占位 "--") */
    s_settings.brightness = 50U;
    s_settings.hour24     = true;
    s_uistate_ver = 1U;
}

/* -------------------------------------------------------------------------
 * ① 状态投递
 * ------------------------------------------------------------------------- */
void ui_data_post_time(const struct tm *t)
{
    if (t == NULL) return;
    LOCK(s_lock_data);
    s_time       = *t;
    s_time_valid = true;
    s_dirty.time = true;
    UNLOCK(s_lock_data);
}

void ui_data_post_sync(ui_sync_t st)
{
    LOCK(s_lock_data);
    if (s_sync != st) {
        s_sync       = st;
        s_dirty.sync = true;
    }
    UNLOCK(s_lock_data);
}

void ui_data_post_weather(const weather_storage_t *wx)
{
    if (wx == NULL) return;
    LOCK(s_lock_data);
    s_weather = *wx;
    str_guard(s_weather.text, sizeof(s_weather.text));
    str_guard(s_weather.city, sizeof(s_weather.city));
    s_dirty.weather = true;
    UNLOCK(s_lock_data);
}

void ui_data_post_forecast(const weather_daily_forecast_t *fc)
{
    if (fc == NULL) return;
    LOCK(s_lock_data);
    s_forecast = *fc;
    str_guard(s_forecast.fx_date,    sizeof(s_forecast.fx_date));
    str_guard(s_forecast.temp_max,   sizeof(s_forecast.temp_max));
    str_guard(s_forecast.temp_min,   sizeof(s_forecast.temp_min));
    str_guard(s_forecast.text_day,   sizeof(s_forecast.text_day));
    str_guard(s_forecast.text_night, sizeof(s_forecast.text_night));
    str_guard(s_forecast.precip,     sizeof(s_forecast.precip));
    str_guard(s_forecast.pop,        sizeof(s_forecast.pop));
    str_guard(s_forecast.sunrise,    sizeof(s_forecast.sunrise));
    str_guard(s_forecast.sunset,     sizeof(s_forecast.sunset));
    s_dirty.forecast = true;
    UNLOCK(s_lock_data);
}

void ui_data_post_alert(const weather_alert_storage_t *al)
{
    if (al == NULL) return;
    LOCK(s_lock_data);
    s_alert = *al;
    if (s_alert.count > MAX_ALERT_STORAGE_COUNT) {
        s_alert.count = MAX_ALERT_STORAGE_COUNT;
    }
    for (uint8_t i = 0; i < MAX_ALERT_STORAGE_COUNT; i++) {
        str_guard(s_alert.items[i].id,         sizeof(s_alert.items[i].id));
        str_guard(s_alert.items[i].headline,   sizeof(s_alert.items[i].headline));
        str_guard(s_alert.items[i].event_name, sizeof(s_alert.items[i].event_name));
        str_guard(s_alert.items[i].severity,   sizeof(s_alert.items[i].severity));
        str_guard(s_alert.items[i].color_code, sizeof(s_alert.items[i].color_code));
        str_guard(s_alert.items[i].pub_time,   sizeof(s_alert.items[i].pub_time));
    }
    str_guard(s_alert.city, sizeof(s_alert.city));
    s_dirty.alert = true;
    UNLOCK(s_lock_data);
}

void ui_data_post_env(const temp_sensor_data_t *env)
{
    if (env == NULL) return;
    LOCK(s_lock_data);
    s_env       = *env;
    s_dirty.env = true;
    UNLOCK(s_lock_data);
}

void ui_data_post_trend(const ui_trend_point_t *pts, uint8_t count)
{
    if (pts == NULL || count == 0U) return;
    if (count > UI_TREND_MAX) count = UI_TREND_MAX;
    LOCK(s_lock_data);
    memcpy(s_trend, pts, sizeof(ui_trend_point_t) * (size_t)count);
    s_trend_n          = count;
    s_dirty.trend      = true;
    UNLOCK(s_lock_data);
}

void ui_data_post_settings(const ui_settings_data_t *s)
{
    if (s == NULL) return;
    LOCK(s_lock_data);
    s_settings = *s;
    str_guard(s_settings.ip, sizeof(s_settings.ip));
    s_dirty.settings = true;
    s_dirty.countdown = true;
    s_dirty.timer     = true;
    UNLOCK(s_lock_data);
}

void ui_data_set_countdown(const ui_countdown_t items[UI_COUNTDOWN_MAX])
{
    if (items == NULL) return;                     /* NULL => 本次不更新 */

    /* 先在锁外做规范化 (纯计算, 不碰共享数据), 再一次性拷入 */
    ui_countdown_t clean[UI_COUNTDOWN_MAX];
    for (uint8_t i = 0; i < UI_COUNTDOWN_MAX; i++) {
        clean[i] = items[i];

        /* 强制名称以 '\0' 结尾, 防止调用方给未终止的定长数组 */
        clean[i].label[UI_COUNTDOWN_LABEL_LEN - 1U] = '\0';

        /* 模式取值越界时归为"每年重复", 避免 UI 侧再去判断 */
        if (clean[i].repeat != UI_CD_REPEAT_MONTHLY) {
            clean[i].repeat = UI_CD_REPEAT_YEARLY;
        }

        /* 日期合法性校验, 越界视为无效项 (调用方无需预先校验) */
        if (clean[i].day < 1U || clean[i].day > 31U) {
            clean[i].valid = false;
        } else if (clean[i].repeat == UI_CD_REPEAT_YEARLY) {
            if (clean[i].month < 1U || clean[i].month > 12U) {
                clean[i].valid = false;
            }
        }
    }

    LOCK(s_lock_data);
    memcpy(s_countdown, clean, sizeof(s_countdown));
    s_dirty.countdown = true;
    s_dirty.timer     = true;
    UNLOCK(s_lock_data);
}

void ui_data_get_countdown(ui_countdown_t out[UI_COUNTDOWN_MAX])
{
    if (out == NULL) return;
    LOCK(s_lock_data);
    memcpy(out, s_countdown, sizeof(s_countdown));
    UNLOCK(s_lock_data);
}

void ui_data_set_timer(const ui_timer_data_t *data)
{
    if (data == NULL) return;                     /* NULL => 本次不更新 */

    /* 锁外规范化 (纯计算), 再整份拷入 */
    ui_timer_data_t clean = *data;

    /* 闹钟: 时刻越界 -> 该行无效; 重复掩码只保留低 7 位 */
    for (uint8_t i = 0; i < UI_ALARM_MAX; i++) {
        if (clean.alarms[i].hour > 23U || clean.alarms[i].minute > 59U) {
            clean.alarms[i].valid = false;
        }
        clean.alarms[i].repeat &= (uint8_t)UI_ALARM_REP_ALL;
    }

    /* 番茄钟: 未设定时长时回退到默认值 (工作 25 分 / 休息 5 分),
     * 避免界面拿 0 去算比例或做预填 */
    if (clean.pomo_work_s == 0U) clean.pomo_work_s = 25U * 60U;
    if (clean.pomo_rest_s == 0U) clean.pomo_rest_s =  5U * 60U;

    /* 番茄钟: 段号/总段数做下限保护, 避免界面出现"第 0 / 0 轮" */
    if (clean.pomo_rounds == 0U) clean.pomo_rounds = UI_TIMER_ROUNDS;
    if (clean.pomo_rounds > UI_TIMER_ROUNDS) clean.pomo_rounds = UI_TIMER_ROUNDS;
    if (clean.pomo_round == 0U) clean.pomo_round = 1U;
    if (clean.pomo_round > clean.pomo_rounds) clean.pomo_round = clean.pomo_rounds;

    LOCK(s_lock_data);
    s_timer_data  = clean;
    s_timer_valid = true;
    s_dirty.timer = true;
    UNLOCK(s_lock_data);
}

void ui_data_get_timer(ui_timer_data_t *out)
{
    if (out == NULL) return;
    LOCK(s_lock_data);
    *out = s_timer_data;
    UNLOCK(s_lock_data);
}

/* -------------------------------------------------------------------------
 * ② 事件投递 / 查询
 * ------------------------------------------------------------------------- */
void ui_data_post_event(ui_event_type_t type, int32_t arg0, int32_t arg1, int32_t arg2)
{
    if (type <= UI_EVENT_NONE || type >= UI_EVENT_MAX) return;

    LOCK(s_lock_event);
    if (s_ev_count >= UI_EVENT_QUEUE_LEN) {
        s_ev_dropped++;                 /* 队列满: 计数丢弃, 便于调试观察 */
    } else {
        s_evq[s_ev_tail].type = type;
        s_evq[s_ev_tail].arg0 = arg0;
        s_evq[s_ev_tail].arg1 = arg1;
        s_evq[s_ev_tail].arg2 = arg2;
        s_ev_tail = (uint8_t)((s_ev_tail + 1U) % UI_EVENT_QUEUE_LEN);
        s_ev_count++;
    }
    UNLOCK(s_lock_event);
}

uint32_t ui_data_event_dropped(void)
{
    uint32_t n;
    LOCK(s_lock_event);
    n = s_ev_dropped;
    UNLOCK(s_lock_event);
    return n;
}

/* 内部: 取出一条事件 (LVGL 任务使用) */
static bool evq_pop(ui_event_t *out)
{
    bool ok = false;
    if (out == NULL) return false;
    LOCK(s_lock_event);
    if (s_ev_count > 0U) {
        *out      = s_evq[s_ev_head];
        s_ev_head = (uint8_t)((s_ev_head + 1U) % UI_EVENT_QUEUE_LEN);
        s_ev_count--;
        ok = true;
    }
    UNLOCK(s_lock_event);
    return ok;
}

/* -------------------------------------------------------------------------
 * ③ 状态回读 (UI -> 中间层)
 * ------------------------------------------------------------------------- */
uint32_t ui_data_get_ui_state(ui_state_t *out)
{
    uint32_t ver;
    LOCK(s_lock_state);
    ver = s_uistate_ver;
    if (out != NULL) *out = s_uistate;
    UNLOCK(s_lock_state);
    return ver;
}

/* -------------------------------------------------------------------------
 * ④ 操作队列 (UI -> 中间层)
 * ------------------------------------------------------------------------- */
void ui_data_post_action(ui_action_type_t type, int32_t arg0, int32_t arg1, int32_t arg2)
{
    if (type <= UI_ACTION_NONE || type >= UI_ACTION_MAX) return;

    LOCK(s_lock_action);
    if (s_act_count >= UI_ACTION_QUEUE_LEN) {
        s_act_dropped++;
    } else {
        s_actq[s_act_tail].type = type;
        s_actq[s_act_tail].arg0 = arg0;
        s_actq[s_act_tail].arg1 = arg1;
        s_actq[s_act_tail].arg2 = arg2;
        s_act_tail = (uint8_t)((s_act_tail + 1U) % UI_ACTION_QUEUE_LEN);
        s_act_count++;
    }
    UNLOCK(s_lock_action);
}

bool ui_data_poll_action(ui_action_t *out)
{
    bool ok = false;
    if (out == NULL) return false;
    LOCK(s_lock_action);
    if (s_act_count > 0U) {
        *out       = s_actq[s_act_head];
        s_act_head = (uint8_t)((s_act_head + 1U) % UI_ACTION_QUEUE_LEN);
        s_act_count--;
        ok = true;
    }
    UNLOCK(s_lock_action);
    return ok;
}

uint32_t ui_data_action_dropped(void)
{
    uint32_t n;
    LOCK(s_lock_action);
    n = s_act_dropped;
    UNLOCK(s_lock_action);
    return n;
}

/* -------------------------------------------------------------------------
 * 状态镜像写入 (仅 LVGL 任务调用)
 * ------------------------------------------------------------------------- */
static void uistate_touch(void)
{
    s_uistate_ver++;
    if (s_uistate_ver == 0U) s_uistate_ver = 1U;   /* 0 保留为"未初始化" */
}

void ui_data_ui_set_page(uint8_t page, bool in_settings)
{
    /* 同步本地副本供 ui_data_apply() 判断当前可见页 (同一任务, 无需加锁) */
    s_cur_page        = page;
    s_cur_in_settings = in_settings;

    LOCK(s_lock_state);
    if (s_uistate.page != page || s_uistate.in_settings != in_settings) {
        s_uistate.page        = page;
        s_uistate.in_settings = in_settings;
        uistate_touch();
    }
    UNLOCK(s_lock_state);
}

void ui_data_ui_set_settings(uint8_t brightness, bool auto_bright, bool hour24, bool mute)
{
    LOCK(s_lock_state);
    if (s_uistate.brightness  != brightness  ||
        s_uistate.auto_bright != auto_bright ||
        s_uistate.hour24      != hour24      ||
        s_uistate.mute        != mute) {
        s_uistate.brightness  = brightness;
        s_uistate.auto_bright = auto_bright;
        s_uistate.hour24      = hour24;
        s_uistate.mute        = mute;
        uistate_touch();
    }
    UNLOCK(s_lock_state);
}

void ui_data_ui_set_timer(uint8_t mode, uint32_t countdown_left_s, bool countdown_running,
                          uint32_t pomo_work_s, uint32_t pomo_rest_s, uint8_t pomo_rounds,
                          uint8_t pomo_phase, uint8_t pomo_round, uint32_t pomo_left_s,
                          bool pomo_running)
{
    LOCK(s_lock_state);
    s_uistate.timer_mode        = mode;
    s_uistate.countdown_left_s  = countdown_left_s;
    s_uistate.countdown_running = countdown_running;
    s_uistate.pomo_work_s       = pomo_work_s;
    s_uistate.pomo_rest_s       = pomo_rest_s;
    s_uistate.pomo_rounds       = pomo_rounds;
    s_uistate.pomo_phase        = pomo_phase;
    s_uistate.pomo_round        = pomo_round;
    s_uistate.pomo_left_s       = pomo_left_s;
    s_uistate.pomo_running      = pomo_running;
    uistate_touch();
    UNLOCK(s_lock_state);
}

/* -------------------------------------------------------------------------
 * 刷新控制
 * ------------------------------------------------------------------------- */
void ui_data_refresh_all(void)
{
    LOCK(s_lock_data);
    s_dirty.time     = true;
    s_dirty.sync     = true;
    s_dirty.weather  = true;
    s_dirty.forecast = true;
    s_dirty.alert    = true;
    s_dirty.env      = true;
    s_dirty.trend    = true;
    s_dirty.settings = true;
    s_dirty.countdown = true;
    s_dirty.timer     = true;
    UNLOCK(s_lock_data);
}

/* 读取趋势快照 (环境页曲线用; 仅 LVGL 任务调用) */
uint8_t ui_data_get_trend(ui_trend_point_t *out, uint8_t max)
{
    uint8_t n = 0;
    if (out == NULL || max == 0U) return 0U;
    LOCK(s_lock_data);
    n = (s_trend_n < max) ? s_trend_n : max;
    if (n > 0U) memcpy(out, s_trend, sizeof(ui_trend_point_t) * (size_t)n);
    UNLOCK(s_lock_data);
    return n;
}


/* -------------------------------------------------------------------------
 * 主循环应用: 消费脏标记刷新界面 + 分发事件 (仅 LVGL 任务调用)
 * ------------------------------------------------------------------------- */
void ui_data_apply(void)
{
    bool d_time, d_sync, d_weather, d_forecast, d_alert, d_env, d_trend, d_settings, d_countdown, d_timer;
    bool timer_valid = false;
    bool t_valid = false;

    /* ---------- ① 锁内: 取快照到临时拷贝, 同时清脏标记 ----------
     * 清标记与取数据在同一临界区, 保证"清标记后新到的数据"会重新置位,
     * 不会被本次清除动作吞掉。                                          */
    LOCK(s_lock_data);
    d_time     = s_dirty.time;
    d_sync     = s_dirty.sync;
    d_weather  = s_dirty.weather;
    d_forecast = s_dirty.forecast;
    d_alert    = s_dirty.alert;
    d_env      = s_dirty.env;
    d_trend    = s_dirty.trend;
    d_settings = s_dirty.settings;
    d_countdown = s_dirty.countdown;
    d_timer     = s_dirty.timer;

    if (d_time)     { s_tmp_time     = s_time;         t_valid = s_time_valid; s_dirty.time = false; }
    if (d_sync)     { s_tmp_sync     = s_sync;         s_dirty.sync     = false; }
    if (d_weather)  { s_tmp_weather  = s_weather;      s_dirty.weather  = false; }
    if (d_forecast) { s_tmp_forecast = s_forecast;     s_dirty.forecast = false; }
    if (d_alert)    { s_tmp_alert    = s_alert;        s_dirty.alert    = false; }
    if (d_env)      { s_tmp_env      = s_env;          s_dirty.env      = false; }
    if (d_trend)    { s_dirty.trend = false; }
    if (d_settings) { s_tmp_settings = s_settings;  s_dirty.settings = false; }
    if (d_countdown) { s_dirty.countdown = false; }
    if (d_timer)     { s_tmp_timer = s_timer_data; timer_valid = s_timer_valid; s_dirty.timer = false; }
    UNLOCK(s_lock_data);

    /* ---------- ② 锁外: 应用到界面 (lv_* 只在此处出现) ----------
     * 刷新策略 B: 只驱动"当前可见页"的控件, 其余页面的数据仅保留在快照中,
     * 待切页时由 ui_manager -> ui_data_refresh_all() 重新置脏后再刷。
     * 状态栏是所有页面共用的公共组件, 无论在哪一页都刷新。            */

    /* 状态栏 (所有已注册实例)。时间未就绪时跳过, 保留初始占位 "--" */
    if (d_time && t_valid) ui_status_bar_set_time(&s_tmp_time);
    if (d_sync)            ui_status_bar_set_sync(s_tmp_sync);
    /* 12/24 小时制: 状态栏是公共组件, 不受当前页影响, 故在此统一下发 */
    if (d_settings)        ui_status_bar_set_hour24(s_tmp_settings.hour24);

    /* 设置页是叠加层 (不属于 4 个物理面): 显示设置页时只刷设置页, 否则刷当前页。
     * 切页 / 进出设置时 ui_manager 会调 refresh_all() 重新置位脏标记。 */
    if (s_cur_in_settings) {
        /* ---------- 设置页 (叠加层) ----------
         * 设置页的显示值全部来自设置快照, 故只在收到新设置时刷新一次 */
        if (d_settings) ui_screen_settings_update(&s_tmp_settings);
    } else {
        switch (s_cur_page) {
        case 0: /* ---------- 主页 ---------- */
            /* 12/24 制式须先于时间刷新下发: 切制式时它会用缓存时间自刷一次 */
            if (d_settings) ui_screen_home_set_hour24(s_tmp_settings.hour24);
            if (d_time && t_valid) ui_screen_home_update_time(&s_tmp_time);
            if (d_weather) {
                ui_status_bar_set_city(s_tmp_weather.is_valid ? s_tmp_weather.city : NULL);
                ui_screen_home_update_weather(&s_tmp_weather);
            }
            if (d_forecast) ui_screen_home_update_forecast(&s_tmp_forecast);
            if (d_alert)    ui_screen_home_update_alert(&s_tmp_alert);
            if (d_env)      ui_screen_home_update_env(&s_tmp_env);
            break;

        case 1: /* ---------- 天气页 ---------- */
            if (d_weather)  ui_screen_weather_update_weather(&s_tmp_weather);
            if (d_forecast) ui_screen_weather_update_forecast(&s_tmp_forecast);
            if (d_alert)    ui_screen_weather_update_alert(&s_tmp_alert);
            break;

        case 2: /* ---------- 环境页 ----------
                 * 室内来自 d_env, 室外对比来自 d_weather;
                 * 趋势曲线由页面内部调 ui_data_get_trend() 拉取, 故 d_trend
                 * 也触发一次刷新 (数据本身不在本次快照里传递) */
            if (d_env || d_weather || d_trend) {
                ui_screen_env_update(d_env     ? &s_tmp_env     : NULL,
                                     d_weather ? &s_tmp_weather : NULL);
            }
            break;

        case 3: /* ---------- 日历页 (+ 其子页"计时") ----------
                 * 倒数卡依赖"当天日期"算天数, 故 countdown 变化时也需重算;
                 * 计时页的闹钟"还有多久"同样依赖当前时间, 故一并纳入条件 */
            if ((d_time || d_countdown) && t_valid) {
                ui_screen_calendar_update(&s_tmp_time);
            }
            if ((d_timer || (d_time && t_valid))) {
                ui_screen_timer_update(timer_valid ? &s_tmp_timer : NULL,
                                       t_valid ? &s_tmp_time : NULL);
            }
            break;

        default:
            break;
        }
    }

    /* ---------- ③ 事件分发 (中间层事件 -> 提示弹窗) ----------
     * 响铃类事件用全屏提示层弹出; 用户点按钮后, 提示层会沿 action 通道
     * 把 UI_ACTION_ALARM_STOP / _SNOOZE / COUNTDOWN_DISMISS / POMO_DISMISS
     * 回传给中间层, 由中间层决定何时停蜂鸣器。 */
    ui_event_t ev;
    while (evq_pop(&ev)) {
        switch (ev.type) {

        case UI_EVENT_ALARM_RING: {
            /* arg0 = 闹钟索引。时间/重复方式的文案规则与卡片列表一致,
             * 故直接向计时页索取 (它内部复用同一个格式化函数)。 */
            char time_text[16];
            char sub_text[32];
            ui_screen_timer_format_alarm_prompt(ev.arg0,
                                               time_text, sizeof(time_text),
                                               sub_text,  sizeof(sub_text));
            /* 贪睡分钟用事件 arg1 (中间层可指定), <=0 时提示层用默认值 */
            ui_alert_show_alarm(time_text, sub_text, ev.arg0, ev.arg1);
            break;
        }

        case UI_EVENT_COUNTDOWN_END: {
            /* 倒计时到点: 大字固定显示 00 : 00 (剩余时间已归零) */
            ui_alert_show_countdown("00 : 00", "时间到");
            break;
        }

        case UI_EVENT_POMO_PHASE: {
            /* arg0 = 0 进入工作 / 1 进入休息; arg1 = 轮次 */
            const char *sub = (ev.arg0 == 0) ? "继续专注" : "开始休息";
            ui_alert_show_pomo_phase(NULL, sub);
            break;
        }

        case UI_EVENT_POMO_END: {
            ui_timer_data_t cur;
            ui_data_get_timer(&cur);
            ui_alert_show_pomo_done(cur.pomo_done, NULL);
            break;
        }

        default:
            /* 其余事件暂无界面动作, 保留日志便于联调 */
            ESP_LOGI(TAG, "event=%d args=(%d,%d,%d)",
                     (int)ev.type, (int)ev.arg0, (int)ev.arg1, (int)ev.arg2);
            break;
        }
    }
}