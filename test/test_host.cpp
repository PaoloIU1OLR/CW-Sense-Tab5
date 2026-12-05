// Prova sul PC di CW Sense: QSO sintetico -> decoder -> motore di deduzione.
// g++ -O2 -I../CWSense_Tab5 test_host.cpp -o t && ./t
#include <cstdio>
#include <cstring>
#include <string>
#include "cw_brain.h"
#include "qso_demo.h"

static const char* kindName(int k) {
  static const char* n[] = {"", "CALL", "MYCALL", "RST", "KEY", "LBL", "INFO", "REF", "LOC", "PS", "UNK", "NUM"};
  return n[k];
}

static void dump(brain::Brain& b, bool verbose) {
  printf("\n===== %d passaggi, fase: %s =====\n", b.count, b.phaseName(false));
  for (int i = 0; i < b.count; i++) {
    brain::Msg& g = b.at(i);
    if (g.divider) { printf("------ nuovo QSO ------\n"); continue; }
    const char* side = g.side == 0 ? "SX " : (g.side == 1 ? "  DX" : " ?? ");
    printf("[%s %3d%%] %-7s tono %4.0f lvl %5.1f wpm %4.1f | ", side, g.conf, g.speaker, g.tone(), g.lvl(), g.wpm());
    for (int j = 0; j < g.nw; j++) {
      brain::Word& w = g.w[j];
      printf("%s", w.t);
      if (verbose && w.kind) printf("{%s}", kindName(w.kind));
      if (w.flags & brain::WF_CORR) printf("(<-%s)", w.orig);
      if (w.flags & brain::WF_SPLIT) printf("^");
      if (w.flags & brain::WF_MERGE) printf("+");
      printf(" ");
    }
    printf("\n");
  }
  for (int s = 0; s < 2; s++) {
    brain::Station& S = b.st[s];
    printf("Stazione %s: call %s(%d) name %s(%d) qth %s(%d) rst %s(%d) ref %s(%d) | tono %.0f lvl %.1f wpm %.1f\n",
           s ? "DX" : "SX", S.call.v, S.call.conf(), S.name.v, S.name.conf(), S.qth.v, S.qth.conf(), S.rst.v,
           S.rst.conf(), S.ref.v, S.ref.conf(), S.tone, S.lvl, S.wpm);
  }
}

// prova solo del motore, con testo gia' "decodificato" (errori a mano)
static void textTest() {
  brain::Brain b;
  b.setMyCall("IU1OLR");
  struct P { const char* t; float tone, lvl, wpm; };
  P ps[] = {
    {"CQCQ DE IK1ABC IK1ABC K", 650, 60, 22},
    {"IK1ABCDEF5ROX F5ROX K", 760, 50, 17},
    {"F5RO* DE IK1ABC GM UR 579 579 NAME MARIO QTH TORINO POTA IT-1234 KN", 650, 60, 22},
    {"R TU MARIO UR 559 NAME JE AN QTH LYON IK1ABG DE F5ROX K", 760, 50, 17},
    {"TU JEAN 73 F5ROX DE IK1ABC SK", 650, 60, 22},
    {"NNQ NNQ DE IU1OL R K", 700, 55, 20},
  };
  uint32_t t = 1000;
  for (auto& p : ps) {
    for (const char* c = p.t;; c++) {
      cwdec::Decoder::Ev e;
      e.s[0] = *c ? *c : ' '; e.s[1] = 0;
      e.tone = p.tone; e.lvlDb = p.lvl; e.snrDb = 20; e.wpm = p.wpm;
      t += 120;
      b.feed(e, t);
      if (!*c) break;
    }
    t += 3000;
    b.tick(t, 3000, 300);
  }
  dump(b, true);
}

int main() {
  textTest();

  // catena completa: audio sintetico -> decoder -> motore
  qsodemo::QsoDemo demo;
  demo.start();
  cwdec::Decoder dec;
  dec.begin(8000.0f, 700.0f, 20);
  dec.setToneMode(cwdec::Decoder::TONE_AUTO);
  dec.setSens(5);
  brain::Brain b;
  b.setMyCall("IU1OLR");
  int16_t buf[80];
  uint32_t samples = 0;
  std::string raw;
  while (demo.active() && samples < 8000u * 400) {
    demo.render(buf, 80);
    dec.process(buf, 80);
    samples += 80;
    uint32_t now = samples / 8;
    cwdec::Decoder::Ev e;
    while (dec.readEv(e)) { b.feed(e, now); raw += e.s; }
    b.tick(now, dec.silenceMs(), dec.wordGapMs());
  }
  for (int i = 0; i < 8000 * 4 / 80; i++) {   // 4 s di silenzio finale
    memset(buf, 0, sizeof(buf));
    dec.process(buf, 80); samples += 80;
    cwdec::Decoder::Ev e;
    while (dec.readEv(e)) { b.feed(e, samples / 8); raw += e.s; }
    b.tick(samples / 8, dec.silenceMs(), dec.wordGapMs());
  }
  printf("\nDECODIFICA GREZZA:\n%s\n", raw.c_str());
  dump(b, false);
  return 0;
}
