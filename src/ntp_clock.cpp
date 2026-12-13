#include "ntp_clock.h"
#include <Arduino.h>
#include <WiFi.h>
#include "secret.h"

namespace {
uint32_t lastWifiRetry = 0;
}

namespace NtpClock {
void begin() {
  WiFi.mode(WIFI_STA);
  if (!WiFi.config(WIFI_STATIC_IP, WIFI_GATEWAY, WIFI_SUBNET,
                   WIFI_DNS1, WIFI_DNS2)) {
    Serial.println("Fehler beim Setzen der statischen WLAN-Konfiguration.");
  }
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Verbinde mit WLAN: %s\n", WIFI_SSID);
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
}

void maintainConnection() {
  const uint32_t nowMs = millis();
  if (WiFi.status() != WL_CONNECTED && nowMs - lastWifiRetry >= 10000UL) {
    lastWifiRetry = nowMs;
    Serial.println("WLAN getrennt; erneuter Verbindungsversuch.");
    WiFi.reconnect();
  }
}

bool getTime(struct tm &localTime) {
  return WiFi.status() == WL_CONNECTED && getLocalTime(&localTime, 0);
}
}  // namespace NtpClock
