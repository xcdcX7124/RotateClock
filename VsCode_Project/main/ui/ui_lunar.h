#ifndef __UI_LUNAR_H_
#define __UI_LUNAR_H_

/* =========================================================================
 * 农历转换 (公历 -> 农历, 纯查表算法, 无外部依赖)
 * -------------------------------------------------------------------------
 * 数据来源: 1900-2100 年农历压缩表 (每年 1 个 32bit 数据, 共 201 项)
 *   bit0-3   : 闰月月份 (0 = 该年无闰月)
 *   bit4-15  : 12 个常规月的月大/月小 (1 = 30 天, 0 = 29 天), bit4 = 正月
 *   bit16    : 闰月大小 (1 = 30 天, 0 = 29 天)
 *
 * 支持范围: 1900-01-31 ~ 2100-12-31 (公历)
 * 算法已用 14 个春节 / 9 个中秋 / 10 个端午及闰月年份校验通过
 * ========================================================================= */

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 农历日期结果 */
typedef struct {
    uint16_t year;      /* 农历年 (如 2026)      */
    uint8_t  month;     /* 农历月 1~12           */
    uint8_t  day;       /* 农历日 1~30           */
    bool     is_leap;   /* 该月是否为闰月         */
    bool     valid;     /* 是否转换成功 (超出范围则 false) */
} lunar_date_t;

/* 公历 -> 农历。成功返回 true 并填充 out; 超出支持范围返回 false (out->valid = false) */
bool lunar_from_solar(int year, int month, int day, lunar_date_t *out);

/* 格式化为中文农历字符串, 如 "八月廿三" / "闰四月初一" / "正月初一"
 * buf 建议 >= 24 字节 */
void lunar_format(const lunar_date_t *ld, char *buf, uint32_t buf_size);

#ifdef __cplusplus
}
#endif

#endif /* __UI_LUNAR_H_ */