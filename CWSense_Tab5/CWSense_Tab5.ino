// =============================================================================
//  CW Sense Tab5 - decodifica CW dal microfono con motore di deduzione
//  IU1OLR - M5Stack Tab5 (ESP32-P4, schermo 1280x720)
//
//  Il punto di forza non e' solo il decoder, ma l'intelligenza che c'e' dietro
//  (cw_brain.h): divide le parole attaccate e riunisce quelle spezzate, corregge
//  gli errori dal contesto (nominativi votati, segni identici a parole note),
//  capisce chi sta trasmettendo e mostra il QSO come una chat: una stazione a
//  sinistra, l'altra a destra. A fianco, la scheda del QSO con quello che ha
//  dedotto di ciascuna stazione (nominativo, nome, QTH, RST, referenza POTA/SOTA)
//  e la fase del collegamento, ognuno col suo livello di confidenza.
//
//  Basato su:
//   - OLR Suite Tab5: decoder CW (cw_decoder.h), microfono (CW Assist), divisione
//     delle parole attaccate (cw_split.h), cuffie/altoparlante (audio_route.h);
//   - TABSdr: struttura dell'app, touch in un task separato, rotazione, lingua.
//
//  Compilazione: PlatformIO (platformio.ini nella cartella superiore) oppure
//  Arduino IDE 2.x con core M5Stack esp32 3.3.x, scheda M5Stack Tab5, PSRAM.
//  Librerie: M5Unified, M5GFX.
//
//  Versioni:
//   0.1 (05/12/2026) prima versione: microfono, demo QSO a due stazioni, chat,
//       scheda QSO, italiano/inglese.
//   0.2 (05/12/2026) rotazione automatica dello schermo anche in verticale (richiesta
//       dell'utente): disposizione dedicata (chat sopra, scheda del QSO sotto a due
//       colonne, tasti su due righe); tasto "Rot." Auto / Orizzontale / Verticale.
//   0.3 (06/12/2026) schermata d'avvio con il cervello-rete neurale (splash_image.h);
//       fumetti piu' compatti (se ne vedono di piu') e mai con testo che esce; barra di
//       scorrimento della chat; tasto "Salva" che scrive il QSO in un file di testo su SD
//       (/cwsense/qso_AAAAMMGG_HHMM.txt, solo chi trasmette e il testo); il proprio
//       nominativo si imposta toccandolo nella scheda del QSO (non piu' nei tasti).
//   0.4 (11/12/2026) tasto "Vista Chat / Vista Testo": la chat a fumetti si puo'
//       disattivare (nelle chiamate rapide i passaggi si incrociano); in vista testo il
//       QSO scorre come in un decoder classico, con le stesse deduzioni.
// =============================================================================
#include <M5Unified.h>
#include <Wire.h>   // citate qui perche' PlatformIO colleghi le librerie del core usate da M5GFX/M5Unified
#include <SPI.h>
#include <SD.h>
#include "app_config.h"
#include "settings.h"
#include "cw_decoder.h"
#include "cw_brain.h"
#include "mic_audio.h"
#include "splash_image.h"
#include "freertos/queue.h"

static auto &D = M5.Display;
static int SW = 1280, SH = 720;

static cwdec::Decoder dec;
static brain::Brain br;

// ----------------------------------------------------------------------------
//  Pulsanti
// ----------------------------------------------------------------------------
struct Btn { int16_t x, y, w, h; int16_t id; };
#define MAX_BTNS 64
static Btn btns[MAX_BTNS];
static int nBtns = 0;
static void btnReset() { nBtns = 0; }
static void btnAdd(int x, int y, int w, int h, int id) {
  if (nBtns < MAX_BTNS) btns[nBtns++] = { (int16_t) x, (int16_t) y, (int16_t) w, (int16_t) h, (int16_t) id };
}
static int btnHit(int x, int y) {
  for (int i = nBtns - 1; i >= 0; i--)
    if (x >= btns[i].x && x < btns[i].x + btns[i].w && y >= btns[i].y && y < btns[i].y + btns[i].h) return btns[i].id;
  return -1;
}

enum BtnId {
  B_LISTEN = 1, B_DEMO, B_TONE, B_SENS, B_GAIN, B_CHAN, B_NEWQSO, B_CLEAR, B_CALL, B_LANG, B_BRIGHT, B_DOWN, B_ROT, B_SAVE, B_VIEW,
  B_KEY0 = 100, B_KDEL = 200, B_KOK, B_KCANCEL,
};

static void drawButton(int x, int y, int w, int h, const char *label, bool active, const lgfx::IFont *font = &fonts::FreeSansBold9pt7b,
                       uint32_t fg = Col::TEXT) {
  D.fillRoundRect(x, y, w, h, 10, active ? Col::ACCENT_D : Col::PANEL2);
  D.drawRoundRect(x, y, w, h, 10, active ? Col::ACCENT : Col::BORDER);
  D.setFont(font); D.setTextSize(1); D.setTextDatum(textdatum_t::middle_center);
  D.setTextColor(fg, active ? Col::ACCENT_D : Col::PANEL2);
  D.drawString(label, x + w / 2, y + h / 2);
}
static void button(int id, int x, int y, int w, int h, const char *label, bool active = false) {
  drawButton(x, y, w, h, label, active);
  btnAdd(x, y, w, h, id);
}
static void textAt(const char *s, int x, int y, const lgfx::IFont *f, uint32_t fg, uint32_t bg,
                   textdatum_t datum = textdatum_t::top_left) {
  D.setFont(f); D.setTextSize(1); D.setTextDatum(datum); D.setTextColor(fg, bg);
  D.drawString(s, x, y);
}

// ----------------------------------------------------------------------------
//  Disposizione (orizzontale, 1280x720; ruotato di 180 gradi se capovolto)
// ----------------------------------------------------------------------------
// v0.2: misure calcolate da layout() secondo il verso dello schermo.
//  Orizzontale (1280x720): chat a sinistra, scheda del QSO a destra, una riga di tasti.
//  Verticale (720x1280): misure in una riga sotto la barra, chat sopra, scheda del QSO
//  sotto (due colonne, una per stazione), tasti su due righe.
static const int TOP_H = 56;
static bool portrait = false;
static int MET_X = 860, MET_Y = 4;              // misure (WPM, tono, SNR, livello)
static int SCOPE_Y = 60, SCOPE_H = 58;
static int CHAT_X = 0, CHAT_Y = 122, CHAT_W = 860, CHAT_H = 520;
static int CARD_X = 866, CARD_Y = 60, CARD_W = 410, CARD_H = 582;
static int BAR_Y = 648, BAR_H = 66, BAR_ROWS = 1;
static int BUB_MAXW = 600;
static void layout() {
  portrait = SH > SW;
  if (!portrait) {
    MET_X = 860; MET_Y = 4;
    SCOPE_Y = 60; SCOPE_H = 58;
    CHAT_X = 0; CHAT_Y = 122; CHAT_W = 860; CHAT_H = 520;
    CARD_X = 866; CARD_Y = 60; CARD_W = 410; CARD_H = 582;
    BAR_Y = 648; BAR_H = 66; BAR_ROWS = 1;
    BUB_MAXW = 600;
  } else {
    MET_X = 8; MET_Y = TOP_H + 2;
    SCOPE_Y = 108; SCOPE_H = 54;
    CHAT_X = 0; CHAT_Y = 166; CHAT_W = 720; CHAT_H = 704;
    CARD_X = 0; CARD_Y = 874; CARD_W = 720; CARD_H = 248;
    BAR_Y = 1128; BAR_H = 74; BAR_ROWS = 2;
    BUB_MAXW = 560;
  }
}

