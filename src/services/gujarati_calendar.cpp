#include "gujarati_calendar.h"
#include "gujarati_panchang_table.h"
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline double deg2rad(double deg) {
    return deg * (M_PI / 180.0);
}

static inline double normalizeDeg(double deg) {
    deg = fmod(deg, 360.0);
    if (deg < 0.0) deg += 360.0;
    return deg;
}

double GujaratiCalendar::getJulianDay(int year, int month, int day, double hourUtc) {
    if (month <= 2) {
        year -= 1;
        month += 12;
    }
    int A = year / 100;
    int B = 2 - A + (A / 4);
    double jd = std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + B - 1524.5;
    jd += hourUtc / 24.0;
    return jd;
}

void GujaratiCalendar::getSunMoonLong(double jd, double &sunLong, double &moonLong) {
    double T = (jd - 2451545.0) / 36525.0;

    // Sun mean longitude & mean anomaly
    double L0 = 280.46646 + 36000.76983 * T + 0.0003032 * T * T;
    double M = 357.52911 + 35999.05029 * T - 0.0001537 * T * T;
    double M_rad = deg2rad(normalizeDeg(M));

    // Equation of center
    double C = (1.914602 - 0.004817 * T - 0.000014 * T * T) * std::sin(M_rad)
             + (0.019993 - 0.000101 * T) * std::sin(2.0 * M_rad)
             + 0.000289 * std::sin(3.0 * M_rad);
    sunLong = normalizeDeg(L0 + C);

    // Moon fundamental arguments (Meeus Ch. 47)
    double L_prime = 218.3164477 + 481267.88123421 * T - 0.0015786 * T * T;
    double D = 297.8501921 + 445267.1114034 * T - 0.0018819 * T * T;
    double M_sun = 357.5291092 + 35999.0502909 * T - 0.0001536 * T * T;
    double M_moon = 134.9633964 + 477198.8675055 * T + 0.0087414 * T * T;
    double F = 93.2720950 + 483202.0175233 * T - 0.0036539 * T * T;

    double D_r = deg2rad(normalizeDeg(D));
    double M_sun_r = deg2rad(normalizeDeg(M_sun));
    double M_moon_r = deg2rad(normalizeDeg(M_moon));
    double F_r = deg2rad(normalizeDeg(F));

    // Periodic perturbations for Moon's ecliptic longitude
    double l_corr = 6.288774 * std::sin(M_moon_r)
                  + 1.274027 * std::sin(2.0 * D_r - M_moon_r)
                  + 0.658314 * std::sin(2.0 * D_r)
                  + 0.213618 * std::sin(2.0 * M_moon_r)
                  - 0.185116 * std::sin(M_sun_r)
                  - 0.114332 * std::sin(2.0 * F_r)
                  + 0.058793 * std::sin(2.0 * D_r - 2.0 * M_moon_r)
                  + 0.057066 * std::sin(2.0 * D_r - M_sun_r - M_moon_r)
                  + 0.053322 * std::sin(2.0 * D_r + M_moon_r)
                  + 0.045758 * std::sin(2.0 * D_r - M_sun_r)
                  - 0.040923 * std::sin(M_sun_r - M_moon_r)
                  - 0.034720 * std::sin(D_r)
                  - 0.030383 * std::sin(M_sun_r + M_moon_r);
    moonLong = normalizeDeg(L_prime + l_corr);
}

double GujaratiCalendar::getLahiriAyanamsha(double jd) {
    // Lahiri Ayanamsha: 23.856 degrees at J2000.0, precession ~50.29 arcsec/yr
    double T_years = (jd - 2451545.0) / 365.25;
    return 23.856 + 0.013969 * T_years;
}

