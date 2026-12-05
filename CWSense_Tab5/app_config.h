// CW Sense Tab5 - app_config.h
// Costanti dell'app: nome, versione, lingua, colori.
// Progetto: decodifica CW dal microfono del M5Stack Tab5 con motore di deduzione.
// Autore: IU1OLR. Basato su OLR Suite Tab5 (CW Assist) e TABSdr.
#pragma once
#include <Arduino.h>
#include <M5Unified.h>

// Evento di tocco (in un header: Arduino IDE mette i prototipi del .ino in cima al file).
// Il touch si legge in un task separato e arriva al ciclo principale come eventi, cosi'
// un tocco breve non si perde mentre il ciclo e' occupato (stessa idea di Suite e TABSdr).
struct TouchDetail {
  uint8_t type;   // 1 = appoggio, 2 = trascinamento, 3 = rilascio
  int16_t x, y;
  bool wasPressed() const { return type == 1; }
  bool isPressed() const { return type == 2; }
  bool wasReleased() const { return type == 3; }
};

#define APP_NAME    "CW Sense"
#define APP_VERSION "0.1"   // da alzare a ogni versione consegnata

// Data di compilazione in formato italiano: si aggiorna da sola a ogni build.
static const char *buildDateIt() {
  static char out[12];
  const char *d = __DATE__;   // "Dec  5 2026"
  static const char *M = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int mon = 0;
  for (int i = 0; i < 12; i++) if (!strncmp(d, M + i * 3, 3)) mon = i + 1;
  snprintf(out, sizeof(out), "%02d/%02d/%.4s", atoi(d + 4), mon, d + 7);
  return out;
}
#define BUILD_DATE buildDateIt()
#define BUILD_TIME __TIME__

// --- Lingua (italiano / inglese) --------------------------------------------
// T("italiano", "English"): scelta a runtime. Si parte dalla lingua della OLR Suite
// (chiave LANG in /suite_config.txt) e si cambia col tasto IT/EN (salvata in /cwsense.txt).
inline bool &langEn() { static bool v = false; return v; }
#define T(it, en) (langEn() ? (en) : (it))

// --- Colori (palette della OLR Suite Tab5 / TABSdr, RGB888) ----------------
namespace Col {
  constexpr uint32_t BG       = 0x101418;
  constexpr uint32_t PANEL    = 0x181D22;
  constexpr uint32_t PANEL2   = 0x1D2A36;
  constexpr uint32_t BORDER   = 0x263544;
  constexpr uint32_t ACCENT   = 0x3FB6FF;   // stazione a sinistra
  constexpr uint32_t ACCENT_D = 0x1E4A66;
  constexpr uint32_t ACCENT2  = 0xFF8C3C;   // stazione a destra
  constexpr uint32_t ACCENT2_D = 0x5A3418;
  constexpr uint32_t TEXT     = 0xE8EEF2;
  constexpr uint32_t DIM      = 0x7E8A93;
  constexpr uint32_t OK       = 0x4FE080;
  constexpr uint32_t WARN     = 0xFFB020;
  constexpr uint32_t ERR      = 0xFF4F4F;
  constexpr uint32_t CALL     = 0xFFD166;   // nominativi
  constexpr uint32_t MYCALL   = 0xFF8C3C;
  constexpr uint32_t RST      = 0x4FE080;
  constexpr uint32_t KEY      = 0x6FC8FF;   // parole chiave e prosegni
  constexpr uint32_t INFO     = 0xD9A0FF;   // nome, QTH...
  constexpr uint32_t REF      = 0x4FE0D0;   // referenze POTA/SOTA, locatori
  constexpr uint32_t CORR     = 0x40E0FF;   // sottolineatura delle parole corrette
}
