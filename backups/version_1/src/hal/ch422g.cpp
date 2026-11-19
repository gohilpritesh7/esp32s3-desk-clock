#include "ch422g.h"

CH422G::CH422G(TwoWire &wire)
    : _wire(wire), _currentOutput(0x3E) // Default: all active resets HIGH, BL HIGH
{
}

bool CH422G::begin() {
    // Mode 0x01: enable EXIO output mode
    if (!writeRegister(ADDR_MODE, 0x01)) {
        // Retry with 0x81 (alternate mode command if needed)
        writeRegister(ADDR_MODE, 0x81);
    }
    delay(10);

    // Initial state: release reset lines and turn backlight ON
    _currentOutput = PIN_TP_RST | PIN_LCD_BL | PIN_LCD_RST | PIN_SD_CS | PIN_USB_SEL;
    return writeRegister(ADDR_IO, _currentOutput);
}

void CH422G::setPin(uint8_t pinMask, bool high) {
    if (high) {
        _currentOutput |= pinMask;
    } else {
        _currentOutput &= ~pinMask;
    }
    writeRegister(ADDR_IO, _currentOutput);
}

void CH422G::setBacklight(bool on) {
    setPin(PIN_LCD_BL, on);
}

void CH422G::resetDisplay() {
    setPin(PIN_LCD_RST, false);
    delay(20);
    setPin(PIN_LCD_RST, true);
    delay(50);
}

void CH422G::resetTouch() {
    setPin(PIN_TP_RST, false);
    delay(15);
    setPin(PIN_TP_RST, true);
    delay(50);
}

bool CH422G::writeRegister(uint8_t addr, uint8_t val) {
    _wire.beginTransmission(addr);
    _wire.write(val);
    return (_wire.endTransmission() == 0);
}
