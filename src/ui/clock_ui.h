#pragma once

#include <Arduino.h>
#include "../hal/display_config.h"
#include "../hal/ch422g.h"
#include "../services/time_service.h"

struct GujaratiHDFontSet;

enum class ClockTheme {
    OBSIDIAN_CYAN = 0,
    WARM_MINIMALIST,
    CYBER_EMERALD,
    PURE_DARK,
    THEME_COUNT
};

enum class ActiveDropdown {
    NONE = 0,
    THEME,
    FONT
};

enum class SettingsSubPage {
    MAIN = 0,
    WIFI_DETAILS,
    MCU_DETAILS
};

enum class ClockFont {
    MODERN_SANS = 0, // DejaVu Sans Bold
    TECH_UBUNTU,     // Ubuntu Sans Bold
    CLASSIC_SERIF,   // Liberation Serif Bold
    GUJARATI_BALOO,  // Baloo Bhai 2 Regular Gujarati (HD)
    GUJARATI_ANEK,   // Anek Gujarati (HD)
    FONT_COUNT
};

enum class ClockMode {
    DIGITAL = 0,
    ANALOG_CLOCK,
    MODE_COUNT
};

struct ThemeColors {
    uint32_t bg;
    uint32_t cardBg;
    uint32_t cardBorder;
    uint32_t textPrimary;
    uint32_t textSecondary;
    uint32_t accent;
    uint32_t barBg;
};

class ClockUI {
public:
    ClockUI(LGFX_Waveshare43 &lcd, CH422G &ioExpander, TimeService &timeService);

    bool begin();
    void update();
    void handleTouchPress(int32_t x, int32_t y);
    void handleTouchDrag(int32_t x, int32_t y);
    void handleTouchRelease(int32_t x, int32_t y);
    void handleTouch(int32_t touchX, int32_t touchY); // backward compatibility
    void cycleTheme();
    void cycleFont();
    void toggleBacklight();
    void toggleClockMode();
    void setClockMode(ClockMode mode);
    ClockMode getClockMode() const { return _clockMode; }
    void toggleDisplayRotation();
    void setDisplayUpsideDown(bool upsideDown);
    bool isDisplayUpsideDown() const { return _upsideDown; }
    void toggleEnglishCalendar();
    bool isEnglishCalendarVisible() const { return _showEnglishCalendar; }
    void setSleep(bool sleep);
    bool isSleeping() const { return !_backlightOn; }
    void toggleNightMode();
    bool isNightMode() const { return _brightnessPct <= 50; }
    uint8_t getBrightnessPct() const { return _brightnessPct; }
    void setBrightnessPct(uint8_t pct);
    void requestFullRedraw() { _needsFullRedraw = true; }
    bool isOverlayOpen() const { return _quickDrawerOpen || _settingsDashboardOpen; }

private:
    LGFX_Waveshare43 &_lcd;
    CH422G &_ioExpander;
    TimeService &_timeService;

    // Lean 70x45 sprite in fast internal SRAM for second updates (zero PSRAM bus contention)
    LGFX_Sprite _secSprite;  // SS digits (70x45 in SRAM)

    ClockTheme _currentTheme;
    ClockFont  _currentFont;
    ClockMode  _clockMode;
    uint8_t    _brightnessPct;
    bool _backlightOn;
    bool _nightModeActive;
    bool _needsFullRedraw;
    bool _showSideMetrics;
    bool _upsideDown;
    bool _showEnglishCalendar;

    // Overlay & Dropdown states
    bool _quickDrawerOpen;
    bool _settingsDashboardOpen;
    ActiveDropdown _activeDropdown;
    SettingsSubPage _settingsSubPage;
    int32_t _touchStartX;
    int32_t _touchStartY;
    int32_t _lastTouchY;

    // State caching to prevent redundant redraws
    int8_t   _lastRenderedMinute;
    int8_t   _lastRenderedSecond;
    int8_t   _lastRenderedDay;
    bool     _lastWifiState;
    int      _lastBarWidth;
    unsigned long _lastRenderedUptimeMin;

    int16_t  _cachedStackScreenX;
    int16_t  _cachedStackScreenY;

    // Pulse animation state
    float    _lastPulseSec;

    ThemeColors getThemeColors() const;
    void savePreferences() const;
    bool isGujaratiFont() const {
        return _currentFont == ClockFont::GUJARATI_BALOO || _currentFont == ClockFont::GUJARATI_ANEK;
    }
    const GujaratiHDFontSet &getGujaratiFontSet() const;
    void getAnalogGeometry(int &cx, int &cy, int &radius) const;
    void renderStaticBackground(const ThemeColors &colors);
    void renderHeader(const ThemeColors &colors);
    void renderTimeDigits(const ThemeColors &colors);
    void renderSeconds(const ThemeColors &colors);
    void renderAnalogDialStatic(const ThemeColors &colors, int cx, int cy, int radius);
    void renderAnalogHands(const ThemeColors &colors, int cx, int cy, int radius);
    void renderSubClockPanchang(const ThemeColors &colors);
    void renderSideWidgets(const ThemeColors &colors);
    void renderSideWidgetsDynamic(const ThemeColors &colors);
    void renderProgressBar(const ThemeColors &colors);
    void renderHeartbeat(const ThemeColors &colors);
    void renderFooter(const ThemeColors &colors);
    void renderStatusBadge(int x, int y, const ThemeColors &colors);

    // Minimal Quick Drawer (Swipe-down, top 145px)
    void openQuickDrawer();
    void closeQuickDrawer();
    void renderQuickDrawer(const ThemeColors &colors);
    bool handleQuickDrawerTouch(int32_t x, int32_t y);

    // Full Settings Dashboard (SET button, 800x480 full screen)
    void openSettingsDashboard();
    void closeSettingsDashboard();
    void renderSettingsDashboard(const ThemeColors &colors);
    bool handleSettingsDashboardTouch(int32_t x, int32_t y);

    // Sub-Dashboards & Dropdown Overlays
    void renderWifiDetailsPage(const ThemeColors &colors);
    void renderMcuDetailsPage(const ThemeColors &colors);
    void renderDropdownOverlay(const ThemeColors &colors);
    bool handleDropdownTouch(int32_t x, int32_t y);
    bool handleWifiDetailsTouch(int32_t x, int32_t y);
    bool handleMcuDetailsTouch(int32_t x, int32_t y);
};