static M5Canvas chat(&M5.Display);
static M5Canvas card(&M5.Display);
static M5Canvas scope(&M5.Display);
static bool sprOk = false;

enum Screen { SCR_MAIN, SCR_KEYPAD };
static Screen screen = SCR_MAIN;
static uint8_t curRot = 1;
static void makeSprites();
static void applyRotation(bool redraw);
static void drawMain();
static void drawKeypad();

// ----------------------------------------------------------------------------
//  Cuffie / altoparlante (da TABSdr e Suite v2.39): con le cuffie inserite
//  l'amplificatore dell'altoparlante si spegne (espansore 0x43: P1 SPK_EN, P7 HP_DET)
// ----------------------------------------------------------------------------
static const uint8_t IOX1 = 0x43, IOX_OUT = 0x05, IOX_IN = 0x0F;
static bool hpIn = false;
static bool readHeadphones() { return (M5.In_I2C.readRegister8(IOX1, IOX_IN, 400000) & 0x80) != 0; }
static void applySpeakerAmp() {
  if (hpIn) M5.In_I2C.bitOff(IOX1, IOX_OUT, 0x02, 400000);
  else if (M5.Speaker.isEnabled()) M5.In_I2C.bitOn(IOX1, IOX_OUT, 0x02, 400000);
}

// ----------------------------------------------------------------------------
//  Stato dell'ascolto
// ----------------------------------------------------------------------------
static bool settingsDirty = false;
static uint32_t settingsDirtyAt = 0;
static void markDirty() { settingsDirty = true; settingsDirtyAt = millis(); }
static int chatScroll = 0;          // pixel di scorrimento verso il passato (0 = in fondo)
static int chatTotalH = 0;          // altezza di tutti i fumetti (per la barra e il limite)
static int myCallX = -1, myCallY = 0, myCallW = 0;   // zona del proprio nominativo (scheda QSO)
static uint32_t chatDrawnVer = 0xFFFFFFFF, cardDrawnVer = 0xFFFFFFFF;
static char statusMsg[80] = "";
static uint32_t statusCol = Col::DIM;

static void applyDecoderSettings() {
  dec.setSens(S.sens);
  if (S.toneSel == 0) dec.setToneMode(cwdec::Decoder::TONE_AUTO);
  else { dec.setPitch((float) TONE_SEL_HZ[S.toneSel]); dec.setToneMode(cwdec::Decoder::TONE_NEAR); }
  audio::micChanMode = S.micChan;
}

static void setStatus(const char *m, uint32_t c) { strlcpy(statusMsg, m, sizeof(statusMsg)); statusCol = c; }

static void startListen() {
  if (!audio::start(audio::SRC_MIC, S.micMag)) { setStatus(T("Microfono non disponibile", "Microphone not available"), Col::ERR); return; }
  dec.begin(8000.0f, S.toneSel ? (float) TONE_SEL_HZ[S.toneSel] : 700.0f, 20);
  applyDecoderSettings();
  setStatus(T("In ascolto dal microfono", "Listening on the microphone"), Col::OK);
}
static void startDemo() {
  audio::demoSound = S.demoSound;
  audio::start(audio::SRC_DEMO, S.micMag);
  dec.begin(8000.0f, 700.0f, 20);
  applyDecoderSettings();
  br.newQso();
  audio::demoStart("IK1ABC", "F5ROX");
  applySpeakerAmp();
  setStatus(T("Demo: QSO di prova a due stazioni", "Demo: two-station test QSO"), Col::WARN);
}
static void stopAll() {
  audio::stop();
  applySpeakerAmp();
  setStatus(T("Fermo", "Stopped"), Col::DIM);
}

// ----------------------------------------------------------------------------
//  Barra in alto
// ----------------------------------------------------------------------------
static void drawTopBar() {
  D.fillRect(0, 0, SW, TOP_H, Col::PANEL);
  D.drawFastHLine(0, TOP_H - 1, SW, Col::BORDER);
  textAt(APP_NAME, 16, TOP_H / 2, &fonts::FreeSansBold18pt7b, Col::ACCENT, Col::PANEL, textdatum_t::middle_left);
  char v[24]; snprintf(v, sizeof(v), "v%s", APP_VERSION);
  textAt(v, 212, TOP_H / 2 + 6, &fonts::FreeSans9pt7b, Col::DIM, Col::PANEL, textdatum_t::middle_left);
  // stato
  const char *st = audio::source() == audio::SRC_MIC ? T("ASCOLTO", "LISTENING")
                 : audio::source() == audio::SRC_DEMO ? "DEMO" : T("FERMO", "STOPPED");
  uint32_t sc = audio::source() == audio::SRC_MIC ? Col::OK : audio::source() == audio::SRC_DEMO ? Col::WARN : Col::DIM;
  D.fillRoundRect(270, 12, 140, 32, 8, sc);
  textAt(st, 340, 28, &fonts::FreeSansBold9pt7b, Col::BG, sc, textdatum_t::middle_center);
  if (!portrait) textAt(statusMsg, 424, 28, &fonts::FreeSans9pt7b, statusCol, Col::PANEL, textdatum_t::middle_left);
  // batteria e cuffie
  char b[32];
  int lvl = M5.Power.getBatteryLevel();
  snprintf(b, sizeof(b), "%s%d%%", hpIn ? T("cuffie  ", "phones  ") : "", lvl < 0 ? 0 : lvl);
  textAt(b, SW - 16, TOP_H / 2, &fonts::FreeSansBold9pt7b, Col::TEXT, Col::PANEL, textdatum_t::middle_right);
}

// misure del segnale (aggiornate spesso, solo questa parte)
static void drawMeters() {
  uint32_t bg = portrait ? Col::BG : Col::PANEL;
  int mw = portrait ? SW - 16 : 300, mh = portrait ? 46 : TOP_H - 8;
  D.fillRect(MET_X, MET_Y, mw, mh, bg);
  char t[48];
  if (audio::source() != audio::SRC_NONE) {
    snprintf(t, sizeof(t), "%2.0f WPM  %4.0f Hz  %s", dec.wpm(), dec.toneHz(), dec.squelched() ? "--" : "");
    textAt(t, MET_X + 10, MET_Y + 14, &fonts::FreeSansBold9pt7b, Col::TEXT, bg, textdatum_t::middle_left);
    float snr = dec.snrDb();
    snprintf(t, sizeof(t), "SNR %2.0f dB", snr);
    textAt(t, MET_X + 10, MET_Y + 36, &fonts::FreeSans9pt7b, snr > 12 ? Col::OK : (snr > 6 ? Col::WARN : Col::DIM), bg, textdatum_t::middle_left);
    // livello del microfono (barra)
    if (audio::source() == audio::SRC_MIC) {
      float pk = audio::micPeak;
      int w = (int) (pk * 3.0f * 120); if (w > 120) w = 120;
      D.drawRect(MET_X + 130, MET_Y + 30, 122, 12, Col::BORDER);
      D.fillRect(MET_X + 131, MET_Y + 31, w, 10, pk > 0.30f ? Col::ERR : (pk > 0.02f ? Col::OK : Col::DIM));
    }
  }
  if (portrait) textAt(statusMsg, MET_X + 270, MET_Y + 24, &fonts::FreeSans9pt7b, statusCol, bg, textdatum_t::middle_left);
}

