#include <stdio.h>
#include "tilt_switch.h"

/* =========================================================================
 * TILT_SWITCH 实现 (B型扫描法, 4 个旋转状态 + 方向检测)
 * ========================================================================= */

/* ------------------------- 内部数据 ------------------------- */

/* 引脚表 */
static const gpio_num_t s_tilt_pins[TILT_PIN_COUNT] = {
    TILT_PIN_0, TILT_PIN_1, TILT_PIN_2, TILT_PIN_3
};

/* 姿态枚举 -> 字符串 */
static const char *const s_state_name[TILT_STATE_MAX] = {
    "ROT_0", "ROT_1", "ROT_2", "ROT_3", "UNKNOWN"
};

/* 方向枚举 -> 字符串 */
static const char *const s_dir_name[TILT_DIR_MAX] = {
    "NONE", "CW", "CCW"
};

/* 原始掩码(0~15) -> 姿态
 * 4 个侧面姿态对应 4 组短接对, 本开关为相邻两脚短接:
 *   0x03 (脚0+脚1) / 0x06 (脚1+脚2) / 0x0C (脚2+脚3) / 0x09 (脚0+脚3)
 *
 * 注意!!! 下面 ROT_0~ROT_3 只是"占位"顺序:
 *   1. 先烧录运行, 旋转立方体依次停到 4 个侧面, 记下每个面(模式0/1/2/3)的 raw 值
 *   2. 按下表对应位置调整即可, 其他组合保持 TILT_UNKNOWN
 *   3. 旋转方向(CW/CCW)按此表行序推导, 若与实际相反, 把 ROT_1 和 ROT_3 对调即可
 */
static const tilt_state_t s_raw_map[16] = {
    /* 0x00 */ TILT_UNKNOWN, TILT_UNKNOWN, TILT_UNKNOWN, TILT_ROT_0,   /* 0x00~0x03 */
    /* 0x04 */ TILT_UNKNOWN, TILT_UNKNOWN, TILT_ROT_1,    TILT_UNKNOWN, /* 0x04~0x07 */
    /* 0x08 */ TILT_UNKNOWN, TILT_ROT_3,   TILT_UNKNOWN, TILT_UNKNOWN, /* 0x08~0x0B */
    /* 0x0C */ TILT_ROT_2,    TILT_UNKNOWN, TILT_UNKNOWN, TILT_UNKNOWN, /* 0x0C~0x0F */
};

/* 全局状态 */
tilt_state_t Tilt_State = TILT_ROT_0;
tilt_dir_t   Tilt_Dir   = TILT_DIR_NONE;
uint32_t     Tilt_ChangeCount = 0;

/* 状态切换标志 (供 TILT_StateChanged 查询后清除) */
static bool s_state_changed = false;

/* ------------------------- 内部辅助 ------------------------- */

/* 根据相邻两次状态推导旋转方向 (假设映射表行序符合物理旋转顺序) */
static tilt_dir_t TILT_DirFromTransition(tilt_state_t from, tilt_state_t to)
{
    int delta = ((int)to - (int)from + 4) % 4;
    if (delta == 1) return TILT_DIR_CW;    /* +1 格: 顺时针 */
    if (delta == 3) return TILT_DIR_CCW;   /* -1 格: 逆时针 */
    return TILT_DIR_NONE;                  /* delta==2: 跳到对面面, 方向无法判定 */
}

/* ------------------------- 公开接口 ------------------------- */

void TILT_GPIO_Init(void)
{
    /* 4 个脚全部配置为: 输入 + 开漏输出 + 内部上拉
     * 开漏写 1 = 高阻(靠上拉保持高电平), 写 0 = 强下拉 */
    uint64_t mask = 0;
    for (uint8_t i = 0; i < TILT_PIN_COUNT; i++) {
        mask |= (1ULL << s_tilt_pins[i]);
    }

    gpio_config_t cfg = {
        .pin_bit_mask  = mask,
        .mode          = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en    = GPIO_PULLUP_ENABLE,
        .pull_down_en  = GPIO_PULLDOWN_DISABLE,
        .intr_type     = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);

    /* 初始全部释放: 写 1 -> 高阻 + 上拉 */
    for (uint8_t i = 0; i < TILT_PIN_COUNT; i++) {
        gpio_set_level(s_tilt_pins[i], 1);
    }

    Tilt_State = TILT_ROT_0;
    Tilt_Dir   = TILT_DIR_NONE;
    Tilt_ChangeCount = 0;
    s_state_changed  = false;
}

