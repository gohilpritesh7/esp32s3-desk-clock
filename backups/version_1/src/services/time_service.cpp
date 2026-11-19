#include "time_service.h"
#include <WiFi.h>
#include <time.h>

static const char *DAY_NAMES[] = {
    "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"
};

static const char *MONTH_NAMES[] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

TimeService::TimeService(PCF85063 &rtc)
    : _rtc(rtc),
      _hasRtc(false),
      _ntpSynced(false),
      _wifiConnecting(false),
      _ntpStatus(NtpSyncStatus::IDLE),
      _currentYear(2026),
      _currentMonth(11),
      _currentDay(16),
      _currentHour(12),
      _currentMinute(0),
      _currentSecond(0),
      _currentMillis(0),
      _currentDayOfWeek(1),
      _lastTickMillis(0),
      _lastRtcSyncMillis(0),
      _wifiStartMillis(0),
      _lastWifiAttempt(0),
      _ntpSyncStartMillis(0),
      _ntpStatusMsgTime(0),
      _gmtOffsetSec(19800),
      _daylightOffsetSec(0),
      _wifiChannel(0)
{
    _wifiSsid[0] = '\0';
    _wifiPass[0] = '\0';
}

void TimeService::begin() {
    _lastTickMillis = millis();
    _lastRtcSyncMillis = _lastTickMillis;

    if (_rtc.begin()) {
        _hasRtc = true;
        syncFromRtc();
        Serial.printf("[RTC] Hardware PCF85063 initialized: %04d-%02d-%02d %02d:%02d:%02d\n",
                      _currentYear, _currentMonth, _currentDay, _currentHour, _currentMinute, _currentSecond);
    } else {
        Serial.println("[RTC] PCF85063 not found or failed to initialize!");
    }
}

static uint8_t s_lastDisconnectReason = 0;
static char s_wifiDiagBuf[96] = "OFFLINE";
static bool s_wifiEventsRegistered = false;

static const char *getDisconnectReasonName(uint8_t reason) {
    switch (reason) {
        case 1:   return "UNSPECIFIED";
        case 2:   return "AUTH_EXPIRE";
        case 3:   return "AUTH_LEAVE";
        case 4:   return "ASSOC_EXPIRE";
        case 5:   return "ASSOC_TOOMANY";
        case 6:   return "NOT_AUTHED";
        case 7:   return "NOT_ASSOCED";
        case 8:   return "ASSOC_LEAVE";
        case 9:   return "ASSOC_NOT_AUTHED";
        case 13:  return "IE_INVALID";
        case 14:  return "MIC_FAILURE";
        case 15:  return "4WAY_HANDSHAKE_TIMEOUT";
        case 16:  return "GROUP_KEY_UPDATE_TIMEOUT";
        case 17:  return "IE_IN_4WAY_DIFFERS";
        case 18:  return "GROUP_CIPHER_INVALID";
        case 19:  return "PAIRWISE_CIPHER_INVALID";
        case 20:  return "AKMP_INVALID";
        case 23:  return "802_1X_AUTH_FAILED";
        case 24:  return "CIPHER_SUITE_REJECTED";
        case 36:  return "STA_LEAVING";
        case 200: return "BEACON_TIMEOUT";
        case 201: return "NO_AP_FOUND";
        case 202: return "AUTH_FAIL";
        case 203: return "ASSOC_FAIL";
        case 204: return "HANDSHAKE_TIMEOUT";
        case 205: return "CONNECTION_FAIL";
        case 210: return "SECURITY_INCOMPATIBLE";
        default:  return "UNKNOWN";
    }
}