// ----------------------------------------------------------------------------
//  Oscilloscopio dell'inviluppo (ultimi ~2,5 s): inviluppo, soglia, tasto
// ----------------------------------------------------------------------------
static void drawScope() {
  if (!sprOk) return;
  const int W = CHAT_W, H = SCOPE_H;
  scope.fillScreen(Col::PANEL);
  uint32_t n = dec.histCount;
  int pts = W;
  for (int x = 0; x < pts; x++) {
    int32_t idx = (int32_t) n - pts + x;
    if (idx < 0) continue;
    const auto &h = dec.hist[idx % cwdec::Decoder::HIST];
    int ye = H - 2 - (h.env * (H - 4) / 255);
    int yt = H - 2 - (h.thr * (H - 4) / 255);
    if (h.key) scope.drawFastVLine(x, 2, H - 4, 0x1E4A66);
    scope.drawPixel(x, yt, Col::WARN);
    scope.drawFastVLine(x, ye, H - 2 - ye, h.key ? Col::OK : Col::DIM);
  }
  // segni del carattere in corso
  const char *pt = dec.partial();
  if (pt && pt[0]) {
    scope.setFont(&fonts::FreeSansBold12pt7b); scope.setTextDatum(textdatum_t::top_right);
    scope.setTextColor(Col::CALL, Col::PANEL);
    scope.drawString(pt, W - 8, 4);
  }
  scope.pushSprite(CHAT_X, SCOPE_Y);
}

// ----------------------------------------------------------------------------
//  Chat: un fumetto per passaggio, stazione 0 a sinistra, stazione 1 a destra
// ----------------------------------------------------------------------------
struct BubbleHit { int16_t x, y, w, h; int16_t msg; };
static BubbleHit hits[brain::MAXM];
static int nHits = 0;
static const lgfx::IFont *CHAT_FONT = &fonts::FreeSansBold12pt7b;
static const lgfx::IFont *HDR_FONT = &fonts::FreeSans9pt7b;
// v0.3: fumetti piu' compatti (richiesta dell'utente: troppo distanziati, se ne vedevano pochi)
static const int BUB_PAD = 8, LINE_H = 27, HDR_H = 18, BUB_GAP = 4;

static uint32_t wordColor(const brain::Word &w) {
  switch (w.kind) {
    case brain::K_CALL: return Col::CALL;
    case brain::K_MYCALL: return Col::MYCALL;
    case brain::K_RST: return Col::RST;
    case brain::K_KEY: case brain::K_PROSIGN: return Col::KEY;
    case brain::K_INFOLBL: return Col::DIM;
    case brain::K_INFO: return Col::INFO;
    case brain::K_REF: case brain::K_LOC: return Col::REF;
    case brain::K_UNK: return Col::ERR;
    default: return Col::TEXT;
  }
}

// misura (e se draw=true disegna) il testo di un passaggio in una larghezza massima.
// Ritorna il numero di righe; *usedW = larghezza della riga piu' lunga.
static int layoutText(brain::Msg &g, int x0, int y0, int maxW, bool draw, int *usedW, uint32_t bg) {
  chat.setFont(CHAT_FONT);
  int spaceW = chat.textWidth(" ");
  int x = 0, lines = 1, maxLine = 0;
  auto put = [&](const char *t0, uint32_t col, bool underline) {
    // una parola piu' larga del fumetto si accorcia (v0.3)
    char t[48];
    strlcpy(t, t0, sizeof(t));
    while (strlen(t) > 2 && chat.textWidth(t) > maxW) t[strlen(t) - 1] = 0;
    int w = chat.textWidth(t);
    if (x > 0 && x + w > maxW) { lines++; x = 0; }
    if (draw) {
      int yy = y0 + (lines - 1) * LINE_H;
      chat.setTextColor(col, bg);
      chat.setTextDatum(textdatum_t::top_left);
      chat.drawString(t, x0 + x, yy);
      if (underline) chat.drawFastHLine(x0 + x, yy + LINE_H - 5, w, Col::CORR);
    }
    x += w;
    if (x > maxLine) maxLine = x;
    x += spaceW;
  };
  for (int j = 0; j < g.nw; j++) put(g.w[j].t, wordColor(g.w[j]), g.w[j].flags & brain::WF_CORR);
  if (g.open) {
    char cur[48];
    snprintf(cur, sizeof(cur), "%s_", g.cur);
    put(cur, Col::DIM, false);
  }
  *usedW = maxLine < 60 ? 60 : maxLine;
  return lines;
}

static int bubbleHeight(brain::Msg &g, int *textW) {
  if (g.divider) return 34;
  int lines = layoutText(g, 0, 0, BUB_MAXW - 2 * BUB_PAD, false, textW, 0);
  return HDR_H + lines * LINE_H + 2 * BUB_PAD - 2 + (g.qsoStart ? 34 : 0);
}

static void drawDivider(int y, const char *txt) {
  chat.drawFastHLine(20, y + 16, CHAT_W - 40, Col::BORDER);
  chat.setFont(HDR_FONT); chat.setTextDatum(textdatum_t::middle_center);
  int w = chat.textWidth(txt) + 24;
  chat.fillRect(CHAT_W / 2 - w / 2, y + 6, w, 22, Col::BG);
  chat.setTextColor(Col::DIM, Col::BG);
  chat.drawString(txt, CHAT_W / 2, y + 17);
}

// v0.3: barra di scorrimento (quanto c'e' sopra e sotto quello che si vede) e tasto
// "v" per tornare in fondo. v0.4: in comune tra vista a chat e vista testo.
static void drawScrollUi(int total) {
  chatTotalH = total;
  if (total > CHAT_H) {
    int barH = CHAT_H * CHAT_H / total; if (barH < 30) barH = 30;
    int maxScroll = total - CHAT_H;
    int sc = chatScroll > maxScroll ? maxScroll : chatScroll;
    int barY = (CHAT_H - barH) - (int) ((long) (CHAT_H - barH) * sc / maxScroll);
    chat.fillRoundRect(CHAT_W - 6, 2, 4, CHAT_H - 4, 2, Col::PANEL);
    chat.fillRoundRect(CHAT_W - 6, barY, 4, barH, 2, Col::DIM);
  }
  if (chatScroll > 0) {   // si sta guardando il passato: tasto per tornare in fondo
    chat.fillRoundRect(CHAT_W - 70, CHAT_H - 62, 56, 50, 12, Col::ACCENT_D);
    chat.setFont(&fonts::FreeSansBold12pt7b); chat.setTextDatum(textdatum_t::middle_center); chat.setTextColor(Col::TEXT, Col::ACCENT_D);
    chat.drawString("v", CHAT_W - 42, CHAT_H - 38);
  }
}

