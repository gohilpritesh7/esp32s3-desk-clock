#pragma once

#include <Arduino.h>

struct WifiTimeResult {
    bool found;
    char targetSsid[33];
    int channel;
    int rssi;
    uint64_t tsfTimestampUs;
    bool hasTimeAdvertisementIE;
    bool isUtcTime;
    uint32_t decodedUtcSeconds;
    char details[256];
};

class WifiProbe {
public:
    static WifiTimeResult probeSsid(const char *targetSsid, unsigned long timeoutMs = 8000);
};
