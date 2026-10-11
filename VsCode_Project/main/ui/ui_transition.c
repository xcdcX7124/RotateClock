#include "ui_transition.h"
#include "ui_orientation.h"
#include "ui_theme.h"

/* =========================================================================
 * 过渡层实现 (设计说明见 ui_transition.h)
 * -------------------------------------------------------------------------
 * 顶层三个对象 (都挂在 lv_layer_top(), 并插到响铃提示层之下):
 *   s_cover : 不透明"面"(主题底色)。每帧只改它的宽度 -> 失效区是小窄带
 *   s_edge  : 前缘 2px 高光, 标出"棱边"扫过的位置
 *   s_block : 过渡期间铺满屏幕的透明可点击层, 吞掉触摸, 避免误触被遮住的控件
 *
 * 几何: 用"扫过边界" b 表示进度 (来向侧的像素位置)
 *   ① 擦除: 面从来向边缘长到 b      -> 旧页被逐段盖住
 *   ③ 揭示: 面从对侧边缘缩到 b      -> 新页被逐段露出
 * 两段的 b 沿同一方向移动, 因此整体读起来是一次连续扫过, 中间只夹一帧翻转。
 * ========================================================================= */

/* ------------------------- 可调参数 ------------------------- */

/* 两段时长 (ms): 擦除 + 揭示, 总时长约等于两者之和 */
#define TR_OUT_MS   110
#define TR_IN_MS    150

/* 前缘高光 (1 = 显示) */
#define TR_EDGE_ON  1
#define TR_EDGE_W   2

/* --- 方向标定 (上机只需改这一处) ---------------------------------------
 * TR_CW_ENTER_LEFT:
 *   0 -> 顺时针(CW) 时内容自右向左扫过 (面从右侧进入, 新页自右向左露出)
 *   1 -> 顺时针(CW) 时内容自左向右扫过
 *
 * 依据: 每页的显示旋转都是为了让文字在用户视角正立 (ui_orientation.h 与
 *       docs/项目总结.md 4.1 规则2), 所以"用户看到的画面"就是 LVGL 逻辑坐标系,
 *       横向扫过方向与页面是横屏(320x240)还是竖屏(240x320)无关, 4 页共用一条。
 * 验证: 慢速顺时针转一格, 看新页从哪条边进入; 若与预期相反, 把本宏取反即可。
 * ---------------------------------------------------------------------- */
#define TR_CW_ENTER_LEFT 0

/* ------------------------- 内部状态 ------------------------- */
typedef enum {
    TR_IDLE = 0,
    TR_OUT,     /* ① 擦除旧页 */
    TR_IN       /* ③ 揭示新页 */
} tr_state_t;

static lv_obj_t *s_cover = NULL;
static lv_obj_t *s_edge  = NULL;
static lv_obj_t *s_block = NULL;

static tr_state_t    s_state       = TR_IDLE;
static uint32_t      s_t0          = 0;
static bool          s_enter_left  = false;   /* 本次扫过的来向是否为左侧 */
static lv_obj_t     *s_scr         = NULL;    /* 本次目标屏 */
static lv_disp_rot_t s_rot         = LV_DISP_ROT_NONE;
static uint8_t       s_tag_page    = 0;       /* 翻转帧回传的页面标记 */
static bool          s_tag_settings = false;

static void (*s_on_applied)(uint8_t page, bool in_settings) = NULL;

/* 待处理请求 (忙碌期间最新一次覆盖) */
static bool           s_pend          = false;
static lv_obj_t      *s_pend_scr      = NULL;
static lv_disp_rot_t  s_pend_rot      = LV_DISP_ROT_NONE;
static ui_trans_dir_t s_pend_dir      = UI_TRANS_DIR_CW;
static uint8_t        s_pend_page     = 0;
static bool           s_pend_settings = false;

/* ------------------------- 小工具 ------------------------- */

/* 方向 -> 来向是否在左侧 (标定宏在此收口) */
static bool dir_to_enter_left(ui_trans_dir_t dir)
{
    bool cw_enter_left = (TR_CW_ENTER_LEFT != 0);
    return (dir == UI_TRANS_DIR_CW) ? cw_enter_left : !cw_enter_left;
}

/* 0..256 -> 缓动后 0..256 */
static uint32_t ease_in(uint32_t p)  { return (p * p) / 256u; }                 /* 起步慢 */
static uint32_t ease_out(uint32_t p) { return ((512u * p) - (p * p)) / 256u; }  /* 收尾慢 */

static uint32_t progress(uint32_t elapsed, uint32_t dur)
{
    if(elapsed >= dur) return 256u;
    return (uint32_t)((elapsed * 256u) / dur);
}

