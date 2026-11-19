#include "rtc_pcf85063.h"

PCF85063::PCF85063(TwoWire &wire) : _wire(wire) {}

bool PCF85063::begin() {
    _wire.beginTransmission(RTC_ADDR);
    if (_wire.endTransmission() != 0) {
        return false;
    }

    // Ensure oscillator is running (Control 1: clear STOP bit)
    _wire.beginTransmission(RTC_ADDR);
    _wire.write(0x00); // Control_1 register
    _wire.write(0x00); // 12/24h=0 (24h), normal mode, STOP=0
    _wire.endTransmission();

    return true;
}

bool PCF85063::isRunning() {
    _wire.beginTransmission(RTC_ADDR);
    _wire.write(0x04); // Seconds register
    if (_wire.endTransmission() != 0) return false;

    if (_wire.requestFrom(static_cast<uint8_t>(RTC_ADDR), static_cast<uint8_t>(1)) != 1) return false;
    uint8_t sec = _wire.read();
    // Bit 7 is OS (Oscillator Stop) flag: 0 = running, 1 = clock integrity not guaranteed
    return (sec & 0x80) == 0;
}

bool PCF85063::getDateTime(RtcDateTime &dt) {
    _wire.beginTransmission(RTC_ADDR);
    _wire.write(0x04); // Start at seconds register
    if (_wire.endTransmission() != 0) return false;

    if (_wire.requestFrom(static_cast<uint8_t>(RTC_ADDR), static_cast<uint8_t>(7)) != 7) return false;

    uint8_t s = _wire.read() & 0x7F; // mask OS bit
    uint8_t m = _wire.read() & 0x7F;
    uint8_t h = _wire.read() & 0x3F;
    uint8_t d = _wire.read() & 0x3F;
    uint8_t wd = _wire.read() & 0x07;
    uint8_t mo = _wire.read() & 0x1F;
    uint8_t y = _wire.read();

    dt.second = bcd2dec(s);
    dt.minute = bcd2dec(m);
    dt.hour = bcd2dec(h);
    dt.day = bcd2dec(d);
    dt.dayOfWeek = wd;
    dt.month = bcd2dec(mo);
    dt.year = 2000 + bcd2dec(y);

    return true;
}

bool PCF85063::setDateTime(const RtcDateTime &dt) {
    _wire.beginTransmission(RTC_ADDR);
    _wire.write(0x04); // Start at seconds register
    _wire.write(dec2bcd(dt.second) & 0x7F);
    _wire.write(dec2bcd(dt.minute) & 0x7F);
    _wire.write(dec2bcd(dt.hour) & 0x3F);
    _wire.write(dec2bcd(dt.day) & 0x3F);
    _wire.write(dt.dayOfWeek & 0x07);
    _wire.write(dec2bcd(dt.month) & 0x1F);
    _wire.write(dec2bcd(static_cast<uint8_t>(dt.year >= 2000 ? dt.year - 2000 : dt.year)));
    return (_wire.endTransmission() == 0);
}
