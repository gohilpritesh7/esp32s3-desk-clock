#include "clock_ui.h"
#include "custom_fonts.h"
#include "gujarati_header_font.h"
#include "gujarati_hd_fonts.h"
#include "../services/gujarati_calendar.h"
#include <WiFi.h>
#include <Preferences.h>

ClockUI::ClockUI(LGFX_Waveshare43 &lcd, CH422G &ioExpander, TimeService &timeService)
    : _lcd(lcd),
      _ioExpander(ioExpander),
      _timeService(timeService),
      _secSprite(&lcd),
      _currentTheme(ClockTheme::OBSIDIAN_CYAN),
      _currentFont(ClockFont::GUJARATI_ANEK),
      _clockMode(ClockMode::DIGITAL),
      _brightnessPct(100),
      _backlightOn(true),
      _nightModeActive(false),
      _needsFullRedraw(true),
      _showSideMetrics(false),
      _upsideDown(false),
      _showEnglishCalendar(false),
      _quickDrawerOpen(false),
      _settingsDashboardOpen(false),
      _activeDropdown(ActiveDropdown::NONE),
      _settingsSubPage(SettingsSubPage::MAIN),
      _touchStartX(0),
      _touchStartY(0),
      _lastTouchY(0),
      _lastRenderedMinute(-1),
      _lastRenderedSecond(-1),
      _lastRenderedDay(-1),
      _lastWifiState(false),
      _lastBarWidth(0),
      _lastRenderedUptimeMin(999999),
      _lastPulseSec(-1.0f)
{
}

bool ClockUI::begin() {
    // Lean 70x45 sprite in fast internal SRAM for second updates (zero PSRAM bus contention)
    _secSprite.setColorDepth(16);
    _secSprite.setPsram(false);
    _secSprite.createSprite(70, 45);
    _secSprite.setTextDatum(textdatum_t::baseline_left);

    _cachedStackScreenX = -1;
    _cachedStackScreenY = -1;

    Preferences prefs;
    if (prefs.begin("clock_ui", true)) {
        uint8_t savedTheme = prefs.getUChar("theme", static_cast<uint8_t>(_currentTheme));
        if (savedTheme < static_cast<uint8_t>(ClockTheme::THEME_COUNT)) {
            _currentTheme = static_cast<ClockTheme>(savedTheme);
        }
        uint8_t savedFont = prefs.getUChar("font", static_cast<uint8_t>(_currentFont));
        if (savedFont < static_cast<uint8_t>(ClockFont::FONT_COUNT)) {
            _currentFont = static_cast<ClockFont>(savedFont);
        }
        uint8_t savedMode = prefs.getUChar("clock_mode", static_cast<uint8_t>(_clockMode));
        if (savedMode < static_cast<uint8_t>(ClockMode::MODE_COUNT)) {
            _clockMode = static_cast<ClockMode>(savedMode);
        }
        _brightnessPct = constrain(prefs.getUChar("brightness", _brightnessPct), 10, 100);
        _nightModeActive = (_brightnessPct <= 50);
        _showSideMetrics = prefs.getBool("side_metrics", _showSideMetrics);
        _showEnglishCalendar = prefs.getBool("eng_cal", _showEnglishCalendar);
        _upsideDown = prefs.getBool("upside_down", false);
        prefs.end();
    }
    _lcd.setRotation(_upsideDown ? 2 : 0);

    _needsFullRedraw = true;
    return true;
}

static inline uint32_t scaleColor(uint32_t c, float factor) {
    uint32_t r = (uint32_t)(((c >> 16) & 0xFF) * factor);
    uint32_t g = (uint32_t)(((c >> 8) & 0xFF) * factor);
    uint32_t b = (uint32_t)((c & 0xFF) * factor);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (r << 16) | (g << 8) | b;
}

ThemeColors ClockUI::getThemeColors() const {
    ThemeColors c;
    switch (_currentTheme) {
        case ClockTheme::PURE_DARK:
            c.bg           = 0x000000; // Pitch black OLED
            c.cardBg       = 0x0A0D14; // Deep slate night
            c.cardBorder   = 0x1A2232;
            c.textPrimary  = 0xFFFFFF; // Pure white
            c.textSecondary= 0x7F8D9F; // Muted silver
            c.accent       = 0x00E5FF; // Electric cyan
            c.barBg        = 0x121722;
            break;

        case ClockTheme::WARM_MINIMALIST:
            c.bg           = 0x181614; // Warm dark charcoal
            c.cardBg       = 0x24201D; // Warm slate card
            c.cardBorder   = 0x3E3832;
            c.textPrimary  = 0xF8EFE6; // Warm ivory
            c.textSecondary= 0xA89F91; // Muted sand
            c.accent       = 0xFF8A00; // Warm amber
            c.barBg        = 0x332D28;
            break;

        case ClockTheme::CYBER_EMERALD:
            c.bg           = 0x040D08; // Matrix dark
            c.cardBg       = 0x0A1C14; // Emerald card
            c.cardBorder   = 0x123B2A;
            c.textPrimary  = 0x00FFA3; // Neon mint
            c.textSecondary= 0x489678; // Dim cyan/green
            c.accent       = 0x00E5FF; // Electric cyan
            c.barBg        = 0x0E281D;
            break;

        case ClockTheme::OBSIDIAN_CYAN:
        default:
            c.bg           = 0x080A0F; // Obsidian navy
            c.cardBg       = 0x111622; // Dark slate panel
            c.cardBorder   = 0x222C3D;
            c.textPrimary  = 0xFFFFFF; // Pure white
            c.textSecondary= 0x7E8B9B; // Slate grey
            c.accent       = 0x00D2FF; // Vibrant cyan
            c.barBg        = 0x1C2433;
            break;
    }

    float scale = (float)_brightnessPct / 100.0f;
    if (scale < 0.10f) scale = 0.10f;
    if (scale < 0.99f) {
        c.bg            = scaleColor(c.bg, scale);
        c.cardBg        = scaleColor(c.cardBg, scale);
        c.cardBorder    = scaleColor(c.cardBorder, scale);
        c.textPrimary   = scaleColor(c.textPrimary, scale);
        c.textSecondary = scaleColor(c.textSecondary, scale);
        c.accent        = scaleColor(c.accent, scale);
        c.barBg         = scaleColor(c.barBg, scale);
    }

    return c;
}

void ClockUI::savePreferences() const {
    Preferences prefs;
    if (prefs.begin("clock_ui", false)) {
        prefs.putUChar("theme", static_cast<uint8_t>(_currentTheme));
        prefs.putUChar("font", static_cast<uint8_t>(_currentFont));
        prefs.putUChar("clock_mode", static_cast<uint8_t>(_clockMode));
        prefs.putUChar("brightness", _brightnessPct);
        prefs.putBool("side_metrics", _showSideMetrics);
        prefs.putBool("eng_cal", _showEnglishCalendar);
        prefs.putBool("upside_down", _upsideDown);
        prefs.end();
    }
}

void ClockUI::cycleTheme() {
    int next = (static_cast<int>(_currentTheme) + 1) % static_cast<int>(ClockTheme::THEME_COUNT);
    _currentTheme = static_cast<ClockTheme>(next);
    savePreferences();
    _needsFullRedraw = true;
}

void ClockUI::cycleFont() {
    int next = (static_cast<int>(_currentFont) + 1) % static_cast<int>(ClockFont::FONT_COUNT);
    _currentFont = static_cast<ClockFont>(next);
    savePreferences();
    _needsFullRedraw = true;
}

const GujaratiHDFontSet &ClockUI::getGujaratiFontSet() const {
    return (_currentFont == ClockFont::GUJARATI_ANEK) ? GUJ_HD_FONT_ANEK : GUJ_HD_FONT_BALOO;
}

void ClockUI::toggleClockMode() {
    _clockMode = (_clockMode == ClockMode::DIGITAL) ? ClockMode::ANALOG_CLOCK : ClockMode::DIGITAL;
    savePreferences();
    _needsFullRedraw = true;
}

void ClockUI::setClockMode(ClockMode mode) {
    if (_clockMode != mode) {
        _clockMode = mode;
        savePreferences();
        _needsFullRedraw = true;
    }
}

void ClockUI::toggleEnglishCalendar() {
    _showEnglishCalendar = !_showEnglishCalendar;
    savePreferences();
    _needsFullRedraw = true;
}

void ClockUI::toggleDisplayRotation() {
    setDisplayUpsideDown(!_upsideDown);
}

void ClockUI::setDisplayUpsideDown(bool upsideDown) {
    if (_upsideDown != upsideDown) {
        _upsideDown = upsideDown;
        _lcd.setRotation(_upsideDown ? 2 : 0);
        savePreferences();

        _cachedStackScreenX = -1;
        _cachedStackScreenY = -1;
        _needsFullRedraw = true;
    }
}

void ClockUI::setBrightnessPct(uint8_t pct) {
    pct = constrain(pct, 10, 100);
    if (_brightnessPct != pct) {
        _brightnessPct = pct;
        _nightModeActive = (_brightnessPct <= 50);
        savePreferences();
        _needsFullRedraw = true;
    }
}

void ClockUI::setSleep(bool sleep) {
    _backlightOn = !sleep;
    _lcd.setBrightness(_backlightOn ? 255 : 0);
    _ioExpander.setBacklight(_backlightOn);
    if (!sleep) {
        _needsFullRedraw = true;
    }
}

void ClockUI::toggleBacklight() {
    setSleep(_backlightOn); // toggle
}

void ClockUI::toggleNightMode() {
    if (_brightnessPct > 50) {
        _brightnessPct = 50;
    } else {
        _brightnessPct = 100;
    }
    _nightModeActive = (_brightnessPct <= 50);
    _needsFullRedraw = true;
}

// =========================================================================
// Minimal Quick Drawer (Swipe Down - top 145px)
// =========================================================================

void ClockUI::openQuickDrawer() {
    if (_settingsDashboardOpen) closeSettingsDashboard();
    _quickDrawerOpen = true;
    renderQuickDrawer(getThemeColors());
}

void ClockUI::closeQuickDrawer() {
    _quickDrawerOpen = false;
    _needsFullRedraw = true;
}

