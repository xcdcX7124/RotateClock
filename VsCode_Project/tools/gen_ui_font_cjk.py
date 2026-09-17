# -*- coding: utf-8 -*-
"""生成 LVGL 8.3 中文字体 (微软雅黑, 参数化)
用法:
  全量:  python gen_ui_font_cjk.py [SIZE]                (默认 14, GB2312 全量)
  子集:  python gen_ui_font_cjk.py [SIZE] "<字符列表>"   (只含 ASCII + 列出字符 + 常用符号)
输出: ../main/ui/ui_font_cjk_<SIZE>.c / .h
"""
import math, sys

SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 14
SUBSET = sys.argv[2] if len(sys.argv) > 2 else None
BPP = 2
THRESH = 40
FONT_SRC = "C:/Windows/Fonts/msyh.ttc"
FONT_NAME = "ui_font_cjk_%d" % SIZE
OUT_C = "../main/ui/%s.c" % FONT_NAME
OUT_H = "../main/ui/%s.h" % FONT_NAME

from PIL import Image, ImageDraw, ImageFont

font = ImageFont.truetype(FONT_SRC, SIZE)
ascent, descent = font.getmetrics()
LINE_H = ascent + descent
BASE = descent
print("size=%d metrics: ascent=%d descent=%d line_h=%d base=%d subset=%s" % (SIZE, ascent, descent, LINE_H, BASE, "yes" if SUBSET else "no"))

chars = set()
for i in range(0x20, 0x7F):
    chars.add(chr(i))
if SUBSET:
    for c in SUBSET:
        chars.add(c)
