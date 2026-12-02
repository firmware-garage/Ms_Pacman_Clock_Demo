// Copy this file to include/secrets.h and fill it in before flashing.
// secrets.h is git-ignored, so the real passwords never reach GitHub.
#pragma once

// Station mode: the network the S3 joins. Leave the SSID empty ("") to skip
// straight to the access point. Note: the school network blocks device-to-device
// traffic, so on school Wi-Fi the page won't open from a laptop or phone; use the
// AP there (set WIFI_SSID to "") and station mode at home.
#define WIFI_SSID ""
#define WIFI_PASSWORD ""

// Fallback access point, started when station mode fails within 15 s.
// WPA2 needs 8-63 characters. The page is at http://192.168.4.1
#define AP_SSID "MSPAC-TEST"
#define AP_PASSWORD "CHANGE-ME-PLEASE"

// mDNS name: http://mspac.local works on most phones and PCs in station mode.
#define MDNS_NAME "mspac"