void TimeService::initWifiCredentials(const char *ssid, const char *password, long gmtOffsetSec, int daylightOffsetSec, int channel) {
    if (ssid) {
        strncpy(_wifiSsid, ssid, sizeof(_wifiSsid) - 1);
        _wifiSsid[sizeof(_wifiSsid) - 1] = '\0';
    }
    if (password) {
        strncpy(_wifiPass, password, sizeof(_wifiPass) - 1);
        _wifiPass[sizeof(_wifiPass) - 1] = '\0';
    }
    _gmtOffsetSec = gmtOffsetSec;
    _daylightOffsetSec = daylightOffsetSec;
    _wifiChannel = channel;
}

void TimeService::connectWifi() {
    if (strlen(_wifiSsid) == 0) {
        Serial.println("[WIFI] Cannot connect: No SSID configured!");
        return;
    }
    if (isWifiConnected()) {
        Serial.println("[WIFI] Already connected.");
        return;
    }

    WiFi.mode(WIFI_STA);

    if (!s_wifiEventsRegistered) {
        s_wifiEventsRegistered = true;
        WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
            if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
                s_lastDisconnectReason = info.wifi_sta_disconnected.reason;
                snprintf(s_wifiDiagBuf, sizeof(s_wifiDiagBuf), "DISC #%u (%s)",
                         s_lastDisconnectReason, getDisconnectReasonName(s_lastDisconnectReason));
                Serial.printf("[WIFI] Disconnected! Reason: %u (%s)\n",
                              s_lastDisconnectReason, getDisconnectReasonName(s_lastDisconnectReason));
            } else if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
                snprintf(s_wifiDiagBuf, sizeof(s_wifiDiagBuf), "CONNECTED (Ch %d)", (int)WiFi.channel());
                Serial.printf("[WIFI] Connected to AP on channel %d!\n", (int)WiFi.channel());
            } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
                snprintf(s_wifiDiagBuf, sizeof(s_wifiDiagBuf), "IP: %s", WiFi.localIP().toString().c_str());
                Serial.printf("[WIFI] Got IP address: %s\n", WiFi.localIP().toString().c_str());
            }
        });
    }

    WiFi.STA.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.STA.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.setAutoReconnect(true);

    s_lastDisconnectReason = 0;
    snprintf(s_wifiDiagBuf, sizeof(s_wifiDiagBuf), "CONNECTING...");
    _wifiConnecting = true;
    _wifiStartMillis = millis();
    _lastWifiAttempt = _wifiStartMillis;

    WiFi.begin(_wifiSsid, _wifiPass, _wifiChannel, nullptr, true);
    Serial.printf("[WIFI] Manual connection started for '%s'...\n", _wifiSsid);
}

void TimeService::disconnectWifi() {
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    _wifiConnecting = false;
    _ntpStatus = NtpSyncStatus::IDLE;
    snprintf(s_wifiDiagBuf, sizeof(s_wifiDiagBuf), "DISCONNECTED");
    Serial.println("[WIFI] Manual disconnect called. Wi-Fi turned off.");
}

bool TimeService::triggerNtpSync() {
    if (!isWifiConnected()) {
        _ntpStatus = NtpSyncStatus::ERROR_NO_WIFI;
        _ntpStatusMsgTime = millis();
        Serial.println("[NTP] Sync requested but Wi-Fi is disconnected! Reporting ERROR_NO_WIFI.");
        return false;
    }

    _ntpStatus = NtpSyncStatus::SYNCING;
    _ntpSyncStartMillis = millis();
    _ntpStatusMsgTime = millis();
    configTime(_gmtOffsetSec, _daylightOffsetSec, "pool.ntp.org", "time.google.com", "time.nist.gov");
    Serial.println("[NTP] Manual NTP sync initiated with NTP pool...");
    return true;
}

void TimeService::startWifiNtp(const char *ssid, const char *password, long gmtOffsetSec, int daylightOffsetSec, int channel) {
    initWifiCredentials(ssid, password, gmtOffsetSec, daylightOffsetSec, channel);
    connectWifi();
    configTime(gmtOffsetSec, daylightOffsetSec, "pool.ntp.org", "time.google.com", "time.nist.gov");
}