uint8_t TILT_ReadRaw(void)
{
    for (uint8_t drive = 0; drive < TILT_PIN_COUNT; drive++) {
        /* 1. 全部释放 (写 1 = 高阻 + 上拉) */
        for (uint8_t i = 0; i < TILT_PIN_COUNT; i++) {
            gpio_set_level(s_tilt_pins[i], 1);
        }

        /* 2. 只把当前脚拉低 */
        gpio_set_level(s_tilt_pins[drive], 0);

        /* 3. 读其他脚: 谁变低就说明和当前脚被滚珠短接 */
        for (uint8_t s = 0; s < TILT_PIN_COUNT; s++) {
            if (s != drive && !gpio_get_level(s_tilt_pins[s])) {
                return (uint8_t)((1u << drive) | (1u << s));
            }
        }
    }
    return 0x00;   /* 无任何短接 (翻转过程/异常姿态) */
}

tilt_state_t TILT_MapRaw(uint8_t raw)
{
    if (raw >= 16) {
        return TILT_UNKNOWN;
    }
    return s_raw_map[raw];
}

tilt_state_t TILT_Update(void)
{
    static tilt_state_t stable  = TILT_ROT_0;   /* 已确认的稳定姿态 */
    static tilt_state_t last    = TILT_ROT_0;   /* 上一次读到的有效姿态 */
    static uint8_t      confirm = 0;            /* 连续一致计数 */

    uint8_t      raw = TILT_ReadRaw();
    tilt_state_t now = TILT_MapRaw(raw);

    /* 未识别组合: 翻转过程/异常姿态, 保持上次确认的状态, 不切换 */
    if (now == TILT_UNKNOWN) {
        confirm = 0;
        return stable;
    }

    if (now == last) {
        if (confirm < TILT_DEBOUNCE_CONFIRM) {
            confirm++;
        }
        /* 连续多次一致, 且与当前稳定姿态不同 -> 确认切换 */
        if (confirm >= TILT_DEBOUNCE_CONFIRM && now != stable) {
            tilt_state_t old_state = stable;          /* 切换前的状态, 用于算方向 */
            stable     = now;
            Tilt_State = stable;
            Tilt_Dir   = TILT_DirFromTransition(old_state, now);
            Tilt_ChangeCount++;
            s_state_changed = true;
        }
    } else {
        last    = now;
        confirm = 0;
    }
    return stable;
}

/* ------------------------- LVGL 预留接口 ------------------------- */

uint8_t TILT_GetMode(void)
{
    /* Tilt_State 只可能是 0~3 (UNKNOWN 从不写入), 这里做防御 */
    uint8_t mode = (uint8_t)Tilt_State;
    return (mode <= 3) ? mode : 0;
}

tilt_dir_t TILT_GetDir(void)
{
    return Tilt_Dir;
}

uint32_t TILT_GetChangeCount(void)
{
    return Tilt_ChangeCount;
}

bool TILT_StateChanged(void)
{
    bool changed = s_state_changed;
    s_state_changed = false;      /* 查询后清除, 保证只响应一次 */
    return changed;
}

/* ------------------------- 调试辅助 ------------------------- */

tilt_state_t TILT_GetState(void)
{
    return Tilt_State;
}

const char *TILT_StateName(tilt_state_t state)
{
    if (state < TILT_STATE_MAX) {
        return s_state_name[state];
    }
    return "???";
}

const char *TILT_DirName(tilt_dir_t dir)
{
    if (dir < TILT_DIR_MAX) {
        return s_dir_name[dir];
    }
    return "?";
}