static double getGujaratSunriseUtc(uint16_t year, uint8_t month, uint8_t day) {
    static const uint16_t daysBeforeMonth[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    int n = daysBeforeMonth[(month >= 1 && month <= 12) ? (month - 1) : 0] + day;
    bool leap = ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
    if (leap && month > 2) n += 1;

    double lat = deg2rad(23.0225); // Ahmedabad, Gujarat
    double angle = deg2rad(360.0 / 365.0 * (n - 81));
    double decl = deg2rad(23.44 * std::sin(angle));
    double eot = 9.87 * std::sin(2.0 * angle) - 7.53 * std::cos(angle) - 1.5 * std::sin(angle);
    double cosHa = (std::cos(deg2rad(90.833)) / (std::cos(lat) * std::cos(decl))) - std::tan(lat) * std::tan(decl);
    if (cosHa < -1.0) cosHa = -1.0;
    if (cosHa > 1.0) cosHa = 1.0;
    double haDeg = std::acos(cosHa) * (180.0 / M_PI);
    double solarNoonUtc = 12.0 - (72.5714 / 15.0) - (eot / 60.0);
    return solarNoonUtc - (haDeg / 15.0);
}

GujaratiCalendarInfo GujaratiCalendar::calculate(uint16_t year, uint8_t month, uint8_t day) {
    GujaratiCalendarInfo info;

    // 1. Fast exact lookup from embedded PROGMEM table (2026-2028)
    if (GujaratiPanchangTable::lookup(year, month, day, info)) {
        return info;
    }

    // 2. Fallback: Calculate Udaya Tithi at Gujarat sunrise (Ahmedabad)
    double jdSunrise = getJulianDay(year, month, day, getGujaratSunriseUtc(year, month, day));
    double sunLong = 0.0, moonLong = 0.0;
    getSunMoonLong(jdSunrise, sunLong, moonLong);

    double diff = normalizeDeg(moonLong - sunLong);
    int tithiIndex = static_cast<int>(diff / 12.0); // 0 to 29
    if (tithiIndex < 0) tithiIndex = 0;
    if (tithiIndex > 29) tithiIndex = 29;

    info.isSud = (tithiIndex < 15);
    info.tithiNumber = (tithiIndex % 15) + 1; // 1 to 15

    if (!info.isSud && info.tithiNumber == 15) {
        info.tithiNameIndex = 15; // Amas
    } else {
        info.tithiNameIndex = info.tithiNumber - 1; // 0=Ekam .. 14=Punam
    }

    // Determine Amanta Month by finding the moment of the preceding New Moon (Amas conjunction)
    // Elongation diff / 12.19075 gives approximate days elapsed since New Moon
    double daysBack = diff / 12.19075;
    double jdNewMoon = jdSunrise - daysBack;

    // 3 iterations of Newton-Raphson to converge within seconds of New Moon
    for (int i = 0; i < 3; ++i) {
        double sNm = 0.0, mNm = 0.0;
        getSunMoonLong(jdNewMoon, sNm, mNm);
        double dNm = normalizeDeg(mNm - sNm);
        if (dNm > 180.0) dNm -= 360.0;
        jdNewMoon -= dNm / 12.19075;
    }

    // Solar longitude at New Moon determines the Nirayana (Sidereal) Rashi
    double sNm = 0.0, mNm = 0.0;
    getSunMoonLong(jdNewMoon, sNm, mNm);
    double ayanamsha = getLahiriAyanamsha(jdNewMoon);
    double siderealSun = normalizeDeg(sNm - ayanamsha);

    int rashi = static_cast<int>(siderealSun / 30.0); // 0..11
    if (rashi < 0) rashi = 0;
    if (rashi > 11) rashi = 11;
    info.rashi = static_cast<uint8_t>(rashi);

    // In Amanta Gujarati Calendar:
    // Rashi 6 = Tula -> Kartak (Month 0 of Gujarati Year)
    // Rashi 7 = Vrishchika -> Magshar
    // Rashi 8 = Dhanu -> Posh
    // Rashi 9 = Makara -> Maha
    // Rashi 10 = Kumbha -> Fagan
    // Rashi 11 = Meena -> Chaitra
    // Rashi 0 = Mesha -> Vaishakh
    // Rashi 1 = Vrishabha -> Jeth
    // Rashi 2 = Mithuna -> Ashadh
    // Rashi 3 = Karka -> Shravan
    // Rashi 4 = Simha -> Bhadarvo
    // Rashi 5 = Kanya -> Aaso
    info.gujMonthIndex = static_cast<uint8_t>((rashi + 6) % 12);

    // Gujarati Vikram Samvat Year:
    // Commences on Kartak Sud 1 (Bestu Varas / Diwali New Year).
    // In Oct/Nov/Dec during or after Kartak: VS = Gregorian Year + 57.
    // In Jan..Oct (before next Diwali): VS = Gregorian Year + 56.
    if (rashi >= 6 && month >= 10) {
        info.vikramSamvat = year + 57;
    } else {
        info.vikramSamvat = year + 56;
    }

    return info;
}
