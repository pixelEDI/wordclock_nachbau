#include "wordclock_led.h"
#include <Arduino.h>
#include <FastLED.h>
#include <cstring>

namespace {
uint8_t brightnessPercent = 60;
CRGB wordColors[WordClockLed::WORD_COUNT];
uint8_t selectedDialect = 0;

/* ========== Hardware-Definitionen / LED-Layout ========== */

// GPIO-Pin am ESP32, an dem der Dateneingang des LED-Streifens hängt
constexpr uint8_t DATA_PIN = 5;

// Gesamtanzahl der LEDs im Streifen (10×11 = 110 Wort-LEDs + 4 Minuten-Punkte)
constexpr uint16_t NUM_LEDS = 114;
static_assert(NUM_LEDS <= 255, "LED-Indizes müssen in uint8_t passen.");

// Helligkeit der Startanimation auf der FastLED-Skala 0–255.
constexpr uint8_t START_ANIMATION_BRIGHTNESS = 120;

/*
  Zwei LED-Arrays:
    leds[]       = der aktuell angezeigte Zustand (wird direkt an FastLED übergeben)
    targetLeds[] = der Zielzustand für den nächsten Fade-Übergang
  Der Crossfade-Effekt blendet leds[] schrittweise zu targetLeds[] über.
*/
CRGB leds[NUM_LEDS];
CRGB targetLeds[NUM_LEDS];

/* ========== Wort-zu-LED-Zuordnung (LED-Indizes für jedes Wort) ========== */
/*
  Jedes Array enthält die Indizes der LEDs, die zu einem bestimmten Wort gehören.
  Die Reihenfolge entspricht dem physischen Layout der Buchstabenmatrix.
  LED 0 = erste LED oben links, LED 113 = letzte LED unten rechts.
*/

/* Basiswörter (immer aktiv) */
const uint8_t ES[]      = { 0, 1 };
const uint8_t IST[]     = { 3, 4, 5 };             // LED 2 = Leerzeichen
const uint8_t UHR[]     = { 101, 100, 99 };         // "UHR" (rückwärts im Streifen)

/* Minuten-Wörter */
const uint8_t FUENF[]   = { 7, 8, 9, 10 };          // "FÜNF" (Minuten)
const uint8_t ZEHN[]    = { 18, 19, 20, 21 };        // "ZEHN" (Minuten)
const uint8_t ZWANZIG[] = { 11, 12, 13, 14, 15, 16, 17 }; // "ZWANZIG"
const uint8_t VIERTEL[] = { 26, 27, 28, 29, 30, 31, 32 }; // "VIERTEL"
const uint8_t VOR[]     = { 41, 42, 43 };            // "VOR"
const uint8_t NACH[]    = { 33, 34, 35, 36 };        // "NACH"
const uint8_t HALB[]    = { 44, 45, 46, 47 };        // "HALB"

/* DREIVIERTEL belegt LEDs 22–32 (enthält auch die LEDs von VIERTEL) */
const uint8_t DREIVIERTEL[] = { 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32 };

/* Stunden-Wörter */
const uint8_t DREI[]    = { 66, 67, 68, 69 };        // "DREI"
const uint8_t VIER_H[]  = { 73, 74, 75, 76 };        // "VIER" (Stunde)
const uint8_t FUENF_H[] = { 51, 52, 53, 54 };        // "FÜNF" (Stunde)
const uint8_t EINS[]    = { 62, 63, 64, 65 };        // "EINS"
const uint8_t ZWEI[]    = { 55, 56, 57, 58 };        // "ZWEI"
const uint8_t SECHS[]   = { 83, 84, 85, 86, 87 };   // "SECHS"
const uint8_t ACHT[]    = { 77, 78, 79, 80 };        // "ACHT"
const uint8_t SIEBEN[]  = { 88, 89, 90, 91, 92, 93 }; // "SIEBEN"
const uint8_t ZWOELF[]  = { 94, 95, 96, 97, 98 };   // "ZWÖLF"
const uint8_t ZEHN_H[]  = { 106, 107, 108, 109 };   // "ZEHN" (Stunde)
const uint8_t NEUN[]    = { 103, 104, 105, 106 };   // "NEUN"
const uint8_t ELF[]     = { 49, 50, 51 };            // "ELF"
const uint8_t EIN[]     = { 63, 64, 65 };            // "EIN" (für "EIN UHR", ohne das S)

/* Vier Minuten-Punkte (zeigen 1–4 Minuten innerhalb einer 5-Minuten-Gruppe an) */
constexpr uint8_t MIN_LEDS[] = { 110, 111, 112, 113 };


/* ========== Hilfsfunktionen für den Ziel-Zustand (targetLeds) ========== */

/* Setzt alle LEDs im Ziel-Array auf Schwarz (aus) */
void clearTarget() {
  fill_solid(targetLeds, NUM_LEDS, CRGB::Black);
}

/*
  Setzt die LEDs eines Wortes im Ziel-Array auf seine eigene Farbe.
  Die Array-Länge wird automatisch vom Compiler ermittelt. Dadurch kann sie
  beim Aufruf nicht mehr versehentlich falsch angegeben werden.
*/
template <size_t N>
void setWordTarget(const uint8_t (&arr)[N], WordClockLed::Word word) {
  for (size_t i = 0; i < N; i++) {
    uint8_t idx = arr[i];
    // Nur gültige Indizes setzen.
    if (idx < NUM_LEDS)
      targetLeds[idx] = wordColors[word];
  }
}

/*
  Setzt die Minuten-Punkte im Ziel-Array.
  count = 0..4: Wie viele der vier Punkte sollen leuchten?
  Punkte 0..count-1 werden eingeschalten, der Rest bleibt aus.
*/
void setMinuteDotsTarget(uint8_t count) {
  if (count > sizeof(MIN_LEDS)) count = sizeof(MIN_LEDS);
  for (uint8_t i = 0; i < sizeof(MIN_LEDS); i++) {
    uint8_t idx = MIN_LEDS[i];
    if (idx < NUM_LEDS)
      targetLeds[idx] = (i < count) ? wordColors[WordClockLed::MINUTENPUNKTE] : CRGB::Black;
  }
}


/* ========== Crossfade: Weicher Übergang von leds[] zu targetLeds[] ========== */
/*
  Blendet den beim Start des Übergangs gespeicherten Anzeigestatus schrittweise
  in den Zielstatus (targetLeds[]) über. FastLEDs blend()-Funktion mischt
  zwei Farben anhand
  eines Wertes von 0 (100% alt) bis 255 (100% neu).

  steps   = Anzahl der Zwischenschritte (mehr = flüssiger, aber langsamer)
  delayMs = Pause zwischen zwei Schritten in Millisekunden
*/
void crossFade(uint8_t steps = 45, uint16_t delayMs = 18) {
  if (steps == 0) {
    memcpy(leds, targetLeds, sizeof(leds));
    FastLED.show();
    return;
  }

  // Wichtig: Jeder Schritt muss vom unveränderten Startbild ausgehen.
  // Ein erneutes Blenden des bereits veränderten Bildes würde den Verlauf
  // beschleunigen und damit ungleichmäßig machen.
  CRGB startLeds[NUM_LEDS];
  memcpy(startLeds, leds, sizeof(leds));

  for (uint8_t s = 0; s <= steps; s++) {
    // Mischverhältnis berechnen: 0 bei s=0, 255 bei s=steps
    const uint8_t amt = static_cast<uint8_t>((255UL * s) / steps);
    for (uint16_t i = 0; i < NUM_LEDS; i++) {
      leds[i] = blend(startLeds[i], targetLeds[i], amt);
    }
    FastLED.show(); // Berechnetes Bild an den LED-Streifen senden
    delay(delayMs); // Kurze Pause für das menschliche Auge
  }
}


/* ========== Hilfsfunktion: Stunden-LED für eine bestimmte Stunde setzen ========== */
/*
  Wählt anhand der Stunde (1–12) das passende Stunden-Wort-Array aus
  und trägt es in targetLeds[] ein.
*/
void showHourTarget(uint8_t h) {
  switch (h) {
    case  1: setWordTarget(EINS, WordClockLed::EINS);    break;
    case  2: setWordTarget(ZWEI, WordClockLed::ZWEI);    break;
    case  3: setWordTarget(DREI, WordClockLed::DREI);    break;
    case  4: setWordTarget(VIER_H, WordClockLed::VIER_H);  break;
    case  5: setWordTarget(FUENF_H, WordClockLed::FUENF_H); break;
    case  6: setWordTarget(SECHS, WordClockLed::SECHS);   break;
    case  7: setWordTarget(SIEBEN, WordClockLed::SIEBEN);  break;
    case  8: setWordTarget(ACHT, WordClockLed::ACHT);    break;
    case  9: setWordTarget(NEUN, WordClockLed::NEUN);    break;
    case 10: setWordTarget(ZEHN_H, WordClockLed::ZEHN_H);  break;
    case 11: setWordTarget(ELF, WordClockLed::ELF);     break;
    case 12: setWordTarget(ZWOELF, WordClockLed::ZWOELF);  break;
  }
}


/* ========== Kernfunktion: Ziel-LED-Zustand für eine Uhrzeit berechnen ========== */
/*
  Baut den targetLeds[]-Zustand für die angegebene Stunde und Minute auf.
  Wählt dabei automatisch zwischen West- und Ostdialekt.

  hourVal   = Stunde (0–23)
  minuteVal = Minute (0–59)
*/
void buildTimeTarget(uint8_t hourVal, uint8_t minuteVal) {

  // Tageshelligkeit von Prozent auf FastLED-Skala 0-255 umrechnen.
  const uint8_t brightnessVal =
      static_cast<uint8_t>((brightnessPercent * 255U + 50U) / 100U);
  FastLED.setBrightness(brightnessVal);

  /* Alle Ziel-LEDs zunächst ausschalten */
  clearTarget();

  /* "ES" und "IST" leuchten immer, jeweils in eigener Farbe */
  setWordTarget(ES, WordClockLed::ES);
  setWordTarget(IST, WordClockLed::IST);

  /*
    Minutenwert auf das nächste 5-Minuten-Raster abrunden:
      rounded = 0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55
    extra = Restminuten (0–4) → werden als Punkte angezeigt
  */
  const uint8_t rounded = static_cast<uint8_t>((minuteVal / 5U) * 5U);
  const uint8_t extra   = static_cast<uint8_t>(minuteVal % 5U);

  /*
    Stundenwert auf 12-Stunden-Format umrechnen (1–12).
    Ab Minute 25 wird die nächste Stunde angesagt
    (z.B. "fünf vor halb DREI" statt "fünf vor halb ZWEI").
  */
  uint8_t h = hourVal % 12;
  if (h == 0) h = 12;
  if (rounded >= 25) h = (h % 12) + 1; // nächste Stunde

  /* ---- Dialekt-Modus 1: Ostdeutsch ---- */
  if (selectedDialect == 1) {
    /*
      Ostdeutscher Dialekt:
        "Viertel DREI"    statt "Viertel nach ZWEI"
        "Dreiviertel DREI" statt "Viertel vor DREI"
    */
    switch (rounded) {
      case 0:  // Volle Stunde: "EIN UHR" oder "ZWEI UHR" usw.
        if (h == 1) {
          setWordTarget(EIN, WordClockLed::EIN); // "EIN" statt "EINS" (grammatikalisch korrekt)
        } else {
          showHourTarget(h);
        }
        setWordTarget(UHR, WordClockLed::UHR);
        break;

      case 5:  // "FÜNF NACH [Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 10: // "ZEHN NACH [Stunde]"
        setWordTarget(ZEHN, WordClockLed::ZEHN);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 15: // Ostdialekt: "VIERTEL [nächste Stunde]" (ohne "nach"!)
        {
          uint8_t nextHour = (h % 12) + 1; // nächste Stunde berechnen
          setWordTarget(VIERTEL, WordClockLed::VIERTEL);
          showHourTarget(nextHour);
        }
        break;

      case 20: // "ZWANZIG NACH [Stunde]"
        setWordTarget(ZWANZIG, WordClockLed::ZWANZIG);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 25: // "FÜNF VOR HALB [nächste Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(VOR, WordClockLed::VOR);
        setWordTarget(HALB, WordClockLed::HALB);
        showHourTarget(h);
        break;

      case 30: // "HALB [nächste Stunde]"
        setWordTarget(HALB, WordClockLed::HALB);
        showHourTarget(h);
        break;

      case 35: // "FÜNF NACH HALB [nächste Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(NACH, WordClockLed::NACH);
        setWordTarget(HALB, WordClockLed::HALB);
        showHourTarget(h);
        break;

      case 40: // "ZWANZIG VOR [nächste Stunde]"
        setWordTarget(ZWANZIG, WordClockLed::ZWANZIG);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;

      case 45: // Ostdialekt: "DREIVIERTEL [nächste Stunde]" (ohne "vor"!)
        setWordTarget(DREIVIERTEL, WordClockLed::DREIVIERTEL);
        showHourTarget(h);
        break;

      case 50: // "ZEHN VOR [nächste Stunde]"
        setWordTarget(ZEHN, WordClockLed::ZEHN);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;

      case 55: // "FÜNF VOR [nächste Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;
    }

  } else {
    /* ---- Dialekt-Modus 0: Westdeutsch (Standard) ---- */
    /*
      Westdeutscher Dialekt:
        "Viertel nach ZWEI"
        "Viertel vor DREI"
    */
    switch (rounded) {
      case 0:  // Volle Stunde: "EIN UHR" oder "ZWEI UHR" usw.
        if (h == 1) {
          setWordTarget(EIN, WordClockLed::EIN); // "EIN" statt "EINS"
        } else {
          showHourTarget(h);
        }
        setWordTarget(UHR, WordClockLed::UHR);
        break;

      case 5:  // "FÜNF NACH [Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 10: // "ZEHN NACH [Stunde]"
        setWordTarget(ZEHN, WordClockLed::ZEHN);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 15: // Westdialekt: "VIERTEL NACH [Stunde]"
        setWordTarget(VIERTEL, WordClockLed::VIERTEL);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 20: // "ZWANZIG NACH [Stunde]"
        setWordTarget(ZWANZIG, WordClockLed::ZWANZIG);
        setWordTarget(NACH, WordClockLed::NACH);
        showHourTarget(h);
        break;

      case 25: // "FÜNF VOR HALB [nächste Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(VOR, WordClockLed::VOR);
        setWordTarget(HALB, WordClockLed::HALB);
        showHourTarget(h);
        break;

      case 30: // "HALB [nächste Stunde]"
        setWordTarget(HALB, WordClockLed::HALB);
        showHourTarget(h);
        break;

      case 35: // "FÜNF NACH HALB [nächste Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(NACH, WordClockLed::NACH);
        setWordTarget(HALB, WordClockLed::HALB);
        showHourTarget(h);
        break;

      case 40: // "ZWANZIG VOR [nächste Stunde]"
        setWordTarget(ZWANZIG, WordClockLed::ZWANZIG);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;

      case 45: // Westdialekt: "VIERTEL VOR [nächste Stunde]"
        setWordTarget(VIERTEL, WordClockLed::VIERTEL);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;

      case 50: // "ZEHN VOR [nächste Stunde]"
        setWordTarget(ZEHN, WordClockLed::ZEHN);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;

      case 55: // "FÜNF VOR [nächste Stunde]"
        setWordTarget(FUENF, WordClockLed::FUENF);
        setWordTarget(VOR, WordClockLed::VOR);
        showHourTarget(h);
        break;
    }
  }

  /* Minuten-Punkte setzen (0–4 Punkte für die Restminuten) */
  setMinuteDotsTarget(extra);

}


/* ========== Zeit anzeigen (mit Crossfade) ========== */

/*
  Berechnet den Ziel-LED-Zustand für h:m und blendet
  sanft von der aktuellen Darstellung in die neue über.
*/
void showTimeAndFade(uint8_t h, uint8_t m) {
  buildTimeTarget(h, m); // targetLeds[] mit der neuen Uhrzeit füllen
  crossFade();           // Weicher Übergang von leds[] nach targetLeds[]

  FastLED.show();
}

/* ========== Startanimation ========== */
/*
  Zeigt nach dem Einschalten eine bunte Laufanimation:
    1. Alle LEDs schalten in zufälliger Reihenfolge in zufälligen Farben ein.
    2. Nach einer kurzen Pause werden alle LEDs weich ausgeblendet.
  So ist sichtbar, dass alle LEDs funktionieren.
*/
void playStartAnimation() {
  FastLED.setBrightness(START_ANIMATION_BRIGHTNESS);

  /* Alle LEDs ausschalten */
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();

  /*
    Zufällige Reihenfolge der LED-Indizes bestimmen (Fisher-Yates-Shuffle).
    So leuchten die LEDs in einer zufälligen, nicht sequenziellen Reihenfolge auf.
  */
  uint8_t order[NUM_LEDS];
  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    order[i] = static_cast<uint8_t>(i);
  }

