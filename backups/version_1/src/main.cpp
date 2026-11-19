#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include "hal/ch422g.h"
#include "hal/rtc_pcf85063.h"
#include "hal/display_config.h"
#include "services/time_service.h"
#include "ui/clock_ui.h"

// Hardware instances
static CH422G ioExpander(Wire);
static PCF85063 rtc(Wire);
static LGFX_Waveshare43 lcd;
static TimeService timeService(rtc);
static ClockUI clockUI(lcd, ioExpander, timeService);

// Wi-Fi credentials for automatic NTP sync
static const char *WIFI_SSID = "TP-Link_IoT_91A8";
static const char *WIFI_PASS = "HaveKaiNaThay#87";

// Timezone offset for Indian Standard Time (IST: UTC+5:30)
static const long TIMEZONE_OFFSET_SEC = 19800; // 5.5 hours * 3600
static const int  DAYLIGHT_OFFSET_SEC = 0;

static bool touchWasPressed = false;

void setup() {
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0); // Non-blocking USB CDC

    delay(200);
    Serial.println("\n==============================================");
    Serial.println("  Waveshare ESP32-S3-Touch-LCD-4.3B Bringup   ");
    Serial.println("             Modern Desk Clock                ");
    Serial.println("==============================================");

    // 1. Initialize Shared I2C Bus (SDA = GPIO 8, SCL = GPIO 9)
    Wire.begin(8, 9, 400000);

    // Scan I2C devices
    Serial.println("[I2C] Scanning I2C bus (SDA=8, SCL=9)...");
    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("[I2C] Device found at 0x%02X\n", addr);
        }
    }

    // 2. Initialize CH422G IO Expander and Hardware Reset Display & Touch
    ioExpander.begin();
    ioExpander.resetDisplay();
    ioExpander.resetTouch();

    // 3. Initialize LCD, Backlight and GT911 Touch Controller
    if (lcd.init()) {
        Serial.println("[HAL] Display initialized successfully.");
    } else {
        Serial.println("[HAL] ERROR: Failed to initialize display.");
    }
    Serial.printf("[HAL] lcd.touch() = %p\n", lcd.touch());
    lcd.setBrightness(255);

    // 3. Initialize RTC on boot
    timeService.begin();

    // 4. Store Wi-Fi credentials for manual connect & NTP sync from Settings
    // (Device boots instantly in offline RTC mode powered by PCF85063 button cell)
    timeService.initWifiCredentials(WIFI_SSID, WIFI_PASS, TIMEZONE_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, 6);

    // 5. Initialize Clock UI (instant launch)
    clockUI.begin();

    Serial.printf("[SYS] Free Heap: %lu bytes, Free PSRAM: %lu bytes\n",
                  (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getFreePsram());
    Serial.println("[SYS] Boot complete! Running modern desk clock.");
}

void loop() {
    // 1. Process Touch Input (gestures, swipe down, and taps)
    int32_t touchX = 0, touchY = 0;
    bool touched = lcd.getTouch(&touchX, &touchY);

    static int32_t s_lastValidX = 0;
    static int32_t s_lastValidY = 0;

    if (touched) {
        s_lastValidX = touchX;
        s_lastValidY = touchY;
        if (!touchWasPressed) {
            touchWasPressed = true;
            Serial.printf("[TOUCH PRESS] X=%ld, Y=%ld\n", (long)touchX, (long)touchY);
            clockUI.handleTouchPress(touchX, touchY);
        } else {
            clockUI.handleTouchDrag(touchX, touchY);
        }
    } else if (touchWasPressed) {
        touchWasPressed = false;
        Serial.printf("[TOUCH RELEASE] at last pos X=%ld, Y=%ld\n", (long)s_lastValidX, (long)s_lastValidY);
        clockUI.handleTouchRelease(s_lastValidX, s_lastValidY);
    }


    // 2. Update Time & Services (NTP sync + software ticker)
    timeService.update();

    // 3. Render Modern Clock Frame (60 FPS)
    clockUI.update();

    // Yield to FreeRTOS tasks (16ms = ~60 FPS)
    vTaskDelay(pdMS_TO_TICKS(16));
}
