#include "ui_theme.h"

static lv_style_t s_card_style;
static bool      s_inited = false;

/* ============ 预警等级配色 (和风 color_code: yellow/orange/red/blue) ============
 * 说明: lv_color_hex() 展开后不是编译期常量, 不能在文件作用域静态表里直接初始化;
 *       因此这里只在静态区存等级字符串, 颜色在运行时(函数内)用 lv_color_hex() 解析. */
static const char * const s_alert_codes[] = {
    "yellow", "orange", "red", "blue"
};
#define UI_ALERT_COLOR_CNT ((uint32_t)(sizeof(s_alert_codes) / sizeof(s_alert_codes[0])))

/* 不区分大小写且长度必须一致的 ASCII 比较 (防 "yellowx" 误命中 "yellow") */
static bool ui_alert_code_eq(const char *a, const char *b)
{
    uint32_t i = 0;
    for (;;) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + ('a' - 'A'));
        if (ca != cb) return false;
        if (ca == '\0') return true;   /* 双方同时到结尾 */
        i++;
    }
}

bool ui_alert_color_get(const char *code, ui_alert_colors_t *out)
{
    if (code == NULL || out == NULL) return false;

    for (uint32_t i = 0; i < UI_ALERT_COLOR_CNT; i++) {
        if (!ui_alert_code_eq(code, s_alert_codes[i])) continue;

        /* 运行时用 lv_color_hex() 解析, 避免静态初始化非常量问题 */
        switch (i) {
            case 0u: /* yellow */
                out->txt = lv_color_hex(0xFFE9A8); out->bg = lv_color_hex(0x2A2410); out->bdr = lv_color_hex(0x8A6A1F);
                break;
            case 1u: /* orange */
                out->txt = lv_color_hex(0xFFD0A0); out->bg = lv_color_hex(0x2A1E12); out->bdr = lv_color_hex(0x6A4A1D);
                break;
            case 2u: /* red */
                out->txt = lv_color_hex(0xFFB4B4); out->bg = lv_color_hex(0x2A1414); out->bdr = lv_color_hex(0x6A2A2A);
                break;
            default: /* blue (i==3) */
                out->txt = lv_color_hex(0xA8D8FF); out->bg = lv_color_hex(0x101D2B); out->bdr = lv_color_hex(0x1F3A5C);
                break;
        }
        return true;
    }
    return false;
}

/* ======================================================================== */

void ui_theme_init(void)
{
    if (s_inited) return;

    lv_style_init(&s_card_style);
    lv_style_set_bg_color(&s_card_style, UI_COL_CARD);
    lv_style_set_bg_opa(&s_card_style, LV_OPA_COVER);
    lv_style_set_border_color(&s_card_style, UI_COL_BORDER);
    lv_style_set_border_width(&s_card_style, 1);
    lv_style_set_radius(&s_card_style, 10);

    s_inited = true;
}

lv_style_t *ui_theme_style_card(void)
{
    return &s_card_style;
}