#include "wifi_probe.h"
#include <WiFi.h>
#include <esp_wifi.h>

static volatile bool s_beaconCaptured = false;
static WifiTimeResult s_probeResult;
static uint8_t s_targetBssid[6];
static bool s_filterByBssid = false;

static void wifiSnifferCallback(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (s_beaconCaptured || type != WIFI_PKT_MGMT) return;

    wifi_promiscuous_pkt_t *pkt = (wifi_promiscuous_pkt_t *)buf;
    const uint8_t *payload = pkt->payload;
    int len = pkt->rx_ctrl.sig_len;

    // Beacon frame subtype is 0x80 (type 0, subtype 8)
    uint8_t frameControl = payload[0];
    if ((frameControl & 0xFC) != 0x80) return;

    // Minimum beacon frame length: 24 (MAC header) + 12 (fixed parameters) = 36
    if (len < 36) return;

    // BSSID is at bytes 16..21
    const uint8_t *bssid = &payload[16];
    if (s_filterByBssid && memcmp(bssid, s_targetBssid, 6) != 0) {
        return; // Not our target AP
    }

    // 8-byte TSF Timestamp starts at payload offset 24 (little-endian uint64)
    uint64_t tsf = 0;
    for (int i = 0; i < 8; ++i) {
        tsf |= ((uint64_t)payload[24 + i]) << (i * 8);
    }
    s_probeResult.tsfTimestampUs = tsf;

    // Check Information Elements (IEs) starting at offset 36
    int idx = 36;
    bool foundTimeIE = false;
    while (idx + 2 <= len) {
        uint8_t tagId = payload[idx];
        uint8_t tagLen = payload[idx + 1];
        if (idx + 2 + tagLen > len) break;

        // Tag 108 (0x6C): 802.11u Time Advertisement
        if (tagId == 108 && tagLen >= 4) {
            foundTimeIE = true;
            s_probeResult.hasTimeAdvertisementIE = true;
        }

        idx += 2 + tagLen;
    }

    uint64_t tsfSec = tsf / 1000000ULL;
    // Check if timestamp is in UTC epoch range (year 2024 to 2038)
    if (tsfSec >= 1700000000ULL && tsfSec <= 2147483647ULL) {
        s_probeResult.isUtcTime = true;
        s_probeResult.decodedUtcSeconds = (uint32_t)tsfSec;
        snprintf(s_probeResult.details, sizeof(s_probeResult.details),
                 "YES! TSF contains UTC epoch: %lu (approx %lu seconds since 1970)",
                 (unsigned long)tsfSec, (unsigned long)tsfSec);
    } else {
        s_probeResult.isUtcTime = false;
        unsigned long upDays = tsfSec / 86400ULL;
        unsigned long upHours = (tsfSec % 86400ULL) / 3600ULL;
        unsigned long upMins = (tsfSec % 3600ULL) / 60ULL;
        unsigned long upSecs = tsfSec % 60ULL;
        snprintf(s_probeResult.details, sizeof(s_probeResult.details),
                 "NO UTC: TSF is AP Uptime (%lud %luh %lum %lus), Time IE: %s",
                 upDays, upHours, upMins, upSecs,
                 foundTimeIE ? "Present" : "None");
    }

    s_beaconCaptured = true;
}

WifiTimeResult WifiProbe::probeSsid(const char *targetSsid, unsigned long timeoutMs) {
    memset(&s_probeResult, 0, sizeof(s_probeResult));
    strncpy(s_probeResult.targetSsid, targetSsid, sizeof(s_probeResult.targetSsid) - 1);
    s_beaconCaptured = false;
    s_filterByBssid = false;

    Serial.printf("\n[PROBE] Scanning for Wi-Fi SSID '%s'...\n", targetSsid);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);

    int n = WiFi.scanNetworks(false, true);
    int targetChannel = -1;

    for (int i = 0; i < n; ++i) {
        String ssid = WiFi.SSID(i);
        Serial.printf("[PROBE] Found: '%s' (RSSI: %d, Ch: %d, BSSID: %s)\n",
                      ssid.c_str(), WiFi.RSSI(i), WiFi.channel(i), WiFi.BSSIDstr(i).c_str());
        if (ssid.equalsIgnoreCase(targetSsid)) {
            targetChannel = WiFi.channel(i);
            memcpy(s_targetBssid, WiFi.BSSID(i), 6);
            s_filterByBssid = true;
            s_probeResult.found = true;
            s_probeResult.channel = targetChannel;
            s_probeResult.rssi = WiFi.RSSI(i);
            Serial.printf("[PROBE] >>> TARGET MATCH: '%s' on Channel %d <<<\n", ssid.c_str(), targetChannel);
            break;
        }
    }

    if (!s_probeResult.found) {
        snprintf(s_probeResult.details, sizeof(s_probeResult.details),
                 "SSID '%s' was NOT detected during scan (%d networks found).", targetSsid, n);
        return s_probeResult;
    }

    // Set channel and listen for beacon packet
    Serial.printf("[PROBE] Tuning radio to Channel %d to sniff Beacon frame...\n", targetChannel);
    esp_wifi_set_channel(targetChannel, WIFI_SECOND_CHAN_NONE);

    wifi_promiscuous_filter_t filter = { .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT };
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous_rx_cb(wifiSnifferCallback);
    esp_wifi_set_promiscuous(true);

    unsigned long start = millis();
    while (!s_beaconCaptured && (millis() - start < timeoutMs)) {
        delay(10);
    }

    esp_wifi_set_promiscuous(false);
    WiFi.mode(WIFI_OFF);

    if (!s_beaconCaptured) {
        snprintf(s_probeResult.details, sizeof(s_probeResult.details),
                 "Found on Ch %d, but no Beacon captured within timeout.", targetChannel);
    }

    Serial.printf("[PROBE] Result: %s\n", s_probeResult.details);
    return s_probeResult;
}