else:
    for hi in range(0xA1, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                chars.add(bytes([hi, lo]).decode("gb2312"))
            except Exception:
                pass
for c in "\u00b0\u00b7\u2013\u2014\u2018\u2019\u201c\u201d\u2026\u3008\u3009\u3010\u3011\u2103\u00b1\u00d7":
    chars.add(c)
chars = sorted(chars, key=lambda c: ord(c))
print("charset size:", len(chars))

def is_wide(cp):
    return (0x2E80 <= cp <= 0x9FFF) or (0x3000 <= cp <= 0x303F) or (0xFF00 <= cp <= 0xFFEF) or (0x3400 <= cp <= 0x4DBF)

def pack_bpp(px, w, h):
    nbytes = (w * h * BPP + 7) // 8
    buf = bytearray(nbytes)
    i = 0
    for yy in range(h):
        for xx in range(w):
            q = px[xx, yy] >> (8 - BPP)
            if q:
                bit = i * BPP
                buf[bit >> 3] |= (q & ((1 << BPP) - 1)) << (8 - BPP - (bit & 7))
            i += 1
    return bytes(buf)

bitmap = bytearray()
entries = []
for ch in chars:
    cp = ord(ch)
    if ch == " " or cp in (0x2003, 0x3000):
        entries.append((cp, max(1, int(round(SIZE * 0.5 * 16))), 0, 0, 0, 0, len(bitmap)))
        continue
    Wc = max(SIZE * 2 + 4, int(math.ceil(font.getlength(ch))) + 8)
    img = Image.new("L", (Wc, LINE_H), 0)
    d = ImageDraw.Draw(img)
    try:
        d.text((3, 0), ch, font=font, anchor="la", fill=255)
    except Exception:
        d.text((3, ascent), ch, font=font, fill=255)
    mask = img.point(lambda p: 255 if p >= THRESH else 0)
    bb = mask.getbbox()
    if bb is None:
        entries.append((cp, SIZE * 16, 0, 0, 0, 0, len(bitmap)))
        continue
    x0, y0, x1, y1 = bb
    iw, ih = x1 - x0, y1 - y0
    ink = img.crop(bb)
    adv = SIZE * 16 if is_wide(cp) else max(1, int(round(font.getlength(ch) * 16)))
    ofs_y = ascent - y1
    ofs_x = x0 - 3
    entries.append((cp, adv, iw, ih, ofs_x, ofs_y, len(bitmap)))
    bitmap += pack_bpp(ink.load(), iw, ih)

print("glyph count:", len(entries), " bitmap bytes:", len(bitmap))
assert len(bitmap) < (1 << 20), "bitmap exceeds 1MB limit!"
if not SUBSET:
    for req in "圳风预警距离国庆还有湿压雷阵倒中自数午日天气温湿度压室内明晴体感台风色":
        assert req in chars, "missing char: %s" % req

def hexdump(data, per=12):
    lines = []
    for i in range(0, len(data), per):
        lines.append("    " + ", ".join("0x%02x" % b for b in data[i:i + per]) + ",")
    return "\n".join(lines)

uds = ", ".join("0x%04x" % (cp - entries[0][0]) for cp, *_ in entries)
L = []
L.append("/*******************************************************************************")
L.append(" * %s - 由 tools/gen_ui_font_cjk.py 自动生成, 请勿手改" % FONT_NAME)
L.append(" * 字体: Microsoft YaHei %dpx, bpp=%d; 统一基线规则 ofs_y=ascent-y1%s" % (SIZE, BPP, "; 子集模式" if SUBSET else ""))
L.append(" *******************************************************************************/")
L.append('#include "lvgl.h"')
if SIZE != 14:
    L.append('#include "ui_font_cjk_14.h"   /* fallback 目标字体声明 */')
L.append("")
L.append("static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {")
L.append(hexdump(bitmap))
L.append("};")
L.append("")
L.append("static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {")
L.append("    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id=0 reserved */,")
for cp, adv, w, h, ox, oy, bi in entries:
    L.append("    {.bitmap_index = %d, .adv_w = %d, .box_w = %d, .box_h = %d, .ofs_x = %d, .ofs_y = %d}," % (bi, adv, w, h, ox, oy))
L.append("};")
L.append("")
L.append("static const uint16_t unicode_list_0[] = { %s };" % uds)
L.append("")
L.append("static const lv_font_fmt_txt_cmap_t cmaps[] = {")
L.append("    {")
L.append("        .range_start = %d, .range_length = %d, .glyph_id_start = 1," % (entries[0][0], entries[-1][0] - entries[0][0] + 1))
L.append("        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = %d, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY" % len(entries))
L.append("    }")
L.append("};")
L.append("")
L.append("#if LV_VERSION_CHECK(8, 0, 0)")
L.append("static lv_font_fmt_txt_glyph_cache_t cache;")
L.append("static const lv_font_fmt_txt_dsc_t font_dsc = {")
L.append("#else")
L.append("static const lv_font_fmt_txt_dsc_t font_dsc = {")
L.append("#endif")
L.append("    .glyph_bitmap = glyph_bitmap,")
L.append("    .glyph_dsc = glyph_dsc,")
L.append("    .cmaps = cmaps,")
L.append("    .kern_dsc = NULL,")
L.append("    .kern_scale = 0,")
L.append("    .cmap_num = 1,")
L.append("    .bpp = %d," % BPP)
L.append("    .kern_classes = 0,")
L.append("    .bitmap_format = 0,")
L.append("#if LV_VERSION_CHECK(8, 0, 0)")
L.append("    .cache = &cache")
L.append("#endif")
L.append("};")
L.append("")
L.append("#if LV_VERSION_CHECK(8, 0, 0)")
L.append("const lv_font_t %s = {" % FONT_NAME)
L.append("#else")
L.append("lv_font_t %s = {" % FONT_NAME)
L.append("#endif")
L.append("    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,")
L.append("    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,")
L.append("    .line_height = %d," % LINE_H)
L.append("    .base_line = %d," % BASE)
L.append("#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)")
L.append("    .subpx = LV_FONT_SUBPX_NONE,")
L.append("#endif")
L.append("#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8")
L.append("    .underline_position = -1,")
L.append("    .underline_thickness = 1,")
L.append("#endif")
L.append("    .dsc = &font_dsc,")
# fallback: 本字体缺字时由 14px 全量字库补位 (LVGL 原生机制, 不额外占用 flash)
# 仅 16px 子集需要; 14px 本身已是全量, 不设 fallback
if SIZE != 14:
    L.append("    .fallback = &ui_font_cjk_14   /* 缺字时回退到 14px 全量字库 (含全部 GB2312) */")
L.append("};")
L.append("")
c_code = "\n".join(L)

h_code = """#ifndef __UI_FONT_CJK_%d_H_
#define __UI_FONT_CJK_%d_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"
#include "ui_font_cjk_14.h"   /* fallback 目标字体声明 */

LV_FONT_DECLARE(%s)

#ifdef __cplusplus
}
#endif

#endif /* __UI_FONT_CJK_%d_H_ */
""" % (SIZE, SIZE, FONT_NAME, SIZE)

with open(OUT_C, "w", encoding="utf-8") as f:
    f.write(c_code)
with open(OUT_H, "w", encoding="utf-8") as f:
    f.write(h_code)
print("written:", OUT_C, len(c_code), "bytes ;", OUT_H)