// v0.4: vista testo (richiesta dell'utente: nelle chiamate rapide i passaggi delle due
// stazioni si incrociano e i fumetti diventano confusi). Testo decodificato di seguito,
// come un decoder classico: ogni passaggio su una riga nuova, parole colorate e
// correzioni sottolineate come nella chat, senza fumetti ne' assegnazione alle stazioni.
// Le deduzioni (scheda del QSO) restano attive.
static void drawTextView() {
  chat.fillScreen(Col::BG);
  nHits = 0;
  const int maxW = CHAT_W - 40;
  int total = 6, tw;
  for (int i = 0; i < br.count; i++) {
    brain::Msg &g = br.at(i);
    total += (g.divider || g.qsoStart) ? 34 : 0;
    if (!g.divider) total += layoutText(g, 0, 0, maxW, false, &tw, 0) * LINE_H + 6;
  }
  int y = CHAT_H - 6 + chatScroll;
  for (int i = br.count - 1; i >= 0 && y > 0; i--) {
    brain::Msg &g = br.at(i);
    if (!g.divider) {
      int h = layoutText(g, 0, 0, maxW, false, &tw, 0) * LINE_H + 6;
      y -= h;
      if (y < CHAT_H) layoutText(g, 16, y, maxW, true, &tw, Col::BG);
    }
    if (g.divider || g.qsoStart) { y -= 34; if (y < CHAT_H) drawDivider(y, T("nuovo QSO", "new QSO")); }
  }
  if (br.count == 0) {
    chat.setFont(&fonts::FreeSans12pt7b); chat.setTextDatum(textdatum_t::middle_center); chat.setTextColor(Col::DIM, Col::BG);
    chat.drawString(T("Premi Ascolta e avvicina il Tab5 all'altoparlante della radio.", "Press Listen and hold the Tab5 near the radio's speaker."), CHAT_W / 2, CHAT_H / 2);
  }
  drawScrollUi(total);
  chat.pushSprite(CHAT_X, CHAT_Y);
}

static void drawChat() {
  if (!sprOk) return;
  if (!S.chatView) { drawTextView(); return; }
  chat.fillScreen(Col::BG);
  nHits = 0;
  int y = CHAT_H - 6 + chatScroll;
  for (int i = br.count - 1; i >= 0 && y > 0; i--) {
    brain::Msg &g = br.at(i);
    int tw = 0;
    int h = bubbleHeight(g, &tw);
    y -= h;
    if (y > CHAT_H) { y -= BUB_GAP; continue; }
    if (g.divider) { drawDivider(y, T("nuovo QSO", "new QSO")); y -= BUB_GAP; continue; }
    int by = y;
    if (g.qsoStart) { drawDivider(by, T("nuovo QSO", "new QSO")); by += 34; }
    // intestazione: chi trasmette e quanto ne siamo sicuri
    char hdr[64];
    const char *who = g.speaker[0] ? g.speaker : (g.side >= 0 && br.st[g.side].call.n ? br.st[g.side].call.v : "?");
    if (g.side < 0) snprintf(hdr, sizeof(hdr), "%s", g.open ? T("in ascolto...", "listening...") : T("? stazione incerta", "? unsure station"));
    else if (g.manual) snprintf(hdr, sizeof(hdr), "%s  (%s)", who, T("a mano", "manual"));
    else snprintf(hdr, sizeof(hdr), "%s  %d%%", who, g.conf);
    if (g.nFeat) {
      char f[32]; snprintf(f, sizeof(f), "   %.0f Hz  %.0f WPM", g.tone(), g.wpm());
      strlcat(hdr, f, sizeof(hdr));
    }
    // v0.3: il fumetto e' largo quanto il piu' largo tra testo e intestazione (prima solo il
    // testo: sui passaggi corti, es. "73 TU", l'intestazione usciva dal fumetto)
    chat.setFont(HDR_FONT);
    int hw = chat.textWidth(hdr);
    int bw = (tw > hw ? tw : hw) + 2 * BUB_PAD;
    if (bw < 120) bw = 120;
    if (bw > CHAT_W - 24) bw = CHAT_W - 24;
    int bh = h - (g.qsoStart ? 34 : 0);
    int bx;
    uint32_t bg, border, hdrCol;
    if (g.side == 0) { bx = 12; bg = 0x14283A; border = Col::ACCENT; hdrCol = Col::ACCENT; }
    else if (g.side == 1) { bx = CHAT_W - 12 - bw; bg = 0x33230F; border = Col::ACCENT2; hdrCol = Col::ACCENT2; }
    else { bx = (CHAT_W - bw) / 2; bg = Col::PANEL; border = Col::BORDER; hdrCol = Col::DIM; }
    chat.fillRoundRect(bx, by, bw, bh, 14, bg);
    chat.drawRoundRect(bx, by, bw, bh, 14, border);
    if (g.open) chat.drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 13, border);
    // tutto quello che segue resta dentro il fumetto (anche una parola lunghissima)
    chat.setClipRect(bx + 2, by + 2, bw - 4, bh - 4);
    chat.setFont(HDR_FONT); chat.setTextDatum(textdatum_t::top_left); chat.setTextColor(hdrCol, bg);
    chat.drawString(hdr, bx + BUB_PAD, by + 4);
    int dummy;
    layoutText(g, bx + BUB_PAD, by + HDR_H + 2, BUB_MAXW - 2 * BUB_PAD, true, &dummy, bg);
    chat.clearClipRect();
    if (nHits < brain::MAXM && by < CHAT_H && by + bh > 0) hits[nHits++] = { (int16_t) bx, (int16_t) (by + CHAT_Y), (int16_t) bw, (int16_t) bh, (int16_t) i };
    y -= BUB_GAP;
  }
  if (br.count == 0) {
    chat.setFont(&fonts::FreeSans12pt7b); chat.setTextDatum(textdatum_t::middle_center); chat.setTextColor(Col::DIM, Col::BG);
    chat.drawString(T("Premi Ascolta e avvicina il Tab5 all'altoparlante della radio,", "Press Listen and hold the Tab5 near the radio's speaker,"), CHAT_W / 2, CHAT_H / 2 - 20);
    chat.drawString(T("oppure prova la Demo.", "or try the Demo."), CHAT_W / 2, CHAT_H / 2 + 14);
  }
  int total = 6;
  for (int i = 0; i < br.count; i++) { int tw2; total += bubbleHeight(br.at(i), &tw2) + BUB_GAP; }
  drawScrollUi(total);
  chat.pushSprite(CHAT_X, CHAT_Y);
}

// ----------------------------------------------------------------------------
//  Scheda del QSO: cosa e' stato dedotto di ciascuna stazione
// ----------------------------------------------------------------------------
static void cardField(int x, int &y, const char *label, const brain::Field &f, uint32_t col) {
  card.setFont(HDR_FONT); card.setTextDatum(textdatum_t::top_left); card.setTextColor(Col::DIM, Col::PANEL);
  card.drawString(label, x, y + 6);
  card.setFont(&fonts::FreeSansBold12pt7b);
  card.setTextColor(f.n ? col : Col::BORDER, Col::PANEL);
  card.drawString(f.n ? f.v : "-", x + 92, y + 2);
  if (f.n) {
    char c[8]; snprintf(c, sizeof(c), "%d%%", f.conf());
    card.setFont(HDR_FONT); card.setTextDatum(textdatum_t::top_right);
    card.setTextColor(f.conf() >= 80 ? Col::OK : (f.conf() >= 55 ? Col::WARN : Col::DIM), Col::PANEL);
    card.drawString(c, CARD_W - 18, y + 6);
  }
  y += 30;
}

