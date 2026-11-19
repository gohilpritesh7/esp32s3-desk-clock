#pragma once

#include <Arduino.h>
#include <Wire.h>

struct RtcDateTime {
    uint16_t year;    // e.g. 2026
    uint8_t month;    // 1 - 12
    uint8_t day;      // 1 - 31
    uint8_t hour;     // 0 - 23
    uint8_t minute;   // 0 - 59
    uint8_t second;   // 0 - 59
    uint8_t dayOfWeek;// 0: Sunday, 1: Monday, ... 6: Saturday
};

class PCF85063 {
public:
    static constexpr uint8_t RTC_ADDR = 0x51;

    PCF85063(TwoWire &wire = Wire);

    bool begin();
    bool isRunning();
    bool getDateTime(RtcDateTime &dt);
    bool setDateTime(const RtcDateTime &dt);

private:
    TwoWire &_wire;

    static uint8_t bcd2dec(uint8_t bcd) {
        return ((bcd >> 4) * 10) + (bcd & 0x0F);
    }

    static uint8_t dec2bcd(uint8_t dec) {
        return ((dec / 10) << 4) | (dec % 10);
    }
};
