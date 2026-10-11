#include "ui_orientation.h"
#include "lvgl.h"

/* 页面索引 -> LVGL 显示旋转 (上机校准值)
 *   页0 主页   320x240 横屏 -> 90°
 *   页1 天气   240x320 竖屏 -> 0°   (原为 180°: 实机整页倒置 180°)
 *   页2 环境   320x240 横屏 -> 270°
 *   页3 日历   240x320 竖屏 -> 180° (原为 0°:   实机整页倒置 180°)
 *
 * 约束: 立方体每换一页转 90°, 所以本表必须满足 C(k+1) = C(k) ± 90 (模 360)。
 *       校准后本表是"每步 -90"的循环 (原表是"每步 +90")。这一 180° 差异只落在
 *       两个竖屏页上: 若对整表再加 180°, 90°/270° 两个横屏页会互相交换, 与
 *       "横屏页正常"的实机现象矛盾, 因此横屏页保持不动。
 * 配套: 若修改 tilt_switch.c 的姿态映射 (RAW 表 / ROT_1 与 ROT_3 对调),
 *       本表需重新上机确认 —— 两者共同决定"哪一面显示哪一页、朝向如何"。 */
static const lv_disp_rot_t s_rot_tbl[4] = {
    LV_DISP_ROT_90, LV_DISP_ROT_NONE, LV_DISP_ROT_270, LV_DISP_ROT_180
};

lv_disp_rot_t ui_orientation_get(uint8_t page)
{
    if (page > 3) page = 0;
    return s_rot_tbl[page];
}

void ui_orientation_apply(lv_disp_rot_t rot)
{
    lv_disp_t *disp = lv_disp_get_default();
    if (disp == NULL || disp->driver == NULL) return;
    if (disp->driver->rotated == rot) return;

    /* v8.3 无公开 setter, 直接更新 driver->rotated 后走官方通知入口 */
    disp->driver->rotated = rot;
    lv_disp_drv_update(disp, disp->driver);   /* 重算分辨率/重排所有屏幕/失效重绘 */
}

void ui_orientation_set(uint8_t page)
{
    ui_orientation_apply(ui_orientation_get(page));
}