static void drawStationCard(int s, int y0) {
  const brain::Station &S2 = br.st[s];
  uint32_t ac = s == 0 ? Col::ACCENT : Col::ACCENT2;
  card.fillRoundRect(8, y0, CARD_W - 16, 228, 12, Col::PANEL);
  card.drawRoundRect(8, y0, CARD_W - 16, 228, 12, ac);
  card.setFont(&fonts::FreeSansBold9pt7b); card.setTextDatum(textdatum_t::top_left); card.setTextColor(ac, Col::PANEL);
  card.drawString(s == 0 ? T("< STAZIONE A SINISTRA", "< LEFT STATION") : T("STAZIONE A DESTRA >", "RIGHT STATION >"), 22, y0 + 8);
  int y = y0 + 32;
  cardField(22, y, T("Nominativo", "Callsign"), S2.call, Col::CALL);
  cardField(22, y, T("Nome", "Name"), S2.name, Col::INFO);
  cardField(22, y, "QTH", S2.qth, Col::INFO);
  cardField(22, y, T("RST dato", "RST sent"), S2.rst, Col::RST);
  cardField(22, y, T("Riferim.", "Ref."), S2.ref, Col::REF);
  if (S2.loc.n) cardField(22, y, "Loc", S2.loc, Col::REF);
  if (S2.nProf) {
    char t[64]; snprintf(t, sizeof(t), T("segnale: %.0f Hz  %.0f WPM  (%d passaggi)", "signal: %.0f Hz  %.0f WPM  (%d overs)"), S2.tone, S2.wpm, S2.msgs);
    card.setFont(HDR_FONT); card.setTextDatum(textdatum_t::top_left); card.setTextColor(Col::DIM, Col::PANEL);
    card.drawString(t, 22, y0 + 200);
  }
}

// v0.3: il proprio nominativo in alto a destra nella scheda del QSO; toccandolo si cambia.
// Serve al motore: il proprio nominativo viene evidenziato in arancione, corretto anche se
// decodificato con un errore e riconosciuto quando qualcuno chiama proprio te.
static void drawMyCall() {
  char t[40];
  snprintf(t, sizeof(t), "%s %s", T("Io:", "Me:"), S.callsign.length() ? S.callsign.c_str() : T("tocca per inserire", "tap to set"));
  card.setFont(&fonts::FreeSansBold9pt7b);
  int w = card.textWidth(t) + 20;
  card.fillRoundRect(CARD_W - w - 8, 6, w, 28, 8, Col::PANEL2);
  card.drawRoundRect(CARD_W - w - 8, 6, w, 28, 8, Col::MYCALL);
  card.setTextDatum(textdatum_t::middle_center); card.setTextColor(Col::MYCALL, Col::PANEL2);
  card.drawString(t, CARD_W - w / 2 - 8, 20);
  myCallX = CARD_X + CARD_W - w - 8; myCallY = CARD_Y + 6; myCallW = w;
}

// verticale: le due stazioni affiancate, una colonna ciascuna
static void drawStationColumn(int s, int x0, int w) {
  const brain::Station &S2 = br.st[s];
  uint32_t ac = s == 0 ? Col::ACCENT : Col::ACCENT2;
  card.fillRoundRect(x0, 40, w, CARD_H - 44, 12, Col::PANEL);
  card.drawRoundRect(x0, 40, w, CARD_H - 44, 12, ac);
  card.setFont(&fonts::FreeSansBold9pt7b); card.setTextDatum(textdatum_t::top_left); card.setTextColor(ac, Col::PANEL);
  card.drawString(s == 0 ? T("< SINISTRA", "< LEFT") : T("DESTRA >", "RIGHT >"), x0 + 12, 48);
  const brain::Field *F[5] = {&S2.call, &S2.name, &S2.qth, &S2.rst, &S2.ref};
  const char *L[5] = {T("Nom.", "Call"), T("Nome", "Name"), "QTH", "RST", T("Rif.", "Ref.")};
  uint32_t C[5] = {Col::CALL, Col::INFO, Col::INFO, Col::RST, Col::REF};
  int y = 72;
  for (int i = 0; i < 5; i++) {
    card.setFont(HDR_FONT); card.setTextDatum(textdatum_t::top_left); card.setTextColor(Col::DIM, Col::PANEL);
    card.drawString(L[i], x0 + 12, y + 6);
    card.setFont(&fonts::FreeSansBold12pt7b); card.setTextColor(F[i]->n ? C[i] : Col::BORDER, Col::PANEL);
    card.drawString(F[i]->n ? F[i]->v : "-", x0 + 70, y + 2);
    if (F[i]->n) {
      char c[8]; snprintf(c, sizeof(c), "%d%%", F[i]->conf());
      card.setFont(HDR_FONT); card.setTextDatum(textdatum_t::top_right);
      card.setTextColor(F[i]->conf() >= 80 ? Col::OK : (F[i]->conf() >= 55 ? Col::WARN : Col::DIM), Col::PANEL);
      card.drawString(c, x0 + w - 10, y + 6);
    }
    y += 34;
  }
}

static void drawCard() {
  if (!sprOk) return;
  card.fillScreen(Col::BG);
  if (portrait) {
    card.setFont(&fonts::FreeSansBold12pt7b); card.setTextDatum(textdatum_t::top_left); card.setTextColor(Col::TEXT, Col::BG);
    card.drawString("QSO", 12, 8);
    const char *ph = br.phaseName(langEn());
    card.setFont(&fonts::FreeSansBold9pt7b);
    int pw = card.textWidth(ph) + 24;
    uint32_t pc = br.phase == brain::PH_BYE ? Col::OK : (br.phase == brain::PH_EXCH ? Col::INFO : (br.phase == brain::PH_NONE ? Col::BORDER : Col::ACCENT));
    card.fillRoundRect(80, 6, pw, 28, 8, pc);
    card.setTextDatum(textdatum_t::middle_center); card.setTextColor(Col::BG, pc);
    card.drawString(ph, 80 + pw / 2, 20);
    drawMyCall();
    int w = (CARD_W - 24) / 2;
    drawStationColumn(0, 8, w);
    drawStationColumn(1, 16 + w, w);
    card.pushSprite(CARD_X, CARD_Y);
    return;
  }
  card.setFont(&fonts::FreeSansBold12pt7b); card.setTextDatum(textdatum_t::top_left); card.setTextColor(Col::TEXT, Col::BG);
  card.drawString("QSO", 12, 8);
  const char *ph = br.phaseName(langEn());
  card.setFont(&fonts::FreeSansBold9pt7b);
  int pw = card.textWidth(ph) + 24;
  uint32_t pc = br.phase == brain::PH_BYE ? Col::OK : (br.phase == brain::PH_EXCH ? Col::INFO : (br.phase == brain::PH_NONE ? Col::BORDER : Col::ACCENT));
  card.fillRoundRect(80, 6, pw, 28, 8, pc);
  card.setTextDatum(textdatum_t::middle_center); card.setTextColor(Col::BG, pc);
  card.drawString(ph, 80 + pw / 2, 20);
  drawMyCall();
  drawStationCard(0, 44);
  drawStationCard(1, 282);
  // legenda e suggerimento
  card.setFont(HDR_FONT); card.setTextDatum(textdatum_t::top_left);
  card.setTextColor(Col::DIM, Col::BG);
  card.drawString(T("Tocca un fumetto per spostarlo", "Tap a bubble to move it"), 12, 520);
  card.drawString(T("(sinistra / destra / incerto)", "(left / right / unsure)"), 12, 540);
  card.setTextColor(Col::CORR, Col::BG);
  card.drawString(T("sottolineato = corretto dal contesto", "underlined = fixed from context"), 12, 560);
  card.pushSprite(CARD_X, CARD_Y);
}

