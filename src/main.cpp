/*
  Wortuhr für Seeed XIAO ESP32-C3, PlatformIO-Port und Anpassungen: PixelEDI.

  Ursprüngliches Wortuhr-Projekt: Mirc0, "Offline Wortuhr + 1-Minuten-AP Config V3".
  Optimierte Ausgangsversion:
  https://netcrash.eu/esp32_wortuhr_optimiert.ino
  Projekt- und Bauanleitung:
  https://prilchen.de/word-clock-mit-esp32-bauen-komplette-anleitung/

  Im optimierten Original-Sketch ist keine Lizenz angegeben.
  Diese Version wurde für den Seeed XIAO ESP32-C3 angepasst.
  WLAN-Zugangsdaten stehen in src/secret.h; die Uhrzeit kommt per NTP.
*/

/* ---- Benötigte Bibliotheken einbinden ---- */
#include <Arduino.h>
#include <WebServer.h>  // Einfacher HTTP-Server
#include <Preferences.h> // Persistente Schlüssel-Wert-Speicherung im Flash-Speicher
#include <time.h>
#include <ctype.h>
#include <stdlib.h>
#include "wordclock_led.h"
#include "ntp_clock.h"
#include <esp_sleep.h>

WebServer server(80);
Preferences prefs;

constexpr uint8_t DEFAULT_DAY_BRI_PERCENT = 60;
constexpr uint8_t DEFAULT_SLEEP_START = 23;
constexpr uint8_t DEFAULT_SLEEP_END = 5;
constexpr uint8_t DEFAULT_COLOR_R = 255;
constexpr uint8_t DEFAULT_COLOR_G = 225;
constexpr uint8_t DEFAULT_COLOR_B = 200;
constexpr uint8_t DEFAULT_DIALECT = 0;

uint8_t dayBrightPercent = DEFAULT_DAY_BRI_PERCENT;
uint8_t sleepStartHour = DEFAULT_SLEEP_START;
uint8_t sleepEndHour = DEFAULT_SLEEP_END;
uint32_t wordColors[WordClockLed::WORD_COUNT];
uint8_t dialectMode = DEFAULT_DIALECT;
bool timeReady = false;
int lastHour = -1;
int lastMinute = -1;

const char *P_SS = "sleepStart";
const char *P_SE = "sleepEnd";
const char *P_DB = "dayB";
const char *P_R = "rc";
const char *P_G = "gc";
const char *P_B = "bc";
const char *P_DI = "di";

const char *const WORD_LABELS[] = {
  "ES", "IST", "UHR", "FÜNF (Minuten)", "ZEHN (Minuten)", "ZWANZIG",
  "VIERTEL", "VOR", "NACH", "HALB", "DREIVIERTEL", "DREI",
  "VIER (Stunde)", "FÜNF (Stunde)", "EINS", "ZWEI", "SECHS", "ACHT",
  "SIEBEN", "ZWÖLF", "ZEHN (Stunde)", "NEUN", "ELF", "EIN", "Minutenpunkte"
};
static_assert(sizeof(WORD_LABELS) / sizeof(WORD_LABELS[0]) == WordClockLed::WORD_COUNT,
              "Für jedes LED-Wort muss ein Farbfeld vorhanden sein.");

bool parseColor(const String &value, uint32_t &color) {
  if (value.length() != 7 || value[0] != '#') return false;
  for (uint8_t i = 1; i < 7; i++) {
    if (!isxdigit(static_cast<unsigned char>(value[i]))) return false;
  }
  color = static_cast<uint32_t>(strtoul(value.c_str() + 1, nullptr, 16));
  return true;
}


