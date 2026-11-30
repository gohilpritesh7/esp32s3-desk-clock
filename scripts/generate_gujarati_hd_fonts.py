#!/usr/bin/env python3
"""Generate 4-bit anti-aliased (16-level) PROGMEM Gujarati HD fonts for Baloo Bhai 2 and Anek Gujarati."""

from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

FONT_SPECS = [
    {
        "key": "baloo",
        "upper": "BALOO",
        "path": "/home/john-doe/.local/share/fonts/BalooBhai2-Regular.ttf",
        "axes": None,
        "desc": "BalooBhai2-Regular.ttf",
    },
    {
        "key": "anek",
        "upper": "ANEK",
        "path": "/home/john-doe/.local/share/fonts/AnekGujarati-VariableFont_wdth,wght.ttf",
        "axes": [500, 100],
        "desc": "AnekGujarati-VariableFont_wdth,wght.ttf (wght=500, wdth=100)",
    },
]

OUT_PATH = Path(__file__).resolve().parent.parent / "src" / "ui" / "gujarati_hd_fonts.h"

GUJ_DIGITS_CHARS = ["૦", "૧", "૨", "૩", "૪", "૫", "૬", "૭", "૮", "૯"]

DAYS_WORDS = ["રવિવાર", "સોમવાર", "મંગળવાર", "બુધવાર", "ગુરુવાર", "શુક્રવાર", "શનિવાર"]
GREG_MONTHS = [
    "જાન્યુઆરી", "ફેબ્રુઆરી", "માર્ચ", "એપ્રિલ", "મે", "જૂન",
    "જુલાઈ", "ઓગસ્ટ", "સપ્ટેમ્બર", "ઓક્ટોબર", "નવેમ્બર", "ડિસેમ્બર",
]
AMANTA_MONTHS = [
    "કાર્તક", "માગશર", "પોષ", "મહા", "ફાગણ", "ચૈત્ર",
    "વૈશાખ", "જેઠ", "અષાઢ", "શ્રાવણ", "ભાદરવો", "આસો",
]
PAKSHA_WORDS = ["સુદ", "વદ"]
EXTRAS_WORDS = ["વિ.સં.", ",", "|"]
PHASE_WORDS = [
    "પરોઢિયું", "સવાર", "બપોર", "રોંઢો",
    "સાંજ", "વાળુ ટાણું", "રાત", "અડધી રાત",
]
SPECIAL_WORDS = [
    "એકાદશી",         # 0
    "પૂનમ",           # 1
    "અમાસ",           # 2
    "અધિક માસ",       # 3
    "નૂતન વર્ષ",      # 4
    "ભાઈબીજ",         # 5
    "લાભ પાંચમ",      # 6
    "દેવઊઠી એકાદશી",  # 7
    "દેવ દિવાળી",     # 8
    "વસંત પંચમી",     # 9
    "મહાશિવરાત્રિ",    # 10
    "હોળી",           # 11
    "ધૂળેટી",         # 12
    "રામ નવમી",       # 13
    "હનુમાન જયંતિ",   # 14
    "અક્ષય તૃતીયા",   # 15
    "રથયાત્રા",       # 16
    "ગુરુ પૂર્ણિમા",  # 17
    "રક્ષાબંધન",      # 18
    "જન્માષ્ટમી",     # 19
    "ગણેશ ચતુર્થી",   # 20
    "દશેરા",          # 21
    "શરદ પૂર્ણિમા",   # 22
    "ધનતેરસ",         # 23
    "કાળી ચૌદશ",      # 24
    "દિવાળી",         # 25
]


def load_font(font_path: str, font_size: int, axes: list[int] | None) -> ImageFont.FreeTypeFont:
    font = ImageFont.truetype(font_path, font_size)
    if axes is not None:
        font.set_variation_by_axes(axes)
    return font