// ----------------------------------------------------------------------------
//  Barra dei tasti
// ----------------------------------------------------------------------------
static void drawBar() {
  D.fillRect(0, BAR_Y - 4, SW, SH - BAR_Y + 4, Col::BG);
  btnReset();
  const int n = 13, gap = 6;
  int perRow = (n + BAR_ROWS - 1) / BAR_ROWS;
  int w = (SW - 12 - gap * (perRow - 1)) / perRow, x = 6, h = BAR_H - 6, y = BAR_Y;
  int col = 0;
  // dopo ogni tasto: avanti nella riga, o a capo sulla riga successiva
  auto next = [&]() { x += w + gap; if (++col >= perRow) { col = 0; x = 6; y += BAR_H; } };
  char t[32];
  bool listening = audio::source() == audio::SRC_MIC;
  button(B_LISTEN, x, y, w, h, listening ? T("Ferma", "Stop") : T("Ascolta", "Listen"), listening); next();
  button(B_DEMO, x, y, w, h, "Demo", audio::source() == audio::SRC_DEMO); next();
  if (S.toneSel == 0) snprintf(t, sizeof(t), T("Tono Auto", "Tone Auto")); else snprintf(t, sizeof(t), T("Tono %d", "Tone %d"), TONE_SEL_HZ[S.toneSel]);
  button(B_TONE, x, y, w, h, t); next();
  snprintf(t, sizeof(t), T("Sens. %d", "Sens. %d"), S.sens);
  button(B_SENS, x, y, w, h, t); next();
  snprintf(t, sizeof(t), T("Mic x%d", "Mic x%d"), S.micMag);
  button(B_GAIN, x, y, w, h, t); next();
  // v0.4: etichette piu' corte (13 tasti in una riga in orizzontale)
  static const char *CH_IT[4] = {"Mic migl.", "Mic sin.", "Mic des.", "Mic L+R"};
  static const char *CH_EN[4] = {"Best mic", "Left mic", "Right mic", "Mic L+R"};
  button(B_CHAN, x, y, w, h, langEn() ? CH_EN[S.micChan] : CH_IT[S.micChan]); next();
  button(B_NEWQSO, x, y, w, h, T("Nuovo QSO", "New QSO")); next();
  button(B_CLEAR, x, y, w, h, T("Pulisci", "Clear")); next();
  button(B_SAVE, x, y, w, h, T("Salva QSO", "Save QSO")); next();
  button(B_VIEW, x, y, w, h, S.chatView ? T("Vista Chat", "Chat") : T("Vista Testo", "Text"), !S.chatView); next();
  button(B_BRIGHT, x, y, w, h, T("Lumin.", "Bright")); next();
  button(B_ROT, x, y, w, h, S.rotMode == 0 ? T("Rot. Auto", "Rot. Auto") : (S.rotMode == 1 ? T("Orizz.", "Landsc.") : T("Vert.", "Portrait"))); next();
  button(B_LANG, x, y, w, h, langEn() ? "EN" : "IT");
}

// v0.3: salva il QSO in un file di testo sulla SD: solo chi trasmette e il testo
// decodificato (niente percentuali, toni, velocita'). Una riga per passaggio.
static void saveQso() {
  if (!S.sdOk) { setStatus(T("SD non trovata: impossibile salvare", "No SD card: cannot save"), Col::ERR); return; }
  if (br.count == 0) { setStatus(T("Niente da salvare", "Nothing to save"), Col::WARN); return; }
  if (!SD.exists("/cwsense")) SD.mkdir("/cwsense");
  char path[64];
  auto dt = M5.Rtc.getDateTime();
  bool rtcOk = M5.Rtc.isEnabled() && dt.date.year >= 2024;
  if (rtcOk) snprintf(path, sizeof(path), "/cwsense/qso_%04d%02d%02d_%02d%02d.txt", dt.date.year, dt.date.month, dt.date.date, dt.time.hours, dt.time.minutes);
  else {
    int n = 1;
    do { snprintf(path, sizeof(path), "/cwsense/qso_%03d.txt", n++); } while (SD.exists(path) && n < 999);
  }
  File f = SD.open(path, FILE_WRITE);
  if (!f) { setStatus(T("Errore di scrittura su SD", "SD write error"), Col::ERR); return; }
  if (rtcOk) f.printf("CW Sense - %02d/%02d/%04d %02d:%02d\n\n", dt.date.date, dt.date.month, dt.date.year, dt.time.hours, dt.time.minutes);
  for (int i = 0; i < br.count; i++) {
    brain::Msg &g = br.at(i);
    if (g.divider || g.qsoStart) f.print("\n--- nuovo QSO / new QSO ---\n\n");
    if (g.divider || g.nw == 0) continue;
    const char *who = g.speaker[0] ? g.speaker : (g.side >= 0 && br.st[g.side].call.n ? br.st[g.side].call.v : "?");
    f.printf("%s: ", who);
    for (int j = 0; j < g.nw; j++) f.printf(j ? " %s" : "%s", g.w[j].t);
    f.print("\n");
  }
  f.close();
  char m[96]; snprintf(m, sizeof(m), "%s %s", T("Salvato:", "Saved:"), path);
  setStatus(m, Col::OK);
}

static void drawMain() {
  D.fillScreen(Col::BG);
  drawTopBar();
  drawMeters();
  chatDrawnVer = cardDrawnVer = 0xFFFFFFFF;
  drawScope();
  drawChat(); chatDrawnVer = br.version;
  drawCard(); cardDrawnVer = br.version;
  drawBar();
}

// ----------------------------------------------------------------------------
//  Tastiera per il nominativo
// ----------------------------------------------------------------------------
static char kpBuf[16] = "";
static const char *KP_ROWS[] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL/", "ZXCVBNM" };

static void drawKeypad() {
  D.fillScreen(Col::BG);
  btnReset();
  textAt(T("Il tuo nominativo (evidenziato e usato per le deduzioni)", "Your callsign (highlighted and used for deductions)"), SW / 2, 40,
         &fonts::FreeSansBold12pt7b, Col::TEXT, Col::BG, textdatum_t::middle_center);
  D.fillRoundRect(SW / 2 - 300, 80, 600, 70, 12, Col::PANEL2);
  D.drawRoundRect(SW / 2 - 300, 80, 600, 70, 12, Col::ACCENT);
  textAt(kpBuf[0] ? kpBuf : "_", SW / 2, 115, &fonts::FreeSansBold24pt7b, Col::CALL, Col::PANEL2, textdatum_t::middle_center);
  const int gap = 10, kh = 86;
  const int kw = (SW - 40 - 9 * gap) / 10 > 104 ? 104 : (SW - 40 - 9 * gap) / 10;
  for (int r = 0; r < 4; r++) {
    int len = strlen(KP_ROWS[r]);
    int x0 = (SW - (len * kw + (len - 1) * gap)) / 2;
    for (int c = 0; c < len; c++) {
      char l[2] = { KP_ROWS[r][c], 0 };
      button(B_KEY0 + (uint8_t) KP_ROWS[r][c], x0 + c * (kw + gap), 176 + r * (kh + gap), kw, kh, l);
    }
  }
  int bw3 = (SW - 80) / 3 > 260 ? 260 : (SW - 80) / 3, bx3 = (SW - 3 * bw3 - 40) / 2;
  button(B_KDEL, bx3, 176 + 4 * (kh + gap), bw3, kh, T("Cancella", "Delete"));
  button(B_KCANCEL, bx3 + bw3 + 20, 176 + 4 * (kh + gap), bw3, kh, T("Annulla", "Cancel"));
  button(B_KOK, bx3 + 2 * (bw3 + 20), 176 + 4 * (kh + gap), bw3, kh, "OK", true);
}