/* 扫过前沿在逻辑坐标系里的 x (0..w): 来向在左则从左往右扫 */
static lv_coord_t front_x(uint32_t prog)
{
    lv_coord_t w = lv_disp_get_hor_res(NULL);
    lv_coord_t f = (lv_coord_t)(((int32_t)w * (int32_t)prog) / 256);
    return s_enter_left ? f : (lv_coord_t)(w - f);
}

/* ------------------------- 步骤B: 每帧只失效"真正变化的那条窄带" -------------
 * 依据: lv_obj_set_pos/set_size 会按 LVGL 语义把"原面积 + 新面积"都失效
 *       (lv_obj_pos.c:169/200 的注释 "Invalidate the original/new area"),
 *       于是一帧的失效面积 = 当前整个"面" -> 整屏级别的重绘+重传。
 * 做法: 改几何时用 lv_disp_enable_invalidation(disp,false) 屏蔽 LVGL 的自动失效
 *       (lv_disp.c:426 是计数式开关, lv_refr.c:209 在关闭期间丢弃失效请求),
 *       改完只把"覆盖区变化的那段 ∪ 前缘高光移动段"用 lv_obj_invalidate_area()
 *       标回来。窄带还让 90/270 的旋转分块 (lv_refr.c:1196: max_row 随面积宽度
 *       变小而变大) 从 16 行/块并成 1~2 次发送。
 * -------------------------------------------------------------------------- */
static bool       s_last_on    = false;   /* 上一帧覆盖区是否有效 */
static lv_coord_t s_last_x1    = 0;
static lv_coord_t s_last_x2    = -1;
static bool       s_last_e_on  = false;   /* 上一帧前缘高光是否显示 */
static lv_coord_t s_last_edge  = 0;

static bool       s_band_on    = false;   /* 本帧待失效的窄带 */
static lv_coord_t s_band_x1    = 0;
static lv_coord_t s_band_x2    = -1;

static void inv_off(void) { lv_disp_enable_invalidation(NULL, false); }
static void inv_on(void)  { lv_disp_enable_invalidation(NULL, true); }

static void band_add(lv_coord_t x1, lv_coord_t x2)
{
    if(x2 < x1) return;
    if(!s_band_on) {
        s_band_x1 = x1;
        s_band_x2 = x2;
        s_band_on = true;
        return;
    }
    if(x1 < s_band_x1) s_band_x1 = x1;
    if(x2 > s_band_x2) s_band_x2 = x2;
}

/* 用常显的吞触摸层当坐标基准: lv_obj_invalidate_area() 会把区域裁剪到该对象
 * 及其父层范围内 (lv_obj_pos.c:865-877), 吞触摸层固定铺满两种分辨率, 安全 */
static void band_flush(void)
{
    lv_area_t a;
    lv_coord_t w = lv_disp_get_hor_res(NULL);
    lv_coord_t h = lv_disp_get_ver_res(NULL);
    lv_coord_t x1, x2;

    if(!s_band_on) return;
    x1 = s_band_x1;
    x2 = s_band_x2;
    s_band_on = false;

    if(x1 < 0) x1 = 0;
    if(x2 > w - 1) x2 = w - 1;
    if(x2 < x1) return;

    lv_area_set(&a, x1, 0, x2, h - 1);
    lv_obj_invalidate_area(s_block, &a);
}

/* 一次设定"面"的覆盖区 [x1, x2] 与前缘高光位置 (覆盖区为空则两者都隐藏)
 * accumulate = true: 计算并提交本帧的变化窄带; false: 只改几何(翻转帧用) */