bool TimeService::isWifiConnected() const {
    return (WiFi.status() == WL_CONNECTED);
}

bool TimeService::isWifiConnecting() const {
    return _wifiConnecting && (WiFi.status() != WL_CONNECTED);
}

int TimeService::getWifiRssi() const {
    if (WiFi.status() == WL_CONNECTED) {
        return WiFi.RSSI();
    }
    return 0;
}

void TimeService::getLocalIpStr(char *buffer, size_t maxLen) const {
    if (!buffer || maxLen == 0) return;
    if (WiFi.status() == WL_CONNECTED) {
        snprintf(buffer, maxLen, "%s", WiFi.localIP().toString().c_str());
    } else {
        snprintf(buffer, maxLen, "NO IP");
    }
}

const char *TimeService::getWifiStatusStr() const {
    if (_ntpSynced) return "NTP SYNCED";
    if (WiFi.status() == WL_CONNECTED) return "WIFI CONNECTED";
    if (_wifiConnecting) return "CONNECTING...";
    return "RTC MODE";
}

const char *TimeService::getWifiDiagStr() const {
    return s_wifiDiagBuf;
}

const char *TimeService::getNtpStatusMessage() const {
    switch (_ntpStatus) {
        case NtpSyncStatus::ERROR_NO_WIFI:
            return "ERROR: Wi-Fi Not Connected! Connect Wi-Fi first.";
        case NtpSyncStatus::ERROR_TIMEOUT:
            return "ERROR: NTP Server Timeout! Check Internet.";
        case NtpSyncStatus::SYNCING:
            return "SYNCING: Contacting NTP servers & updating RTC...";
        case NtpSyncStatus::SUCCESS:
            return "SUCCESS: Time synchronized & saved to RTC!";
        case NtpSyncStatus::IDLE:
        default:
            if (isWifiConnecting()) {
                return "Wi-Fi connecting... Please wait.";
            } else if (isWifiConnected()) {
                static char onlineMsg[64];
                char ipBuf[24];
                getLocalIpStr(ipBuf, sizeof(ipBuf));
                snprintf(onlineMsg, sizeof(onlineMsg), "Online (IP: %s) - Ready to Sync", ipBuf);
                return onlineMsg;
            } else {
                return "RTC Mode Active (Offline - Hardware PCF85063)";
            }
    }
}

uint32_t TimeService::getNtpStatusColor() const {
    switch (_ntpStatus) {
        case NtpSyncStatus::ERROR_NO_WIFI:
        case NtpSyncStatus::ERROR_TIMEOUT:
            return 0xE84545; // Bright Red
        case NtpSyncStatus::SYNCING:
            return 0xFFB703; // Amber
        case NtpSyncStatus::SUCCESS:
            return 0x57CC99; // Crisp Green
        case NtpSyncStatus::IDLE:
        default:
            if (isWifiConnected()) return 0x57CC99;
            return 0x00E5FF; // Obsidian Cyan
    }
}

void TimeService::syncFromRtc() {
    if (!_hasRtc) return;

    RtcDateTime dt;
    if (_rtc.getDateTime(dt)) {
        if (dt.year >= 2024 && dt.month >= 1 && dt.month <= 12 && dt.day >= 1 && dt.day <= 31) {
            _currentYear = dt.year;
            _currentMonth = dt.month;
            _currentDay = dt.day;
            _currentHour = dt.hour;
            _currentMinute = dt.minute;
            _currentSecond = dt.second;
            _currentDayOfWeek = dt.dayOfWeek % 7;
            _currentMillis = 0;
            _lastTickMillis = millis();
        }
    }
}

void TimeService::syncToRtc() {
    if (!_hasRtc) return;

    RtcDateTime dt;
    dt.year = _currentYear;
    dt.month = _currentMonth;
    dt.day = _currentDay;
    dt.hour = _currentHour;
    dt.minute = _currentMinute;
    dt.second = _currentSecond;
    dt.dayOfWeek = _currentDayOfWeek;
    _rtc.setDateTime(dt);
}