def pack_4bit_rows(img: Image.Image) -> bytes:
    """Pack 8-bit grayscale image (0..255) into byte-aligned 4-bit rows (high nibble first)."""
    w, h = img.size
    pixels = list(img.getdata())
    out = bytearray()
    for y in range(h):
        row = pixels[y * w : (y + 1) * w]
        nibbles = [min(15, (p + 8) // 17) for p in row]
        if len(nibbles) % 2 == 1:
            nibbles.append(0)
        for i in range(0, len(nibbles), 2):
            out.append((nibbles[i] << 4) | nibbles[i + 1])
    return bytes(out)


def render_group(
    font_path: str,
    axes: list[int] | None,
    font_size: int,
    texts: list[str],
    prefix: str,
    shared_bounds: tuple[int, int] | None = None,
) -> tuple[list[str], list[tuple[int, int, str]]]:
    font = load_font(font_path, font_size, axes)
    bboxes = [font.getbbox(t) for t in texts]
    if shared_bounds is not None:
        min_top, max_bot = shared_bounds
    else:
        min_top = min(b[1] for b in bboxes)
        max_bot = max(b[3] for b in bboxes)
    common_h = max_bot - min_top

    arrays: list[str] = []
    tokens: list[tuple[int, int, str]] = []

    for idx, t in enumerate(texts):
        b = bboxes[idx]
        w = max(1, b[2] - b[0])
        img = Image.new("L", (w, common_h), 0)
        draw = ImageDraw.Draw(img)
        draw.text((-b[0], -min_top), t, font=font, fill=255)
        packed = pack_4bit_rows(img)
        sym = f"hd_{prefix}_{idx}"
        hex_bytes = ", ".join(f"0x{byte:02X}" for byte in packed)
        arrays.append(f"static const uint8_t {sym}[] PROGMEM = {{{hex_bytes}}};")
        tokens.append((w, common_h, sym))

    return arrays, tokens


def main() -> None:
    all_arrays: list[str] = []
    sections: list[str] = []

    for spec in FONT_SPECS:
        key = spec["key"]
        upper = spec["upper"]
        font_path = spec["path"]
        axes = spec["axes"]

        sections.append(f"// --- {spec['desc']} ---")

        def add_table(name: str, font_size: int, texts: list[str], prefix: str, shared_bounds: tuple[int, int] | None = None) -> None:
            arrs, toks = render_group(font_path, axes, font_size, texts, f"{key}_{prefix}", shared_bounds)
            all_arrays.extend(arrs)
            entries = "\n".join(f"    {{ {w}, {h}, {sym} }}," for w, h, sym in toks)
            sections.append(f"static const GujaratiHDToken GUJ_HD_{upper}_{name}[{len(toks)}] = {{\n{entries}\n}};")

        # Compute shared baseline across all 34px label/digit groups
        label_font_size = 34
        label_font = load_font(font_path, label_font_size, axes)
        all_label_texts = DAYS_WORDS + GREG_MONTHS + AMANTA_MONTHS + PAKSHA_WORDS + EXTRAS_WORDS + PHASE_WORDS + GUJ_DIGITS_CHARS
        all_label_bb = [label_font.getbbox(t) for t in all_label_texts]
        label_bounds = (min(b[1] for b in all_label_bb), max(b[3] for b in all_label_bb))

        add_table("DAYS", label_font_size, DAYS_WORDS, "day", label_bounds)
        add_table("GREG_MONTHS", label_font_size, GREG_MONTHS, "gmon", label_bounds)
        add_table("AMANTA_MONTHS", label_font_size, AMANTA_MONTHS, "amon", label_bounds)
        add_table("PAKSHA", label_font_size, PAKSHA_WORDS, "pak", label_bounds)
        add_table("EXTRAS", label_font_size, EXTRAS_WORDS, "ext", label_bounds)
        add_table("PHASES", label_font_size, PHASE_WORDS, "pha", label_bounds)
        add_table("DIGITS_SM", label_font_size, GUJ_DIGITS_CHARS, "dsm", label_bounds)

        add_table("DIGITS_SEC", 54, GUJ_DIGITS_CHARS, "dsec")
        add_table("CLOCK", 96, GUJ_DIGITS_CHARS + [":"], "clk")
        add_table("DIGITS_BIG", 150, GUJ_DIGITS_CHARS, "dbig")
        add_table("SPECIALS", 24, SPECIAL_WORDS, "spc")

        sections.append(
            f"static const GujaratiHDFontSet GUJ_HD_FONT_{upper} = {{\n"
            f"    GUJ_HD_{upper}_DAYS,\n"
            f"    GUJ_HD_{upper}_GREG_MONTHS,\n"
            f"    GUJ_HD_{upper}_AMANTA_MONTHS,\n"
            f"    GUJ_HD_{upper}_PAKSHA,\n"
            f"    GUJ_HD_{upper}_EXTRAS,\n"
            f"    GUJ_HD_{upper}_PHASES,\n"
            f"    GUJ_HD_{upper}_DIGITS_SM,\n"
            f"    GUJ_HD_{upper}_DIGITS_SEC,\n"
            f"    GUJ_HD_{upper}_CLOCK,\n"
            f"    GUJ_HD_{upper}_DIGITS_BIG,\n"
            f"    GUJ_HD_{upper}_SPECIALS,\n"
            f"}};\n"
        )

    header = [
        "#pragma once",
        "#include <LovyanGFX.hpp>",
        "#include <cstdio>",
        "",
        "// Auto-generated 4-bit (16-level) anti-aliased Gujarati HD bitmaps (Baloo Bhai 2 & Anek Gujarati)",
        "struct GujaratiHDToken {",
        "    int16_t w;",
        "    int16_t h;",
        "    const uint8_t *bitmap;",
        "};",
        "",
        "struct GujaratiHDFontSet {",
        "    const GujaratiHDToken *days;",
        "    const GujaratiHDToken *gregMonths;",
        "    const GujaratiHDToken *amantaMonths;",
        "    const GujaratiHDToken *paksha;",
        "    const GujaratiHDToken *extras;",
        "    const GujaratiHDToken *phases;",
        "    const GujaratiHDToken *digitsSm;",
        "    const GujaratiHDToken *digitsSec;",
        "    const GujaratiHDToken *clock;",
        "    const GujaratiHDToken *digitsBig;",
        "    const GujaratiHDToken *specials;",
        "};",
        "",
        *all_arrays,
        "",
        *sections,
        "",
        "class GujaratiHDRenderer {",
        "public:",
        "    static void buildPalette(uint32_t fgColor, uint32_t bgColor, lgfx::rgb888_t pal[16]) {",
        "        uint8_t fr = (fgColor >> 16) & 0xFF;",
        "        uint8_t fg = (fgColor >> 8) & 0xFF;",
        "        uint8_t fb = fgColor & 0xFF;",
        "        uint8_t br = (bgColor >> 16) & 0xFF;",
        "        uint8_t bg = (bgColor >> 8) & 0xFF;",
        "        uint8_t bb = bgColor & 0xFF;",
        "        for (int i = 0; i < 16; ++i) {",
        "            uint8_t r = (uint8_t)((br * (15 - i) + fr * i + 7) / 15);",
        "            uint8_t g = (uint8_t)((bg * (15 - i) + fg * i + 7) / 15);",
        "            uint8_t b = (uint8_t)((bb * (15 - i) + fb * i + 7) / 15);",
        "            pal[i] = lgfx::rgb888_t(r, g, b);",
        "        }",
        "    }",
        "",
        "    static int drawToken(LGFX_Device &lcd, int x, int y, const GujaratiHDToken &token, uint32_t fgColor, uint32_t bgColor) {",
        "        lgfx::rgb888_t pal[16];",
        "        buildPalette(fgColor, bgColor, pal);",
        "        lcd.pushImage(x, y, token.w, token.h, token.bitmap, lgfx::color_depth_t::palette_4bit, pal);",
        "        return token.w;",
        "    }",
        "",
        "    static int measureNumber(const GujaratiHDToken digits[10], int num, int gap, bool twoDigits = false) {",
        "        char buf[16];",
        "        snprintf(buf, sizeof(buf), twoDigits ? \"%02d\" : \"%d\", num);",
        "        int totalW = 0;",
        "        int count = 0;",
        "        for (int i = 0; buf[i] != '\\0'; ++i) {",
        "            int d = buf[i] - '0';",
        "            if (d >= 0 && d <= 9) {",
        "                if (count > 0) totalW += gap;",
        "                totalW += digits[d].w;",
        "                ++count;",
        "            }",
        "        }",
        "        return totalW;",
        "    }",
        "",
        "    static int drawNumber(LGFX_Device &lcd, int x, int y, const GujaratiHDToken digits[10], int num, int gap, uint32_t fgColor, uint32_t bgColor, bool twoDigits = false) {",
        "        char buf[16];",
        "        snprintf(buf, sizeof(buf), twoDigits ? \"%02d\" : \"%d\", num);",
        "        int curX = x;",
        "        for (int i = 0; buf[i] != '\\0'; ++i) {",
        "            int d = buf[i] - '0';",
        "            if (d >= 0 && d <= 9) {",
        "                curX += drawToken(lcd, curX, y, digits[d], fgColor, bgColor) + gap;",
        "            }",
        "        }",
        "        return curX - x;",
        "    }",
        "",
        "    static int measureTime(const GujaratiHDToken clockTokens[11], int hour12, int minute, int gap) {",
        "        return measureNumber(clockTokens, hour12, gap, true)",
        "             + gap + clockTokens[10].w + gap",
        "             + measureNumber(clockTokens, minute, gap, true);",
        "    }",
        "",
        "    static void drawTime(LGFX_Device &lcd, int cx, int y, const GujaratiHDToken clockTokens[11], int hour12, int minute, int gap, uint32_t fgColor, uint32_t bgColor) {",
        "        int totalW = measureTime(clockTokens, hour12, minute, gap);",
        "        int curX = cx - (totalW / 2);",
        "        curX += drawNumber(lcd, curX, y, clockTokens, hour12, gap, fgColor, bgColor, true);",
        "        curX += drawToken(lcd, curX, y, clockTokens[10], fgColor, bgColor) + gap;",
        "        drawNumber(lcd, curX, y, clockTokens, minute, gap, fgColor, bgColor, true);",
        "    }",
        "};",
        "",
    ]

    OUT_PATH.write_text("\n".join(header), encoding="utf-8")
    total_bytes = OUT_PATH.stat().st_size
    print(f"Generated {OUT_PATH} ({total_bytes / 1024:.1f} KB source)")


if __name__ == "__main__":
    main()