/* ========== Webserver: HTML-Konfigurationsseite erzeugen ========== */
/*
  Erstellt den vollständigen HTML-Code der Einstellungsseite als String.
  Alle Platzhalter (%WORD_COLORS%, %DAY% usw.) werden durch die aktuellen Werte ersetzt.
  Die Seite enthält:
    - Farbwähler
    - Schieberegler für die Tageshelligkeit
    - Eingabefelder für die Deep-Sleep-Zeiten
    - Dialektauswahl (West/Ost)
    - Anzeige der per NTP synchronisierten Zeit
    - Schaltfläche "Speichern & Neustart"
*/
String makePageHtml() {
  String colorFields;
  colorFields.reserve(2600);
  for (uint8_t i = 0; i < WordClockLed::WORD_COUNT; i++) {
    char field[120];
    snprintf(field, sizeof(field),
             "<label for=\"w%u\">%s</label><input id=\"w%u\" data-word=\"%u\" type=\"color\" value=\"#%06lX\">",
             i, WORD_LABELS[i], i, i, static_cast<unsigned long>(wordColors[i]));
    colorFields += field;
  }

  char timeBuf[64];
  struct tm now;
  if (NtpClock::getTime(now)) {
    strftime(timeBuf, sizeof(timeBuf), "%d.%m.%Y %H:%M Uhr", &now);
  } else {
    snprintf(timeBuf, sizeof(timeBuf), "Warte auf NTP-Zeit");
  }

  /*
    HTML-Rohstring (R"rawliteral(...)rawliteral" = C++ Raw-String-Literal).
    In einem Raw-String können Anführungszeichen und Backslashes ohne
    Escape-Zeichen verwendet werden, was HTML/CSS/JS-Code sehr vereinfacht.
  */
  String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Wortuhr Setup</title>

<style>
body{
  margin:0;
  background:#0f1115;
  color:#fff;
  font-family:system-ui,Arial;
}
.container{
  max-width:480px;
  margin:auto;
  padding:20px;
}
h1{text-align:center;}
.card{
  background:#171a22;
  padding:18px;
  border-radius:16px;
  margin-bottom:18px;
}
label{
  font-size:16px;
  display:flex;
  justify-content:space-between;
  align-items:center;
  margin-bottom:8px;
}
.range-value{
  text-align:right;
  min-width:50px;
}
input[type=color]{
  width:100%;
  height:42px;
  border:none;
  margin-bottom:12px;
}
input[type=range]{
  width:100%;
}
select,input[type=number]{
  width:100%;
  height:48px;
  font-size:18px;
}
button{
  width:100%;
  background:#4da3ff;
  color:white;
  border:none;
  padding:16px;
  border-radius:14px;
  font-size:18px;
}
.secondary{
  background:#2f3748;
}
.time-display{
  text-align:center;
  background:#10131a;
  padding:12px;
  border-radius:10px;
}
.row{
  display:flex;
  gap:12px;
}
.hint{
  font-size:12px;
  color:#aaa;
  margin-top:6px;
}
.small-input{
  width:50%;
}
</style>
</head>

<body>
<div class="container">

<h1>Wortuhr Setup</h1>

<!-- Farbwähler für jedes Wort -->
<div class="card">
<h2>Wortfarben</h2>
%WORD_COLORS%
</div>

<!-- Schieberegler Tageshelligkeit -->
<div class="card">
<label>
Helligkeit Tag
<span class="range-value"><span id="dayv">%DAY%</span>%</span>
</label>
<input id="day" type="range" min="0" max="100" value="%DAY%">
</div>

<!-- Deep-Sleep-Zeiten -->
<div class="card">
<label>Deep-Sleep (von / bis)</label>

<div class="row">
  <input id="sleepFrom" type="number" min="0" max="23" value="%SS%" class="small-input">
  <input id="sleepTo" type="number" min="0" max="23" value="%SE%" class="small-input">
</div>

<div class="hint">Während dieser Zeit sind die LEDs aus, zum Endzeitpunkt wacht die Uhr auf. Beispiel: 23 bis 5</div>
</div>

<!-- Dialektauswahl -->
<div class="card">
<label>Modus</label>
<select id="dial">
<option value="0">Westdeutsch (Viertel nach)</option>
<option value="1">Ostdeutsch (Viertel / Dreiviertel)</option>
</select>
</div>

<!-- Zeitanzeige und Synchronisation -->
<div class="card">
<label>Aktuelle NTP-Zeit</label>
<div class="time-display">%NTP_TIME%</div>
</div>

<!-- Speichern und Neustart -->
<button onclick="save()">Speichern & Neustart</button>

<script>
/* Schieberegler-Beschriftung live aktualisieren */
document.getElementById('day').oninput = function(){
  document.getElementById('dayv').innerText = this.value;
}

/* Gespeicherten Dialektwert im Dropdown vorauswählen */
document.getElementById('dial').value = "%DIA%";

/* Alle Einstellungen per HTTP-GET an den ESP32 senden */
function save(){
  var day   = document.getElementById('day').value;
  var sleepFrom = document.getElementById('sleepFrom').value;
  var sleepTo   = document.getElementById('sleepTo').value;
  var di    = document.getElementById('dial').value;

  /* URL mit allen Parametern zusammenbauen und abrufen */
  var params = new URLSearchParams({day: day, sleepFrom: sleepFrom, sleepTo: sleepTo, di: di});
  document.querySelectorAll('input[data-word]').forEach(function(input){
    params.set('w' + input.dataset.word, input.value);
  });
  var url = '/save?' + params.toString();

  fetch(url)
    .then(async r => {
      const text = await r.text();
      if (!r.ok) throw new Error(text);
      document.body.innerHTML = text;
    })
    .catch(e => alert("Speichern fehlgeschlagen: " + e.message));
}

</script>

</div>
</body>
</html>
)rawliteral";

  /* Alle Platzhalter im HTML-Template durch echte Werte ersetzen */
  html.replace("%WORD_COLORS%", colorFields);
  html.replace("%DAY%",   String(dayBrightPercent));
  html.replace("%SS%",    String(sleepStartHour));
  html.replace("%SE%",    String(sleepEndHour));
  html.replace("%DIA%",   String(dialectMode));
  html.replace("%NTP_TIME%",   String(timeBuf));

  return html;
}


