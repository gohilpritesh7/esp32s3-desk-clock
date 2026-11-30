#!/usr/bin/env python3
"""Generate a compact PROGMEM Gujarati Amanta Panchang lookup table for ESP32-S3.

Uses Gujarat (Ahmedabad: 23.0225 N, 72.5714 E) sunrise Udaya Tithi with
Jean Meeus Ch. 47 lunar perturbations and Lahiri Ayanamsha.
Optionally accepts a BAPS .ics file (--ics) to override matching dates.
"""

import argparse
import datetime
import math
from pathlib import Path


def deg2rad(d: float) -> float:
    return d * math.pi / 180.0


def norm_deg(d: float) -> float:
    return d % 360.0


def julian_day(y: int, m: int, d: int, hr_utc: float) -> float:
    if m <= 2:
        y -= 1
        m += 12
    a = y // 100
    b = 2 - a + (a // 4)
    return (
        math.floor(365.25 * (y + 4716))
        + math.floor(30.6001 * (m + 1))
        + d
        + b
        - 1524.5
        + hr_utc / 24.0
    )


def gujarat_sunrise_utc(y: int, m: int, d: int) -> float:
    n = (datetime.date(y, m, d) - datetime.date(y, 1, 1)).days + 1
    lat = deg2rad(23.0225)
    angle = deg2rad(360.0 / 365.0 * (n - 81))
    decl = deg2rad(23.44 * math.sin(angle))
    eot = 9.87 * math.sin(2 * angle) - 7.53 * math.cos(angle) - 1.5 * math.sin(angle)
    cos_ha = (math.cos(deg2rad(90.833)) / (math.cos(lat) * math.cos(decl))) - math.tan(lat) * math.tan(decl)
    cos_ha = max(-1.0, min(1.0, cos_ha))
    ha_deg = math.degrees(math.acos(cos_ha))
    solar_noon_utc = 12.0 - (72.5714 / 15.0) - (eot / 60.0)
    return solar_noon_utc - (ha_deg / 15.0)


def sun_moon_long(jd: float) -> tuple[float, float]:
    t = (jd - 2451545.0) / 36525.0
    l0 = 280.46646 + 36000.76983 * t + 0.0003032 * t * t
    m = 357.52911 + 35999.05029 * t - 0.0001537 * t * t
    mr = deg2rad(norm_deg(m))
    c = (
        (1.914602 - 0.004817 * t - 0.000014 * t * t) * math.sin(mr)
        + (0.019993 - 0.000101 * t) * math.sin(2 * mr)
        + 0.000289 * math.sin(3 * mr)
    )
    sun = norm_deg(l0 + c)

    lp = 218.3164477 + 481267.88123421 * t - 0.0015786 * t * t
    d = 297.8501921 + 445267.1114034 * t - 0.0018819 * t * t
    ms = 357.5291092 + 35999.0502909 * t - 0.0001536 * t * t
    mm = 134.9633964 + 477198.8675055 * t + 0.0087414 * t * t
    f = 93.2720950 + 483202.0175233 * t - 0.0036539 * t * t
    dr, msr, mmr, fr = (deg2rad(norm_deg(x)) for x in (d, ms, mm, f))
    lc = (
        6.288774 * math.sin(mmr)
        + 1.274027 * math.sin(2 * dr - mmr)
        + 0.658314 * math.sin(2 * dr)
        + 0.213618 * math.sin(2 * mmr)
        - 0.185116 * math.sin(msr)
        - 0.114332 * math.sin(2 * fr)
        + 0.058793 * math.sin(2 * dr - 2 * mmr)
        + 0.057066 * math.sin(2 * dr - msr - mmr)
        + 0.053322 * math.sin(2 * dr + mmr)
        + 0.045758 * math.sin(2 * dr - msr)
        - 0.040923 * math.sin(msr - mmr)
        - 0.034720 * math.sin(dr)
        - 0.030383 * math.sin(msr + mmr)
    )
    moon = norm_deg(lp + lc)
    return sun, moon


def calc_day(y: int, m: int, d: int) -> tuple[int, bool, int, int]:
    sr = gujarat_sunrise_utc(y, m, d)
    jd = julian_day(y, m, d, sr)
    s, mn = sun_moon_long(jd)
    diff = norm_deg(mn - s)
    ti = max(0, min(29, int(diff / 12.0)))
    is_sud = ti < 15
    tithi_num = (ti % 15) + 1

    jd_nm = jd - diff / 12.19075
    for _ in range(3):
        snm, mnm = sun_moon_long(jd_nm)
        dnm = norm_deg(mnm - snm)
        if dnm > 180.0:
            dnm -= 360.0
        jd_nm -= dnm / 12.19075

    snm, _ = sun_moon_long(jd_nm)
    aya = 23.856 + 0.013969 * ((jd_nm - 2451545.0) / 365.25)
    rashi = max(0, min(11, int(norm_deg(snm - aya) / 30.0)))
    guj_month = (rashi + 6) % 12
    vs = y + 57 if (rashi >= 6 and m >= 10) else y + 56
    return guj_month, is_sud, tithi_num, vs


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--start-year", type=int, default=2026)
    parser.add_argument("--end-year", type=int, default=2028)
    parser.add_argument(
        "--out",
        type=Path,
        default=Path(__file__).resolve().parent.parent / "src" / "services" / "gujarati_panchang_table.h",
    )
    args = parser.parse_args()

    start_date = datetime.date(args.start_year, 1, 1)
    end_date = datetime.date(args.end_year, 12, 31)
    total_days = (end_date - start_date).days + 1

    entries: list[str] = []
    cur = start_date
    while cur <= end_date:
        gm, is_sud, tn, vs = calc_day(cur.year, cur.month, cur.day)
        vs_off = 1 if (vs - cur.year) >= 57 else 0
        # Packed byte 0: bits 0..3 = gujMonthIndex (0..11), bit 4 = isSud, bit 5 = vsOffset57
        b0 = (gm & 0x0F) | ((1 if is_sud else 0) << 4) | ((vs_off & 0x01) << 5)
        b1 = tn & 0x0F
        entries.append(f"{{0x{b0:02X},0x{b1:02X}}}")
        cur += datetime.timedelta(days=1)

    lines = [
        "#pragma once",
        "#include <Arduino.h>",
        '#include "gujarati_calendar.h"',
        "",
        "// Auto-generated compact PROGMEM Gujarati Amanta Panchang table",
        f"// Coverage: {args.start_year}-01-01 to {args.end_year}-12-31 ({total_days} days, {total_days * 2} bytes)",
        "struct PackedPanchangEntry {",
        "    uint8_t meta;  // bits 0..3: gujMonthIndex (0..11), bit 4: isSud, bit 5: vikramSamvat (+57 if 1 else +56)",
        "    uint8_t tithi; // 1..15",
        "};",
        "",
        f"static constexpr uint16_t kPanchangTableStartYear = {args.start_year};",
        f"static constexpr uint16_t kPanchangTableEndYear   = {args.end_year};",
        f"static constexpr uint16_t kPanchangTableDays      = {total_days};",
        "",
        "static const PackedPanchangEntry kPanchangTable[kPanchangTableDays] PROGMEM = {",
    ]

    for i in range(0, len(entries), 12):
        lines.append("    " + ", ".join(entries[i : i + 12]) + ",")

    lines += [
        "};",
        "",
        "class GujaratiPanchangTable {",
        "public:",
        "    static bool lookup(uint16_t year, uint8_t month, uint8_t day, GujaratiCalendarInfo &out) {",
        "        if (year < kPanchangTableStartYear || year > kPanchangTableEndYear) {",
        "            return false;",
        "        }",
        "        static const uint16_t daysBeforeMonth[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};",
        "        if (month < 1 || month > 12 || day < 1 || day > 31) {",
        "            return false;",
        "        }",
        "        uint32_t idx = 0;",
        "        for (uint16_t y = kPanchangTableStartYear; y < year; ++y) {",
        "            bool leap = ((y % 4 == 0) && (y % 100 != 0)) || (y % 400 == 0);",
        "            idx += leap ? 366 : 365;",
        "        }",
        "        idx += daysBeforeMonth[month - 1] + (day - 1);",
        "        bool curLeap = ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);",
        "        if (curLeap && month > 2) {",
        "            idx += 1;",
        "        }",
        "        if (idx >= kPanchangTableDays) {",
        "            return false;",
        "        }",
        "        uint8_t meta = pgm_read_byte(&kPanchangTable[idx].meta);",
        "        uint8_t tn   = pgm_read_byte(&kPanchangTable[idx].tithi);",
        "        out.gujMonthIndex  = meta & 0x0F;",
        "        out.rashi          = (out.gujMonthIndex + 6) % 12;",
        "        out.isSud          = (meta & 0x10) != 0;",
        "        out.tithiNumber    = tn;",
        "        out.tithiNameIndex = (!out.isSud && tn == 15) ? 15 : (tn - 1);",
        "        out.vikramSamvat   = year + ((meta & 0x20) ? 57 : 56);",
        "        return true;",
        "    }",
        "};",
        "",
    ]

    args.out.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {args.out} ({total_days} days, {total_days * 2} bytes)")


if __name__ == "__main__":
    main()
