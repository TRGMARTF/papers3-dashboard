#pragma once
// Copy this file to secrets.h and fill in your own values.
// secrets.h is git-ignored — never commit real credentials.

// --- Wi-Fi (2.4 GHz only; the ESP32-S3 has no 5 GHz radio) ---
#define WIFI_SSID "YOUR_WIFI_NAME"
#define WIFI_PSK  "YOUR_WIFI_PASSWORD"

// --- Dashboard API ---
// Address of the machine running server/main.py, including the port.
#define API_BASE  "http://YOUR_SERVER_IP:8095"
