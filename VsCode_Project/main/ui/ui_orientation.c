#include "ui_orientation.h"
#include "lvgl.h"

void ui_orientation_set(uint8_t page)
{
    /* 页面索引 -> LVGL 旋转: 主页横屏(90), 天气竖屏(180), 第3页(270), 第4页(0) */
    static const lv_disp_rot_t rot_tbl[4] = {
        LV_DISP_ROT_90, LV_DISP_ROT_180, LV_DISP_ROT_270, LV_DISP_ROT_NONE
    };
    if (page > 3) page = 0;

    lv_disp_t *disp = lv_disp_get_default();
    if (disp == NULL) return;
    if (disp->driver->rotated == rot_tbl[page]) return;

    /* v8.3 无公开 setter, 直接更新 driver->rotated 后走官方通知入口 */
    disp->driver->rotated = rot_tbl[page];
    lv_disp_drv_update(disp, disp->driver);   /* 重算分辨率/重排所有屏幕/失效重绘 */
}

