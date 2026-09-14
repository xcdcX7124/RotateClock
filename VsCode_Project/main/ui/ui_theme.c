#include "ui_theme.h"

static lv_style_t s_card_style;
static bool      s_inited = false;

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