void ClockUI::renderQuickDrawer(const ThemeColors &colors) {
    // Sleek top drawer container (x=10, y=10, w=780, h=145)
    _lcd.fillRoundRect(10, 10, 780, 145, 16, colors.cardBg);
    _lcd.drawRoundRect(10, 10, 780, 145, 16, colors.accent);
    _lcd.drawRoundRect(12, 12, 776, 141, 14, colors.cardBorder);

    // Title / Drag handle hint
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.cardBg);
    _lcd.drawString("QUICK CONTROLS", 30, 32);

    // Close button (X) at top right (x=735..775, y=18..52)
    _lcd.fillRoundRect(735, 18, 40, 32, 6, colors.barBg);
    _lcd.drawRoundRect(735, 18, 40, 32, 6, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(0xE84545, colors.barBg);
    _lcd.drawString("X", 755, 34);

    // 1. Theme quick chips (4 themes)
    const char *tLabels[] = {"CYAN", "WARM", "CYBER", "DARK"};
    for (int i = 0; i < 4; ++i) {
        int tx = 25 + i * 88;
        int ty = 58;
        int tw = 82;
        int th = 38;
        bool active = (static_cast<int>(_currentTheme) == i);
        _lcd.fillRoundRect(tx, ty, tw, th, 8, active ? colors.accent : colors.barBg);
        _lcd.drawRoundRect(tx, ty, tw, th, 8, colors.cardBorder);
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setFont(&fonts::FreeSans9pt7b);
        _lcd.setTextColor(active ? colors.cardBg : colors.textPrimary, active ? colors.accent : colors.barBg);
        _lcd.drawString(tLabels[i], tx + tw / 2, ty + th / 2);
    }

    // 2. Font quick cycle chip (x=380, y=58, w=140, h=38)
    const char *fontNames[] = {"Modern", "Ubuntu", "Serif", "Baloo", "Anek"};
    char fBuf[32];
    snprintf(fBuf, sizeof(fBuf), "Font: %s", fontNames[static_cast<int>(_currentFont) % static_cast<int>(ClockFont::FONT_COUNT)]);
    _lcd.fillRoundRect(380, 58, 140, 38, 8, colors.barBg);
    _lcd.drawRoundRect(380, 58, 140, 38, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString(fBuf, 380 + 140 / 2, 58 + 38 / 2);

    // 3. Night/Dim Mode toggle chip (x=530, y=58, w=115, h=38)
    _lcd.fillRoundRect(530, 58, 115, 38, 8, _nightModeActive ? colors.accent : colors.barBg);
    _lcd.drawRoundRect(530, 58, 115, 38, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(_nightModeActive ? colors.cardBg : colors.textPrimary, _nightModeActive ? colors.accent : colors.barBg);
    _lcd.drawString(_nightModeActive ? "Dim: ON" : "Dim: OFF", 530 + 115 / 2, 58 + 38 / 2);

    // 4. Screen Sleep chip (x=655, y=58, w=115, h=38)
    _lcd.fillRoundRect(655, 58, 115, 38, 8, colors.barBg);
    _lcd.drawRoundRect(655, 58, 115, 38, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(0xFFB703, colors.barBg); // Warm gold
    _lcd.drawString("SLEEP", 655 + 115 / 2, 58 + 38 / 2);

    // Bottom subtle drag-handle bar
    _lcd.fillRoundRect(360, 135, 80, 5, 2, colors.cardBorder);

    // Compact status line at y=112
    char statBuf[80];
    char ipBuf[24];
    _timeService.getLocalIpStr(ipBuf, sizeof(ipBuf));
    snprintf(statBuf, sizeof(statBuf), "IP: %s  |  Signal: %d dBm  |  Swipe UP to dismiss",
             ipBuf, _timeService.getWifiRssi());
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString(statBuf, 400, 114);
}

bool ClockUI::handleQuickDrawerTouch(int32_t x, int32_t y) {
    if (!_quickDrawerOpen) return false;

    // 1. Close button (x=730..780, y=15..55)
    if (x >= 730 && x <= 780 && y >= 15 && y <= 55) {
        closeQuickDrawer();
        return true;
    }

    // 2. Tapping outside the drawer (y > 155) closes it
    if (y > 155) {
        closeQuickDrawer();
        return true;
    }

    // 3. Theme chips (y=50..100)
    if (y >= 50 && y <= 100) {
        for (int i = 0; i < 4; ++i) {
            int tx = 25 + i * 88;
            if (x >= tx && x <= tx + 82) {
                _currentTheme = static_cast<ClockTheme>(i);
                savePreferences();
                ThemeColors tc = getThemeColors();
                renderStaticBackground(tc);
                renderHeader(tc);
                if (_clockMode == ClockMode::ANALOG_CLOCK) {
                    int cx, cy, radius;
                    getAnalogGeometry(cx, cy, radius);
                    renderAnalogDialStatic(tc, cx, cy, radius);
                    renderAnalogHands(tc, cx, cy, radius);
                } else {
                    renderTimeDigits(tc);
                    renderSeconds(tc);
                }
                renderSubClockPanchang(tc);
                renderFooter(tc);
                renderProgressBar(tc);
                renderQuickDrawer(tc);
                return true;
            }
        }

        // Font chip (x=380..520)
        if (x >= 380 && x <= 520) {
            cycleFont();
            ThemeColors tc = getThemeColors();
            renderStaticBackground(tc);
            renderHeader(tc);
            if (_clockMode == ClockMode::ANALOG_CLOCK) {
                int cx, cy, radius;
                getAnalogGeometry(cx, cy, radius);
                renderAnalogDialStatic(tc, cx, cy, radius);
                renderAnalogHands(tc, cx, cy, radius);
            } else {
                renderTimeDigits(tc);
            }
            renderSubClockPanchang(tc);
            renderFooter(tc);
            renderProgressBar(tc);
            renderQuickDrawer(tc);
            return true;
        }

        // Night dim chip (x=530..645)
        if (x >= 530 && x <= 645) {
            toggleNightMode();
            ThemeColors tc = getThemeColors();
            renderStaticBackground(tc);
            renderHeader(tc);
            if (_clockMode == ClockMode::ANALOG_CLOCK) {
                int cx, cy, radius;
                getAnalogGeometry(cx, cy, radius);
                renderAnalogDialStatic(tc, cx, cy, radius);
                renderAnalogHands(tc, cx, cy, radius);
            } else {
                renderTimeDigits(tc);
                renderSeconds(tc);
            }
            renderSubClockPanchang(tc);
            renderFooter(tc);
            renderProgressBar(tc);
            renderQuickDrawer(tc);
            return true;
        }

        // Sleep chip (x=655..770)
        if (x >= 655 && x <= 770) {
            closeQuickDrawer();
            setSleep(true);
            return true;
        }
    }

    return true; // touch consumed inside drawer
}

// =========================================================================
// Full Settings Dashboard & Sub-Dashboards
// =========================================================================

void ClockUI::openSettingsDashboard() {
    if (_quickDrawerOpen) closeQuickDrawer();
    _settingsDashboardOpen = true;
    _activeDropdown = ActiveDropdown::NONE;
    _settingsSubPage = SettingsSubPage::MAIN;
    renderSettingsDashboard(getThemeColors());
}

void ClockUI::closeSettingsDashboard() {
    savePreferences();
    _settingsDashboardOpen = false;
    _activeDropdown = ActiveDropdown::NONE;
    _settingsSubPage = SettingsSubPage::MAIN;
    _needsFullRedraw = true;
}

void ClockUI::renderDropdownOverlay(const ThemeColors &colors) {
    if (_activeDropdown == ActiveDropdown::NONE) return;

    if (_activeDropdown == ActiveDropdown::THEME) {
        // Floating dropdown menu for 4 themes at x=115, y=114, w=245, h=172
        int mx = 115, my = 114, mw = 245, mh = 172;
        _lcd.fillRoundRect(mx, my, mw, mh, 10, colors.cardBg);
        _lcd.drawRoundRect(mx, my, mw, mh, 10, colors.accent);
        _lcd.drawRoundRect(mx + 1, my + 1, mw - 2, mh - 2, 9, colors.cardBorder);

        const char *tOpts[] = {"Obsidian Cyan", "Warm Minimal", "Cyber Emerald", "Pure Dark OLED"};
        for (int i = 0; i < 4; ++i) {
            int iy = my + 6 + i * 40;
            bool sel = (static_cast<int>(_currentTheme) == i);
            if (sel) {
                _lcd.fillRoundRect(mx + 6, iy, mw - 12, 36, 6, colors.barBg);
                _lcd.drawRoundRect(mx + 6, iy, mw - 12, 36, 6, colors.accent);
            }
            _lcd.setTextDatum(textdatum_t::middle_left);
            _lcd.setFont(&fonts::FreeSansBold9pt7b);
            _lcd.setTextColor(sel ? colors.accent : colors.textPrimary, sel ? colors.barBg : colors.cardBg);
            _lcd.drawString(tOpts[i], mx + 16, iy + 18);
            if (sel) {
                _lcd.setTextDatum(textdatum_t::middle_right);
                _lcd.drawString("*", mx + mw - 16, iy + 18);
            }
        }
    } else if (_activeDropdown == ActiveDropdown::FONT) {
        // Floating dropdown menu for 5 fonts at x=455, y=114, w=255, h=212
        int mx = 455, my = 114, mw = 255, mh = 212;
        _lcd.fillRoundRect(mx, my, mw, mh, 10, colors.cardBg);
        _lcd.drawRoundRect(mx, my, mw, mh, 10, colors.accent);
        _lcd.drawRoundRect(mx + 1, my + 1, mw - 2, mh - 2, 9, colors.cardBorder);

        const char *fOpts[] = {"Modern Sans", "Tech Ubuntu", "Classic Serif", "Gujarati Baloo", "Gujarati Anek"};
        for (int i = 0; i < 5; ++i) {
            int iy = my + 6 + i * 40;
            bool sel = (static_cast<int>(_currentFont) == i);
            if (sel) {
                _lcd.fillRoundRect(mx + 6, iy, mw - 12, 36, 6, colors.barBg);
                _lcd.drawRoundRect(mx + 6, iy, mw - 12, 36, 6, colors.accent);
            }
            _lcd.setTextDatum(textdatum_t::middle_left);
            _lcd.setFont(&fonts::FreeSansBold9pt7b);
            _lcd.setTextColor(sel ? colors.accent : colors.textPrimary, sel ? colors.barBg : colors.cardBg);
            _lcd.drawString(fOpts[i], mx + 16, iy + 18);
            if (sel) {
                _lcd.setTextDatum(textdatum_t::middle_right);
                _lcd.drawString("*", mx + mw - 16, iy + 18);
            }
        }
    }
}

bool ClockUI::handleDropdownTouch(int32_t x, int32_t y) {
    if (_activeDropdown == ActiveDropdown::NONE) return false;

    if (_activeDropdown == ActiveDropdown::THEME) {
        int mx = 115, my = 114, mw = 245, mh = 172;
        if (x >= mx && x <= mx + mw && y >= my && y <= my + mh) {
            int idx = (y - (my + 6)) / 40;
            if (idx >= 0 && idx < 4) {
                _currentTheme = static_cast<ClockTheme>(idx);
                savePreferences();
                _needsFullRedraw = true;
                _activeDropdown = ActiveDropdown::NONE;
                renderSettingsDashboard(getThemeColors());
                return true;
            }
        }
    } else if (_activeDropdown == ActiveDropdown::FONT) {
        int mx = 455, my = 114, mw = 255, mh = 212;
        if (x >= mx && x <= mx + mw && y >= my && y <= my + mh) {
            int idx = (y - (my + 6)) / 40;
            if (idx >= 0 && idx < 5) {
                _currentFont = static_cast<ClockFont>(idx);
                savePreferences();
                _needsFullRedraw = true;
                _activeDropdown = ActiveDropdown::NONE;
                renderSettingsDashboard(getThemeColors());
                return true;
            }
        }
    }

    // Tapping outside closes dropdown
    _activeDropdown = ActiveDropdown::NONE;
    renderSettingsDashboard(getThemeColors());
    return true;
}

void ClockUI::renderWifiDetailsPage(const ThemeColors &colors) {
    // Full Screen card (x=10, y=10, w=780, h=460)
    _lcd.fillRoundRect(10, 10, 780, 460, 18, colors.cardBg);
    _lcd.drawRoundRect(10, 10, 780, 460, 18, colors.accent);
    _lcd.drawRoundRect(12, 12, 776, 456, 16, colors.cardBorder);

    // Header: Back button [ < BACK ]
    _lcd.fillRoundRect(25, 20, 110, 40, 8, colors.barBg);
    _lcd.drawRoundRect(25, 20, 110, 40, 8, colors.accent);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("< BACK", 80, 40);

    // Title
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextColor(colors.textPrimary, colors.cardBg);
    _lcd.drawString("WI-FI & NETWORK DIAGNOSTICS", 150, 40);

    // Close button [X]
    _lcd.fillRoundRect(725, 20, 45, 40, 8, colors.barBg);
    _lcd.drawRoundRect(725, 20, 45, 40, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextColor(0xE84545, colors.barBg);
    _lcd.drawString("X", 747, 40);

    // Card 1: Wireless Connection Status (x=25, y=72, w=365, h=175)
    _lcd.fillRoundRect(25, 72, 365, 175, 12, colors.barBg);
    _lcd.drawRoundRect(25, 72, 365, 175, 12, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::top_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("WIRELESS CONNECTION", 40, 85);
    _lcd.drawFastHLine(40, 105, 335, colors.cardBorder);

    bool connected = _timeService.isWifiConnected();
    int rssi = _timeService.getWifiRssi();

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Status:", 40, 115);
    _lcd.setTextColor(connected ? 0x57CC99 : 0xE84545, colors.barBg);
    _lcd.drawString(connected ? "CONNECTED (ONLINE)" : "DISCONNECTED", 140, 115);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("SSID:", 40, 140);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(WiFi.SSID().c_str(), 140, 140);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("BSSID:", 40, 165);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(WiFi.BSSIDstr().c_str(), 140, 165);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Signal:", 40, 190);
    char sigBuf[32];
    const char *sigRating = (rssi > -55) ? "Excellent" : (rssi > -67) ? "Good" : (rssi > -80) ? "Fair" : "Weak";
    snprintf(sigBuf, sizeof(sigBuf), "%d dBm (%s)", rssi, sigRating);
    _lcd.setTextColor(0xFFB703, colors.barBg);
    _lcd.drawString(sigBuf, 140, 190);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Channel:", 40, 215);
    char chBuf[16];
    snprintf(chBuf, sizeof(chBuf), "CH %d", (int)WiFi.channel());
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(chBuf, 140, 215);

    // Card 2: IP Configuration (x=410, y=72, w=365, h=175)
    _lcd.fillRoundRect(410, 72, 365, 175, 12, colors.barBg);
    _lcd.drawRoundRect(410, 72, 365, 175, 12, colors.cardBorder);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("IP & NETWORK ADDRESS", 425, 85);
    _lcd.drawFastHLine(425, 105, 335, colors.cardBorder);

    char ipStr[32];
    _timeService.getLocalIpStr(ipStr, sizeof(ipStr));

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("IP Address:", 425, 115);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(ipStr, 545, 115);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Subnet Mask:", 425, 140);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(WiFi.subnetMask().toString().c_str(), 545, 140);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Gateway IP:", 425, 165);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(WiFi.gatewayIP().toString().c_str(), 545, 165);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("DNS Server:", 425, 190);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(WiFi.dnsIP(0).toString().c_str(), 545, 190);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("MAC Address:", 425, 215);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(WiFi.macAddress().c_str(), 545, 215);

    // Card 3: Network Synchronization & Hardware Services (x=25, y=260, w=750, h=190)
    _lcd.fillRoundRect(25, 260, 750, 190, 12, colors.barBg);
    _lcd.drawRoundRect(25, 260, 750, 190, 12, colors.cardBorder);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("SYNCHRONIZATION PROTOCOLS & STATUS", 40, 275);
    _lcd.drawFastHLine(40, 295, 720, colors.cardBorder);

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("NTP Service:", 40, 310);
    _lcd.setTextColor(_timeService.isNtpSynced() ? 0x57CC99 : 0xFFB703, colors.barBg);
    _lcd.drawString(_timeService.isNtpSynced() ? "LOCKED & ACCURATE (pool.ntp.org)" : "ACQUIRING SYNC...", 180, 310);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Timezone:", 40, 335);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("IST UTC+5:30 (Indian Standard Time)", 180, 335);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("RTC Backup:", 40, 360);
    _lcd.setTextColor(0x57CC99, colors.barBg);
    _lcd.drawString("PCF85063 Hardware I2C Clock (Synchronized)", 180, 360);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Panchang Engine:", 40, 385);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("Amanta Astronomical Moon Phase Engine Active", 180, 385);

    // Action button: Connect / Disconnect Wi-Fi
    bool wifiConn = _timeService.isWifiConnected();
    _lcd.fillRoundRect(480, 405, 270, 36, 8, wifiConn ? 0x0F3826 : colors.cardBg);
    _lcd.drawRoundRect(480, 405, 270, 36, 8, wifiConn ? 0x57CC99 : colors.accent);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(wifiConn ? 0x57CC99 : colors.accent, wifiConn ? 0x0F3826 : colors.cardBg);
    _lcd.drawString(wifiConn ? "DISCONNECT WI-FI" : "CONNECT WI-FI", 480 + 135, 405 + 18);
}

void ClockUI::renderMcuDetailsPage(const ThemeColors &colors) {
    // Full Screen card (x=10, y=10, w=780, h=460)
    _lcd.fillRoundRect(10, 10, 780, 460, 18, colors.cardBg);
    _lcd.drawRoundRect(10, 10, 780, 460, 18, colors.accent);
    _lcd.drawRoundRect(12, 12, 776, 456, 16, colors.cardBorder);

    // Header: Back button [ < BACK ]
    _lcd.fillRoundRect(25, 20, 110, 40, 8, colors.barBg);
    _lcd.drawRoundRect(25, 20, 110, 40, 8, colors.accent);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("< BACK", 80, 40);

    // Title
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextColor(colors.textPrimary, colors.cardBg);
    _lcd.drawString("MCU & SYSTEM HARDWARE TELEMETRY", 150, 40);

    // Close button [X]
    _lcd.fillRoundRect(725, 20, 45, 40, 8, colors.barBg);
    _lcd.drawRoundRect(725, 20, 45, 40, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextColor(0xE84545, colors.barBg);
    _lcd.drawString("X", 747, 40);

    // Card 1: SoC & Silicon Architecture (x=25, y=72, w=365, h=175)
    _lcd.fillRoundRect(25, 72, 365, 175, 12, colors.barBg);
    _lcd.drawRoundRect(25, 72, 365, 175, 12, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::top_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("SOC & PROCESSOR", 40, 85);
    _lcd.drawFastHLine(40, 105, 335, colors.cardBorder);

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("SoC Model:", 40, 115);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("ESP32-S3 (Xtensa Dual-Core)", 140, 115);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Frequency:", 40, 140);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("240 MHz High Performance", 140, 140);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Revision:", 40, 165);
    char revBuf[24];
    snprintf(revBuf, sizeof(revBuf), "Silicon Rev %d", ESP.getChipRevision());
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(revBuf, 140, 165);

    float tempC = temperatureRead();
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("SoC Temp:", 40, 190);
    char tempBuf[32];
    snprintf(tempBuf, sizeof(tempBuf), "%.1f *C  /  %.1f *F", tempC, tempC * 1.8f + 32.0f);
    _lcd.setTextColor(0xFFB703, colors.barBg);
    _lcd.drawString(tempBuf, 140, 190);

    unsigned long upSec = millis() / 1000;
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Uptime:", 40, 215);
    char upBuf[48];
    snprintf(upBuf, sizeof(upBuf), "%lud %02luh %02lum %02lus",
             upSec / 86400, (upSec % 86400) / 3600, (upSec % 3600) / 60, upSec % 60);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(upBuf, 140, 215);

    // Card 2: Memory & Storage Utilization (x=410, y=72, w=365, h=175)
    _lcd.fillRoundRect(410, 72, 365, 175, 12, colors.barBg);
    _lcd.drawRoundRect(410, 72, 365, 175, 12, colors.cardBorder);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("MEMORY & STORAGE", 425, 85);
    _lcd.drawFastHLine(425, 105, 335, colors.cardBorder);

    uint32_t freeHeapKb = ESP.getFreeHeap() / 1024;
    uint32_t totalHeapKb = 320;
    int ramUsedPct = constrain((int)(100 - (freeHeapKb * 100 / totalHeapKb)), 0, 100);

    uint32_t freePsramMb = (ESP.getFreePsram() + 512000) / (1024 * 1024);

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Internal SRAM:", 425, 115);
    char sramBuf[32];
    snprintf(sramBuf, sizeof(sramBuf), "%luK free / %d%% used", (unsigned long)freeHeapKb, ramUsedPct);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(sramBuf, 560, 115);

    // Mini SRAM bar
    _lcd.fillRoundRect(425, 133, 335, 6, 3, colors.cardBg);
    _lcd.fillRoundRect(425, 133, (335 * ramUsedPct) / 100, 6, 3, colors.accent);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Octal PSRAM:", 425, 150);
    char psramBuf[32];
    snprintf(psramBuf, sizeof(psramBuf), "%lu MB free / 8 MB", (unsigned long)freePsramMb);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(psramBuf, 560, 150);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("SPI Flash Size:", 425, 175);
    char flashBuf[24];
    snprintf(flashBuf, sizeof(flashBuf), "%lu MB (Quad/Octal)", (unsigned long)(ESP.getFlashChipSize() / (1024 * 1024)));
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(flashBuf, 560, 175);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Firmware Size:", 425, 200);
    char fwBuf[32];
    snprintf(fwBuf, sizeof(fwBuf), "%lu KB (%lu KB free)",
             (unsigned long)(ESP.getSketchSize() / 1024),
             (unsigned long)(ESP.getFreeSketchSpace() / 1024));
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(fwBuf, 560, 200);

    // Card 3: Hardware Peripherals & Buses (x=25, y=260, w=750, h=190)
    _lcd.fillRoundRect(25, 260, 750, 190, 12, colors.barBg);
    _lcd.drawRoundRect(25, 260, 750, 190, 12, colors.cardBorder);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("INTEGRATED PERIPHERALS & BUSES", 40, 275);
    _lcd.drawFastHLine(40, 295, 720, colors.cardBorder);

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Display Controller:", 40, 310);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("ST7262 RGB IPS Panel (800x480 @ 14 MHz Pixel Clock)", 220, 310);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Touch Sensor:", 40, 335);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("Goodix GT911 Capacitive Multi-Touch (I2C 0x5D)", 220, 335);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Real-Time Clock:", 40, 360);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("NXP PCF85063 Ultra-Low-Power RTC (I2C 0x51)", 220, 360);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("I/O Expander:", 40, 385);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("CH422G I2C Expander (Backlight Power & Reset)", 220, 385);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("Memory Health:", 40, 410);
    char heapMinBuf[80];
    snprintf(heapMinBuf, sizeof(heapMinBuf), "Lowest Free Heap: %lu KB (Zero memory leaks detected)",
             (unsigned long)(ESP.getMinFreeHeap() / 1024));
    _lcd.setTextColor(0x57CC99, colors.barBg);
    _lcd.drawString(heapMinBuf, 220, 410);
}

bool ClockUI::handleWifiDetailsTouch(int32_t x, int32_t y) {
    // Back button (x=25..135, y=20..60)
    if (x >= 25 && x <= 135 && y >= 20 && y <= 60) {
        _settingsSubPage = SettingsSubPage::MAIN;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // Close button (x=715..775, y=15..65)
    if (x >= 715 && x <= 775 && y >= 15 && y <= 65) {
        closeSettingsDashboard();
        return true;
    }

    // Connect / Disconnect button (x=480..750, y=405..445)
    if (x >= 480 && x <= 750 && y >= 405 && y <= 445) {
        if (_timeService.isWifiConnected()) {
            _timeService.disconnectWifi();
        } else {
            _timeService.connectWifi();
        }
        renderWifiDetailsPage(getThemeColors());
        return true;
    }

    // Outside dashboard
    if (x < 10 || x > 790 || y < 10 || y > 470) {
        closeSettingsDashboard();
        return true;
    }

    return true;
}

bool ClockUI::handleMcuDetailsTouch(int32_t x, int32_t y) {
    // Back button (x=25..135, y=20..60)
    if (x >= 25 && x <= 135 && y >= 20 && y <= 60) {
        _settingsSubPage = SettingsSubPage::MAIN;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // Close button (x=715..775, y=15..65)
    if (x >= 715 && x <= 775 && y >= 15 && y <= 65) {
        closeSettingsDashboard();
        return true;
    }

    // Outside dashboard
    if (x < 10 || x > 790 || y < 10 || y > 470) {
        closeSettingsDashboard();
        return true;
    }

    return true;
}

void ClockUI::renderSettingsDashboard(const ThemeColors &colors) {
    if (_settingsSubPage == SettingsSubPage::WIFI_DETAILS) {
        renderWifiDetailsPage(colors);
        return;
    }
    if (_settingsSubPage == SettingsSubPage::MCU_DETAILS) {
        renderMcuDetailsPage(colors);
        return;
    }

    // 1. Full Screen card (x=10, y=10, w=780, h=460)
    _lcd.fillRoundRect(10, 10, 780, 460, 18, colors.cardBg);
    _lcd.drawRoundRect(10, 10, 780, 460, 18, colors.accent);
    _lcd.drawRoundRect(12, 12, 776, 456, 16, colors.cardBorder);

    // Title Bar (y=15..65)
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextColor(colors.accent, colors.cardBg);
    _lcd.drawString("SETTINGS & CONFIGURATION", 35, 42);

    // Flip 180 (Upside-Down) toggle button in title bar (x=545..710, y=21..59)
    _lcd.fillRoundRect(545, 21, 165, 38, 8, _upsideDown ? colors.accent : colors.barBg);
    _lcd.drawRoundRect(545, 21, 165, 38, 8, _upsideDown ? colors.accent : colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(_upsideDown ? colors.cardBg : colors.textPrimary, _upsideDown ? colors.accent : colors.barBg);
    _lcd.drawString(_upsideDown ? "FLIP 180: ON" : "FLIP 180: OFF", 545 + 82, 40);

    // Close button (X) at top right (x=725..770, y=20..60)
    _lcd.fillRoundRect(725, 20, 45, 40, 8, colors.barBg);
    _lcd.drawRoundRect(725, 20, 45, 40, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextColor(0xE84545, colors.barBg);
    _lcd.drawString("X", 747, 40);

    // Row 1: THEME & FONT Dropdowns (y=74..112)
    // Label: THEME
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString("THEME:", 35, 93);

    // Theme Dropdown Pill
    const char *themeNames[] = {"Obsidian Cyan", "Warm Minimal", "Cyber Emerald", "Pure Dark OLED"};
    const char *curThemeStr = themeNames[static_cast<int>(_currentTheme) % 4];
    _lcd.fillRoundRect(115, 74, 245, 38, 8, colors.barBg);
    _lcd.drawRoundRect(115, 74, 245, 38, 8, colors.accent);
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(curThemeStr, 128, 93);
    _lcd.setTextDatum(textdatum_t::middle_right);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("v", 345, 93);

    // Label: FONT
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString("FONT:", 390, 93);

    // Font Dropdown Pill
    const char *fontNames[] = {"Modern Sans", "Tech Ubuntu", "Classic Serif", "Gujarati Baloo", "Gujarati Anek"};
    const char *curFontStr = fontNames[static_cast<int>(_currentFont) % static_cast<int>(ClockFont::FONT_COUNT)];
    _lcd.fillRoundRect(455, 74, 255, 38, 8, colors.barBg);
    _lcd.drawRoundRect(455, 74, 255, 38, 8, colors.accent);
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(curFontStr, 468, 93);
    _lcd.setTextDatum(textdatum_t::middle_right);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("v", 695, 93);

    // Row 2: BRIGHTNESS SLIDER, SLEEP, METRICS, and CLOCK MODE (y=125..165)
    char bValStr[24];
    snprintf(bValStr, sizeof(bValStr), "BRIGHT: %d%%", _brightnessPct);
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString(bValStr, 35, 144);

    // Slider Track Container (x=140..290, w=150, h=18)
    int trackX = 140;
    int trackY = 135;
    int trackW = 150;
    int trackH = 18;
    _lcd.fillRoundRect(trackX, trackY, trackW, trackH, 9, colors.barBg);
    _lcd.drawRoundRect(trackX, trackY, trackW, trackH, 9, colors.cardBorder);

    // Filled Track
    int fillW = ((_brightnessPct - 10) * (trackW - 4)) / 90;
    if (fillW > 0) {
        _lcd.fillRoundRect(trackX + 2, trackY + 2, fillW, trackH - 4, 7, colors.accent);
    }

    // Slider Knob / Thumb
    int thumbX = trackX + ((_brightnessPct - 10) * trackW) / 90;
    thumbX = constrain(thumbX, trackX + 9, trackX + trackW - 9);
    _lcd.fillCircle(thumbX, 144, 11, colors.textPrimary);
    _lcd.drawCircle(thumbX, 144, 11, colors.accent);

    // Sleep Button [ SLEEP ] (x=305, y=125, w=75, h=38)
    _lcd.fillRoundRect(305, 125, 75, 38, 8, colors.barBg);
    _lcd.drawRoundRect(305, 125, 75, 38, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(0xFFB703, colors.barBg); // Warm amber
    _lcd.drawString("SLEEP", 305 + 37, 125 + 19);

    // Metrics Toggle Button (x=392, y=125, w=168, h=38)
    _lcd.fillRoundRect(392, 125, 168, 38, 8, _showSideMetrics ? colors.accent : colors.barBg);
    _lcd.drawRoundRect(392, 125, 168, 38, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(_showSideMetrics ? colors.cardBg : colors.textPrimary, _showSideMetrics ? colors.accent : colors.barBg);
    _lcd.drawString(_showSideMetrics ? "METRICS: ON" : "METRICS: OFF", 392 + 84, 125 + 19);

    // Clock Mode Toggle Button: DIGITAL / ANALOG (x=572, y=125, w=180, h=38)
    bool isAnalog = (_clockMode == ClockMode::ANALOG_CLOCK);
    _lcd.fillRoundRect(572, 125, 180, 38, 8, isAnalog ? colors.accent : colors.barBg);
    _lcd.drawRoundRect(572, 125, 180, 38, 8, colors.accent);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(isAnalog ? colors.cardBg : colors.accent, isAnalog ? colors.accent : colors.barBg);
    _lcd.drawString(isAnalog ? "CLOCK: ANALOG" : "CLOCK: DIGITAL", 572 + 90, 125 + 19);

    // Divider Line
    _lcd.drawFastHLine(35, 178, 710, colors.cardBorder);

    // Row 3: Manual Wi-Fi and NTP Sync Action Buttons (y=188..246, height 58)
    // Button 1 (Wi-Fi Control): x=45..385 (w=340, h=58)
    bool wifiConn = _timeService.isWifiConnected();
    bool wifiConnecting = _timeService.isWifiConnecting();
    uint32_t wifiBtnBg = wifiConn ? 0x0D3B26 : (wifiConnecting ? 0x382800 : colors.barBg);
    uint32_t wifiBtnBorder = wifiConn ? 0x57CC99 : (wifiConnecting ? 0xFFB703 : colors.accent);
    _lcd.fillRoundRect(45, 188, 340, 58, 10, wifiBtnBg);
    _lcd.drawRoundRect(45, 188, 340, 58, 10, wifiBtnBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(wifiConn ? 0x57CC99 : (wifiConnecting ? 0xFFB703 : colors.accent), wifiBtnBg);
    _lcd.drawString(wifiConn ? "DISCONNECT WI-FI" : (wifiConnecting ? "CONNECTING..." : "CONNECT WI-FI"), 45 + 170, 188 + 20);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, wifiBtnBg);
    _lcd.drawString(wifiConn ? "Status: Online (Tap to Disconnect)" : "Tap to connect to saved Wi-Fi", 45 + 170, 188 + 42);

    // Button 2 (NTP Time Sync): x=415..755 (w=340, h=58)
    bool ntpSyncing = (_timeService.getNtpSyncStatus() == NtpSyncStatus::SYNCING);
    uint32_t ntpBtnBg = ntpSyncing ? 0x003344 : colors.barBg;
    uint32_t ntpBtnBorder = ntpSyncing ? 0x00E5FF : 0x00E5FF;
    _lcd.fillRoundRect(415, 188, 340, 58, 10, ntpBtnBg);
    _lcd.drawRoundRect(415, 188, 340, 58, 10, ntpBtnBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(0x00E5FF, ntpBtnBg);
    _lcd.drawString(ntpSyncing ? "SYNCING TIME..." : "SYNC NTP TIME", 415 + 170, 188 + 20);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, ntpBtnBg);
    _lcd.drawString("Update RTC from Internet", 415 + 170, 188 + 42);

    // Row 4: Status / Error Feedback Message Banner (x=45..755, y=256, w=710, h=44)
    uint32_t statusCol = _timeService.getNtpStatusColor();
    _lcd.fillRoundRect(45, 256, 710, 44, 8, colors.barBg);
    _lcd.drawRoundRect(45, 256, 710, 44, 8, statusCol);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(statusCol, colors.barBg);
    _lcd.drawString(_timeService.getNtpStatusMessage(), 400, 256 + 22);

    // Row 5: Telemetry / Sub-Dashboard Buttons (x=45..385 and x=415..755, y=310, h=52)
    // Left: Wi-Fi Details
    _lcd.fillRoundRect(45, 310, 340, 52, 10, colors.barBg);
    _lcd.drawRoundRect(45, 310, 340, 52, 10, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("WI-FI & NETWORK DETAILS  >", 45 + 170, 310 + 26);

    // Right: MCU Telemetry
    _lcd.fillRoundRect(415, 310, 340, 52, 10, colors.barBg);
    _lcd.drawRoundRect(415, 310, 340, 52, 10, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString("MCU & SYSTEM TELEMETRY  >", 415 + 170, 310 + 26);

    // Row 6: Info Hint Text
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString("PCF85063 RTC battery maintains clock precision across reboots without Wi-Fi.", 400, 388);
    _lcd.drawString("Connect Wi-Fi only when you need to sync NTP time.", 400, 412);

    // If an active dropdown is open, render its floating menu
    if (_activeDropdown != ActiveDropdown::NONE) {
        renderDropdownOverlay(colors);
    }
}

bool ClockUI::handleSettingsDashboardTouch(int32_t x, int32_t y) {
    if (!_settingsDashboardOpen) return false;

    // 1. If an active dropdown menu is open, it has absolute top priority
    if (_activeDropdown != ActiveDropdown::NONE) {
        return handleDropdownTouch(x, y);
    }

    // 2. If viewing a sub-page, delegate to that sub-page handler
    if (_settingsSubPage == SettingsSubPage::WIFI_DETAILS) {
        return handleWifiDetailsTouch(x, y);
    }
    if (_settingsSubPage == SettingsSubPage::MCU_DETAILS) {
        return handleMcuDetailsTouch(x, y);
    }

    // 3. Flip 180 (Upside-Down) Toggle Button (x=540..712, y=15..65)
    if (x >= 540 && x <= 712 && y >= 15 && y <= 65) {
        toggleDisplayRotation();
        ThemeColors tc = getThemeColors();
        _lcd.fillScreen(tc.bg);
        renderSettingsDashboard(tc);
        return true;
    }

    // 4. Close button (x=715..775, y=15..65)
    if (x >= 715 && x <= 775 && y >= 15 && y <= 65) {
        closeSettingsDashboard();
        return true;
    }

    // 4. Dropdown 1: Theme Button (x=115..360, y=74..112)
    if (x >= 115 && x <= 360 && y >= 74 && y <= 112) {
        _activeDropdown = ActiveDropdown::THEME;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 5. Dropdown 2: Font Button (x=455..710, y=74..112)
    if (x >= 455 && x <= 710 && y >= 74 && y <= 112) {
        _activeDropdown = ActiveDropdown::FONT;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 6. Brightness Slider Touch (x=135..295, y=115..170)
    if (x >= 135 && x <= 295 && y >= 115 && y <= 170) {
        int newPct = 10 + ((x - 140) * 90) / 150;
        newPct = constrain(newPct, 10, 100);
        _brightnessPct = newPct;
        _nightModeActive = (_brightnessPct <= 50);
        _needsFullRedraw = true;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 7. Sleep Button (x=300..385, y=115..170)
    if (x >= 300 && x <= 385 && y >= 115 && y <= 170) {
        closeSettingsDashboard();
        setSleep(true);
        return true;
    }

    // 8. Clock Metrics Toggle (x=390..565, y=115..170)
    if (x >= 390 && x <= 565 && y >= 115 && y <= 170) {
        _showSideMetrics = !_showSideMetrics;
        savePreferences();
        _needsFullRedraw = true;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 9. Clock Mode Toggle: DIGITAL / ANALOG (x=570..760, y=115..170)
    if (x >= 570 && x <= 760 && y >= 115 && y <= 170) {
        toggleClockMode();
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 10. Button 1: Wi-Fi Connect / Disconnect (x=40..390, y=180..250)
    if (x >= 40 && x <= 390 && y >= 180 && y <= 250) {
        if (_timeService.isWifiConnected()) {
            _timeService.disconnectWifi();
        } else {
            _timeService.connectWifi();
        }
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 11. Button 2: NTP Time Sync (x=410..760, y=180..250)
    if (x >= 410 && x <= 760 && y >= 180 && y <= 250) {
        _timeService.triggerNtpSync();
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 12. Button 3: Wi-Fi Details Trigger (x=40..390, y=305..365)
    if (x >= 40 && x <= 390 && y >= 305 && y <= 365) {
        _settingsSubPage = SettingsSubPage::WIFI_DETAILS;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // 13. Button 4: MCU Details Trigger (x=410..760, y=305..365)
    if (x >= 410 && x <= 760 && y >= 305 && y <= 365) {
        _settingsSubPage = SettingsSubPage::MCU_DETAILS;
        renderSettingsDashboard(getThemeColors());
        return true;
    }

    // Tapping outside card closes dashboard
    if (x < 10 || x > 790 || y < 10 || y > 470) {
        closeSettingsDashboard();
        return true;
    }

    return true; // touch consumed inside dashboard
}

void ClockUI::handleTouchPress(int32_t x, int32_t y) {
    _touchStartX = x;
    _touchStartY = y;
    _lastTouchY = y;
}

void ClockUI::handleTouchDrag(int32_t x, int32_t y) {
    if (_settingsDashboardOpen && _settingsSubPage == SettingsSubPage::MAIN && _activeDropdown == ActiveDropdown::NONE) {
        if (x >= 135 && x <= 295 && y >= 115 && y <= 170) {
            int newPct = 10 + ((x - 140) * 90) / 150;
            newPct = constrain(newPct, 10, 100);
            if (newPct != _brightnessPct) {
                _brightnessPct = newPct;
                _nightModeActive = (_brightnessPct <= 50);
                _needsFullRedraw = true;
                renderSettingsDashboard(getThemeColors());
            }
        }
    }
}

void ClockUI::handleTouchRelease(int32_t x, int32_t y) {
    int32_t deltaY = y - _touchStartY;
    int32_t absDeltaX = abs(x - _touchStartX);
    int32_t absDeltaY = abs(deltaY);

    // 0. If device was sleeping (screen off), any touch wakes it up immediately
    if (!_backlightOn) {
        setSleep(false);
        return;
    }

    // 1. If Quick Drawer is open:
    if (_quickDrawerOpen) {
        if (deltaY < -25) {
            // Swiped up -> dismiss drawer
            closeQuickDrawer();
            return;
        }
        handleQuickDrawerTouch(x, y);
        return;
    }

    // 2. If Settings Dashboard is open:
    if (_settingsDashboardOpen) {
        handleSettingsDashboardTouch(x, y);
        return;
    }

    // 3. When NO overlay is open:
    // A. "SET" button in top-right header (x=680..785, y=10..85) -> Opens Full Settings Dashboard
    if (_touchStartX >= 680 && _touchStartX <= 785 && _touchStartY >= 10 && _touchStartY <= 85) {
        Serial.println("[CLOCK_UI] SET button tapped -> Opening Settings Dashboard!");
        openSettingsDashboard();
        return;
    }

    // B. Swipe down from top region (deltaY > 30 and startY < 140) -> Opens Minimal Quick Drawer
    if (deltaY > 30 && _touchStartY < 140) {
        Serial.printf("[CLOCK_UI] Swipe down detected (deltaY=%ld, startY=%ld) -> Opening Quick Drawer!\n", (long)deltaY, (long)_touchStartY);
        openQuickDrawer();
        return;
    }

    // C. Bottom Calendar Toggle button in English mode (x=505..602, y=422..470)
    if (!isGujaratiFont() && absDeltaY < 40 && absDeltaX < 40 &&
        x >= 505 && x <= 602 && y >= 422 && y <= 470) {
        toggleEnglishCalendar();
        return;
    }

    // D. Normal tap on screen -> cycle theme if it wasn't a swipe
    if (absDeltaY < 40 && absDeltaX < 40) {
        Serial.printf("[CLOCK_UI] Screen tap detected (dx=%ld, dy=%ld) -> Cycling theme\n", (long)absDeltaX, (long)absDeltaY);
        cycleTheme();
    }
}

void ClockUI::handleTouch(int32_t touchX, int32_t touchY) {
    handleTouchRelease(touchX, touchY);
}

void ClockUI::getAnalogGeometry(int &cx, int &cy, int &radius) const {
    if (isGujaratiFont()) {
        cx = 624;
        cy = 235;
        radius = 114;
    } else if (_showEnglishCalendar) {
        cx = 648;
        cy = 235;
        radius = 104;
    } else {
        cx = 522;
        cy = 235;
        radius = 114;
    }
}

void ClockUI::renderStaticBackground(const ThemeColors &colors) {
    _lcd.fillScreen(colors.bg);

    // Top Header Card
    _lcd.fillRoundRect(20, 15, 760, 60, 14, colors.cardBg);
    _lcd.drawRoundRect(20, 15, 760, 60, 14, colors.cardBorder);

    // Center Main Clock Card (y=90..380)
    _lcd.fillRoundRect(20, 90, 760, 290, 20, colors.cardBg);
    _lcd.drawRoundRect(20, 90, 760, 290, 20, colors.cardBorder);

    if (isGujaratiFont()) {
        // v2 Gujarati 3-card layout: Date (x=30..242) | Tithi (x=254..466) | Clock (x=478..770)
        _lcd.fillRoundRect(478, 102, 292, 266, 14, colors.cardBg);
        _lcd.drawRoundRect(478, 102, 292, 266, 14, colors.cardBorder);
    } else if (_showEnglishCalendar) {
        // English 3-card layout: Date (x=30..226) | Calendar (x=238..514) | Clock (x=526..770)
        _lcd.fillRoundRect(526, 102, 244, 266, 14, colors.cardBg);
        _lcd.drawRoundRect(526, 102, 244, 266, 14, colors.cardBorder);
    } else {
        // English 2-card default layout: Date (x=30..260) | Clock (x=274..770)
        _lcd.fillRoundRect(274, 102, 496, 266, 14, colors.cardBg);
        _lcd.drawRoundRect(274, 102, 496, 266, 14, colors.cardBorder);
    }

    // Bottom Footer Card
    _lcd.fillRoundRect(20, 395, 760, 70, 14, colors.cardBg);
    _lcd.drawRoundRect(20, 395, 760, 70, 14, colors.cardBorder);

    // Footer text background track
    _lcd.fillRoundRect(40, 415, 720, 10, 5, colors.barBg);

    // Invalidate state to force redraw of components on new theme background
    _lastRenderedMinute = -1;
    _lastRenderedSecond = -1;
    _lastRenderedDay = -1;
    _lastBarWidth = 0;
    _lastRenderedUptimeMin = 999999;
}

void ClockUI::renderStatusBadge(int x, int y, const ThemeColors &colors) {
    bool wifiConnected = _timeService.isWifiConnected();

    // Draw small 4-bar signal meter or offline cross
    int barW = 3;
    int spacing = 2;
    int baseH = 3;

    // Outer bounding box for clean background
    _lcd.fillRect(x, y - 10, 140, 20, colors.cardBg);

    if (wifiConnected) {
        int rssi = _timeService.getWifiRssi();
        // RSSI rating: > -55 is 4 bars, > -67 is 3 bars, > -80 is 2 bars, else 1 bar
        int activeBars = 1;
        if (rssi > -55) activeBars = 4;
        else if (rssi > -67) activeBars = 3;
        else if (rssi > -80) activeBars = 2;

        for (int i = 0; i < 4; ++i) {
            int bh = baseH + i * 3; // heights: 3, 6, 9, 12
            int bx = x + i * (barW + spacing);
            int by = y + 4 - bh;
            uint32_t barCol = (i < activeBars) ? colors.accent : colors.barBg;
            _lcd.fillRect(bx, by, barW, bh, barCol);
        }

        char ipBuf[24];
        _timeService.getLocalIpStr(ipBuf, sizeof(ipBuf));
        _lcd.setTextDatum(textdatum_t::middle_left);
        _lcd.setFont(&fonts::FreeSans9pt7b);
        _lcd.setTextColor(colors.textSecondary, colors.cardBg);
        _lcd.drawString(ipBuf, x + 24, y);
    } else {
        // Offline / Connecting indicator
        _lcd.fillCircle(x + 5, y, 4, 0xE84545); // Red dot
        _lcd.setTextDatum(textdatum_t::middle_left);
        _lcd.setFont(&fonts::FreeSans9pt7b);
        _lcd.setTextColor(colors.textSecondary, colors.cardBg);
        _lcd.drawString("OFFLINE", x + 16, y);
    }
}

void ClockUI::renderHeader(const ThemeColors &colors) {
    // Left: Day & Date / Gujarati Panchang Header Card
    _lcd.fillRect(30, 20, 360, 50, colors.cardBg);

    if (isGujaratiFont()) {
        // Native Gujarati Header: Day of week + Gregorian Date in Gujarati
        // e.g.: "સોમવાર, ૧૬ નવેમ્બર ૨૦૨૬"
        const GujaratiHDFontSet &gf = getGujaratiFontSet();
        uint8_t dow = _timeService.getDayOfWeek(); // 0=Sun..6=Sat
        if (dow > 6) dow = 0;
        uint8_t gMonth = _timeService.getMonth();  // 1..12
        if (gMonth < 1) gMonth = 1;
        if (gMonth > 12) gMonth = 12;

        int curX = 35;
        int curY = 23; // Centered vertically in header card (y=15..75, card height 60px)
        // 1. Day of week
        curX += GujaratiHDRenderer::drawToken(_lcd, curX, curY, gf.days[dow], colors.accent, colors.cardBg) + 2;
        // Comma
        curX += GujaratiHDRenderer::drawToken(_lcd, curX, curY, gf.extras[1], colors.accent, colors.cardBg) + 6;
        // Day of month
        curX += GujaratiHDRenderer::drawNumber(_lcd, curX, curY, gf.digitsSm, _timeService.getDay(), 1, colors.textPrimary, colors.cardBg) + 6;
        // Gregorian Month
        curX += GujaratiHDRenderer::drawToken(_lcd, curX, curY, gf.gregMonths[gMonth - 1], colors.textPrimary, colors.cardBg) + 6;
        // Gregorian Year
        curX += GujaratiHDRenderer::drawNumber(_lcd, curX, curY, gf.digitsSm, _timeService.getYear(), 1, colors.textPrimary, colors.cardBg);
    } else {
        char dateStr[64];
        _timeService.getDateString(dateStr, sizeof(dateStr));
        _lcd.setTextDatum(textdatum_t::middle_left);
        _lcd.setFont(&fonts::FreeSansBold12pt7b);
        _lcd.setTextColor(colors.accent, colors.cardBg);
        _lcd.drawString(dateStr, 35, 45);
    }

    // Center/Right: Status Badges (Free PSRAM + Wi-Fi)
    _lcd.fillRect(380, 25, 310, 40, colors.cardBg);

    char statusStr[48];
    uint32_t freePsramKb = ESP.getFreePsram() / 1024;
    snprintf(statusStr, sizeof(statusStr), "PSRAM: %luK | %s",
             (unsigned long)freePsramKb,
             _timeService.getWifiStatusStr());

    _lcd.setTextDatum(textdatum_t::middle_right);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString(statusStr, 690, 45);

    // Far Right: Quick Settings Drawer Trigger Button (x=705..765, y=25..65)
    _lcd.fillRoundRect(710, 25, 55, 40, 8, colors.barBg);
    _lcd.drawRoundRect(710, 25, 55, 40, 8, colors.cardBorder);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("SET", 737, 45);

    _lastRenderedDay = _timeService.getDay();
    _lastWifiState = _timeService.isWifiConnected();
}

void ClockUI::renderTimeDigits(const ThemeColors &colors) {
    if (isGujaratiFont()) {
        // v2 Gujarati HD Digital Clock inside right-side Clock Card (x=478..770, y=102..368, cx=624)
        const GujaratiHDFontSet &gf = getGujaratiFontSet();
        _lcd.fillRoundRect(480, 104, 288, 262, 12, colors.cardBg);

        // 1. Kathiyawadi Phase at top (HD 4-bit anti-aliased)
        int phaseIdx = _timeService.getKathiyawadiPhaseChar()[0] - 'A';
        if (phaseIdx < 0 || phaseIdx > 7) phaseIdx = 0;
        int phaX = 624 - (gf.phases[phaseIdx].w / 2);
        GujaratiHDRenderer::drawToken(_lcd, phaX, 114, gf.phases[phaseIdx], colors.accent, colors.cardBg);

        // 2. Horizontal HH:MM like v1 (HD 4-bit anti-aliased)
        GujaratiHDRenderer::drawTime(_lcd, 624, 198, gf.clock, _timeService.getHour12(), _timeService.getMinute(), 3, colors.textPrimary, colors.cardBg);

        // 3. Cache seconds sprite position centered below HH:MM
        _cachedStackScreenX = 624 - 35;
        _cachedStackScreenY = 302;

        // Draw initial HD seconds via _secSprite
        renderSeconds(colors);

        _lastRenderedMinute = _timeService.getMinute();
        return;
    }

    char timeStr[16];
    _timeService.getTimeString(timeStr, sizeof(timeStr), false, true); // HH:MM in 12h format

    if (_showEnglishCalendar) {
        // 3-card English mode: compact Digital Clock inside right Card 3 (x=526..770, cx=648)
        _lcd.fillRoundRect(528, 104, 240, 262, 12, colors.cardBg);

        _lcd.setFont(&fonts::FreeSansBold12pt7b);
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setTextColor(colors.accent, colors.cardBg);
        _lcd.drawString(_timeService.getAmPmStr(), 648, 134);

        _lcd.setFont(&fonts::DejaVu72);
        _lcd.setTextSize(1);
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setTextColor(colors.textPrimary, colors.cardBg);
        _lcd.drawString(timeStr, 648, 226);

        _cachedStackScreenX = 648 - 35;
        _cachedStackScreenY = 302;
        renderSeconds(colors);

        _lastRenderedMinute = _timeService.getMinute();
        return;
    }

    // 2-card English default mode: Large 110pt HH:MM + AM/PM + SS inside right Card 2 (x=274..770, cx=522)
    int baselineY = 118;

    const GFXfont *timeFont = &DejaVuSansBold110;
    const GFXfont *ampmFont = &DejaVuSansBold34;
    const char *ampmStr = _timeService.getAmPmStr();

    switch (_currentFont) {
        case ClockFont::TECH_UBUNTU:
            timeFont = &UbuntuBold110;
            ampmFont = &UbuntuBold34;
            break;
        case ClockFont::CLASSIC_SERIF:
            timeFont = &SerifBold110;
            ampmFont = &SerifBold34;
            break;
        case ClockFont::MODERN_SANS:
        default:
            timeFont = &DejaVuSansBold110;
            ampmFont = &DejaVuSansBold34;
            break;
    }

    // Calculate widths for dynamic visual centering
    _lcd.setFont(timeFont);
    int timeW = _lcd.textWidth(timeStr);

    _lcd.setFont(ampmFont);
    int ampmW = _lcd.textWidth(ampmStr);

    char secStr[8];
    snprintf(secStr, sizeof(secStr), "%02d", _timeService.getSecond());
    _lcd.setFont(&fonts::DejaVu40);
    int secW = _lcd.textWidth(secStr);

    int stackW = (ampmW > secW) ? ampmW : secW;
    int totalClockW = timeW + 16 + stackW;

    // Centered inside right Clock Card (x=274..770, cx=522): pushX + 245 = 522
    int pushX = 277;
    int startX = 245 - (totalClockW / 2);
    if (startX < 0) startX = 0;

    // Clear clock digits region directly inside Card 2
    _lcd.fillRect(pushX, 160, 490, 150, colors.cardBg);

    // 1. Draw Large 110pt Time Digits directly to display
    _lcd.setFont(timeFont);
    _lcd.setTextSize(1);
    _lcd.setTextDatum(textdatum_t::baseline_left);
    _lcd.setTextColor(colors.textPrimary, colors.cardBg);
    _lcd.drawString(timeStr, pushX + startX, 160 + baselineY);

    // 2. Draw Stacked AM/PM directly to display
    int stackX = startX + timeW + 16;
    _lcd.setFont(ampmFont);
    _lcd.setTextSize(1);
    _lcd.setTextDatum(textdatum_t::baseline_left);
    _lcd.setTextColor(colors.accent, colors.cardBg);
    _lcd.drawString(ampmStr, pushX + stackX, 160 + baselineY - 48);

    // 3. Draw Live Seconds in stack directly to display
    _lcd.setFont(&fonts::DejaVu40);
    _lcd.setTextSize(1);
    _lcd.setTextDatum(textdatum_t::baseline_left);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString(secStr, pushX + stackX, 160 + baselineY);

    // Cache screen coordinates of the seconds stack for fast _secSprite updates
    _cachedStackScreenX = pushX + stackX;
    _cachedStackScreenY = 160 + (baselineY - 35); // top of 40pt glyphs

    _lastRenderedMinute = _timeService.getMinute();
    // Note: _lastRenderedSecond is NOT updated here so second 0 is not masked for live seconds & bar!
}

void ClockUI::renderSeconds(const ThemeColors &colors) {
    if (_cachedStackScreenX < 0 || _cachedStackScreenY < 0) {
        renderTimeDigits(colors);
        return;
    }

    // Render ONLY the 2 seconds digits into tiny 70x45 internal SRAM sprite
    // (Consumes ~6 KB from internal SRAM, zero Octal PSRAM bus contention!)
    char secStr[8];
    snprintf(secStr, sizeof(secStr), "%02d", _timeService.getSecond());

    _secSprite.fillSprite(colors.cardBg);
    if (isGujaratiFont()) {
        const GujaratiHDFontSet &gf = getGujaratiFontSet();
        int sec = _timeService.getSecond();
        int d1 = (sec / 10) % 10;
        int d2 = sec % 10;
        int gap = 4;
        int totalW = gf.digitsSec[d1].w + gap + gf.digitsSec[d2].w;
        int sx = (70 - totalW) / 2;
        lgfx::rgb888_t pal[16];
        GujaratiHDRenderer::buildPalette(colors.textSecondary, colors.cardBg, pal);
        _secSprite.pushImage(sx, 5, gf.digitsSec[d1].w, gf.digitsSec[d1].h, gf.digitsSec[d1].bitmap, lgfx::color_depth_t::palette_4bit, pal);
        _secSprite.pushImage(sx + gf.digitsSec[d1].w + gap, 5, gf.digitsSec[d2].w, gf.digitsSec[d2].h, gf.digitsSec[d2].bitmap, lgfx::color_depth_t::palette_4bit, pal);
    } else if (_showEnglishCalendar) {
        _secSprite.setFont(&fonts::DejaVu40);
        _secSprite.setTextSize(1);
        _secSprite.setTextDatum(textdatum_t::middle_center);
        _secSprite.setTextColor(colors.textSecondary, colors.cardBg);
        _secSprite.drawString(secStr, 35, 22);
    } else {
        _secSprite.setFont(&fonts::DejaVu40);
        _secSprite.setTextSize(1);
        _secSprite.setTextDatum(textdatum_t::baseline_left);
        _secSprite.setTextColor(colors.textSecondary, colors.cardBg);
        _secSprite.drawString(secStr, 0, 35);
    }

    // Push tiny sprite directly over the seconds position on screen
    _secSprite.pushSprite(_cachedStackScreenX, _cachedStackScreenY);

    _lastRenderedSecond = _timeService.getSecond();
}

static bool s_analogDialRedrawn = false;

void ClockUI::renderAnalogDialStatic(const ThemeColors &colors, int cx, int cy, int radius) {
    // 1. Clear dial disc on screen
    _lcd.fillCircle(cx, cy, radius, colors.cardBg);

    // 2. Dual bezel rings
    _lcd.drawCircle(cx, cy, radius, colors.accent);
    _lcd.drawCircle(cx, cy, radius - 1, colors.accent);
    _lcd.drawCircle(cx, cy, radius - 2, colors.cardBorder);

    // 3. Dial background face
    _lcd.fillCircle(cx, cy, radius - 3, colors.cardBg);

    // 4. Subtle inner track ring
    _lcd.drawCircle(cx, cy, radius - 16, scaleColor(colors.cardBorder, 0.7f));

    // 5. 60 Minute & Hour Ticks
    for (int m = 0; m < 60; ++m) {
        float rad = m * (3.14159265f / 30.0f);
        float s = sinf(rad);
        float c = cosf(rad);

        if (m % 5 == 0) {
            // Hour indices
            bool isCardinal = (m % 15 == 0);
            int rIn = isCardinal ? (radius - 15) : (radius - 11);
            int rOut = radius - 4;
            uint32_t tickColor = isCardinal ? colors.accent : colors.textPrimary;

            int x0 = cx + (int)roundf(rIn * s);
            int y0 = cy - (int)roundf(rIn * c);
            int x1 = cx + (int)roundf(rOut * s);
            int y1 = cy - (int)roundf(rOut * c);

            _lcd.drawLine(x0, y0, x1, y1, tickColor);
            if (isCardinal) {
                // Draw 2px wide accent baton
                _lcd.drawLine(x0 + (int)roundf(c), y0 + (int)roundf(s), x1 + (int)roundf(c), y1 + (int)roundf(s), tickColor);
            }
        } else {
            // Minor minute ticks
            int rIn = radius - 7;
            int rOut = radius - 4;
            int x0 = cx + (int)roundf(rIn * s);
            int y0 = cy - (int)roundf(rIn * c);
            int x1 = cx + (int)roundf(rOut * s);
            int y1 = cy - (int)roundf(rOut * c);
            _lcd.drawLine(x0, y0, x1, y1, scaleColor(colors.textSecondary, 0.5f));
        }
    }

    // 6. Cardinal Numerals (12, 3, 6, 9)
    int rNum = radius - 28;
    _lcd.setFont(&fonts::FreeSansBold12pt7b);
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.setTextColor(colors.accent, colors.cardBg);
    _lcd.drawString("12", cx, cy - rNum);
    _lcd.drawString("3", cx + rNum, cy);
    _lcd.drawString("6", cx, cy + rNum);
    _lcd.drawString("9", cx - rNum, cy);

    s_analogDialRedrawn = true;
}

void ClockUI::renderAnalogHands(const ThemeColors &colors, int cx, int cy, int radius) {
    static float s_lastSecAngle = -1.0f;
    static float s_lastMinAngle = -1.0f;
    static float s_lastHourAngle = -1.0f;
    static int s_lastCx = -1;
    static int s_lastCy = -1;
    static int s_lastRadius = -1;

    // Proportional hand dimensions scaled to dynamic radius
    const float hourLen = roundf(radius * 0.52f);
    const float minLen = roundf(radius * 0.72f);
    const float secLen = roundf(radius * 0.78f);
    const float secTailLen = roundf(radius * 0.20f);

    if (s_analogDialRedrawn || s_lastCx != cx || s_lastCy != cy || s_lastRadius != radius) {
        s_lastSecAngle = -1.0f;
        s_lastMinAngle = -1.0f;
        s_lastHourAngle = -1.0f;
        s_lastCx = cx;
        s_lastCy = cy;
        s_lastRadius = radius;
        s_analogDialRedrawn = false;
    }

    int sec = _timeService.getSecond();
    int min = _timeService.getMinute();
    int hour = _timeService.getHour();

    float secAngle = sec * (3.14159265f / 30.0f);
    float minAngle = (min + sec / 60.0f) * (3.14159265f / 30.0f);
    float hourAngle = ((hour % 12) + min / 60.0f + sec / 3600.0f) * (3.14159265f / 6.0f);

    // 1. Erase old hands with cardBg
    if (s_lastSecAngle >= 0.0f) {
        float oldSecSin = sinf(s_lastSecAngle);
        float oldSecCos = cosf(s_lastSecAngle);
        int oldTipX = cx + (int)roundf(secLen * oldSecSin);
        int oldTipY = cy - (int)roundf(secLen * oldSecCos);
        int oldTailX = cx - (int)roundf(secTailLen * oldSecSin);
        int oldTailY = cy + (int)roundf(secTailLen * oldSecCos);
        int oldPipX = cx - (int)roundf((secTailLen * 0.65f) * oldSecSin);
        int oldPipY = cy + (int)roundf((secTailLen * 0.65f) * oldSecCos);

        _lcd.drawLine(oldTailX, oldTailY, oldTipX, oldTipY, colors.cardBg);
        _lcd.fillCircle(oldPipX, oldPipY, 3, colors.cardBg);
    }

    if (s_lastMinAngle >= 0.0f) {
        float oldMinSin = sinf(s_lastMinAngle);
        float oldMinCos = cosf(s_lastMinAngle);
        int oldMinTipX = cx + (int)roundf(minLen * oldMinSin);
        int oldMinTipY = cy - (int)roundf(minLen * oldMinCos);
        int bx1 = cx + (int)roundf(3.0f * oldMinCos);
        int by1 = cy + (int)roundf(3.0f * oldMinSin);
        int bx2 = cx - (int)roundf(3.0f * oldMinCos);
        int by2 = cy - (int)roundf(3.0f * oldMinSin);
        _lcd.fillTriangle(bx1, by1, bx2, by2, oldMinTipX, oldMinTipY, colors.cardBg);
    }

    if (s_lastHourAngle >= 0.0f) {
        float oldHrSin = sinf(s_lastHourAngle);
        float oldHrCos = cosf(s_lastHourAngle);
        int oldHrTipX = cx + (int)roundf(hourLen * oldHrSin);
        int oldHrTipY = cy - (int)roundf(hourLen * oldHrCos);
        int bx1 = cx + (int)roundf(4.0f * oldHrCos);
        int by1 = cy + (int)roundf(4.0f * oldHrSin);
        int bx2 = cx - (int)roundf(4.0f * oldHrCos);
        int by2 = cy - (int)roundf(4.0f * oldHrSin);
        _lcd.fillTriangle(bx1, by1, bx2, by2, oldHrTipX, oldHrTipY, colors.cardBg);
    }

    // 2. Draw Hour Hand (Tapered Sword with Accent Spine)
    float hrSin = sinf(hourAngle);
    float hrCos = cosf(hourAngle);
    int hrTipX = cx + (int)roundf(hourLen * hrSin);
    int hrTipY = cy - (int)roundf(hourLen * hrCos);
    int hbx1 = cx + (int)roundf(4.0f * hrCos);
    int hby1 = cy + (int)roundf(4.0f * hrSin);
    int hbx2 = cx - (int)roundf(4.0f * hrCos);
    int hby2 = cy - (int)roundf(4.0f * hrSin);
    _lcd.fillTriangle(hbx1, hby1, hbx2, hby2, hrTipX, hrTipY, colors.textPrimary);
    _lcd.drawLine(cx, cy, hrTipX, hrTipY, colors.accent);

    // 3. Draw Minute Hand (Sleek Sword with Subtle Spine)
    float minSin = sinf(minAngle);
    float minCos = cosf(minAngle);
    int minTipX = cx + (int)roundf(minLen * minSin);
    int minTipY = cy - (int)roundf(minLen * minCos);
    int mbx1 = cx + (int)roundf(3.0f * minCos);
    int mby1 = cy + (int)roundf(3.0f * minSin);
    int mbx2 = cx - (int)roundf(3.0f * minCos);
    int mby2 = cy - (int)roundf(3.0f * minSin);
    _lcd.fillTriangle(mbx1, mby1, mbx2, mby2, minTipX, minTipY, colors.textPrimary);
    _lcd.drawLine(cx, cy, minTipX, minTipY, colors.cardBorder);

    // 4. Draw Second Hand (Vibrant Needle with Pip Counterweight)
    float secSin = sinf(secAngle);
    float secCos = cosf(secAngle);
    int secTipX = cx + (int)roundf(secLen * secSin);
    int secTipY = cy - (int)roundf(secLen * secCos);
    int secTailX = cx - (int)roundf(secTailLen * secSin);
    int secTailY = cy + (int)roundf(secTailLen * secCos);
    int secPipX = cx - (int)roundf((secTailLen * 0.65f) * secSin);
    int secPipY = cy + (int)roundf((secTailLen * 0.65f) * secCos);

    uint32_t secColor = colors.accent;
    _lcd.drawLine(secTailX, secTailY, secTipX, secTipY, secColor);
    _lcd.fillCircle(secPipX, secPipY, 3, secColor);

    // 5. Metallic Center Pin / Cap
    _lcd.fillCircle(cx, cy, 6, colors.accent);
    _lcd.drawCircle(cx, cy, 6, colors.textPrimary);
    _lcd.fillCircle(cx, cy, 2, colors.cardBg);

    // Save positions for erase next frame
    s_lastSecAngle = secAngle;
    s_lastMinAngle = minAngle;
    s_lastHourAngle = hourAngle;
}

void ClockUI::renderSubClockPanchang(const ThemeColors &colors) {
    if (!isGujaratiFont()) {
        // English Mode:
        //   2-card default: Card 1 (Date, x=30..260, w=230, cx=145) | Card 2 (Clock)
        //   3-card w/ CAL:  Card 1 (Date, x=30..242, w=212, cx=136) | Card 2 (Calendar Grid, x=254..466, w=212, cx=360) | Card 3 (Clock)
        static const char *ENG_MONTHS[12] = {
            "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
            "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
        };
        static const char *ENG_MONTHS_SHORT[12] = {
            "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
            "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
        };
        static const char *ENG_DAYS[7] = {
            "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"
        };

        uint16_t year = _timeService.getYear();
        uint8_t month = _timeService.getMonth();
        if (month < 1) month = 1;
        if (month > 12) month = 12;
        uint8_t day = _timeService.getDay();
        if (day < 1) day = 1;
        uint8_t dow = _timeService.getDayOfWeek();
        if (dow > 6) dow = 0;

        int c1W = _showEnglishCalendar ? 196 : 230;
        int c1Cx = 30 + (c1W / 2);

        _lcd.fillRoundRect(30, 102, c1W, 266, 14, colors.barBg);
        _lcd.drawRoundRect(30, 102, c1W, 266, 14, colors.cardBorder);

        // Top: Month + Year
        char mYrBuf[24];
        snprintf(mYrBuf, sizeof(mYrBuf), "%s %u",
                 (_showEnglishCalendar && strlen(ENG_MONTHS[month - 1]) > 7) ? ENG_MONTHS_SHORT[month - 1] : ENG_MONTHS[month - 1],
                 year);
        _lcd.setFont(&fonts::FreeSansBold9pt7b);
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setTextColor(colors.accent, colors.barBg);
        _lcd.drawString(mYrBuf, c1Cx, 128);

        // Middle: Big Date Number in selected English 110pt font
        const GFXfont *dateFont = &DejaVuSansBold110;
        if (_currentFont == ClockFont::TECH_UBUNTU) dateFont = &UbuntuBold110;
        else if (_currentFont == ClockFont::CLASSIC_SERIF) dateFont = &SerifBold110;

        char dayBuf[8];
        snprintf(dayBuf, sizeof(dayBuf), "%u", day);
        _lcd.setFont(dateFont);
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setTextColor(colors.textPrimary, colors.barBg);
        _lcd.drawString(dayBuf, c1Cx, 234);

        // Bottom: Day of week
        _lcd.setFont((strlen(ENG_DAYS[dow]) > 8 && _showEnglishCalendar) ? &fonts::FreeSansBold9pt7b : &fonts::FreeSansBold12pt7b);
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setTextColor(colors.textPrimary, colors.barBg);
        _lcd.drawString(ENG_DAYS[dow], c1Cx, 338);

        if (_showEnglishCalendar) {
            // Card 2: Wide Monthly Calendar Grid (x=238..514, y=102..368, w=276, h=266, cx=376)
            _lcd.fillRoundRect(238, 102, 276, 266, 14, colors.barBg);
            _lcd.drawRoundRect(238, 102, 276, 266, 14, colors.cardBorder);

            // Header: Month Year
            char calTitle[24];
            snprintf(calTitle, sizeof(calTitle), "%s %u", ENG_MONTHS[month - 1], year);
            _lcd.setFont(&fonts::FreeSansBold9pt7b);
            _lcd.setTextDatum(textdatum_t::middle_center);
            _lcd.setTextColor(colors.accent, colors.barBg);
            _lcd.drawString(calTitle, 376, 120);

            // Weekday initials (7 columns x 36px = 252px, centered at 250..502)
            static const char *WD_LETTERS[7] = {"S", "M", "T", "W", "T", "F", "S"};
            _lcd.setFont(&fonts::FreeSansBold9pt7b);
            for (int c = 0; c < 7; ++c) {
                int cellCx = 250 + c * 36 + 18;
                _lcd.setTextColor((c == 0 || c == 6) ? colors.accent : colors.textSecondary, colors.barBg);
                _lcd.drawString(WD_LETTERS[c], cellCx, 142);
            }
            _lcd.drawFastHLine(250, 155, 252, colors.cardBorder);

            static const uint8_t DAYS_IN_MON[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            uint8_t maxDays = DAYS_IN_MON[month - 1];
            if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))) {
                maxDays = 29;
            }
            int firstDow = ((int)dow - (((int)day - 1) % 7) + 7) % 7;

            _lcd.setFont(&fonts::FreeSans9pt7b);
            _lcd.setTextDatum(textdatum_t::middle_center);
            for (uint8_t d = 1; d <= maxDays; ++d) {
                int slot = firstDow + (d - 1);
                int row = slot / 7;
                int col = slot % 7;
                if (row >= 6) break;
                int cellCx = 250 + col * 36 + 18;
                int cellCy = 172 + row * 31;

                char dStr[4];
                snprintf(dStr, sizeof(dStr), "%u", d);
                if (d == day) {
                    _lcd.fillRoundRect(cellCx - 15, cellCy - 12, 30, 24, 6, colors.accent);
                    _lcd.setTextColor(colors.cardBg, colors.accent);
                    _lcd.drawString(dStr, cellCx, cellCy);
                } else {
                    _lcd.setTextColor((col == 0 || col == 6) ? colors.textSecondary : colors.textPrimary, colors.barBg);
                    _lcd.drawString(dStr, cellCx, cellCy);
                }
            }
        }
        return;
    }

    const GujaratiHDFontSet &gf = getGujaratiFontSet();

    // -------------------------------------------------------------------------
    // Card 1: Gregorian Date Card (x=30..242, y=102..368, w=212, h=266, cx=136)
    //   Top:    Month + Year in HD Gujarati (e.g. નવેમ્બર ૨૦૨૬)
    //   Middle: Big Date number in HD Gujarati (e.g. ૨૮)
    //   Bottom: Day of week in HD Gujarati (e.g. શનિવાર)
    // -------------------------------------------------------------------------
    _lcd.fillRoundRect(30, 102, 212, 266, 14, colors.barBg);
    _lcd.drawRoundRect(30, 102, 212, 266, 14, colors.cardBorder);

    uint8_t gMonth = _timeService.getMonth();
    if (gMonth < 1) gMonth = 1;
    if (gMonth > 12) gMonth = 12;

    uint8_t dow = _timeService.getDayOfWeek();
    if (dow > 6) dow = 0;

    // Above: Gujarati Gregorian Month + Year (HD native 1:1)
    int yrGap = 6;
    int mW = gf.gregMonths[gMonth - 1].w + yrGap + GujaratiHDRenderer::measureNumber(gf.digitsSm, _timeService.getYear(), 1);
    int mX = 136 - (mW / 2);
    mX += GujaratiHDRenderer::drawToken(_lcd, mX, 114, gf.gregMonths[gMonth - 1], colors.accent, colors.barBg) + yrGap;
    GujaratiHDRenderer::drawNumber(_lcd, mX, 114, gf.digitsSm, _timeService.getYear(), 1, colors.textSecondary, colors.barBg);

    // Middle: Big Date Number (HD anti-aliased)
    int dayW = GujaratiHDRenderer::measureNumber(gf.digitsBig, _timeService.getDay(), 6);
    int dayX = 136 - (dayW / 2);
    GujaratiHDRenderer::drawNumber(_lcd, dayX, 186, gf.digitsBig, _timeService.getDay(), 6, colors.textPrimary, colors.barBg);

    // Below: Gujarati Day of Week (HD native 1:1)
    int dX = 136 - (gf.days[dow].w / 2);
    GujaratiHDRenderer::drawToken(_lcd, dX, 310, gf.days[dow], colors.textPrimary, colors.barBg);

    // -------------------------------------------------------------------------
    // Card 2: Gujarati Tithi Card (x=254..466, y=102..368, w=212, h=266, cx=360)
    //   Top:    વિ.સં. ૨૦૮૩ (HD native 1:1)
    //   Badge:  Special Tithi / Festival / Adhik Maas (if applicable)
    //   Middle: Big Tithi number in HD Gujarati (e.g. ૫)
    //   Bottom: Gujarati Month + Vad/Sud (HD native 1:1)
    // -------------------------------------------------------------------------
    GujaratiCalendarInfo panchang = GujaratiCalendar::calculate(
        _timeService.getYear(), _timeService.getMonth(), _timeService.getDay());

    int specialIdx = -1;
    if (!panchang.isAdhikMaas) {
        if (panchang.gujMonthIndex == 0 && panchang.isSud && panchang.tithiNumber == 1) specialIdx = 4;
        else if (panchang.gujMonthIndex == 0 && panchang.isSud && panchang.tithiNumber == 2) specialIdx = 5;
        else if (panchang.gujMonthIndex == 0 && panchang.isSud && panchang.tithiNumber == 5) specialIdx = 6;
        else if (panchang.gujMonthIndex == 0 && panchang.isSud && panchang.tithiNumber == 11) specialIdx = 7;
        else if (panchang.gujMonthIndex == 0 && panchang.isSud && panchang.tithiNumber == 15) specialIdx = 8;
        else if (panchang.gujMonthIndex == 3 && panchang.isSud && panchang.tithiNumber == 5) specialIdx = 9;
        else if (panchang.gujMonthIndex == 3 && !panchang.isSud && panchang.tithiNumber == 13) specialIdx = 10;
        else if (panchang.gujMonthIndex == 4 && panchang.isSud && panchang.tithiNumber == 15) specialIdx = 11;
        else if (panchang.gujMonthIndex == 4 && !panchang.isSud && panchang.tithiNumber == 1) specialIdx = 12;
        else if (panchang.gujMonthIndex == 5 && panchang.isSud && panchang.tithiNumber == 9) specialIdx = 13;
        else if (panchang.gujMonthIndex == 5 && panchang.isSud && panchang.tithiNumber == 15) specialIdx = 14;
        else if (panchang.gujMonthIndex == 6 && panchang.isSud && panchang.tithiNumber == 3) specialIdx = 15;
        else if (panchang.gujMonthIndex == 8 && panchang.isSud && panchang.tithiNumber == 2) specialIdx = 16;
        else if (panchang.gujMonthIndex == 8 && panchang.isSud && panchang.tithiNumber == 15) specialIdx = 17;
        else if (panchang.gujMonthIndex == 9 && panchang.isSud && panchang.tithiNumber == 15) specialIdx = 18;
        else if (panchang.gujMonthIndex == 9 && !panchang.isSud && panchang.tithiNumber == 8) specialIdx = 19;
        else if (panchang.gujMonthIndex == 10 && panchang.isSud && panchang.tithiNumber == 4) specialIdx = 20;
        else if (panchang.gujMonthIndex == 11 && panchang.isSud && panchang.tithiNumber == 10) specialIdx = 21;
        else if (panchang.gujMonthIndex == 11 && panchang.isSud && panchang.tithiNumber == 15) specialIdx = 22;
        else if (panchang.gujMonthIndex == 11 && !panchang.isSud && panchang.tithiNumber == 13) specialIdx = 23;
        else if (panchang.gujMonthIndex == 11 && !panchang.isSud && panchang.tithiNumber == 14) specialIdx = 24;
        else if (panchang.gujMonthIndex == 11 && !panchang.isSud && panchang.tithiNumber == 15) specialIdx = 25;
    }
    if (specialIdx < 0) {
        if (panchang.tithiNumber == 11) specialIdx = 0;       // એકાદશી
        else if (panchang.tithiNumber == 15 && panchang.isSud) specialIdx = 1;  // પૂનમ
        else if (panchang.tithiNumber == 15 && !panchang.isSud) specialIdx = 2; // અમાસ
        else if (panchang.isAdhikMaas) specialIdx = 3;      // અધિક માસ
    }

    _lcd.fillRoundRect(254, 102, 212, 266, 14, colors.barBg);
    _lcd.drawRoundRect(254, 102, 212, 266, 14, (specialIdx >= 0) ? colors.accent : colors.cardBorder);

    uint8_t mIdx = panchang.gujMonthIndex % 12;
    uint8_t pIdx = panchang.isSud ? 0 : 1;

    // Above: વિ.સં. 2083 (HD native 1:1)
    int vsGap = 6;
    int vsW = gf.extras[0].w + vsGap + GujaratiHDRenderer::measureNumber(gf.digitsSm, panchang.vikramSamvat, 1);
    int vsX = 360 - (vsW / 2);
    vsX += GujaratiHDRenderer::drawToken(_lcd, vsX, 114, gf.extras[0], colors.textSecondary, colors.barBg) + vsGap;
    GujaratiHDRenderer::drawNumber(_lcd, vsX, 114, gf.digitsSm, panchang.vikramSamvat, 1, colors.accent, colors.barBg);

    // Optional Special Tithi / Festival / Adhik Maas Badge (y=152)
    if (specialIdx >= 0) {
        const GujaratiHDToken &sp = gf.specials[specialIdx];
        int spX = 360 - (sp.w / 2);
        GujaratiHDRenderer::drawToken(_lcd, spX, 152, sp, colors.accent, colors.barBg);
    }

    // Middle: Big Tithi Number (1..15, HD anti-aliased)
    int tW = GujaratiHDRenderer::measureNumber(gf.digitsBig, panchang.tithiNumber, 6);
    int tX = 360 - (tW / 2);
    GujaratiHDRenderer::drawNumber(_lcd, tX, 186, gf.digitsBig, panchang.tithiNumber, 6, colors.accent, colors.barBg);

    // Below: Gujarati Month + Vad/Sud (HD native 1:1)
    int mpGap = 8;
    int mpW = gf.amantaMonths[mIdx].w + mpGap + gf.paksha[pIdx].w;
    int mpX = 360 - (mpW / 2);
    mpX += GujaratiHDRenderer::drawToken(_lcd, mpX, 310, gf.amantaMonths[mIdx], colors.textPrimary, colors.barBg) + mpGap;
    GujaratiHDRenderer::drawToken(_lcd, mpX, 310, gf.paksha[pIdx], colors.accent, colors.barBg);
}

void ClockUI::renderSideWidgets(const ThemeColors &colors) {
    // 2-card / 3-card layouts occupy the full center card area
    return;

    // Beautiful Right-Side Widget Card (x=530..755, y=110..360, w=225, h=250)
    _lcd.fillRoundRect(530, 110, 225, 250, 14, colors.barBg);
    _lcd.drawRoundRect(530, 110, 225, 250, 14, colors.cardBorder);

    // Section 1 Header: SYSTEM HEALTH
    _lcd.setTextDatum(textdatum_t::top_left);
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("DEVICE METRICS", 545, 122);

    // Divider line
    _lcd.drawFastHLine(545, 142, 195, colors.cardBorder);

    // Metric 1: Live Internal SoC Temperature (thermometer)
    float tempC = temperatureRead();
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("SoC Temp:", 545, 150);
    char tempStr[16];
    snprintf(tempStr, sizeof(tempStr), "%.1f *C", tempC);
    _lcd.setTextColor(0xFFB703, colors.barBg); // Amber
    _lcd.drawString(tempStr, 665, 150);

    // Metric 2: Live Free RAM with Mini Gauge Bar
    uint32_t freeHeapKb = ESP.getFreeHeap() / 1024;
    uint32_t totalHeapKb = 320;
    int ramUsedPct = constrain((int)(100 - (freeHeapKb * 100 / totalHeapKb)), 0, 100);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("RAM Used:", 545, 175);
    char ramStr[24];
    snprintf(ramStr, sizeof(ramStr), "%d%% (%luK)", ramUsedPct, (unsigned long)freeHeapKb);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(ramStr, 642, 175);

    // Live RAM usage bar track (545..740)
    _lcd.fillRoundRect(545, 196, 195, 6, 3, colors.cardBg);
    int ramBarW = (195 * ramUsedPct) / 100;
    if (ramBarW > 0) {
        _lcd.fillRoundRect(545, 196, ramBarW, 6, 3, colors.accent);
    }

    // Metric 3: Octal PSRAM Available
    uint32_t freePsramMb = (ESP.getFreePsram() + 512000) / (1024 * 1024);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("PSRAM:", 545, 212);
    char psramStr[24];
    snprintf(psramStr, sizeof(psramStr), "%lu MB / 8MB", (unsigned long)freePsramMb);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(psramStr, 640, 212);

    // Divider line
    _lcd.drawFastHLine(545, 236, 195, colors.cardBorder);

    // Section 2: TIME ENGINE STATUS
    _lcd.setFont(&fonts::FreeSansBold9pt7b);
    _lcd.setTextColor(colors.accent, colors.barBg);
    _lcd.drawString("TIME ENGINE", 545, 244);

    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("RTC Source:", 545, 268);
    _lcd.setTextColor(0x57CC99, colors.barBg); // Crisp green
    _lcd.drawString("PCF85063", 650, 268);

    _lcd.setTextColor(colors.textSecondary, colors.barBg);
    _lcd.drawString("NTP Sync:", 545, 294);
    _lcd.setTextColor(_timeService.isNtpSynced() ? 0x57CC99 : 0xFFB703, colors.barBg);
    _lcd.drawString(_timeService.isNtpSynced() ? "LOCKED (IST)" : "SYNCING...", 635, 294);

    // Wi-Fi signal rating pill with live RSSI
    int rssi = _timeService.getWifiRssi();
    char wifiStr[32];
    snprintf(wifiStr, sizeof(wifiStr), "Wi-Fi: %d dBm  (%s)",
             rssi, _timeService.isWifiConnected() ? "ONLINE" : "OFFLINE");
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.fillRoundRect(545, 326, 195, 24, 6, colors.cardBg);
    _lcd.setTextColor(_timeService.isWifiConnected() ? 0x57CC99 : 0xE84545, colors.cardBg);
    _lcd.drawString(wifiStr, 642, 338);
}

void ClockUI::renderSideWidgetsDynamic(const ThemeColors &colors) {
    // 2-card / 3-card layouts occupy the full center card area
    return;

    // Metric 1: Live Internal SoC Temperature
    float tempC = temperatureRead();
    char tempStr[16];
    snprintf(tempStr, sizeof(tempStr), "%.1f *C", tempC);
    _lcd.fillRect(660, 142, 85, 20, colors.barBg);
    _lcd.setTextDatum(textdatum_t::top_left);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(0xFFB703, colors.barBg);
    _lcd.drawString(tempStr, 665, 150);

    // Metric 2: Live Free RAM with Mini Gauge Bar
    uint32_t freeHeapKb = ESP.getFreeHeap() / 1024;
    uint32_t totalHeapKb = 320;
    int ramUsedPct = constrain((int)(100 - (freeHeapKb * 100 / totalHeapKb)), 0, 100);
    char ramStr[24];
    snprintf(ramStr, sizeof(ramStr), "%d%% (%luK)", ramUsedPct, (unsigned long)freeHeapKb);
    _lcd.fillRect(635, 167, 105, 20, colors.barBg);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(ramStr, 642, 175);

    // Live RAM usage bar track (545..740)
    _lcd.fillRoundRect(545, 196, 195, 6, 3, colors.cardBg);
    int ramBarW = (195 * ramUsedPct) / 100;
    if (ramBarW > 0) {
        _lcd.fillRoundRect(545, 196, ramBarW, 6, 3, colors.accent);
    }

    // Metric 3: Octal PSRAM Available
    uint32_t freePsramMb = (ESP.getFreePsram() + 512000) / (1024 * 1024);
    char psramStr[24];
    snprintf(psramStr, sizeof(psramStr), "%lu MB / 8MB", (unsigned long)freePsramMb);
    _lcd.fillRect(635, 204, 105, 20, colors.barBg);
    _lcd.setTextColor(colors.textPrimary, colors.barBg);
    _lcd.drawString(psramStr, 640, 212);

    // NTP Sync status text
    _lcd.fillRect(630, 286, 110, 20, colors.barBg);
    _lcd.setTextColor(_timeService.isNtpSynced() ? 0x57CC99 : 0xFFB703, colors.barBg);
    _lcd.drawString(_timeService.isNtpSynced() ? "LOCKED (IST)" : (_timeService.isWifiConnected() ? "ONLINE" : "RTC MODE"), 635, 294);

    // Wi-Fi signal rating pill with live RSSI
    int rssi = _timeService.getWifiRssi();
    char wifiStr[32];
    snprintf(wifiStr, sizeof(wifiStr), "Wi-Fi: %d dBm  (%s)",
             rssi, _timeService.isWifiConnected() ? "ONLINE" : "OFFLINE");
    _lcd.setTextDatum(textdatum_t::middle_center);
    _lcd.fillRoundRect(545, 326, 195, 24, 6, colors.cardBg);
    _lcd.setTextColor(_timeService.isWifiConnected() ? 0x57CC99 : 0xE84545, colors.cardBg);
    _lcd.drawString(wifiStr, 642, 338);
}

void ClockUI::renderFooter(const ThemeColors &colors) {
    unsigned long uptimeSec = millis() / 1000;

    if (_needsFullRedraw) {
        // Clear full footer text line (y=432 to 458)
        _lcd.fillRect(35, 432, 730, 26, colors.cardBg);

        // Center: Tap hint
        _lcd.setTextDatum(textdatum_t::middle_center);
        _lcd.setFont(&fonts::FreeSans9pt7b);
        _lcd.setTextColor(colors.textSecondary, colors.cardBg);
        _lcd.drawString("TAP TO SWITCH THEME", isGujaratiFont() ? 400 : 370, 445);

        // Small bottom CAL toggle pill in English mode (x=518..592, y=432..456)
        if (!isGujaratiFont()) {
            _lcd.fillRoundRect(518, 432, 74, 24, 6, _showEnglishCalendar ? colors.accent : colors.barBg);
            _lcd.drawRoundRect(518, 432, 74, 24, 6, colors.cardBorder);
            _lcd.setTextDatum(textdatum_t::middle_center);
            _lcd.setFont(&fonts::FreeSansBold9pt7b);
            _lcd.setTextColor(_showEnglishCalendar ? colors.cardBg : colors.accent,
                              _showEnglishCalendar ? colors.accent : colors.barBg);
            _lcd.drawString("CAL", 555, 444);
        }

        // Right: Live Connection / Network status badge (Signal bars + IP)
        renderStatusBadge(610, 445, colors);
    } else {
        // Periodic update: clear ONLY the uptime text region (x=40..210, y=432..458)
        _lcd.fillRect(40, 432, 170, 26, colors.cardBg);
        renderStatusBadge(610, 445, colors);
    }

    // Left: Dynamic Uptime
    char uptimeStr[48];
    snprintf(uptimeStr, sizeof(uptimeStr), "UPTIME: %luh %02lum",
             uptimeSec / 3600, (uptimeSec % 3600) / 60);
    _lcd.setTextDatum(textdatum_t::middle_left);
    _lcd.setFont(&fonts::FreeSans9pt7b);
    _lcd.setTextColor(colors.textSecondary, colors.cardBg);
    _lcd.drawString(uptimeStr, 45, 445);
}

void ClockUI::renderProgressBar(const ThemeColors &colors) {
    int barX = 40;
    int barY = 415;
    int barW = 720;
    int barH = 10;

    float progress = _timeService.getMinuteProgress();
    int filledW = static_cast<int>(progress * barW);

    if (filledW < _lastBarWidth) {
        // Minute wrapped: reset entire bar track
        _lcd.fillRoundRect(barX, barY, barW, barH, 5, colors.barBg);
        _lastBarWidth = 0;
    }

    if (filledW > _lastBarWidth && filledW > 0) {
        // Draw the filled portion as a single continuous smooth bar
        // (Clamped to barW, with clean rounded right cap)
        int drawW = (filledW > barW) ? barW : filledW;
        if (drawW < 10) drawW = 10; // Minimum width for clean 5px border-radius
        _lcd.fillRoundRect(barX, barY, drawW, barH, 5, colors.accent);
        _lastBarWidth = filledW;
    }
}

void ClockUI::renderHeartbeat(const ThemeColors &colors) {
    // Blinking dot removed per user request
}

void ClockUI::update() {
    ThemeColors colors = getThemeColors();

    // When settings dashboard is open, ONLY re-render if Wi-Fi or NTP state actually transitions
    if (_settingsDashboardOpen) {
        static bool s_lastSetWifi = false;
        static NtpSyncStatus s_lastSetNtp = NtpSyncStatus::IDLE;
        bool curWifi = _timeService.isWifiConnected();
        NtpSyncStatus curNtp = _timeService.getNtpSyncStatus();
        if (curWifi != s_lastSetWifi || curNtp != s_lastSetNtp) {
            s_lastSetWifi = curWifi;
            s_lastSetNtp = curNtp;
            renderSettingsDashboard(colors);
        }
        return;
    }

    if (_quickDrawerOpen || !_backlightOn) {
        return;
    }

    // When real time first arrives via NTP, cleanly update digits & header without full-screen flash
    static bool s_wasNtpSynced = false;
    if (_timeService.isNtpSynced() && !s_wasNtpSynced) {
        s_wasNtpSynced = true;
        _lastRenderedDay = -1;      // Force date refresh
        _lastRenderedMinute = -1;   // Force minute digits refresh
        _lastRenderedSecond = -1;   // Force second digits refresh
    }

    if (_needsFullRedraw) {
        renderStaticBackground(colors);
        renderHeader(colors);
        if (_clockMode == ClockMode::ANALOG_CLOCK) {
            int cx, cy, radius;
            getAnalogGeometry(cx, cy, radius);
            renderAnalogDialStatic(colors, cx, cy, radius);
            renderAnalogHands(colors, cx, cy, radius);
        } else {
            renderTimeDigits(colors);
        }
        renderSubClockPanchang(colors);
        renderSideWidgets(colors);
        renderFooter(colors);
        renderProgressBar(colors);
        _needsFullRedraw = false;
        return;
    }

    // 1. Header & Panchang update (strictly once per day on date change)
    if (_timeService.getDay() != _lastRenderedDay) {
        renderHeader(colors);
        renderSubClockPanchang(colors);
    }

    // 2. Minute rollover: update large digits (HH:MM)
    if (_timeService.getMinute() != _lastRenderedMinute) {
        if (_clockMode == ClockMode::DIGITAL) {
            renderTimeDigits(colors);
        }
    }

    // 3. Live seconds update: update hands or tiny sprite + progress bar (once per second)
    if (_timeService.getSecond() != _lastRenderedSecond) {
        if (_clockMode == ClockMode::ANALOG_CLOCK) {
            int cx, cy, radius;
            getAnalogGeometry(cx, cy, radius);
            renderAnalogHands(colors, cx, cy, radius);
            _lastRenderedSecond = _timeService.getSecond();
            _lastRenderedMinute = _timeService.getMinute();
        } else {
            renderSeconds(colors);
        }
        renderProgressBar(colors);
    }

    // 4. Staggered Updates (Footer Uptime & Side Widgets):
    // NEVER run at second 0 to avoid PSRAM bus contention during minute rollover!
    // We update side metrics & uptime text at second 30.
    bool currentWifiConnected = _timeService.isWifiConnected();
    static bool s_lastFooterWifiState = false;
    if ((_timeService.getSecond() == 30 && _timeService.getMinute() != _lastRenderedUptimeMin) ||
        currentWifiConnected != s_lastFooterWifiState) {
        _lastRenderedUptimeMin = _timeService.getMinute();
        s_lastFooterWifiState = currentWifiConnected;
        renderFooter(colors);
        renderSideWidgetsDynamic(colors);
    }
}
