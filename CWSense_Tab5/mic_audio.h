// CW Sense Tab5 - mic_audio.h
// Audio dal microfono del Tab5 (codec ES7210) ridotto a 8 kHz per il decoder, piu' la
// sorgente "Demo" (QSO sintetico a due stazioni, qso_demo.h).
//
// Il codice del microfono viene da CW Assist della OLR Suite Tab5 (cw_assist_audio.h),
// dove e' gia' stato provato sul campo:
//  - M5.Mic consegna blocchi da 512 campioni; nella callback di fine blocco si riduce a
//    8 kHz (Decim6) e si mette nell'anello, poi si rimette subito in coda il blocco;
//  - se il microfono e' stereo si sceglie il canale con piu' segnale (o fisso, a scelta);
//  - filtro antirumore del driver spento (taglierebbe il tono del CW);
//  - microfono e altoparlante condividono l'I2S: col microfono acceso l'altoparlante si
//    ferma, e si riaccende quando il microfono si spegne.
#pragma once
#include <M5Unified.h>
#include "cw_decoder.h"
#include "qso_demo.h"

namespace audio {

enum Source { SRC_NONE = 0, SRC_MIC = 1, SRC_DEMO = 2 };

// ---- anello di campioni a 8 kHz (scrive la callback del microfono, legge loop()) ----
static const int RING = 16384;           // ~2 s
static int16_t ring[RING];
static volatile uint32_t ringW = 0;
static uint32_t ringR = 0;
static uint32_t ringOver = 0;

static void ringPush(const int16_t *s, int n) {
  uint32_t w = ringW;
  for (int i = 0; i < n; i++) ring[(w + i) & (RING - 1)] = s[i];
  __sync_synchronize();
  ringW = w + n;
}

static int ringPop(int16_t *d, int maxN) {
  uint32_t w = ringW;
  __sync_synchronize();
  uint32_t avail = w - ringR;
  if (avail > (uint32_t) (RING - 512)) { ringR = w - 2048; avail = 2048; ringOver++; }
  int n = avail < (uint32_t) maxN ? (int) avail : maxN;
  for (int i = 0; i < n; i++) d[i] = ring[(ringR + i) & (RING - 1)];
  ringR += n;
  return n;
}

// ---- microfono ---------------------------------------------------------------------
static const int MIC_N = 512;
static int16_t micBuf[2][MIC_N];
static volatile bool micOn = false;
static bool micStarted = false;
static volatile uint32_t micBlocks = 0;
static cwdec::Decim6 decMic;
static int micRateUsed = 16000;
static bool micStereo = true;
static volatile float micPowL = 0, micPowR = 0;
static volatile int micChan = -1;        // -1 non deciso, 0 sinistro, 1 destro
static volatile int micChanMode = 3;     // 0 il migliore, 1 sinistro, 2 destro, 3 entrambi (somma)
static int micMagUsed = 0;
static volatile float micPeak = 0;       // livello (0..1) per il misuratore

static void micRelease(void *, void *data, size_t len) {
  if (!micOn) return;
  micBlocks = micBlocks + 1;
  const int16_t *d = (const int16_t *) data;
  static int16_t mono[MIC_N];
  int n;
  if (micStereo) {
    int pairs = (int) len / 2;
    if (pairs <= 0) { M5.Mic.record((int16_t *) data, len, micRateUsed, true); return; }
    if (pairs > MIC_N / 2) pairs = MIC_N / 2;
    float mL = 0, mR = 0;
    for (int i = 0; i < pairs; i++) { mL += d[2 * i]; mR += d[2 * i + 1]; }
    mL /= pairs; mR /= pairs;
    float pL = 0, pR = 0;
    for (int i = 0; i < pairs; i++) { float a = d[2 * i] - mL, b = d[2 * i + 1] - mR; pL += a * a; pR += b * b; }
    pL /= pairs; pR /= pairs;
    micPowL = micPowL * 0.9f + pL * 0.1f;
    micPowR = micPowR * 0.9f + pR * 0.1f;
    int ch = micChan;
    if (micChanMode == 3) {
      // Entrambi i microfoni sommati: il tono del CW arriva uguale a tutti e due, il rumore
      // proprio di ciascun microfono no -> rapporto segnale/rumore migliore (fino a +3 dB).
      // Le medie (offset) si tolgono prima di sommare.
      micChan = 2;
      for (int i = 0; i < pairs; i++) {
        float v = ((d[2 * i] - mL) + (d[2 * i + 1] - mR)) * 0.5f;
        mono[i] = (int16_t) (v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
      }
    } else {
    if (micChanMode == 1) micChan = ch = 0;
    else if (micChanMode == 2) micChan = ch = 1;
    else if (ch < 0 || (ch == 0 && micPowR > 4 * micPowL) || (ch == 1 && micPowL > 4 * micPowR))
      micChan = ch = (micPowR > micPowL ? 1 : 0);
    for (int i = 0; i < pairs; i++) mono[i] = d[2 * i + ch];
    }
    n = pairs;
  } else {
    n = (int) len;
    if (n > MIC_N) n = MIC_N;
    memcpy(mono, d, n * sizeof(int16_t));
    float p = 0;
    for (int i = 0; i < n; i++) p += (float) mono[i] * mono[i];
    micPowL = micPowL * 0.9f + (p / n) * 0.1f;
  }
  int pk = 0;
  for (int i = 0; i < n; i++) { int a = abs(mono[i]); if (a > pk) pk = a; }
  micPeak = micPeak * 0.8f + (pk / 32768.0f) * 0.2f;
  int16_t o[MIC_N / 2 + 2];
  int m = decMic.process(mono, n, o);
  ringPush(o, m);
  M5.Mic.record((int16_t *) data, len, micRateUsed, true);
}

static bool micStart(int magnification) {
  if (micStarted) return true;
  auto mc = M5.Mic.config();
  mc.noise_filter_level = 0;
  mc.magnification = magnification < 1 ? 1 : (magnification > 16 ? 16 : magnification);
  M5.Mic.config(mc);
  micMagUsed = mc.magnification;
  micRateUsed = (int) mc.sample_rate;
  if (micRateUsed < 8000) micRateUsed = 16000;
  micStereo = (mc.input_channel == m5::input_channel_t::input_stereo);
  int m = (int) ((micRateUsed + 4000) / 8000);
  if (m < 1) m = 1;
  if (m > 8) m = 8;
  decMic.begin(m, (float) micRateUsed);
  M5.Mic.setBufferReleaseCallback(nullptr, micRelease);
  micChan = -1; micPowL = micPowR = 0; micBlocks = 0;
  if (M5.Speaker.isEnabled()) { M5.Speaker.stop(); M5.Speaker.end(); }
  if (!M5.Mic.begin()) { M5.Speaker.begin(); return false; }
  micOn = true;
  micStarted = true;
  M5.Mic.record(micBuf[0], MIC_N, micRateUsed, true);
  M5.Mic.record(micBuf[1], MIC_N, micRateUsed, true);
  return true;
}

static void micStop() {
  if (!micStarted) return;
  micOn = false;
  M5.Mic.end();
  micStarted = false;
  M5.Speaker.begin();
}

// ---- demo (QSO sintetico), anche dall'altoparlante -----------------------------------
static qsodemo::QsoDemo demo;
static bool demoOn = false, demoSound = true;
static uint32_t demoStartMs = 0, demoDone = 0;
static const int PB_N = 8, PB_LEN = 400;          // 8 blocchi da 50 ms per l'altoparlante
static int16_t pbBuf[PB_N][PB_LEN];
static int pbIdx = 0;

static void demoStart(const char *callA, const char *callB) {
  if (callA && callA[0]) demo.v[0].call = callA;
  if (callB && callB[0]) demo.v[1].call = callB;
  demo.start();
  demoStartMs = millis();
  demoDone = 0;
  ringR = ringW;
  demoOn = true;
}
static void demoStop() { demoOn = false; if (M5.Speaker.isEnabled()) M5.Speaker.stop(0); }

static void demoPump() {
  if (!demoOn) return;
  bool snd = demoSound && M5.Speaker.isEnabled();
  if (snd) {
    // col suono il ritmo lo da' l'altoparlante: un blocco nuovo appena c'e' posto in coda
    // (coda di 2 suoni per canale), cosi' quello che si sente e' quello che si decodifica
    int guard = 0;
    while (M5.Speaker.isPlaying(0) < 2 && guard++ < 2) {
      int16_t *b = pbBuf[pbIdx];
      demo.render(b, PB_LEN);
      ringPush(b, PB_LEN);
      M5.Speaker.playRaw(b, PB_LEN, 8000, false, 1, 0, false);
      pbIdx = (pbIdx + 1) % PB_N;
    }
  } else {
    uint32_t want = (millis() - demoStartMs) * 8;
    int guard = 0;
    while (demoDone + PB_LEN <= want && (ringW - ringR) < (uint32_t) (RING - 1024) && guard++ < 16) {
      int16_t *b = pbBuf[pbIdx];
      demo.render(b, PB_LEN);
      ringPush(b, PB_LEN);
      pbIdx = (pbIdx + 1) % PB_N;
      demoDone += PB_LEN;
    }
    if (want - demoDone > 8000) demoDone = want;
  }
  if (!demo.active()) demoOn = false;
}

// ---- sorgente attiva -------------------------------------------------------------------
static Source cur = SRC_NONE;

static bool start(Source s, int mag) {
  demoStop();
  micStop();
  cur = SRC_NONE;
  if (s == SRC_MIC) { if (!micStart(mag)) return false; cur = SRC_MIC; return true; }
  if (s == SRC_DEMO) { cur = SRC_DEMO; return true; }
  return true;
}
static void stop() { demoStop(); micStop(); cur = SRC_NONE; }
static Source source() { return cur; }

static int pull(int16_t *out, int maxN) {
  if (cur == SRC_DEMO) demoPump();
  if (cur == SRC_NONE) return 0;
  return ringPop(out, maxN);
}

static float levelDb() {
  float p = (micStereo && micChan == 1) ? micPowR : (micChan == 2 ? (micPowL + micPowR) * 0.5f : micPowL);
  return 20.0f * log10f(sqrtf(p) + 1e-3f);
}

} // namespace audio