static void keypadTouch(int id) {
  if (id >= B_KEY0 && id < B_KEY0 + 100) {
    size_t l = strlen(kpBuf);
    if (l < sizeof(kpBuf) - 1) { kpBuf[l] = (char) (id - B_KEY0); kpBuf[l + 1] = 0; }
    D.fillRoundRect(SW / 2 - 298, 82, 596, 66, 11, Col::PANEL2);
    textAt(kpBuf, SW / 2, 115, &fonts::FreeSansBold24pt7b, Col::CALL, Col::PANEL2, textdatum_t::middle_center);
  } else if (id == B_KDEL) {
    size_t l = strlen(kpBuf);
    if (l) kpBuf[l - 1] = 0;
    D.fillRoundRect(SW / 2 - 298, 82, 596, 66, 11, Col::PANEL2);
    textAt(kpBuf[0] ? kpBuf : "_", SW / 2, 115, &fonts::FreeSansBold24pt7b, Col::CALL, Col::PANEL2, textdatum_t::middle_center);
  } else if (id == B_KOK) {
    S.callsign = kpBuf;
    br.setMyCall(kpBuf);
    markDirty();
    screen = SCR_MAIN; drawMain();
  } else if (id == B_KCANCEL) {
    screen = SCR_MAIN; drawMain();
  }
}

// ----------------------------------------------------------------------------
//  Tocchi nella schermata principale
// ----------------------------------------------------------------------------
static int dragY0 = -1, dragScroll0 = 0;
static bool dragged = false;

static void mainTouch(const TouchDetail &t) {
  bool inChat = t.x >= CHAT_X && t.x < CHAT_X + CHAT_W && t.y >= CHAT_Y && t.y < CHAT_Y + CHAT_H;
  if (t.wasPressed()) {
    dragged = false;
    if (inChat) { dragY0 = t.y; dragScroll0 = chatScroll; return; }
    dragY0 = -1;
    int id = btnHit(t.x, t.y);
    if (id < 0 && myCallX >= 0 && t.x >= myCallX && t.x < myCallX + myCallW && t.y >= myCallY && t.y < myCallY + 28) id = B_CALL;
    switch (id) {
      case B_LISTEN: if (audio::source() == audio::SRC_MIC) stopAll(); else startListen(); drawTopBar(); drawBar(); break;
      case B_DEMO: if (audio::source() == audio::SRC_DEMO) stopAll(); else startDemo(); drawTopBar(); drawBar(); break;
      case B_TONE: S.toneSel = (S.toneSel + 1) % 4; applyDecoderSettings(); markDirty(); drawBar(); break;
      case B_SENS: S.sens = S.sens >= 9 ? 1 : S.sens + 1; applyDecoderSettings(); markDirty(); drawBar(); break;
      case B_GAIN:
        S.micMag = S.micMag >= 8 ? 1 : S.micMag * 2; markDirty();
        if (audio::source() == audio::SRC_MIC) { audio::stop(); startListen(); }
        drawBar(); break;
      case B_CHAN: S.micChan = (S.micChan + 1) % 4; applyDecoderSettings(); audio::micChan = -1; markDirty(); drawBar(); break;
      case B_NEWQSO: br.newQso(); chatScroll = 0; break;
      case B_CLEAR: br.reset(); chatScroll = 0; break;
      case B_CALL: strlcpy(kpBuf, S.callsign.c_str(), sizeof(kpBuf)); screen = SCR_KEYPAD; drawKeypad(); break;
      case B_SAVE: saveQso(); drawTopBar(); break;
      case B_VIEW: S.chatView = !S.chatView; markDirty(); chatScroll = 0; chatDrawnVer = 0xFFFFFFFF; drawBar(); break;
      case B_BRIGHT: {
        static const uint8_t L[5] = {3, 26, 64, 140, 255};
        int i = 0; while (i < 5 && L[i] <= S.bright + 1) i++;
        S.bright = L[i % 5]; D.setBrightness(S.bright); markDirty(); break;
      }
      case B_ROT: S.rotMode = (S.rotMode + 1) % 3; markDirty(); applyRotation(true); break;
      case B_LANG: langEn() = !langEn(); S.lang = langEn() ? 1 : 0; markDirty(); drawMain(); break;
      default: break;
    }
    return;
  }
  if (t.isPressed() && dragY0 >= 0) {
    int dy = t.y - dragY0;
    if (abs(dy) > 12) dragged = true;
    if (dragged) {
      chatScroll = dragScroll0 + dy;
      if (chatScroll < 0) chatScroll = 0;
      int maxScroll = chatTotalH - CHAT_H; if (maxScroll < 0) maxScroll = 0;
      if (chatScroll > maxScroll) chatScroll = maxScroll;
      chatDrawnVer = 0xFFFFFFFF;
    }
    return;
  }
  if (t.wasReleased() && dragY0 >= 0) {
    if (!dragged) {
      // tasto "torna in fondo"
      if (chatScroll > 0 && t.x > CHAT_W - 74 && t.y > CHAT_Y + CHAT_H - 66) { chatScroll = 0; chatDrawnVer = 0xFFFFFFFF; }
      else
        for (int i = 0; i < nHits; i++)
          if (t.x >= hits[i].x && t.x < hits[i].x + hits[i].w && t.y >= hits[i].y && t.y < hits[i].y + hits[i].h) {
            br.cycleSide(hits[i].msg);
            break;
          }
    }
    dragY0 = -1;
  }
}