void TimeService::update() {
    unsigned long now = millis();
    unsigned long delta = now - _lastTickMillis;
    _lastTickMillis = now;

    if (_wifiConnecting && isWifiConnected()) {
        _wifiConnecting = false;
    }

    // Check NTP only when explicitly triggered by the user
    if (_ntpStatus == NtpSyncStatus::SYNCING) {
        if (!isWifiConnected()) {
            _ntpStatus = NtpSyncStatus::ERROR_NO_WIFI;
            _ntpStatusMsgTime = millis();
        } else {
            struct tm timeinfo;
            if (getLocalTime(&timeinfo, 10)) {
                _currentYear = timeinfo.tm_year + 1900;
                _currentMonth = timeinfo.tm_mon + 1;
                _currentDay = timeinfo.tm_mday;
                _currentHour = timeinfo.tm_hour;
                _currentMinute = timeinfo.tm_min;
                _currentSecond = timeinfo.tm_sec;
                _currentDayOfWeek = timeinfo.tm_wday;
                _currentMillis = 0;
                _ntpSynced = true;
                _ntpStatus = NtpSyncStatus::SUCCESS;
                _ntpStatusMsgTime = millis();
                syncToRtc();
                Serial.printf("[NTP] Sync SUCCESS! Time: %04d-%02d-%02d %02d:%02d:%02d IST. Saved to PCF85063 RTC.\n",
                              _currentYear, _currentMonth, _currentDay, _currentHour, _currentMinute, _currentSecond);
            } else if (millis() - _ntpSyncStartMillis > 12000) {
                _ntpStatus = NtpSyncStatus::ERROR_TIMEOUT;
                _ntpStatusMsgTime = millis();
                Serial.println("[NTP] Sync TIMEOUT after 12 seconds.");
            }
        }
    }

    // Advance software clock smoothly based on hardware crystal timer
    _currentMillis += delta;
    while (_currentMillis >= 1000) {
        _currentMillis -= 1000;
        _currentSecond++;
        if (_currentSecond >= 60) {
            _currentSecond = 0;
            _currentMinute++;
            if (_currentMinute >= 60) {
                _currentMinute = 0;
                _currentHour++;
                if (_currentHour >= 24) {
                    _currentHour = 0;
                    _currentDay++;
                    _currentDayOfWeek = (_currentDayOfWeek + 1) % 7;
                    // (Simplified month wrap)
                    if (_currentDay > 30) {
                        _currentDay = 1;
                        _currentMonth = (_currentMonth % 12) + 1;
                    }
                }
            }
        }
    }
}

float TimeService::getSmoothSecond() const {
    return _currentSecond + (_currentMillis / 1000.0f);
}

float TimeService::getMinuteProgress() const {
    return getSmoothSecond() / 60.0f;
}

void TimeService::getTimeString(char *buffer, size_t maxLen, bool showSeconds, bool use12Hour) const {
    uint8_t h = use12Hour ? getHour12() : _currentHour;
    if (showSeconds) {
        snprintf(buffer, maxLen, "%02d:%02d:%02d", h, _currentMinute, _currentSecond);
    } else {
        snprintf(buffer, maxLen, "%02d:%02d", h, _currentMinute);
    }
}

void TimeService::getDateString(char *buffer, size_t maxLen) const {
    uint8_t m = (_currentMonth >= 1 && _currentMonth <= 12) ? (_currentMonth - 1) : 0;
    snprintf(buffer, maxLen, "%s, %s %02d, %04d", getDayName(), MONTH_NAMES[m], _currentDay, _currentYear);
}

const char *TimeService::getDayName() const {
    return DAY_NAMES[_currentDayOfWeek % 7];
}
