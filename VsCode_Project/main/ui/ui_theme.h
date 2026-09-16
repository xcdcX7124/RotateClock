#ifndef __UI_THEME_H_
#define __UI_THEME_H_

#include "lvgl.h"
#include "ui_font_cjk_14.h"
#include "ui_font_cjk_16.h"

/* =========================================================================
 * UI 设计系统 (全项目统一)
 * - 所有页面只允许使用这里的色板/字体/样式, 保证视觉协调
 * - 配色与主界面设计稿一致 (深色 + 青蓝强调色)
 * ========================================================================= */

/* ------------------------- 色板 ------------------------- */
#define UI_COL_BG        lv_color_hex(0x0B0E14)  /* 页面背景 (近黑深蓝)     */
#define UI_COL_CARD      lv_color_hex(0x131A25)  /* 卡片背景               */
#define UI_COL_BORDER    lv_color_hex(0x1F2937)  /* 卡片 1px 边框          */
#define UI_COL_TEXT      lv_color_hex(0xF2F5FA)  /* 主文字 (近白)          */
#define UI_COL_SUB       lv_color_hex(0x8B94A6)  /* 次级文字 (灰蓝)        */
#define UI_COL_DIM       lv_color_hex(0x566070)  /* 弱化文字               */
#define UI_COL_ACCENT    lv_color_hex(0x4DD0E1)  /* 强调色 (青蓝, 克制使用) */
#define UI_COL_GOOD      lv_color_hex(0x4CD98A)  /* 同步成功指示点          */
#define UI_COL_WARN_TXT  lv_color_hex(0xFFD9A0)  /* 预警文字 (琥珀亮色)     */
#define UI_COL_WARN_BG   lv_color_hex(0x231B12)  /* 预警背景 (琥珀 10% 近似) */
#define UI_COL_WARN_BDR  lv_color_hex(0x604E1D)  /* 预警边框 (琥珀 35% 近似) */
#define UI_COL_HOLIDAY     lv_color_hex(0xFF5A5A)  /* 节假日红 (文字)        */
#define UI_COL_HOLIDAY_BG  lv_color_hex(0x2A1616)  /* 节假日红 (浅红底, 卡片)  */
#define UI_COL_HOLIDAY_BDR lv_color_hex(0x6A2A2A)  /* 节假日红 (边框)        */
#define UI_COL_HOL_BG    lv_color_hex(0x101D2B)  /* 节假日卡底 (暗蓝)        */
#define UI_COL_HOL_BDR   lv_color_hex(0x1F3A5C)  /* 节假日卡描边 (暗蓝)       */
#define UI_COL_HOL_TXT   lv_color_hex(0x7FB0E0)  /* 节假日卡文字 (亮蓝)       */

/* ------------------------- 字体 (均在 lv_conf.h 启用) ------------------------- */
#define UI_FONT_TIME    &lv_font_montserrat_32    /* 大数字 HH:MM:SS: 40号总宽190px>左列174px会flex收缩致竖排; 32号总宽~156px可容纳 */
#define UI_FONT_HERO    &lv_font_montserrat_32    /* 天气页大温度               */
#define UI_FONT_MID     &lv_font_montserrat_20    /* 明日卡片温度等             */
#define UI_FONT_NUM     &lv_font_montserrat_14    /* 数值/单位 (含 ° 符号)     */
#define UI_FONT_VALUE   &lv_font_montserrat_28    /* 大数值 (环境页三卡)        */
#define UI_FONT_GIANT    &lv_font_montserrat_48    /* 超大数字 (日历页大字日期)  */
#define UI_FONT_CJK     &ui_font_cjk_14           /* 中文(微软雅黑14: ASCII+GB2312全量) */
#define UI_FONT_CJK_L   &ui_font_cjk_16           /* 中文大字(微软雅黑16: 天气+日历子集) */


/* ------------------------- 预警等级配色 (和风 color_code, 大小写不敏感) ------------------------- */
typedef struct {
    lv_color_t txt;   /* 图标/文字颜色 */
    lv_color_t bg;    /* 背景颜色     */
    lv_color_t bdr;   /* 边框颜色     */
} ui_alert_colors_t;

/* 按等级取配色 (yellow/orange/red/blue, 大小写均可);
 * 命中返回 true 并填充 out; 未知等级返回 false (调用方回退默认琥珀) */
bool ui_alert_color_get(const char *code, ui_alert_colors_t *out);
/* ------------------------- 共享样式 ------------------------- */
lv_style_t *ui_theme_style_card(void);   /* 深色卡片: 圆角10 + 1px 边框 */

void ui_theme_init(void);                /* 初始化共享样式 (可重复调用) */

#endif /* __UI_THEME_H_ */





