#pragma once

// Diese Datei nach secret.h kopieren und lokal konfigurieren.
#define WIFI_SSID "DEIN_WLAN_NAME"
#define WIFI_PASSWORD "DEIN_WLAN_PASSWORT"

// Netzwerkeinstellungen für das lokale 192.168.178.0/24-Netz.
#define WIFI_STATIC_IP IPAddress(192, 168, 178, 83)
#define WIFI_GATEWAY   IPAddress(192, 168, 178, 1)
#define WIFI_SUBNET    IPAddress(255, 255, 255, 0)
#define WIFI_DNS1      IPAddress(192, 168, 178, 1)
#define WIFI_DNS2      IPAddress(1, 1, 1, 1)
