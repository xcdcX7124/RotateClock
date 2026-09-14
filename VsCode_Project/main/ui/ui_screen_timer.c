#include "ui_screen_timer.h"
#include "ui_theme.h"

/* =========================================================================
 * 计时页实现 (见 ui_screen_timer.h)
 * 结构: 分段指示器(固定) + 横向轮播容器(三模式面板, 左右滑动切换)
 * ========================================================================= */

/* ------------------------- 布局常量 ------------------------- */
#define TIMER_PANE_W   212      /* 内容宽: 240 - 左右 14*2 */
#define TIMER_PANE_H   274      /* 轮播区高: 320 - 顶4 - 指示器28 - 间距6 - 底部留白8 */

/* ------------------------- 私有句柄 ------------------------- */
static lv_obj_t *s_hcar   = NULL;                        /* 横向轮播容器 (三模式) */
static lv_obj_t *s_ind[3] = {NULL, NULL, NULL};          /* 分段指示器三格 */

/* ------------------------- 小工具 ------------------------- */
static lv_obj_t *make_container(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0);
    return o;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, 0);
    lv_obj_set_style_text_color(lbl, color, 0);
    return lbl;
}

/* 小圆点 (轮次/状态指示) */
static lv_obj_t *make_dot(lv_obj_t *parent, lv_color_t color)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_size(d, 8, 8);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, color, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    return d;
}

/* 文字胶囊 (预设/按钮占位): 直接基于 label 实现,
 * 尺寸 = 文本 + 内边距 + 边框, 完全不受 flex/布局引擎影响, 不会失控变大 */
