#pragma once

#include <Arduino.h>
#include <Wire.h>

class CH422G {
public:
    static constexpr uint8_t ADDR_MODE = 0x24; // Configuration register address
    static constexpr uint8_t ADDR_IO   = 0x38; // Digital IO write register address

    // Pin bitmasks on the CH422G expander
    static constexpr uint8_t PIN_EXIO0 = (1 << 0);
    static constexpr uint8_t PIN_TP_RST = (1 << 1); // EXIO1: Touch Reset
    static constexpr uint8_t PIN_LCD_BL = (1 << 2); // EXIO2: LCD Backlight
    static constexpr uint8_t PIN_LCD_RST= (1 << 3); // EXIO3: LCD Reset
    static constexpr uint8_t PIN_SD_CS  = (1 << 4); // EXIO4: SD Card CS
    static constexpr uint8_t PIN_USB_SEL= (1 << 5); // EXIO5: USB Selection

    CH422G(TwoWire &wire = Wire);

    bool begin();
    void setPin(uint8_t pinMask, bool high);
    void setBacklight(bool on);
    void resetDisplay();
    void resetTouch();
    uint8_t getPinState() const { return _currentOutput; }

private:
    TwoWire &_wire;
    uint8_t _currentOutput;

    bool writeRegister(uint8_t addr, uint8_t val);
};
