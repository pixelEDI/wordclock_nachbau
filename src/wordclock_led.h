#pragma once
#include <stdint.h>

namespace WordClockLed {
enum Word : uint8_t {
  ES, IST, UHR, FUENF, ZEHN, ZWANZIG, VIERTEL, VOR, NACH, HALB,
  DREIVIERTEL, DREI, VIER_H, FUENF_H, EINS, ZWEI, SECHS, ACHT,
  SIEBEN, ZWOELF, ZEHN_H, NEUN, ELF, EIN, MINUTENPUNKTE, WORD_COUNT
};

void begin();
void setSettings(uint8_t brightnessPercent, const uint32_t colors[WORD_COUNT],
                 uint8_t dialect);
void showTime(uint8_t hour, uint8_t minute);
void startAnimation();
void clear();
}
