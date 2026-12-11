// CW Sense Tab5 - settings.h
// Impostazioni su SD in /cwsense.txt (chiave=valore, una per riga).
// Nominativo e lingua, se non ancora impostati qui, si leggono (solo lettura) dal file
// della OLR Suite /suite_config.txt (chiavi CALL e LANG): chi usa gia' la Suite non deve
// reinserire nulla. CW Sense non scrive mai quel file.
#pragma once
#include <SD.h>
#include "app_config.h"

#define SUITE_CFG_PATH "/suite_config.txt"
#define APP_CFG_PATH   "/cwsense.txt"

struct AppSettings {
  bool sdOk = false;
  String callsign;          // CALL
  String suiteCall;         // CALL letto dalla Suite
  int8_t lang = -1;         // -1 = come la Suite, 0 = italiano, 1 = inglese
  bool suiteEn = false;
  uint8_t toneSel = 0;      // 0 = Auto, 1 = 600, 2 = 700, 3 = 800 Hz (vicino, +/-150 Hz)
  uint8_t sens = 5;         // 1..9
  uint8_t micMag = 2;       // amplificazione del microfono: 1, 2, 4, 8
  uint8_t micChan = 3;      // 0 = il migliore, 1 = sinistro, 2 = destro, 3 = entrambi sommati
  bool demoSound = true;    // la demo si sente dall'altoparlante
  uint8_t bright = 140;
  uint8_t rotMode = 0;      // 0 = automatica (giroscopio), 1 = orizzontale, 2 = verticale
  bool chatView = true;     // v0.4: true = chat a fumetti, false = testo di seguito
};

static AppSettings S;
static const int TONE_SEL_HZ[4] = {0, 600, 700, 800};

static void parseLines(File &f, void (*kv)(const String &, const String &)) {
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0 || line[0] == '#') continue;
    int eq = line.indexOf('=');
    if (eq <= 0) continue;
    String k = line.substring(0, eq); k.trim();
    String v = line.substring(eq + 1); v.trim();
    kv(k, v);
  }
}

static void suiteKV(const String &k, const String &v) {
  if (k == "CALL") { S.suiteCall = v; S.suiteCall.toUpperCase(); }
  else if (k == "LANG") S.suiteEn = v.equalsIgnoreCase("EN");
}

static void appKV(const String &k, const String &v) {
  if (k == "CALL") { S.callsign = v; S.callsign.toUpperCase(); }
  else if (k == "LANG") S.lang = v.equalsIgnoreCase("EN") ? 1 : 0;
  else if (k == "TONE") S.toneSel = (uint8_t) constrain(v.toInt(), 0, 3);
  else if (k == "SENS") S.sens = (uint8_t) constrain(v.toInt(), 1, 9);
  else if (k == "MICMAG") { int m = v.toInt(); S.micMag = (m == 1 || m == 2 || m == 4 || m == 8) ? m : 2; }
  else if (k == "MICCH") S.micChan = (uint8_t) constrain(v.toInt(), 0, 3);
  else if (k == "DEMOSND") S.demoSound = v.toInt() != 0;
  else if (k == "BRIGHT") S.bright = (uint8_t) constrain(v.toInt(), 3, 255);
  else if (k == "ROT") S.rotMode = (uint8_t) constrain(v.toInt(), 0, 2);
  else if (k == "CHATVIEW") S.chatView = v.toInt() != 0;
}

inline void settingsLoad() {
  S.sdOk = SD.begin();
  if (!S.sdOk) { Serial.println("[cfg] SD non disponibile: impostazioni di default"); return; }
  File f = SD.open(SUITE_CFG_PATH, FILE_READ);
  if (f) { parseLines(f, suiteKV); f.close(); }
  File g = SD.open(APP_CFG_PATH, FILE_READ);
  if (g) { parseLines(g, appKV); g.close(); Serial.println("[cfg] impostazioni CW Sense lette"); }
  langEn() = (S.lang >= 0) ? (S.lang == 1) : S.suiteEn;
  if (!S.callsign.length()) S.callsign = S.suiteCall;
}

inline bool settingsSave() {
  if (!S.sdOk) return false;
  const char *tmp = "/cwsense.tmp";
  SD.remove(tmp);
  File f = SD.open(tmp, FILE_WRITE);
  if (!f) return false;
  f.printf("# CW Sense %s - impostazioni / settings\n", APP_VERSION);
  if (S.callsign.length()) f.printf("CALL=%s\n", S.callsign.c_str());
  if (S.lang >= 0) f.printf("LANG=%s\n", S.lang == 1 ? "EN" : "IT");
  f.printf("TONE=%u\nSENS=%u\nMICMAG=%u\nMICCH=%u\nDEMOSND=%d\nBRIGHT=%u\nROT=%u\nCHATVIEW=%d\n",
           S.toneSel, S.sens, S.micMag, S.micChan, S.demoSound ? 1 : 0, S.bright, S.rotMode, S.chatView ? 1 : 0);
  f.close();
  SD.remove(APP_CFG_PATH);
  return SD.rename(tmp, APP_CFG_PATH);
}
