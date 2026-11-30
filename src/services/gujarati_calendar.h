#pragma once
#include <Arduino.h>

struct GujaratiCalendarInfo {
    uint8_t rashi;             // 0..11 (6=Kartak, 7=Magshar, ..., 5=Aaso)
    uint8_t gujMonthIndex;     // 0..11 (0=Kartak, 1=Magshar, ..., 11=Aaso)
    bool isSud;                // true = Sud (Shukla), false = Vad (Krishna)
    uint8_t tithiNumber;       // 1..15
    uint8_t tithiNameIndex;    // 0..15 (0=Ekam ... 14=Punam, 15=Amas)
    uint16_t vikramSamvat;     // e.g. 2083
    bool isAdhikMaas = false;  // true during intercalary Adhik Maas
};

class GujaratiCalendar {
public:
    static GujaratiCalendarInfo calculate(uint16_t year, uint8_t month, uint8_t day);

private:
    static double getJulianDay(int year, int month, int day, double hourUtc);
    static void getSunMoonLong(double jd, double &sunLong, double &moonLong);
    static double getLahiriAyanamsha(double jd);
};
