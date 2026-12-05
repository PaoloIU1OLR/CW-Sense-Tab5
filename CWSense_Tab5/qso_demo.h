// qso_demo.h - CW Sense Tab5: QSO di prova a due stazioni (audio sintetico a 8 kHz).
//
// Due stazioni con tono, livello, velocita' e "mano" diversi si alternano, come in un
// QSO vero ascoltato in ricezione. Serve per provare il motore di deduzione e la vista
// a chat senza radio. Alcune parole sono volutamente trasmesse attaccate (pausa tra
// parole corta, come fanno molti operatori a mano) e c'e' evanescenza e rumore.
//
// Solo C/C++ standard: lo usa sia il firmware sia la prova sul PC (test_host.cpp).
#pragma once
#include <stdio.h>
#include "cw_decoder.h"

namespace qsodemo {

struct Passage {
  int station;          // 0 o 1
  const char* text;     // %A = nominativo della stazione 0, %B = della stazione 1
};

struct StationVoice {
  const char* call;
  float hz, wpm, amp, jitter, wordUnits, letterUnits;
};

class QsoDemo {
public:
  StationVoice v[2] = {
    {"IK1ABC", 650.0f, 22.0f, 7000.0f, 0.05f, 7.0f, 3.0f},     // stazione in CQ: forte, regolare
    {"F5ROX", 760.0f, 17.0f, 2600.0f, 0.12f, 4.2f, 3.2f},      // risponde: piu' debole, lenta, a mano
  };
  static const int NP = 6;
  Passage p[NP] = {
    {0, "CQ CQ POTA DE %A %A K"},
    {1, "%A DE %B %B K"},
    {0, "%B DE %A GM TNX CALL UR RST 579 579 NAME MARIO MARIO QTH TORINO POTA IT-1234 HW? %B DE %A KN"},
    {1, "R TU MARIO UR 559 559 NAME JEAN JEAN QTH LYON LYON %A DE %B K"},
    {0, "TU JEAN 73 GL %B DE %A SK"},
    {1, "73 TU %A DE %B EE"},
  };
  int cur = -1;
  bool done = true;
  cwdec::Synth syn;
  float noiseAmp = 1700.0f;
  int gapLeft = 0;            // campioni di pausa tra un passaggio e l'altro
  uint32_t rnd = 777;

  void start() {
    cur = -1; done = false; gapLeft = 4000;
    syn.fs = 8000; syn.noiseAmp = noiseAmp; syn.qsbDepth = 0.25f; syn.qsbHz = 0.12f;
    syn.nEv = 0;
  }
  bool active() const { return !done; }
  int passage() const { return cur; }

  void render(int16_t* out, int n) {
    for (int i = 0; i < n; i++) {
      if (done) { out[i] = 0; continue; }
      if (gapLeft > 0) {         // pausa tra i passaggi: solo rumore
        gapLeft--;
        out[i] = (int16_t) (noiseAmp * syn.grand());
        if (gapLeft == 0) next();
        continue;
      }
      if (syn.passes >= 1) {     // passaggio finito
        gapLeft = 8000 + (int) (syn.frand() * 8000);   // 1-2 s
        if (cur + 1 >= NP) { done = true; out[i] = 0; continue; }
        out[i] = 0;
        continue;
      }
      syn.render(&out[i], 1);
    }
  }

private:
  void next() {
    cur++;
    if (cur >= NP) { done = true; return; }
    const StationVoice& s = v[p[cur].station];
    static char txt[256];
    // sostituisce %A e %B. Alcune parole della stazione 1 escono attaccate ("%A DE %B"
    // con pausa corta): e' proprio il caso che il motore deve saper dividere.
    int k = 0;
    for (const char* q = p[cur].text; *q && k < 240; q++) {
      if (*q == '%' && (q[1] == 'A' || q[1] == 'B')) {
        const char* c = v[q[1] == 'A' ? 0 : 1].call;
        while (*c && k < 240) txt[k++] = *c++;
        q++;
      } else txt[k++] = *q;
    }
    txt[k] = 0;
    syn.hz = s.hz; syn.wpm = s.wpm; syn.eff = s.wpm; syn.amp = s.amp; syn.jitter = s.jitter;
    syn.wordUnits = s.wordUnits; syn.letterUnits = s.letterUnits;
    syn.set(txt);
  }
};

} // namespace qsodemo