/* ========== Webserver-Handler: Startseite ("/") ========== */
void handleRoot() {
  // HTTP 200 OK + HTML-Konfigurationsseite senden
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", makePageHtml());
}

/* ========== Webserver-Handler: Einstellungen speichern ("/save") ========== */
/*
  Liest alle URL-Parameter aus der GET-Anfrage, validiert sie und
  speichert sie in den Preferences (Flash). Danach wird der ESP32 neu gestartet.
*/
void handleSave() {
  /* Für jedes vorhandene Farbfeld eine gültige #RRGGBB-Farbe übernehmen. */
  for (uint8_t i = 0; i < WordClockLed::WORD_COUNT; i++) {
    String key = "w" + String(i);
    if (server.hasArg(key)) parseColor(server.arg(key), wordColors[i]);
  }

  /* Tageshelligkeit in Prozent (0–100), Wert begrenzen */
  if (server.hasArg("day")) {
    long d = server.arg("day").toInt();
    if (d < 0)   d = 0;
    if (d > 100) d = 100;
    dayBrightPercent = static_cast<uint8_t>(d);
  }

  /* Deep-Sleep-Start und Aufwachstunde (0–23) */
  if (server.hasArg("sleepFrom")) {
    const long value = server.arg("sleepFrom").toInt();
    if (value >= 0 && value <= 23) sleepStartHour = static_cast<uint8_t>(value);
  }
  if (server.hasArg("sleepTo")) {
    const long value = server.arg("sleepTo").toInt();
    if (value >= 0 && value <= 23) sleepEndHour = static_cast<uint8_t>(value);
  }

  /* Dialektmodus: nur 0 oder 1 erlaubt */
  if (server.hasArg("di")) {
    const long di = server.arg("di").toInt();
    if (di == 0 || di == 1) {
      dialectMode = static_cast<uint8_t>(di);
    }
  }

  /* Alle Einstellungen dauerhaft im Flash-Speicher sichern */
  if (!prefs.begin("wortuhr", false)) {
    server.send(500, "text/plain; charset=utf-8",
                "Einstellungen konnten nicht gespeichert werden");
    return;
  }
  prefs.putUChar(P_DB, dayBrightPercent);
  prefs.putUChar(P_SS, sleepStartHour);
  prefs.putUChar(P_SE, sleepEndHour);
  for (uint8_t i = 0; i < WordClockLed::WORD_COUNT; i++) {
    String key = "w" + String(i);
    prefs.putUInt(key.c_str(), wordColors[i]);
  }
  prefs.putUChar(P_DI, dialectMode);
  prefs.end(); // Namespace schließen (schreibt den Puffer in den Flash)

  /* Bestätigungsseite an den Browser senden */
  server.send(200, "text/html; charset=utf-8",
    "<html><body style='background:#111;color:white;text-align:center;font-family:Arial'>"
    "<h2>Gespeichert!</h2><p>Uhr startet neu...</p></body></html>");

  delay(900); // Kurz warten, damit der Browser die Bestätigungsseite empfängt

  /* Webserver herunterfahren, WLAN-Verbindung vor Neustart beenden */
  server.stop();
  delay(200);
  ESP.restart();
}


/* ========== Webserver-Handler: Unbekannte URLs ========== */
void handleNotFound() {
  server.send(404, "text/plain; charset=utf-8", "Nicht gefunden");
}

/* ========== Webserver im lokalen WLAN starten ========== */
void startWebServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_GET, handleSave);
  server.onNotFound(handleNotFound);
  server.begin();
}