// ----------------------------------------------------------------------------
//  Touch in un task separato (come in Suite e TABSdr)
// ----------------------------------------------------------------------------
static QueueHandle_t touchQ = nullptr;
static void touchTask(void *) {
  int16_t lx = -1, ly = -1;
  uint32_t lastMove = 0;
  for (;;) {
    M5.update();
    auto d = M5.Touch.getDetail();
    TouchDetail e;
    if (d.wasPressed()) { e = { 1, (int16_t) d.x, (int16_t) d.y }; xQueueSend(touchQ, &e, 0); lx = d.x; ly = d.y; }
    else if (d.wasReleased()) { e = { 3, (int16_t) d.x, (int16_t) d.y }; xQueueSend(touchQ, &e, 0); }
    else if (d.isPressed() && (d.x != lx || d.y != ly) && millis() - lastMove > 30) {
      e = { 2, (int16_t) d.x, (int16_t) d.y }; xQueueSend(touchQ, &e, 0); lx = d.x; ly = d.y; lastMove = millis();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// rotazione dal giroscopio/accelerometro (BMI270), stessa regola di Suite e TABSdr:
// 1 = orizzontale dritto, 3 = orizzontale capovolto, 0 / 2 = verticale
static uint8_t imuRot(uint8_t current) {
  if (!M5.Imu.isEnabled()) return current;
  M5.Imu.update();
  auto d = M5.Imu.getImuData();
  float ax = d.accel.x, ay = d.accel.y;
  if (fabsf(ax) < 0.5f && fabsf(ay) < 0.5f) return current;   // quasi in piano: resta com'e'
  if (fabsf(ax) > fabsf(ay)) return (ax > 0) ? 3 : 1;
  return (ay > 0) ? 0 : 2;
}
// verso voluto: automatico, oppure fisso orizzontale / verticale
static uint8_t wantedRot() {
  if (S.rotMode == 1) return (curRot == 3) ? 3 : 1;
  if (S.rotMode == 2) return (curRot == 0 || curRot == 2) ? curRot : 0;
  return imuRot(curRot);
}
static void applyRotation(bool redraw) {
  curRot = wantedRot();
  D.setRotation(curRot);
  SW = D.width(); SH = D.height();
  bool wasPortrait = portrait;
  layout();
  if (wasPortrait != portrait || !sprOk) makeSprites();
  chatScroll = 0;
  if (redraw) { if (screen == SCR_KEYPAD) drawKeypad(); else drawMain(); }
}

// ----------------------------------------------------------------------------
//  Audio -> decoder -> motore
// ----------------------------------------------------------------------------
static void pumpAudio() {
  int16_t buf[256];
  int guard = 0;
  while (guard++ < 24) {
    int n = audio::pull(buf, 256);
    if (n <= 0) break;
    dec.process(buf, n);
    cwdec::Decoder::Ev e;
    uint32_t now = millis();
    while (dec.readEv(e)) br.feed(e, now);
  }
  br.tick(millis(), dec.silenceMs(), dec.wordGapMs());
}

static void makeSprites() {
  chat.deleteSprite(); card.deleteSprite(); scope.deleteSprite();
  sprOk = chat.createSprite(CHAT_W, CHAT_H) && card.createSprite(CARD_W, CARD_H) && scope.createSprite(CHAT_W, SCOPE_H);
  if (!sprOk) Serial.println("[ui] sprite non creati: memoria insufficiente");
}

// v0.3: immagine d'avvio (splash_image.h) proposta all'utente e approvata: cervello come
// rete neurale, Morse "DE IU1OLR" in ingresso e testo decodificato in uscita. Sotto,
// sottotitolo nella lingua scelta e versione/data di compilazione (cambiano a ogni build).
static void drawSplash() {
  D.fillScreen(Col::BG);
  int yTxt;
  if (SW > SH) { D.drawJpg(kSplashJpg, kSplashJpgLen, 0, 0); yTxt = SH - 22; }
  else {   // verticale: immagine ridotta alla larghezza dello schermo
    float k = (float) SW / 1280.0f;
    D.drawJpg(kSplashJpg, kSplashJpgLen, 0, 380, SW, (int) (720 * k), 0, 0, k, 0.0f);
    yTxt = 380 + (int) (720 * k) + 60;
  }
  D.setTextSize(1);
  D.setFont(&fonts::FreeSans12pt7b); D.setTextColor(Col::DIM); D.setTextDatum(textdatum_t::middle_center);
  const char *sub = T("Decodifica CW intelligente dal microfono  -  IU1OLR", "Smart CW decoding from the microphone  -  IU1OLR");
  char ver[64]; snprintf(ver, sizeof(ver), "v%s  -  build %s %.5s", APP_VERSION, BUILD_DATE, BUILD_TIME);
  if (SW > SH) {
    D.drawString(sub, 380, yTxt);
    D.setFont(&fonts::FreeSansBold12pt7b); D.setTextColor(Col::CALL); D.setTextDatum(textdatum_t::middle_right);
    D.drawString(ver, SW - 20, yTxt);
  } else {
    D.drawString(sub, SW / 2, yTxt);
    D.setFont(&fonts::FreeSansBold12pt7b); D.setTextColor(Col::CALL);
    D.drawString(ver, SW / 2, yTxt + 44);
  }
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(100);
  Serial.println("CW Sense " APP_VERSION);
  settingsLoad();
  chat.setColorDepth(16); chat.setPsram(true);
  card.setColorDepth(16); card.setPsram(true);
  scope.setColorDepth(16); scope.setPsram(true);
  if (S.rotMode == 0) for (int i = 0; i < 5; i++) { curRot = imuRot(curRot); delay(20); }
  else curRot = wantedRot();
  D.setRotation(curRot);
  SW = D.width(); SH = D.height();
  layout();
  makeSprites();
  D.setBrightness(S.bright);
  drawSplash();

  M5.Speaker.begin();
  M5.Speaker.setVolume(170);
  hpIn = readHeadphones();
  applySpeakerAmp();

  br.setMyCall(S.callsign.c_str());
  dec.begin(8000.0f, 700.0f, 20);
  applyDecoderSettings();
  setStatus(S.sdOk ? T("Pronto", "Ready") : T("SD non trovata: impostazioni di default", "No SD card: default settings"), S.sdOk ? Col::DIM : Col::WARN);
  delay(2200);   // v0.3: un po' di piu' per vedere la schermata d'avvio

  touchQ = xQueueCreate(32, sizeof(TouchDetail));
  xTaskCreatePinnedToCore(touchTask, "touch", 4096, nullptr, 2, nullptr, 1);
  drawMain();
}

void loop() {
  pumpAudio();
  TouchDetail t;
  int guard = 0;
  while (touchQ && guard++ < 32 && xQueueReceive(touchQ, &t, 0) == pdTRUE) {
    if (screen == SCR_KEYPAD) { if (t.wasPressed()) keypadTouch(btnHit(t.x, t.y)); }
    else mainTouch(t);
  }
  if (screen != SCR_MAIN) { delay(5); return; }
  uint32_t now = millis();

  // fine della demo
  if (audio::source() == audio::SRC_DEMO && !audio::demoOn) {
    static uint32_t endAt = 0;
    if (!endAt) endAt = now;
    if (now - endAt > 4000) { endAt = 0; stopAll(); setStatus(T("Demo finita", "Demo finished"), Col::DIM); drawTopBar(); drawBar(); }
  }

  pumpAudio();
  static uint32_t lastScope = 0, lastChat = 0, lastMeters = 0, lastTop = 0, lastHp = 0, lastImu = 0;
  if (now - lastScope > 60) { lastScope = now; drawScope(); }
  pumpAudio();
  if (br.version != chatDrawnVer && now - lastChat > 120) { lastChat = now; chatDrawnVer = br.version; drawChat(); }
  static uint32_t lastCard = 0;
  if (br.version != cardDrawnVer && now - lastCard > 300) { lastCard = now; cardDrawnVer = br.version; drawCard(); }
  if (now - lastMeters > 250) { lastMeters = now; drawMeters(); }
  if (now - lastTop > 5000) { lastTop = now; drawTopBar(); }
  if (now - lastHp > 400) {
    lastHp = now;
    bool h = readHeadphones();
    if (h != hpIn) { hpIn = h; applySpeakerAmp(); drawTopBar(); }
    else if (hpIn) applySpeakerAmp();   // M5.Speaker.begin() lo riaccende: si tiene spento
  }
  static uint8_t pendRot = 255; static int pendCnt = 0;
  if (now - lastImu > 150) {
    lastImu = now;
    uint8_t r = wantedRot();
    if (r == curRot) pendCnt = 0;
    else if (r == pendRot) { if (++pendCnt >= 4) { pendCnt = 0; applyRotation(true); } }   // stabile ~0,6 s
    else { pendRot = r; pendCnt = 1; }
  }
  if (settingsDirty && now - settingsDirtyAt > 3000) { settingsDirty = false; settingsSave(); }
  delay(2);
}
