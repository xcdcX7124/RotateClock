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

/* 通知数据层: 页面已切换 -> 置全量脏标记, 保证新页面立即拿到最新数据 */
static void notify_page_changed(void)
{
    ui_data_refresh_all();
    ui_data_ui_set_page(s_current, s_in_settings);
}

void ui_manager_switch_to(uint8_t page)
{
    if (page >= UI_PAGE_COUNT) return;
    if (page == s_current)      return;
    s_in_settings = false;   /* 任何普通切页都会离开设置叠加层 */
    s_current = page;
    ui_orientation_set(page);   /* 页面角度 -> 显示旋转 (0/90/180/270), 文字正对用户 */
    lv_scr_load(s_pages[page]);
    if (page == 3) ui_screen_calendar_restore_sub();   /* 恢复日历面子页 (日历/计时) */
    notify_page_changed();
}

void ui_manager_init(void)
{
    ui_theme_init();
    ui_alert_init();   /* 提示层 (闹钟/倒计时/番茄钟响铃全屏提示, 默认隐藏) */
    TILT_GPIO_Init();   /* 倾倒开关初始化 (未接线时不会产生切换, 无副作用) */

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
    notify_page_changed();           /* 初始全量刷新 + 上报页面状态 */
}

void ui_manager_task(void)
{
    /* 每 ~20ms 驱动倾倒状态机; 有稳定切换时执行"切页 + 设置手势判定" */
    static uint8_t step = 0;
    if (++step < TILT_POLL_STEP) return;
    step = 0;

    /* 提示层显示期间屏蔽切页手势 (响铃提示为模态, 翻转不打断) */
    if (ui_alert_is_visible()) return;

    TILT_Update();
    if (!TILT_StateChanged()) return;

    uint8_t    mode = (uint8_t)(TILT_GetMode() % UI_PAGE_COUNT);
    tilt_dir_t dir  = TILT_GetDir();
    uint32_t   now  = lv_tick_get();

    if (s_gest_phase == 0) {
        /* 待命: 记录"从主页方向离开"的开始 (方案B: 先正常切页允许闪现) */
        if (mode != 0 && (dir == TILT_DIR_CW || dir == TILT_DIR_CCW)) {
            s_gest_phase         = 1;
            s_gest_t0            = now;
            s_gest_from_settings = s_in_settings;
        }
        ui_manager_switch_to(mode);
    }
    else {
        /* 待回: 回到主页方向且窗口内 -> 设置开关; 否则取消序列正常切页 */
        if (mode == 0) {
            s_gest_phase = 0;
            if (now - s_gest_t0 <= SET_GESTURE_WINDOW_MS) {
                ui_manager_switch_to(0);   /* 恢复主页方向/屏幕 */
                if (!s_gest_from_settings) {
                    /* 从主页往返 -> 进入设置 */
                    s_current = 0;
                    s_in_settings = true;
                    lv_scr_load(s_settings);
                    notify_page_changed();
                }
                /* 从设置往返 -> 已回主页 (switch_to 已清标志), 无需再处理 */
            }
            else {
                ui_manager_switch_to(0);   /* 超时: 视为普通翻页, 正常切回主页 */
            }
        }
        else {
            s_gest_phase = 0;
            ui_manager_switch_to(mode);
        }
    }
}