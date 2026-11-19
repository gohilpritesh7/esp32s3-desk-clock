# Version 1.0 Snapshot - Waveshare ESP32-S3 Modern Desk Clock

**Snapshot Date**: 2026-11-19  
**Hardware Target**: Waveshare ESP32-S3-Touch-LCD-4.3B (800x480 RGB TTL, GT911, PCF85063 RTC, 16MB Flash, 8MB PSRAM)

---

## What is Included in Version 1.0:

1. **Hardware RTC Boot by Default**:
   - Boots directly from battery-backed PCF85063 RTC in < 100ms.
   - Zero Wi-Fi boot delay or dependencies.
   - Preserves offline time across reboots using the coin cell battery.

2. **Kathiyawadi Traditional Time Phases**:
   - 04:00 - 05:59: પરોઢિયું (Parodhiyu)
   - 06:00 - 10:59: સવાર (Savar)
   - 11:00 - 15:59: બપોર (Bapor)
   - 16:00 - 17:59: રોંઢો (Rondho)
   - 18:00 - 19:29: સાંજ (Sanj)
   - 19:30 - 21:29: વાળુ ટાણું (Vaalu Taanu)
   - 21:30 - 23:59: રાત (Raat)
   - 00:00 - 03:59: અડધી રાત (Adadhi Raat)

3. **Centered Gujarati Panchang Calendar Line**:
   - Accurately centered below the clock numerals both with and without the metrics card enabled.

4. **Settings Dashboard with Manual Controls**:
   - **`[ CONNECT WI-FI ]` / `[ DISCONNECT WI-FI ]`**: Toggles Wi-Fi on demand.
   - **`[ SYNC NTP TIME ]`**: Syncs time from pool.ntp.org and updates the PCF85063 RTC.
   - **Error Handling**: Shows red error message if "SYNC NTP TIME" is pressed while Wi-Fi is disconnected.
   - **Rock-solid UI**: Event-driven redraws with zero repetitive flashing.

5. **Smooth Graphics & Zero Bus Contention**:
   - Eliminated minute-boundary glitch and per-second flicker.
   - Continuous smooth progress bar.
   - Direct LCD drawing without heavy 147 KB PSRAM sprites.

---

## How to Revert to Version 1.0:

### Option A: Restore Source Code & Recompile
```bash
./backups/version_1/restore_v1.sh
./run_pio.sh run -t upload --upload-port /dev/ttyACM0
```

### Option B: Flash Pre-compiled Version 1.0 Binaries Instantly
```bash
./backups/version_1/flash_v1_binaries.sh /dev/ttyACM0
```

### Option C: Restore from Compressed Tarball
```bash
tar -xzf backups/version_1.tar.gz -C .
```