  for (uint16_t i = NUM_LEDS - 1; i > 0; i--) {
    const uint16_t j =
        static_cast<uint16_t>(random(static_cast<long>(i + 1U)));
    uint8_t t = order[i];      // Tausch: order[i] ↔ order[j]
    order[i]  = order[j];
    order[j]  = t;
  }

  /* LEDs nacheinander in einer zufälligen bunten Farbe einschalten */
  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    // CHSV: Hue (zufällige Farbe), Saturation=255 (voll gesättigt), Value=200 (Helligkeit)
    leds[order[i]] = CHSV(random8(), 255, 200);
    FastLED.show();
    delay(35); // 35ms pro LED → Gesamtdauer ca. 4 Sekunden
  }

  delay(500); // Kurze Pause, alle LEDs leuchten bunt

  /* Ohne Helligkeitssprung von der eingestellten Starthelligkeit ausblenden */
  for (int b = START_ANIMATION_BRIGHTNESS; b >= 0; b -= 5) {
    FastLED.setBrightness(static_cast<uint8_t>(b));
    FastLED.show();
    delay(20);
  }

  /* Helligkeit zurücksetzen und LEDs für die normale Uhranzeige vorbereiten */
  FastLED.setBrightness(255);
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();
}



}  // namespace

namespace WordClockLed {
void begin() {
  FastLED.addLeds<WS2812B, DATA_PIN, GRB>(leds, NUM_LEDS)
      .setCorrection(TypicalLEDStrip);
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  fill_solid(targetLeds, NUM_LEDS, CRGB::Black);
  FastLED.show();
}

void setSettings(uint8_t brightness, const uint32_t colors[WORD_COUNT],
                 uint8_t dialect) {
  brightnessPercent = brightness > 100 ? 100 : brightness;
  for (uint8_t i = 0; i < WORD_COUNT; i++) {
    wordColors[i] = CRGB((colors[i] >> 16) & 0xFFU,
                         (colors[i] >> 8) & 0xFFU, colors[i] & 0xFFU);
  }
  selectedDialect = dialect == 1 ? 1 : 0;
}

void showTime(uint8_t hour, uint8_t minute) {
  showTimeAndFade(hour, minute);
}

void startAnimation() {
  playStartAnimation();
}

void clear() {
  fill_solid(leds, NUM_LEDS, CRGB::Black);
  FastLED.show();
}
}  // namespace WordClockLed
