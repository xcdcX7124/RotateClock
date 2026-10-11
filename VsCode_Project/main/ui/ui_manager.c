#include "ui_manager.h"
#include "ui_theme.h"
#include "ui_data.h"
#include "ui_screen_home.h"
#include "ui_screen_weather.h"
#include "ui_screen_env.h"
#include "ui_screen_calendar.h"
#include "ui_screen_settings.h"
#include "ui_screen_alert.h"
#include "ui_orientation.h"
#include "ui_transition.h"
#include "tilt_switch.h"

/* 调试: 1 = 开机直接显示设置页预览; 0 = 正常从主页启动 */
#define UI_SETTINGS_PREVIEW   0

#define UI_PAGE_COUNT          4

/* 设置页手势: 从主页方向(0)旋转离开后在窗口内反向转回 0 = 设置开关 (双向对称) */
#define SET_GESTURE_WINDOW_MS 500
#define TILT_POLL_STEP         10   /* 主循环 2ms/次, 10 次 ≈ 20ms = TILT_POLL_MS */

static lv_obj_t *s_pages[UI_PAGE_COUNT];
static uint8_t   s_current = 0;
static lv_obj_t *s_settings = NULL;   /* 设置页 (叠加层, 非物理面) */
static bool     s_in_settings  = false;  /* 当前是否显示设置页 */
static uint8_t  s_gest_phase   = 0;     /* 0=待命, 1=已离开主页待回 */
static uint32_t s_gest_t0      = 0;     /* 离开主页的时刻 (lv_tick) */
static bool     s_gest_from_settings = false; /* 本次序列起点是否在设置页 */
static ui_trans_dir_t s_gest_dir = UI_TRANS_DIR_CW; /* 离开主页的旋转方向 (设置页取反) */

/* -------------------------------------------------------------------------
 * 过渡层"翻转帧"回调: 新页已真正可见 -> 置全量脏标记 + 上报页面状态
 * page/in_settings 由过渡层按"请求登记时"的值回传, 避免排队期间状态错位
 * ------------------------------------------------------------------------- */
static void on_page_applied(uint8_t page, bool in_settings)
{
    ui_data_refresh_all();
    ui_data_ui_set_page(page, in_settings);
}

/* 物理旋转方向 -> 扫过方向 (无法判定"跳到对面面"时按顺时针处理) */
static ui_trans_dir_t dir_from_tilt(tilt_dir_t d)
{
    return (d == TILT_DIR_CCW) ? UI_TRANS_DIR_CCW : UI_TRANS_DIR_CW;
}

/* 反向 (进出设置时用: 与手转回来的方向一致) */
static ui_trans_dir_t dir_reverse(ui_trans_dir_t d)
{
    return (d == UI_TRANS_DIR_CW) ? UI_TRANS_DIR_CCW : UI_TRANS_DIR_CW;
}

void ui_manager_switch_to(uint8_t page, ui_trans_dir_t dir)
{
    if (page >= UI_PAGE_COUNT) return;
    if (page == s_current)      return;
    s_in_settings = false;   /* 任何普通切页都会离开设置叠加层 */
    s_current = page;
    if (page == 3) ui_screen_calendar_restore_sub();   /* 恢复日历面子页 (日历/计时) */

    ui_transition_start(s_pages[page], ui_orientation_get(page), dir, page, false);
}

/* 进入设置叠加层: 与主页同旋转 (90° 横屏), 扫过方向 = 回程方向 (离开方向取反) */
static void switch_to_settings(ui_trans_dir_t dir)
{
    s_current = 0;
    s_in_settings = true;

    ui_transition_start(s_settings, ui_orientation_get(0), dir, 0, true);
}

void ui_manager_init(void)
{
    ui_theme_init();
    ui_alert_init();        /* 提示层 (闹钟/倒计时/番茄钟响铃全屏提示, 默认隐藏) */
    ui_transition_init(on_page_applied);   /* 过渡层: 顶层覆盖对象, 先于页面建立 */
    TILT_GPIO_Init();       /* 倾倒开关初始化 (未接线时不会产生切换, 无副作用) */

    s_pages[0] = ui_screen_home_create();
    s_pages[1] = ui_screen_weather_create();
    s_pages[2] = ui_screen_env_create();
    s_pages[3] = ui_screen_calendar_create();
    s_settings = ui_screen_settings_create();
    ui_orientation_set(0);          /* 主页/设置页方向: 90° 横屏 (让预览显示正确) */
    lv_scr_load(s_pages[0]);
#if UI_SETTINGS_PREVIEW
    lv_scr_load(s_settings);         /* 预览模式: 直接停在设置页 */
    s_in_settings = true;
#endif
    on_page_applied(0, s_in_settings);   /* 初始全量刷新 + 上报页面状态 */
}

void ui_manager_task(void)
{
    /* 过渡推进: 每 2ms 调用一次 (不受下面 20ms 倾转节流影响) */
    ui_transition_update();

    /* 每 ~20ms 驱动倾倒状态机; 有稳定切换时执行"切页 + 设置手势判定" */
    static uint8_t step = 0;
    if (++step < TILT_POLL_STEP) return;
    step = 0;

    /* 提示层显示期间屏蔽切页手势 (响铃提示为模态, 翻转不打断) */
    if (ui_alert_is_visible()) return;

    TILT_Update();
    if (!TILT_StateChanged()) return;

    uint8_t        mode = (uint8_t)(TILT_GetMode() % UI_PAGE_COUNT);
    tilt_dir_t     tdir = TILT_GetDir();
    uint32_t       now  = lv_tick_get();
    ui_trans_dir_t dir  = dir_from_tilt(tdir);

    if (s_gest_phase == 0) {
        /* 待命: 记录"从主页方向离开"的开始 (方案B: 先正常切页允许闪现) */
        if (mode != 0 && (tdir == TILT_DIR_CW || tdir == TILT_DIR_CCW)) {
            s_gest_phase         = 1;
            s_gest_t0            = now;
            s_gest_from_settings = s_in_settings;
            s_gest_dir           = dir;
        }
        ui_manager_switch_to(mode, dir);
    }
    else {
        /* 待回: 回到主页方向且窗口内 -> 设置开关; 否则取消序列正常切页 */
        if (mode == 0) {
            s_gest_phase = 0;
            /* 回程方向 = 离开方向取反 (手转回来时画面的扫过方向) */
            ui_trans_dir_t back = dir_reverse(s_gest_dir);
            if (now - s_gest_t0 <= SET_GESTURE_WINDOW_MS) {
                if (!s_gest_from_settings) {
                    switch_to_settings(back);      /* 主页往返 -> 进入设置 (反向扫过) */
                }
                else {
                    ui_manager_switch_to(0, back); /* 设置往返 -> 已回主页 */
                }
            }
            else {
                ui_manager_switch_to(0, back);     /* 超时: 视为普通翻页, 正常切回主页 */
            }
        }
        else {
            s_gest_phase = 0;
            ui_manager_switch_to(mode, dir);
        }
    }
}