/* ========== Einstellungen aus dem Flash laden ========== */
/*
  Liest alle gespeicherten Werte aus dem Preferences-Flash-Speicher.
  Falls ein Schlüssel noch nicht existiert (z.B. beim ersten Start),
  wird der angegebene Standardwert verwendet.
*/
void loadSettings() {
  const uint32_t defaultColor = (static_cast<uint32_t>(DEFAULT_COLOR_R) << 16) |
                                (static_cast<uint32_t>(DEFAULT_COLOR_G) << 8) |
                                DEFAULT_COLOR_B;
  for (uint8_t i = 0; i < WordClockLed::WORD_COUNT; i++) {
    wordColors[i] = defaultColor;
  }
  if (!prefs.begin("wortuhr", true)) {
    Serial.println("Preferences konnten nicht geöffnet werden – Standardwerte aktiv.");
    return;
  }

  dayBrightPercent   = prefs.getUChar(P_DB, DEFAULT_DAY_BRI_PERCENT);
  sleepStartHour = prefs.getUChar(P_SS, DEFAULT_SLEEP_START);
  sleepEndHour   = prefs.getUChar(P_SE, DEFAULT_SLEEP_END);
  const uint8_t wordColorR = prefs.getUChar(P_R, DEFAULT_COLOR_R);
  const uint8_t wordColorG = prefs.getUChar(P_G, DEFAULT_COLOR_G);
  const uint8_t wordColorB = prefs.getUChar(P_B, DEFAULT_COLOR_B);
  const uint32_t oldColor = (static_cast<uint32_t>(wordColorR) << 16) |
                            (static_cast<uint32_t>(wordColorG) << 8) | wordColorB;
  for (uint8_t i = 0; i < WordClockLed::WORD_COUNT; i++) {
    String key = "w" + String(i);
    wordColors[i] = prefs.getUInt(key.c_str(), oldColor);
  }
  dialectMode        = prefs.getUChar(P_DI, DEFAULT_DIALECT);
  prefs.end();

  // Auch beschädigte oder manuell veränderte Flash-Werte sicher abfangen.
  if (dayBrightPercent > 100) {
    dayBrightPercent = DEFAULT_DAY_BRI_PERCENT;
  }
  if (sleepStartHour > 23) sleepStartHour = DEFAULT_SLEEP_START;
  if (sleepEndHour > 23) sleepEndHour = DEFAULT_SLEEP_END;
  if (dialectMode > 1) {
    dialectMode = DEFAULT_DIALECT;
  }
}


bool isSleepWindow(const tm &localTime) {
  if (sleepStartHour == sleepEndHour) return false;
  if (sleepStartHour < sleepEndHour) {
    return localTime.tm_hour >= sleepStartHour && localTime.tm_hour < sleepEndHour;
  }
  return localTime.tm_hour >= sleepStartHour || localTime.tm_hour < sleepEndHour;
}

void sleepUntilConfiguredWakeTime(const tm &localTime) {
  tm wakeTime = localTime;
  wakeTime.tm_hour = sleepEndHour;
  wakeTime.tm_min = 0;
  wakeTime.tm_sec = 0;
  wakeTime.tm_isdst = -1;

  if (sleepStartHour > sleepEndHour && localTime.tm_hour >= sleepStartHour) {
    wakeTime.tm_mday += 1;
  }

  const time_t now = time(nullptr);
  const time_t wake = mktime(&wakeTime);
  const int64_t secondsToWake = static_cast<int64_t>(difftime(wake, now));
  if (secondsToWake <= 0) return;

  Serial.printf("Deep-Sleep bis %02u:00 Uhr, ca. %lld Sekunden.\n",
                sleepEndHour, static_cast<long long>(secondsToWake));
  WordClockLed::clear();
  esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(secondsToWake) * 1000000ULL);
  esp_deep_sleep_start();
}

/* ========== setup(): Wird einmalig beim Start ausgeführt ========== */
void setup() {
  Serial.begin(115200);
  delay(50);

  WordClockLed::begin();
  loadSettings();
  WordClockLed::setSettings(dayBrightPercent, wordColors, dialectMode);
  NtpClock::begin();
  startWebServer();

  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER) {
    WordClockLed::startAnimation();
  }
}

/* ========== loop(): WLAN bedienen, Uhr anzeigen und Schlafzeit prüfen ========== */
void loop() {
  server.handleClient();
  NtpClock::maintainConnection();

  tm now;
  if (NtpClock::getTime(now)) {
    if (isSleepWindow(now)) {
      sleepUntilConfiguredWakeTime(now);
    }

    if (!timeReady || now.tm_hour != lastHour || now.tm_min != lastMinute) {
      timeReady = true;
      lastHour = now.tm_hour;
      lastMinute = now.tm_min;
      WordClockLed::showTime(static_cast<uint8_t>(now.tm_hour),
                             static_cast<uint8_t>(now.tm_min));
      Serial.printf("NTP-Zeit: %02d:%02d\n", now.tm_hour, now.tm_min);
    }
  }

  delay(250);
}
