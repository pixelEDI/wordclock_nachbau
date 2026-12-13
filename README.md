# Wortuhr für Seeed XIAO ESP32-C3

Diese Firmware betreibt eine WS2812B-Wortuhr mit einem Seeed XIAO ESP32-C3.

## Credits und Quellen

- Ursprüngliches Wortuhr-Projekt: Mirc0, „Offline Wortuhr + 1-Minuten-AP Config V3“.
- Optimierte Ausgangsversion: [esp32_wortuhr_optimiert.ino](https://netcrash.eu/esp32_wortuhr_optimiert.ino).
- Projekt- und Bauanleitung: [Word Clock mit ESP32 bauen – komplette Anleitung](https://prilchen.de/word-clock-mit-esp32-bauen-komplette-anleitung/).
- YouTube-Kanal: [@pixeledi](https://youtube.com/@pixeledi).

Im optimierten Original-Sketch ist keine Lizenz angegeben. Diese Version wurde für den Seeed XIAO ESP32-C3 angepasst.

## Verdrahtung

| Funktion | XIAO ESP32-C3 Pin | GPIO |
|---|---:|---:|
| WS2812B-Daten | D3 | GPIO5 |
| Gemeinsame Masse | GND | GND |

LED-Streifen und ESP32 benötigen eine gemeinsame Masse. Den LED-Streifen nicht über den 3,3-V-Pin versorgen, sondern eine passende externe Versorgung verwenden. Bei 5-V-WS2812B ist ein 3,3-V-tauglicher Pegelwandler für die Datenleitung empfehlenswert.

## Konfiguration und Betrieb

Kopiere `src/secret.example.h` nach `src/secret.h` und trage dort WLAN-Zugangsdaten ein. Die Konfigurationsseite bietet Farben für Wörter und Minutenpunkte, Tageshelligkeit, Dialekt und Deep-Sleep-Zeiten. Bereits gespeicherte Einstellungen bleiben erhalten; die bisherige Gesamtfarbe wird anfangs für alle Wörter übernommen. Für neue Installationen beträgt die Standardhelligkeit 60 %. Standardmäßig sind die LEDs von 23:00 bis 05:00 Uhr ausgeschaltet. Der ESP32 wacht um 05:00 Uhr per Deep-Sleep-Timer auf und synchronisiert die Zeit erneut per NTP. Gleiche Start- und Endstunden deaktivieren Deep-Sleep.

Die Konfigurationsseite ist im lokalen Netzwerk unter `http://192.168.178.83/` erreichbar. Die feste IP, das Gateway und der primäre DNS sind in `src/secret.h` konfiguriert. Stelle sicher, dass die IP im Router frei oder für die Wortuhr reserviert ist. Die Zeit verwendet Mitteleuropäische Zeit mit automatischer Sommerzeit; NTP benötigt eine Internetverbindung.

## Bauen und Hochladen

Im Projektordner:

```sh
pio run
pio run -t upload
pio device monitor
```

Falls mehrere serielle Geräte angeschlossen sind, kann der Port gesetzt werden, zum Beispiel:

```sh
pio run -t upload --upload-port /dev/ttyACM0
```

Weitere Projekte findest du auf [pixeledi.eu](https://pixeledi.eu).
