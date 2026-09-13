#ifndef __TILT_SWITCH_H
#define __TILT_SWITCH_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * TILT_SWITCH 四向倾倒开关模块 (B型: 无公共脚, 滚珠按姿态短接两个引脚)
 * -------------------------------------------------------------------------
 * 物理特性:
 *   本开关只能检测正方体绕竖直轴旋转时的 4 个侧面姿态,
 *   无法检测前倾/后倾/平放. 旋转立方体时, 4 个面依次对应 4 个状态,
 *   循环顺序为: 初始0 -> 旋转1 -> 旋转2 -> 旋转3 -> 回到初始0.
 *
 * 原理:
 *   开关 4 个引脚都接 GPIO, 内部滚珠会根据落在哪个侧面把对应两个引脚短接.
 *   4 个脚全部配置为 "开漏输出 + 内部上拉", 采用扫描法读取短接对:
 *     依次把每个引脚拉低, 再读其他引脚, 谁变低就说明和当前引脚短接.
 *
 * 使用方式:
 *   1. 开机调用一次 TILT_GPIO_Init()
 *   2. 任意任务里每 TILT_POLL_MS(20ms) 调用一次 TILT_Update() 驱动状态机
 *   3. 界面层(LVGL)使用下方"LVGL 预留接口"读取结果, 无需关心底层扫描/消抖
 *
 * LVGL 界面层预留接口 (轮询式, 每帧调用):
 *   if (TILT_StateChanged()) {              // 有新的一次旋转切换
 *       uint8_t   page = TILT_GetMode();    // 当前页面索引 0~3
 *       tilt_dir_t dir = TILT_GetDir();     // 本次旋转方向 CW/CCW/NONE
 *       // 例如: 切换到 page 页面; 按 dir 决定翻页动画方向
 *   }
 *
 * 方向映射:
 *   s_raw_map 里的 ROT_0~ROT_3 只是"占位"顺序, 安装方向确认后,
 *   对照终端打印的 raw 值修改映射即可.
 *   注意: 旋转方向(CW/CCW)依赖 s_raw_map 的行序符合物理旋转顺序,
 *         若实测方向与期望相反, 交换 CW/CCW 的解释或调整映射即可.
 * ========================================================================= */

/* ------------------------- 硬件引脚配置 ------------------------- */
#define TILT_PIN_0      GPIO_NUM_14
#define TILT_PIN_1      GPIO_NUM_15
#define TILT_PIN_2      GPIO_NUM_16
#define TILT_PIN_3      GPIO_NUM_17
#define TILT_PIN_COUNT  4

/* ------------------------- 消抖参数 ------------------------- */
#define TILT_POLL_MS           20   /* 轮询周期, 调用方的 vTaskDelay 应保持一致 */
#define TILT_DEBOUNCE_CONFIRM  3    /* 连续 N 次一致才确认切换 (20ms*3=60ms) */

/* ------------------------- 姿态枚举 ------------------------- */
typedef enum {
    TILT_ROT_0 = 0,   /* 初始状态 (模式0) */
    TILT_ROT_1,       /* 旋转1 (模式1) */
    TILT_ROT_2,       /* 旋转2 (模式2) */
    TILT_ROT_3,       /* 旋转3 (模式3) */
    TILT_UNKNOWN,     /* 未识别组合: 翻转过程/异常姿态, 状态机保持上一状态 */
    TILT_STATE_MAX
} tilt_state_t;

/* ------------------------- 旋转方向枚举 ------------------------- */
typedef enum {
    TILT_DIR_NONE = 0,  /* 初始 / 无方向 (如跳到对面面时方向无法判定) */
    TILT_DIR_CW,        /* 顺时针: 0->1->2->3->0 */
    TILT_DIR_CCW,       /* 逆时针: 0->3->2->1->0 */
    TILT_DIR_MAX
} tilt_dir_t;

/* ------------------------- 全局状态 (供界面层读取) ------------------------- */
extern tilt_state_t Tilt_State;        /* 当前模式 0~3, 可直接作为页面索引 */
extern tilt_dir_t   Tilt_Dir;          /* 最近一次旋转切换的方向 */
extern uint32_t     Tilt_ChangeCount;  /* 累计切换次数 (自复位以来) */

/* ------------------------- 底层接口 ------------------------- */
void TILT_GPIO_Init(void);                 /* 初始化 4 个 GPIO (开漏输出+内部上拉) */
uint8_t TILT_ReadRaw(void);                /* 扫描读取短接对掩码 (0x00=无) */
tilt_state_t TILT_MapRaw(uint8_t raw);     /* 掩码 -> 姿态 (查表) */
tilt_state_t TILT_Update(void);            /* 状态机: 每 TILT_POLL_MS 调用一次 */

/* ------------------------- LVGL 预留接口 ------------------------- */
uint8_t    TILT_GetMode(void);        /* 当前页面索引 0~3 */
tilt_dir_t TILT_GetDir(void);         /* 最近一次旋转方向 */
uint32_t   TILT_GetChangeCount(void); /* 累计切换次数 */
bool       TILT_StateChanged(void);   /* 自上次调用后是否有新切换 (查询后清除) */

/* ------------------------- 调试辅助 ------------------------- */
tilt_state_t TILT_GetState(void);         /* 获取当前稳定姿态 */
const char  *TILT_StateName(tilt_state_t);/* 姿态 -> 字符串 */
const char  *TILT_DirName(tilt_dir_t);    /* 方向 -> 字符串 */

#ifdef __cplusplus
}
#endif

#endif /* __TILT_SWITCH_H */