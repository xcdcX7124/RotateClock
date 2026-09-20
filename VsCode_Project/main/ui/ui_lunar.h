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

/* 公历日期 -> 连续日序号 (供"两个公历日期相差几天"计算)
 * 内部用 Howard Hinnant days_from_civil 整数算法 (无时区/闰秒依赖),
 * 与 Python 的 date.toordinal() 等价。相同日期返回相同值, 差值为天数差。
 * 例: 求 N 天后 = lunar_solar_daynum(...) 相减即可
 *
 * 参数非法时返回 LUNAR_DAYNUM_INVALID 作为哨兵 (区分于合法的 0):
 *   - 月份不在 1~12
 *   - 日不在该月的实际天数内 (含闰年判断, 如平年 2/29 视为非法) */
#define LUNAR_DAYNUM_INVALID  INT32_MIN
int32_t lunar_solar_daynum(int year, int month, int day);

#ifdef __cplusplus
}
#endif

#endif /* __UI_LUNAR_H_ */