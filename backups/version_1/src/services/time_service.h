#pragma once

#include <Arduino.h>
#include "../hal/rtc_pcf85063.h"

enum class NtpSyncStatus {
    IDLE = 0,
    SYNCING,
    SUCCESS,
    ERROR_NO_WIFI,
    ERROR_TIMEOUT
};

class TimeService {
public:
    TimeService(PCF85063 &rtc);

    void begin();
    void update();

    // WiFi & NTP credentials and manual controls
    void initWifiCredentials(const char *ssid, const char *password, long gmtOffsetSec = 0, int daylightOffsetSec = 0, int channel = 0);
    void connectWifi();
    void disconnectWifi();
    bool triggerNtpSync();

    // WiFi & NTP status
    void startWifiNtp(const char *ssid, const char *password, long gmtOffsetSec = 0, int daylightOffsetSec = 0, int channel = 0);
    bool isNtpSynced() const { return _ntpSynced; }
    bool isWifiConnected() const;
    bool isWifiConnecting() const;
    int  getWifiRssi() const;
    void getLocalIpStr(char *buffer, size_t maxLen) const;
    const char *getWifiStatusStr() const;
    const char *getWifiDiagStr() const;

    NtpSyncStatus getNtpSyncStatus() const { return _ntpStatus; }
    const char *getNtpStatusMessage() const;
    uint32_t getNtpStatusColor() const;

    // Time retrieval
    uint16_t getYear() const { return _currentYear; }
    uint8_t getMonth() const { return _currentMonth; }
    uint8_t getDay() const { return _currentDay; }
    uint8_t getHour() const { return _currentHour; }
    uint8_t getHour12() const { uint8_t h = _currentHour % 12; return (h == 0) ? 12 : h; }
    bool    isPM() const { return _currentHour >= 12; }
    const char *getAmPmStr() const { return isPM() ? "PM" : "AM"; }
    
    // Kathiyawadi Traditional Time Phase
    const char *getKathiyawadiPhase() const {
        int totalMins = _currentHour * 60 + _currentMinute;
        if (totalMins >= 240 && totalMins < 360)   return "પરોઢિયું";    // 04:00 - 05:59
        if (totalMins >= 360 && totalMins < 660)   return "સવાર";       // 06:00 - 10:59
        if (totalMins >= 660 && totalMins < 960)   return "બપોર";       // 11:00 - 15:59
        if (totalMins >= 960 && totalMins < 1080)  return "રોંઢો";       // 16:00 - 17:59
        if (totalMins >= 1080 && totalMins < 1170) return "સાંજ";       // 18:00 - 19:29
        if (totalMins >= 1170 && totalMins < 1290) return "વાળુ ટાણું";  // 19:30 - 21:29
        if (totalMins >= 1290 && totalMins < 1440) return "રાત";        // 21:30 - 23:59
        return "અડધી રાત";                                            // 00:00 - 03:59
    }

    // Encoded character mapped in BalooGuj34 GFXfont:
    // 'A': પરોઢિયું, 'B': સવાર, 'C': બપોર, 'D': રોંઢો,
    // 'E': સાંજ, 'F': વાળુ ટાણું, 'G': રાત, 'H': અડધી રાત
    const char *getKathiyawadiPhaseChar() const {
        int totalMins = _currentHour * 60 + _currentMinute;
        if (totalMins >= 240 && totalMins < 360)   return "A";
        if (totalMins >= 360 && totalMins < 660)   return "B";
        if (totalMins >= 660 && totalMins < 960)   return "C";
        if (totalMins >= 960 && totalMins < 1080)  return "D";
        if (totalMins >= 1080 && totalMins < 1170) return "E";
        if (totalMins >= 1170 && totalMins < 1290) return "F";
        if (totalMins >= 1290 && totalMins < 1440) return "G";
        return "H";
    }

    uint8_t getMinute() const { return _currentMinute; }
    uint8_t getSecond() const { return _currentSecond; }
    uint16_t getMillisecond() const { return _currentMillis; }
    uint8_t getDayOfWeek() const { return _currentDayOfWeek; }

    float getSmoothSecond() const; // 0.0f to 59.999f
    float getMinuteProgress() const; // 0.0f to 1.0f

    void getTimeString(char *buffer, size_t maxLen, bool showSeconds = true, bool use12Hour = true) const;
    void getDateString(char *buffer, size_t maxLen) const;
    const char *getDayName() const;

private:
    PCF85063 &_rtc;
    bool _hasRtc;
    bool _ntpSynced;
    bool _wifiConnecting;
    NtpSyncStatus _ntpStatus;

    uint16_t _currentYear;
    uint8_t  _currentMonth;
    uint8_t  _currentDay;
    uint8_t  _currentHour;
    uint8_t  _currentMinute;
    uint8_t  _currentSecond;
    uint16_t _currentMillis;
    uint8_t  _currentDayOfWeek;

    unsigned long _lastTickMillis;
    unsigned long _lastRtcSyncMillis;
    unsigned long _wifiStartMillis;
    unsigned long _lastWifiAttempt;
    unsigned long _ntpSyncStartMillis;
    unsigned long _ntpStatusMsgTime;

    long _gmtOffsetSec;
    int  _daylightOffsetSec;
    int  _wifiChannel;

    char _wifiSsid[33];
    char _wifiPass[65];

    void syncFromRtc();
    void syncToRtc();
};