static lv_obj_t *make_pill(lv_obj_t *parent, const char *txt, bool accent)
{
    lv_obj_t *p = lv_label_create(parent);
    lv_label_set_text(p, txt);
    lv_obj_set_style_text_font(p, UI_FONT_CJK, 0);
    lv_obj_set_style_text_color(p, accent ? UI_COL_ACCENT : UI_COL_SUB, 0);
    lv_obj_set_style_pad_top(p, 5, 0);
    lv_obj_set_style_pad_bottom(p, 5, 0);
    lv_obj_set_style_pad_left(p, 14, 0);
    lv_obj_set_style_pad_right(p, 14, 0);
    lv_obj_set_style_radius(p, 12, 0);
    lv_obj_set_style_border_width(p, 1, 0);
    lv_obj_set_style_border_color(p, accent ? UI_COL_ACCENT : UI_COL_SUB, 0);
    lv_obj_set_style_border_side(p, LV_BORDER_SIDE_FULL, 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    return p;
}

/* 三模式面板公共容器 */
static lv_obj_t *build_mode_pane(lv_obj_t *parent)
{
    lv_obj_t *mp = lv_obj_create(parent);
    lv_obj_remove_style_all(mp);
    lv_obj_clear_flag(mp, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(mp, TIMER_PANE_W, TIMER_PANE_H);
    lv_obj_set_style_pad_left(mp, 4, 0);
    lv_obj_set_style_pad_right(mp, 4, 0);
    lv_obj_set_style_pad_top(mp, 8, 0);
    lv_obj_set_flex_flow(mp, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(mp, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(mp, 8, 0);
    return mp;
}

/* ------------------------- 模式① 闹钟 (骨架) ------------------------- */
static void build_alarm(lv_obj_t *mp)
{
    make_label(mp, "下一个闹钟", UI_FONT_CJK, UI_COL_DIM);
    make_label(mp, "07 : 30", UI_FONT_TIME, UI_COL_TEXT);
    make_label(mp, "工作日 · 还有 8 小时", UI_FONT_CJK, UI_COL_DIM);

    lv_obj_t *line = lv_obj_create(mp);
    lv_obj_remove_style_all(line);
    lv_obj_set_width(line, LV_PCT(100));
    lv_obj_set_height(line, 1);
    lv_obj_set_style_bg_color(line, UI_COL_BORDER, 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);

    make_label(mp, "07:30  工作日", UI_FONT_CJK, UI_COL_SUB);
    make_label(mp, "08:00  每天",   UI_FONT_CJK, UI_COL_SUB);
    make_label(mp, "22:00  单次",   UI_FONT_CJK, UI_COL_SUB);

    make_pill(mp, "+ 添加闹钟", false);
}

/* ------------------------- 模式② 倒计时 (骨架) ------------------------- */
static void build_countdown(lv_obj_t *mp)
{
    make_label(mp, "10 : 00", UI_FONT_TIME, UI_COL_TEXT);
    make_label(mp, "剩余时间", UI_FONT_CJK, UI_COL_SUB);

    /* 进度环占位 (隐藏旋钮) */
    lv_obj_t *arc = lv_arc_create(mp);
    lv_obj_set_size(arc, 64, 64);
    lv_arc_set_rotation(arc, 270);
    lv_arc_set_bg_angles(arc, 0, 360);
    lv_arc_set_value(arc, 65);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, UI_COL_BORDER, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, UI_COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_border_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);

    /* 预设 chips (两行) */
    static const char *const row1[3] = {"1分", "5分", "10分"};
    static const char *const row2[3] = {"25分", "30分", "45分"};
    for (uint8_t r = 0; r < 2; r++) {
        lv_obj_t *row = make_container(mp);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 10, 0);
        for (uint8_t i = 0; i < 3; i++) {
            make_pill(row, (r == 0) ? row1[i] : row2[i], false);
        }
    }

    /* 操作按钮 */
    lv_obj_t *btns = make_container(mp);
    lv_obj_set_width(btns, LV_PCT(100));
    lv_obj_set_height(btns, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btns, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btns, 12, 0);
        lv_obj_t *b1 = make_pill(btns, "开始", true);
        lv_obj_set_flex_grow(b1, 1);
        lv_obj_set_style_text_align(b1, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *b2 = make_pill(btns, "重置", false);
        lv_obj_set_flex_grow(b2, 1);
        lv_obj_set_style_text_align(b2, LV_TEXT_ALIGN_CENTER, 0);
}

/* ------------------------- 模式③ 番茄钟 (骨架) ------------------------- */
static void build_pomodoro(lv_obj_t *mp)
{
    make_label(mp, "24 : 41", UI_FONT_TIME, UI_COL_TEXT);
    make_label(mp, "专注中", UI_FONT_CJK, UI_COL_ACCENT);

    /* 轮次圆点: 前2已完成(强调), 后2未开始(弱化) */
    lv_obj_t *dots = make_container(mp);
    lv_obj_set_width(dots, LV_SIZE_CONTENT);
    lv_obj_set_height(dots, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dots, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(dots, 6, 0);

    for (uint8_t i = 0; i < 4; i++) {
        make_dot(dots, (i < 2) ? UI_COL_ACCENT : UI_COL_DIM);
    }

    make_label(mp, "第 1 / 4 轮", UI_FONT_CJK, UI_COL_DIM);
    make_label(mp, "今日已完成 2 个番茄", UI_FONT_CJK, UI_COL_DIM);

    /* 操作按钮: 第一行 开始/跳过, 第二行 重置 */
    lv_obj_t *btns = make_container(mp);
    lv_obj_set_width(btns, LV_PCT(100));
    lv_obj_set_height(btns, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btns, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btns, 12, 0);
        lv_obj_t *b1 = make_pill(btns, "开始", true);
        lv_obj_set_flex_grow(b1, 1);
        lv_obj_set_style_text_align(b1, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *b2 = make_pill(btns, "跳过", false);
        lv_obj_set_flex_grow(b2, 1);
        lv_obj_set_style_text_align(b2, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *btns2 = make_container(mp);
    lv_obj_set_width(btns2, LV_PCT(100));
    lv_obj_set_height(btns2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(btns2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btns2, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btns2, 12, 0);
        lv_obj_t *b = make_pill(btns2, "重置", false);
        lv_obj_set_flex_grow(b, 1);
        lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0);
}

/* ------------------------- 分段指示器联动 ------------------------- */
static void ind_set_active(uint8_t idx)
{
    if (idx > 2) idx = 2;
    for (uint8_t i = 0; i < 3; i++) {
        if (s_ind[i] == NULL) continue;
        bool act = (i == idx);
        lv_obj_set_style_bg_opa(s_ind[i], act ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(s_ind[i], act ? UI_COL_CARD : UI_COL_BG, 0);
        lv_obj_set_style_border_color(s_ind[i], act ? UI_COL_ACCENT : UI_COL_SUB, 0);
        lv_obj_t *lbl = lv_obj_get_child(s_ind[i], 0);
        if (lbl) {
            lv_obj_set_style_text_color(lbl, act ? UI_COL_ACCENT : UI_COL_SUB, 0);
        }
    }
}

/* 点击指示器格 -> 跳到对应模式 (动画暂关) */
static void on_ind_clicked(lv_event_t *e)
{
    lv_obj_t *cell = lv_event_get_target(e);
    /* 命中可能是格内文字, 沿父链找到指示器格 */
    while (cell != NULL && cell != s_ind[0] && cell != s_ind[1] && cell != s_ind[2]) {
        cell = lv_obj_get_parent(cell);
    }
    if (cell == NULL) return;
    if (s_hcar == NULL) return;
    for (uint8_t i = 0; i < 3; i++) {
        if (s_ind[i] == cell) {
            lv_obj_scroll_to_x(s_hcar, (lv_coord_t)i * TIMER_PANE_W, LV_ANIM_OFF);
            ind_set_active(i);
            return;
        }
    }
}

/* 轮播滚动结束 -> 同步指示器 */
static void on_hcar_scroll_end(lv_event_t *e)
{
    lv_obj_t *cont = lv_event_get_target(e);
    lv_coord_t idx = lv_obj_get_scroll_x(cont) / TIMER_PANE_W;
    if (idx < 0) idx = 0;
    if (idx > 2) idx = 2;
    ind_set_active((uint8_t)idx);
}

/* ------------------------- 公开接口 ------------------------- */
lv_obj_t *ui_screen_timer_create_pane(lv_obj_t *parent)
{
    lv_obj_t *pane = lv_obj_create(parent);
    lv_obj_remove_style_all(pane);
    lv_obj_clear_flag(pane, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(pane, 240, 320);
    lv_obj_set_style_bg_color(pane, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(pane, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(pane, 0, 0);

    /* ---- 分段指示器 (固定, 不随轮播滚动) ---- */
    lv_obj_t *ind = make_container(pane);
    lv_obj_set_pos(ind, 14, 4);
    lv_obj_set_size(ind, TIMER_PANE_W, 28);
    lv_obj_set_flex_flow(ind, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ind, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ind, 6, 0);

    static const char *const names[3] = {"闹钟", "倒计时", "番茄钟"};
    for (uint8_t i = 0; i < 3; i++) {
        lv_obj_t *cell = lv_obj_create(ind);
        lv_obj_remove_style_all(cell);
        lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_grow(cell, 1);
        lv_obj_set_style_pad_top(cell, 2, 0);
        lv_obj_set_style_pad_bottom(cell, 2, 0);
        lv_obj_set_style_radius(cell, 6, 0);
        lv_obj_set_style_border_width(cell, 1, 0);
        lv_obj_set_style_border_side(cell, LV_BORDER_SIDE_FULL, 0);
        lv_obj_set_height(cell, 26);   /* 固定高度, 保证四边框完整可见 */
        lv_obj_set_flex_flow(cell, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(cell, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        s_ind[i] = cell;
        make_label(cell, names[i], UI_FONT_CJK, UI_COL_SUB);
        lv_obj_add_event_cb(cell, on_ind_clicked, LV_EVENT_CLICKED, NULL);
    }
    ind_set_active(0);

    /* ---- 横向轮播: 三模式, 左右滑动切换 ---- */
    lv_obj_t *hcar = lv_obj_create(pane);
    lv_obj_remove_style_all(hcar);
    lv_obj_set_pos(hcar, 14, 38);
    lv_obj_set_size(hcar, TIMER_PANE_W, TIMER_PANE_H);

    lv_obj_set_scroll_dir(hcar, LV_DIR_HOR);
    lv_obj_set_scroll_snap_x(hcar, LV_SCROLL_SNAP_START);
    lv_obj_set_scrollbar_mode(hcar, LV_SCROLLBAR_MODE_OFF);
    s_hcar = hcar;
    lv_obj_add_event_cb(hcar, on_hcar_scroll_end, LV_EVENT_SCROLL_END, NULL);

    lv_obj_t *mp0 = build_mode_pane(hcar);
    lv_obj_set_pos(mp0, 0, 0);
    build_alarm(mp0);

    lv_obj_t *mp1 = build_mode_pane(hcar);
    lv_obj_set_pos(mp1, TIMER_PANE_W, 0);
    build_countdown(mp1);

    lv_obj_t *mp2 = build_mode_pane(hcar);
    lv_obj_set_pos(mp2, TIMER_PANE_W * 2, 0);
    build_pomodoro(mp2);

    return pane;
}