static void sweep_set(lv_coord_t x1, lv_coord_t x2, lv_coord_t edge_x, bool accumulate)
{
    lv_coord_t w = lv_disp_get_hor_res(NULL);
    lv_coord_t h = lv_disp_get_ver_res(NULL);
    lv_coord_t cover_w;
    bool new_on;
    bool new_edge_on = false;

    if(x1 < 0) x1 = 0;
    if(x2 > w - 1) x2 = w - 1;

    cover_w = (x2 < x1) ? 0 : (lv_coord_t)(x2 - x1 + 1);
    new_on  = (cover_w > 0);

    /* ---- 几何更新 (关闭失效, 否则 LVGL 会按整块面积失效) ---- */
    inv_off();

    if(!new_on) {
        lv_obj_add_flag(s_cover, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        lv_obj_set_pos(s_cover, x1, 0);
        lv_obj_set_size(s_cover, cover_w, h);
        lv_obj_clear_flag(s_cover, LV_OBJ_FLAG_HIDDEN);
    }

#if TR_EDGE_ON
    /* 整屏被面盖住(或面还没出现)时不显示前缘:
     * 翻转帧两侧的边界不在同一处, 高光会"跳", 这里直接隐掉更干净 */
    if(cover_w <= 0 || cover_w >= w) {
        lv_obj_add_flag(s_edge, LV_OBJ_FLAG_HIDDEN);
    }
    else {
        if(edge_x > w - TR_EDGE_W) edge_x = w - TR_EDGE_W;
        if(edge_x < 0) edge_x = 0;
        lv_obj_set_pos(s_edge, edge_x, 0);
        lv_obj_set_size(s_edge, TR_EDGE_W, h);
        lv_obj_clear_flag(s_edge, LV_OBJ_FLAG_HIDDEN);
        new_edge_on = true;
    }
#else
    LV_UNUSED(edge_x);
#endif

    inv_on();

    /* ---- 只失效真正变化的那条带 ---- */
    if(accumulate) {
        /* 覆盖区: 两区间相减 (旧 XOR 新) = 左右各最多一段 */
        if(!s_last_on && !new_on) {
            /* 覆盖区没变化 */
        }
        else if(!s_last_on) {
            band_add(x1, x2);
        }
        else if(!new_on) {
            band_add(s_last_x1, s_last_x2);
        }
        else {
            if(s_last_x1 != x1) band_add(LV_MIN(s_last_x1, x1), LV_MAX(s_last_x1, x1) - 1);
            if(s_last_x2 != x2) band_add(LV_MIN(s_last_x2, x2) + 1, LV_MAX(s_last_x2, x2));
        }

#if TR_EDGE_ON
        /* 前缘高光: 老位置与新位置都要重画 (相邻, 会并成一条小带) */
        if(s_last_e_on && new_edge_on) {
            band_add(LV_MIN(s_last_edge, edge_x), LV_MAX(s_last_edge, edge_x) + TR_EDGE_W);
        }
        else if(new_edge_on) {
            band_add(edge_x, edge_x + TR_EDGE_W);
        }
        else if(s_last_e_on) {
            band_add(s_last_edge, s_last_edge + TR_EDGE_W);
        }
#endif
        band_flush();
    }

    s_last_on   = new_on;
    s_last_x1   = x1;
    s_last_x2   = x2;
    s_last_e_on = new_edge_on;
#if !TR_EDGE_ON
    (void)edge_x;
#endif
    if(new_edge_on) s_last_edge = edge_x;
    else            s_last_edge = 0;
}

/* ① 擦除: prog 0->256, 面从来向边缘长到前沿 */
static void apply_out(uint32_t prog, bool accumulate)
{
    lv_coord_t w = lv_disp_get_hor_res(NULL);
    lv_coord_t x = front_x(prog);

    if(s_enter_left) sweep_set(0, x - 1, x, accumulate);
    else             sweep_set(x, w - 1, x, accumulate);
}

/* ③ 揭示: prog 0->256, 面从对侧边缘缩到同一条前沿 */
static void apply_in(uint32_t prog, bool accumulate)
{
    lv_coord_t w = lv_disp_get_hor_res(NULL);
    lv_coord_t x = front_x(prog);

    if(s_enter_left) sweep_set(x, w - 1, x, accumulate);
    else             sweep_set(0, x - 1, x, accumulate);
}

/* 吞触摸层的开关: 只切 CLICKABLE (lv_obj.c:229/266 里只有 HIDDEN/SCROLLABLE
 * 分支会触发失效, CLICKABLE 不会), 因此不产生任何重绘 */
static void block_clickable(bool en)
{
    if(en) lv_obj_add_flag(s_block, LV_OBJ_FLAG_CLICKABLE);
    else   lv_obj_clear_flag(s_block, LV_OBJ_FLAG_CLICKABLE);
}

static void start_now(lv_obj_t *scr, lv_disp_rot_t rot, ui_trans_dir_t dir,
                      uint8_t page, bool in_settings)
{
    s_scr          = scr;
    s_rot          = rot;
    s_enter_left   = dir_to_enter_left(dir);
    s_tag_page     = page;
    s_tag_settings = in_settings;

    s_state = TR_OUT;
    s_t0    = lv_tick_get();

    block_clickable(true);   /* 过渡期间吞掉触摸 (只切标志, 无失效) */
    apply_out(0, true);      /* 起始: 面宽度为 0 -> 隐藏/无变化带 */
}

static void end_now(void)
{
    s_state = TR_IDLE;
    lv_obj_add_flag(s_cover, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_edge,  LV_OBJ_FLAG_HIDDEN);
    block_clickable(false);     /* 只取消吞触摸, 不隐藏(隐藏会整屏失效) */
}

/* ------------------------- 公开接口 ------------------------- */

void ui_transition_init(void (*on_applied)(uint8_t page, bool in_settings))
{
    if(s_cover != NULL) return;      /* 幂等 */

    lv_obj_t *top = lv_layer_top();
    if(top == NULL) return;

    s_on_applied = on_applied;

    s_cover = lv_obj_create(top);
    lv_obj_remove_style_all(s_cover);
    lv_obj_set_style_bg_color(s_cover, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(s_cover, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_cover, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_cover, LV_OBJ_FLAG_HIDDEN);

    s_edge = lv_obj_create(top);
    lv_obj_remove_style_all(s_edge);
    lv_obj_set_style_bg_color(s_edge, UI_COL_ACCENT, 0);
    lv_obj_set_style_bg_opa(s_edge, LV_OPA_50, 0);
    lv_obj_clear_flag(s_edge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_edge, LV_OBJ_FLAG_HIDDEN);

    s_block = lv_obj_create(top);
    lv_obj_remove_style_all(s_block);
    lv_obj_set_style_bg_opa(s_block, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(s_block, LV_OBJ_FLAG_SCROLLABLE);
    /* A: 常显 + 固定尺寸(要覆盖横竖两种逻辑分辨率), 只在过渡期间可点击。
     *    不再 show/hide —— HIDDEN 切换会让整个对象面积失效(lv_obj.c:236/280)，
     *    实测每次切页因此白送两帧整屏(41~76ms 各一次) */
    lv_obj_clear_flag(s_block, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(s_block, 0, 0);
    lv_obj_set_size(s_block,
                    LV_MAX(lv_disp_get_physical_hor_res(NULL), lv_disp_get_physical_ver_res(NULL)),
                    LV_MAX(lv_disp_get_physical_hor_res(NULL), lv_disp_get_physical_ver_res(NULL)));

    /* 层级: 面 < 前缘 < 吞触摸层 < 响铃提示层
     * ui_alert_init() 先创建了提示遮罩, 这里把三个对象插到它下面, 保证响铃
     * 模态始终盖在过渡之上 (过渡也不打断模态)。 */
    lv_obj_move_to_index(s_cover, 0);
    lv_obj_move_to_index(s_edge,  1);
    lv_obj_move_to_index(s_block, 2);

}

void ui_transition_start(lv_obj_t *target_scr, lv_disp_rot_t rot, ui_trans_dir_t dir,
                         uint8_t page, bool in_settings)
{
    if(target_scr == NULL) return;

    if(s_cover == NULL) {
        /* 过渡层未就绪 (理论上不会发生): 退回原来的瞬时切页 */
        ui_orientation_apply(rot);
        lv_scr_load(target_scr);
        if(s_on_applied) s_on_applied(page, in_settings);
        return;
    }

    if(s_state != TR_IDLE) {
        /* 忙碌: 排队 (最新一次覆盖前一次), 当前过渡自然播完后接续 */
        s_pend          = true;
        s_pend_scr      = target_scr;
        s_pend_rot      = rot;
        s_pend_dir      = dir;
        s_pend_page     = page;
        s_pend_settings = in_settings;
        return;
    }

    start_now(target_scr, rot, dir, page, in_settings);
}

void ui_transition_update(void)
{
    if(s_state == TR_IDLE) return;

    uint32_t elapsed = lv_tick_elaps(s_t0);

    if(s_state == TR_OUT) {
        uint32_t p = progress(elapsed, TR_OUT_MS);
        apply_out(ease_in(p), true);

        if(elapsed >= TR_OUT_MS) {
            /* ---- 翻转帧 ----
             * ① 先把面补满到整屏并立即画掉这一步的变化带:
             *    旋转切换会清空 LVGL 的失效列表 (lv_hal_disp.c:277-280),
             *    不先画就会在屏上留下一条旧页残影 (旋转后逻辑坐标已变,
             *    无法再补画回来)。
             * ② 之后整屏都是不透明面的底色, 所以旋转/换屏/铺面这一段
             *    完全不产生失效 —— 不重绘也不重传 (原来这里是整屏 redraw)。 */
            apply_out(256u, true);
            lv_refr_now(NULL);

            inv_off();
            ui_orientation_apply(s_rot);
            lv_scr_load(s_scr);
            if(s_on_applied) s_on_applied(s_tag_page, s_tag_settings);
            apply_in(0, false);   /* 新页整屏被面盖住; 不产生失效 */
            inv_on();

            s_state = TR_IN;
            s_t0    = lv_tick_get();
        }
        return;
    }

    /* TR_IN */
    uint32_t p = progress(elapsed, TR_IN_MS);
    apply_in(ease_out(p), true);

    if(elapsed >= TR_IN_MS) {
        end_now();
        if(s_pend) {
            lv_obj_t      *scr  = s_pend_scr;
            lv_disp_rot_t  rot  = s_pend_rot;
            ui_trans_dir_t dir  = s_pend_dir;
            uint8_t        page = s_pend_page;
            bool           st   = s_pend_settings;
            s_pend = false;
            start_now(scr, rot, dir, page, st);
        }
    }
}
