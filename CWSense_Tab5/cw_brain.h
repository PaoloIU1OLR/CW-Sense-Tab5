// cw_brain.h - CW Sense Tab5: il "cervello" che sta dietro al decoder.
//
// Il decoder (cw_decoder.h) trasforma l'audio in caratteri. Qui si cerca di CAPIRE
// cosa e' stato trasmesso, come farebbe un operatore esperto che ascolta:
//
//  1) Parole: le parole attaccate si dividono (CQCQDEIU1OLR -> CQ CQ DE IU1OLR) e quelle
//     spezzate da una pausa troppo lunga si riuniscono (IU1 OLR -> IU1OLR).
//  2) Correzione dal contesto:
//     - i nominativi si "votano": se IK1ABC e' gia' stato sentito due volte, un IK1ABG o
//       un IK1A*C diventano IK1ABC (anche a ritroso, nei passaggi gia' scritti);
//     - errori di spaziatura tra le lettere: se i punti e le linee di una parola sono
//       esattamente quelli di un nominativo noto o di una parola tipica, ma divisi in
//       lettere in modo diverso (es. "NNQ" = -. -. --.- sono gli stessi segni di "CQ"
//       = -.-. --.-, letti con le pause tra lettere sbagliate), la parola si corregge.
//  3) Passaggi e stazioni: il testo si divide in passaggi (fine con K/KN/BK/SK o pausa
//     lunga, oppure cambio netto di tono/livello/velocita'). Ogni passaggio si assegna a
//     una delle due stazioni del QSO:
//     - durante la trasmissione, dal "profilo" del segnale (tono, livello, velocita');
//     - a passaggio finito, dal contenuto (richiesta dell'utente): "F5ROX DE IU1OLR" e'
//       di IU1OLR; chi dice "DE X" e' X; un passaggio che comincia col nominativo
//       dell'altro senza DE e' di chi non viene nominato; altrimenti il profilo, e se
//       ancora incerto si alterna col passaggio precedente.
//     Stazione 0 = a sinistra nella chat, stazione 1 = a destra.
//  4) Deduzioni sul QSO: nominativo, nome, QTH, RST dato, referenza POTA/SOTA/WWFF,
//     locatore di ciascuna stazione, fase del QSO (CQ, chiamata, scambio, saluti), con
//     un livello di confidenza (quante volte e' stato confermato).
//
// Solo C/C++ standard (niente Arduino): si prova sul PC con test_host.cpp.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>
#include "cw_decoder.h"
#include "cw_split.h"

namespace brain {

static const int WLEN = 24;       // lunghezza massima di una parola
static const int MAXW = 56;       // parole per passaggio
static const int MAXM = 40;       // passaggi tenuti in memoria
static const int MAXV = 24;       // nominativi votati

enum Kind : uint8_t {
  K_NORMAL = 0, K_CALL, K_MYCALL, K_RST, K_KEY, K_INFOLBL, K_INFO, K_REF, K_LOC, K_PROSIGN, K_UNK, K_NUM
};
enum WFlag : uint8_t { WF_CORR = 1, WF_SPLIT = 2, WF_MERGE = 4 };
enum Phase : uint8_t { PH_NONE = 0, PH_CQ, PH_CALL, PH_EXCH, PH_BYE };

struct Word {
  char t[WLEN];       // testo mostrato (eventualmente corretto)
  char orig[WLEN];    // testo decodificato prima della correzione
  uint8_t kind = K_NORMAL;
  uint8_t flags = 0;
};

struct Msg {
  Word w[MAXW];
  int nw = 0;
  char cur[WLEN];     // parola in corso (non ancora finita)
  int ncur = 0;
  bool open = true;
  int8_t side = -1;           // -1 incerto, 0 sinistra, 1 destra
  uint8_t conf = 0;           // 0..100
  bool manual = false;        // assegnato a mano dall'utente
  char speaker[WLEN];         // nominativo di chi trasmette (dedotto)
  char addressee[WLEN];       // a chi si rivolge
  float toneSum = 0, lvlSum = 0, wpmSum = 0;
  int nFeat = 0;
  uint32_t t0 = 0, t1 = 0;    // inizio e fine (ms)
  uint16_t qso = 0;           // numero del QSO
  bool divider = false;       // separatore "nuovo QSO"
  bool qsoStart = false;      // primo passaggio di un nuovo QSO riconosciuto da solo
  float tone() const { return nFeat ? toneSum / nFeat : 0; }
  float lvl() const { return nFeat ? lvlSum / nFeat : 0; }
  float wpm() const { return nFeat ? wpmSum / nFeat : 0; }
};

struct Field {               // informazione dedotta con il suo numero di conferme
  char v[WLEN];
  uint8_t n = 0;
  void set(const char* s) {
    if (n && strcmp(v, s) == 0) { if (n < 9) n++; return; }
    if (n >= 2) { n--; return; }          // un valore confermato non cede al primo diverso
    strncpy(v, s, WLEN - 1); v[WLEN - 1] = 0; n = 1;
  }
  void clear() { v[0] = 0; n = 0; }
  int conf() const { return n == 0 ? 0 : (n == 1 ? 55 : (n == 2 ? 80 : 95)); }
};

struct Station {
  Field call, name, qth, rst, ref, loc;   // rst = rapporto che QUESTA stazione ha dato
  float tone = 0, lvl = 0, wpm = 0;       // profilo del segnale
  int nProf = 0;
  int msgs = 0;
  void clear() { call.clear(); name.clear(); qth.clear(); rst.clear(); ref.clear(); loc.clear(); tone = lvl = wpm = 0; nProf = 0; msgs = 0; }
};

struct Vote { char c[WLEN]; uint8_t n; };

// ---------------------------------------------------------------------------
//  Riconoscimento delle parole
// ---------------------------------------------------------------------------
static const char* const KEYS[] = {
  "CQ", "DE", "K", "KN", "BK", "TU", "73", "72", "88", "QRZ", "QRZ?", "QRL", "QRL?", "QSL", "QRS", "QRQ", "QRP",
  "QRO", "QSB", "QRM", "QRN", "QSY", "AGN", "PSE", "TNX", "TKS", "FB", "R", "RR", "UR", "ES", "GM", "GA", "GE",
  "GN", "HI", "SK", "AR", "BT", "AS", "DX", "TEST", "POTA", "SOTA", "WWFF", "IOTA", "GL", "CUL", "HW", "HW?",
  "HR", "OM", "YL", "ABT", "SRI", "VY", "NR", "BURO", "?", "CALL", "RPT", "ALL", "ANT", "RIG", "WX", "PWR", nullptr};
static const char* const INFO_LBL[] = {"NAME", "NM", "OP", "QTH", "LOC", "GRID", "REF", nullptr};
static const char* const BYE[] = {"73", "72", "88", "TU", "GL", "CUL", "SK", "<SK>", "GB", nullptr};
static const char* const ENDERS[] = {"K", "KN", "<KN>", "BK", "<BK>", "SK", "<SK>", "<AR>", "AR", nullptr};

inline bool inL(const char* w, const char* const* l) { for (int i = 0; l[i]; i++) if (!strcmp(w, l[i])) return true; return false; }
inline bool isProsign(const char* w) { return w[0] == '<'; }
inline bool hasUnk(const char* w) { return strchr(w, '*') != nullptr; }

// forma di un nominativo (come cwsplit::callsignSuffix, accetta tutti i suffissi)
inline bool isCall(const char* w) { return cwsplit::callsignSuffix(w) > 0; }
inline bool isRst(const char* w) { return cwsplit::isRstC(w); }
inline bool isLoc(const char* w) { return strlen(w) == 6 && cwsplit::isLocatorC(w); }

// referenza POTA (IT-1234, I-0123, US-1234, K-1234), SOTA (I/LO-123, HB/BE-151,
// W6/CT-001), WWFF (IFF-0123, KFF-1234): nel CW il trattino a volte manca.
inline bool isRef(const char* w) {
  int n = (int) strlen(w);
  if (n < 5 || n > 12) return false;
  const char* dash = strchr(w, '-');
  const char* p = w;
  int let = 0, dig = 0;
  if (dash) {
    // parte prima del trattino: lettere/cifre e al massimo una "/"; dopo: 3-4 cifre
    int tail = (int) strlen(dash + 1);
    if (tail < 3 || tail > 4) return false;
    for (const char* q = dash + 1; *q; q++) if (!isdigit((unsigned char) *q)) return false;
    for (; p < dash; p++) { if (isalpha((unsigned char) *p)) let++; else if (isdigit((unsigned char) *p)) dig++; else if (*p != '/') return false; }
    return let >= 1 && (dash - w) <= 6;
  }
  // senza trattino: lettere poi 4 cifre (IT1234, IFF0123)
  int i = 0;
  while (i < n && isalpha((unsigned char) w[i])) i++;
  if (i < 1 || i > 3 || n - i != 4) return false;
  for (int j = i; j < n; j++) if (!isdigit((unsigned char) w[j])) return false;
  return true;
}

// Segni (punti e linee) di una parola, senza le pause tra lettere. false se c'e' un '*'.
inline bool elements(const char* w, char* out, int max) {
  int k = 0;
  for (const char* p = w; *p; p++) {
    const char* code = nullptr;
    if (*p == '<') {
      const char* e = strchr(p, '>');
      if (!e) return false;
      char ps[8]; int l = (int) (e - p + 1); if (l >= 8) return false;
      memcpy(ps, p, l); ps[l] = 0;
      for (unsigned i = 0; i < sizeof(cwdec::MORSE) / sizeof(cwdec::MORSE[0]); i++)
        if (!strcmp(cwdec::MORSE[i].txt, ps)) { code = cwdec::MORSE[i].code; break; }
      p = e;
    } else {
      code = cwdec::morseOf(*p);
    }
    if (!code) return false;
    int l = (int) strlen(code);
    if (k + l >= max) return false;
    memcpy(out + k, code, l); k += l;
  }
  out[k] = 0;
  return true;
}

// distanza tra due parole della stessa lunghezza ('*' = qualunque carattere); -1 se diverse di lunghezza
inline int dist1(const char* a, const char* b) {
  int la = (int) strlen(a), lb = (int) strlen(b);
  if (la != lb) return -1;
  int d = 0;
  for (int i = 0; i < la; i++) if (a[i] != b[i] && a[i] != '*' && b[i] != '*') d++;
  return d;
}

// ---------------------------------------------------------------------------
//  Il motore
// ---------------------------------------------------------------------------
class Brain {
public:
  Msg m[MAXM];
  int head = 0, count = 0;        // anello dei passaggi
  Station st[2];
  Vote votes[MAXV];
  int nVotes = 0;
  char myCall[WLEN] = "";
  uint16_t qsoId = 1;
  Phase phase = PH_NONE;
  uint32_t version = 0;           // cambia a ogni modifica (per ridisegnare)
  uint32_t lastCharMs = 0;
  bool silent = true;

  void setMyCall(const char* c) {
    int i = 0;
    for (; c[i] && c[i] != '/' && i < WLEN - 1; i++) myCall[i] = (char) toupper((unsigned char) c[i]);
    myCall[i] = 0;
  }

  void reset() {
    head = count = 0; nVotes = 0; st[0].clear(); st[1].clear(); qsoId = 1; phase = PH_NONE; version++;
    silent = true;
  }
  void newQso() {
    closeOpen(lastCharMs);
    st[0].clear(); st[1].clear(); phase = PH_NONE; qsoId++;
    Msg& d = push(lastCharMs); d.divider = true; d.open = false;
    version++;
  }

  // i-esimo passaggio dal piu' vecchio (0) al piu' recente (count-1)
  Msg& at(int i) { return m[(head + MAXM - count + i) % MAXM]; }
  Msg* last() { return count ? &at(count - 1) : nullptr; }
  Msg* openMsg() { Msg* l = last(); return (l && l->open && !l->divider) ? l : nullptr; }

  // ---- ingresso dal decoder ------------------------------------------------
  void feed(const cwdec::Decoder::Ev& e, uint32_t now) {
    if (e.s[0] == ' ') { Msg* o = openMsg(); if (o) endWord(*o); lastCharMs = now; return; }
    Msg* o = openMsg();
    // cambio netto di segnale dopo una pausa: e' l'altra stazione -> nuovo passaggio
    if (o && o->nFeat >= 4 && now - lastCharMs > 500) {
      float dt = fabsf(e.tone - o->tone()), dl = fabsf(e.lvlDb - o->lvl());
      if (dt > 45.0f || (dt > 25.0f && dl > 8.0f)) { closeMsg(*o, now); o = nullptr; }
    }
    if (!o) {
      // passaggio appena chiuso con una o due parole e silenzio breve: era solo una pausa
      // (es. il decoder si stava spostando sul tono della nuova stazione) -> si riapre
      Msg* l = last();
      if (l && !l->divider && !l->manual && l->nw <= 2 && now - l->t1 < 2500 &&
          (l->nFeat == 0 || fabsf(e.tone - l->tone()) < 60.0f)) {
        l->open = true;
        o = l;
      } else {
        Msg& n = push(now);
        o = &n;
      }
    }
    lastCharMs = now; silent = false;
    o->t1 = now;
    if (e.lvlDb > -50) { o->toneSum += e.tone; o->lvlSum += e.lvlDb; o->wpmSum += e.wpm; o->nFeat++; }
    // un prosegno e' sempre una parola a se'
    if (isProsign(e.s)) {
      endWord(*o);
      addWordRaw(*o, e.s);
      endWord(*o);
    } else {
      for (const char* p = e.s; *p; p++) if (o->ncur < WLEN - 1) { o->cur[o->ncur++] = *p; o->cur[o->ncur] = 0; }
    }
    liveAssign(*o);
    version++;
  }

  // da chiamare spesso: chiude il passaggio dopo una pausa lunga
  void tick(uint32_t now, float silenceMs, float wordGapMs) {
    Msg* o = openMsg();
    if (!o) return;
    if (silenceMs <= 0 || now - lastCharMs < 300) return;
    const char* lw = o->ncur ? o->cur : (o->nw ? o->w[o->nw - 1].t : "");
    // un "K" finale chiude in fretta solo se il passaggio ha gia' un po' di testo
    // (all'inizio di un passaggio puo' essere un pezzo di nominativo: "I K 1ABC")
    bool ender = (o->nw + (o->ncur ? 1 : 0) >= 3) && (inL(lw, ENDERS) || (o->nw && lw[0] == 0 && inL(o->w[o->nw - 1].t, ENDERS)));
    float lim = ender ? 1100.0f : 2600.0f;
    if (wordGapMs * 5 > lim) lim = wordGapMs * 5;    // operatori molto lenti
    if (now - lastCharMs > lim) closeMsg(*o, now);
  }

  // l'utente tocca un fumetto: sinistra -> destra -> incerto -> sinistra
  void cycleSide(int i) {
    if (i < 0 || i >= count) return;
    Msg& g = at(i);
    if (g.divider) return;
    g.side = g.side == 0 ? 1 : (g.side == 1 ? -1 : 0);
    g.manual = true; g.conf = g.side < 0 ? 0 : 100;
    if (g.side >= 0 && g.speaker[0] && isCall(g.speaker)) st[g.side].call.set(g.speaker);
    rebuild();
    version++;
  }

  const char* phaseName(bool en) const {
    switch (phase) {
      case PH_CQ: return en ? "CQ" : "CQ";
      case PH_CALL: return en ? "Answer" : "Risposta";
      case PH_EXCH: return en ? "Exchange" : "Scambio";
      case PH_BYE: return en ? "Closing" : "Saluti";
      default: return "-";
    }
  }

  // nominativi confermati (per la divisione delle parole)
  int knownCalls(const char* out[], int max) {
    int k = 0;
    for (int i = 0; i < nVotes && k < max; i++) if (votes[i].n >= 2) out[k++] = votes[i].c;
    for (int s = 0; s < 2 && k < max; s++) if (st[s].call.n) out[k++] = st[s].call.v;
    return k;
  }

private:
  Msg& push(uint32_t now) {
    Msg& n = m[head];
    head = (head + 1) % MAXM;
    if (count < MAXM) count++;
    n.nw = 0; n.ncur = 0; n.cur[0] = 0; n.open = true; n.side = -1; n.conf = 0; n.manual = false;
    n.speaker[0] = 0; n.addressee[0] = 0; n.toneSum = n.lvlSum = n.wpmSum = 0; n.nFeat = 0;
    n.t0 = n.t1 = now; n.qso = qsoId; n.divider = false; n.qsoStart = false;
    return n;
  }

  void closeOpen(uint32_t now) { Msg* o = openMsg(); if (o) closeMsg(*o, now); }

  void addWordRaw(Msg& g, const char* t, uint8_t flags = 0, const char* orig = nullptr) {
    if (g.nw >= MAXW) {          // passaggio troppo lungo: si scartano le parole piu' vecchie
      memmove(&g.w[0], &g.w[1], sizeof(Word) * (MAXW - 1));
      g.nw = MAXW - 1;
    }
    Word& w = g.w[g.nw++];
    strncpy(w.t, t, WLEN - 1); w.t[WLEN - 1] = 0;
    strncpy(w.orig, orig ? orig : t, WLEN - 1); w.orig[WLEN - 1] = 0;
    w.flags = flags;
    w.kind = classify(g, g.nw - 1);
  }

  // ---- fine di una parola: unione, divisione, correzione, classificazione ----
  void endWord(Msg& g) {
    if (!g.ncur) return;
    char w[WLEN];
    strncpy(w, g.cur, WLEN); w[WLEN - 1] = 0;
    g.ncur = 0; g.cur[0] = 0;

    // 1) parola spezzata: si riunisce con la precedente se insieme formano qualcosa di noto
    if (g.nw > 0 && tryMerge(g, w)) return;

    // 1b) etichetta attaccata al valore: NAMEJEAN -> NAME JEAN, QTHTORINO -> QTH TORINO
    {
      static const char* const LBL[] = {"NAME", "QTH", nullptr};
      for (int i = 0; LBL[i]; i++) {
        int l = (int) strlen(LBL[i]), n = (int) strlen(w);
        if (n >= l + 3 && !strncmp(w, LBL[i], l) && !hasUnk(w + l)) {
          finishWord(g, LBL[i], WF_SPLIT);
          finishWord(g, w + l, WF_SPLIT);
          return;
        }
      }
    }

    // 2) parole attaccate
    const char* known[MAXV + 2];
    int nk = knownCalls(known, MAXV + 2);
    int cuts[WLEN];
    int k = cwsplit::split(w, myCall, cuts, WLEN - 1, known, nk);
    if (k > 0) {
      int n = (int) strlen(w);
      for (int i = 0; i <= k; i++) {
        int a = i ? cuts[i - 1] : 0, b = i < k ? cuts[i] : n;
        char piece[WLEN];
        memcpy(piece, w + a, b - a); piece[b - a] = 0;
        finishWord(g, piece, WF_SPLIT);
      }
      return;
    }
    finishWord(g, w, 0);
  }

  void finishWord(Msg& g, const char* w, uint8_t flags) {
    char fixed[WLEN];
    if (correct(w, fixed)) addWordRaw(g, fixed, flags | WF_CORR, w);
    else addWordRaw(g, w, flags);
    Word& x = g.w[g.nw - 1];
    if (x.kind == K_CALL || x.kind == K_MYCALL) vote(x.t);
  }

  bool recognized(const char* w) {
    if (inL(w, KEYS) || inL(w, INFO_LBL) || isRst(w) || isProsign(w) || isLoc(w) || isRef(w)) return true;
    if (myCall[0] && !strcmp(w, myCall)) return true;
    for (int i = 0; i < nVotes; i++) if (!strcmp(votes[i].c, w)) return true;
    return false;
  }
  bool knownCall(const char* w) {
    if (myCall[0] && !strcmp(w, myCall)) return true;
    for (int i = 0; i < nVotes; i++) if (votes[i].n >= 2 && !strcmp(votes[i].c, w)) return true;
    for (int s = 0; s < 2; s++) if (st[s].call.n && !strcmp(st[s].call.v, w)) return true;
    return false;
  }

  bool tryMerge(Msg& g, const char* w) {
    Word& p = g.w[g.nw - 1];
    if (p.flags & WF_SPLIT) return false;             // appena divisa: non si riunisce
    if (isProsign(p.t) || isProsign(w)) return false;
    char cat[WLEN];
    if (strlen(p.t) + strlen(w) >= WLEN) return false;
    snprintf(cat, sizeof(cat), "%s%s", p.orig[0] ? p.orig : p.t, w);
    bool pRec = recognized(p.t) && !(p.flags & WF_CORR), wRec = recognized(w);
    bool good = false;
    // nominativo gia' noto (anche se un pezzo da solo sembra una parola: "IU1OL R")
    if (knownCall(cat)) good = true;
    // nome o QTH gia' dedotti ("MA RIO" quando MARIO e' gia' noto)
    for (int s = 0; s < 2 && !good; s++)
      if ((st[s].name.n && !strcmp(cat, st[s].name.v)) || (st[s].qth.n && !strcmp(cat, st[s].qth.v))) good = true;
    // pezzi entrambi non riconosciuti che insieme fanno un nominativo/parola tipica
    else if (!pRec && !wRec && (inL(cat, KEYS) || inL(cat, INFO_LBL) || isRst(cat) || isRef(cat) ||
                                (cwsplit::pieceScore(cat, myCall) >= 2 && isCall(cat))))
      good = true;
    if (!good && !wRec && !hasUnk(cat)) {
      // insieme si dividono in pezzi tutti riconosciuti in modo diverso ("DEF 5ROX" -> DE F5ROX)
      const char* known[MAXV + 2];
      int nk = knownCalls(known, MAXV + 2);
      int cuts[WLEN];
      int k = cwsplit::split(cat, myCall, cuts, WLEN - 1, known, nk);
      int pl = (int) strlen(p.orig[0] ? p.orig : p.t);
      bool same = (k == 1 && cuts[0] == pl);
      if (k > 0 && !same) {
        g.nw--;
        int n = (int) strlen(cat);
        for (int i = 0; i <= k; i++) {
          int a = i ? cuts[i - 1] : 0, b = i < k ? cuts[i] : n;
          char piece[WLEN];
          memcpy(piece, cat + a, b - a); piece[b - a] = 0;
          finishWord(g, piece, WF_MERGE | WF_SPLIT);
        }
        return true;
      }
    }
    if (!good) return false;
    g.nw--;
    char fixed[WLEN];
    if (correct(cat, fixed)) addWordRaw(g, fixed, WF_MERGE | WF_CORR, cat);
    else addWordRaw(g, cat, WF_MERGE);
    Word& x = g.w[g.nw - 1];
    if (x.kind == K_CALL || x.kind == K_MYCALL) vote(x.t);
    return true;
  }

  // ---- correzione dal contesto -------------------------------------------
  bool correct(const char* w, char* out) {
    if (recognized(w) && !hasUnk(w)) return false;
    int n = (int) strlen(w);
    if (n < 2) return false;
    // a) segni identici a un nominativo noto o a una parola tipica (errore nelle pause tra lettere)
    char ew[64];
    if (!hasUnk(w) && elements(w, ew, sizeof(ew))) {
      const char* cands[MAXV + 12];
      int nc = candidates(cands, MAXV + 12);
      for (int i = 0; i < nc; i++) {
        char ec[64];
        if (!elements(cands[i], ec, sizeof(ec))) continue;
        if (strlen(ec) < 6) continue;                 // troppo corto: ambiguo
        if (!strcmp(ew, ec) && strcmp(w, cands[i])) { strcpy(out, cands[i]); return true; }
      }
    }
    // b) nominativo noto con un carattere diverso o illeggibile ('*')
    if (n >= 4) {
      const char* best = nullptr;
      int bestN = 0, ties = 0;
      auto consider = [&](const char* c, int weight) {
        int d = dist1(w, c);
        if (d < 0 || d > 1 || !strcmp(w, c)) return;
        if (weight > bestN) { best = c; bestN = weight; ties = 0; } else if (weight == bestN) ties++;
      };
      if (myCall[0]) consider(myCall, 9);
      for (int s = 0; s < 2; s++) if (st[s].call.n) consider(st[s].call.v, 3 + st[s].call.n);
      for (int i = 0; i < nVotes; i++) if (votes[i].n >= 2) consider(votes[i].c, votes[i].n);
      // una parola che e' gia' un nominativo plausibile si corregge solo se ha un '*'
      // o se il nominativo noto e' molto confermato
      if (best && !ties && (hasUnk(w) || !isCall(w) || bestN >= 3)) { strcpy(out, best); return true; }
    }
    return false;
  }

  int candidates(const char* c[], int max) {
    static const char* const STRONG[] = {"CQ", "73", "5NN", "599", "TNX", "TEST", "POTA", "SOTA", "QRZ", "NAME", "QTH", "RST", "WWFF", "QSL", nullptr};
    int k = 0;
    if (myCall[0]) c[k++] = myCall;
    for (int i = 0; i < nVotes && k < max; i++) if (votes[i].n >= 2) c[k++] = votes[i].c;
    for (int i = 0; STRONG[i] && k < max; i++) c[k++] = STRONG[i];
    return k;
  }

  void vote(const char* c) {
    for (int i = 0; i < nVotes; i++) if (!strcmp(votes[i].c, c)) { if (votes[i].n < 250) votes[i].n++; if (votes[i].n == 2) retroFix(votes[i].c); return; }
    if (nVotes < MAXV) { strncpy(votes[nVotes].c, c, WLEN - 1); votes[nVotes].c[WLEN - 1] = 0; votes[nVotes].n = 1; nVotes++; return; }
    int lo = 0;
    for (int i = 1; i < nVotes; i++) if (votes[i].n < votes[lo].n) lo = i;
    strncpy(votes[lo].c, c, WLEN - 1); votes[lo].n = 1;
  }

  // un nominativo appena confermato corregge le sue varianti sbagliate gia' scritte
  void retroFix(const char* c) {
    for (int i = 0; i < count; i++) {
      Msg& g = at(i);
      if (g.qso != qsoId) continue;
      for (int j = 0; j < g.nw; j++) {
        Word& w = g.w[j];
        if (!strcmp(w.t, c) || (w.kind != K_CALL && w.kind != K_UNK && w.kind != K_NORMAL)) continue;
        int d = dist1(w.t, c);
        if (d != 1) continue;
        bool weak = true;   // la variante e' stata sentita una volta sola?
        for (int v = 0; v < nVotes; v++) if (!strcmp(votes[v].c, w.t) && votes[v].n >= 2) weak = false;
        if (!weak) continue;
        if (!(w.flags & WF_CORR)) strncpy(w.orig, w.t, WLEN);
        strncpy(w.t, c, WLEN - 1);
        w.flags |= WF_CORR;
        w.kind = classify(g, j);
      }
      if (!g.open) assignFromContent(g, true);
    }
    rebuild();
  }

  uint8_t classify(Msg& g, int j) {
    const char* w = g.w[j].t;
    const char* prev = j > 0 ? g.w[j - 1].t : "";
    if (isProsign(w)) return K_PROSIGN;
    if (hasUnk(w)) return K_UNK;
    if (myCall[0] && !strcmp(w, myCall)) return K_MYCALL;
    if (inL(prev, INFO_LBL) && !inL(w, KEYS)) return (!strcmp(prev, "REF") && isRef(w)) ? K_REF : K_INFO;
    if ((!strcmp(prev, "POTA") || !strcmp(prev, "SOTA") || !strcmp(prev, "WWFF") || !strcmp(prev, "IOTA")) && (isRef(w) || strchr(w, '-')))
      return K_REF;
    if (isRef(w) && strchr(w, '-')) return K_REF;
    if (isRst(w)) return K_RST;
    if (inL(w, INFO_LBL)) return K_INFOLBL;
    if (inL(w, KEYS)) return K_KEY;
    if (isLoc(w)) return K_LOC;
    if (isCall(w)) return K_CALL;
    bool num = true;
    for (const char* p = w; *p; p++) if (!isdigit((unsigned char) *p)) num = false;
    if (num) return K_NUM;
    return K_NORMAL;
  }

  // ---- stazioni -----------------------------------------------------------
  // distanza tra il segnale di un passaggio e il profilo di una stazione (0 = identico)
  float profDist(const Msg& g, const Station& s) const {
    if (!s.nProf || !g.nFeat) return 99;
    float d = fabsf(g.tone() - s.tone) / 25.0f + fabsf(g.lvl() - s.lvl) / 6.0f;
    if (g.wpm() > 0 && s.wpm > 0) d += fabsf(logf(g.wpm() / s.wpm)) / 0.25f;
    return d;
  }

  // assegnazione provvisoria mentre la stazione trasmette
  void liveAssign(Msg& g) {
    if (g.manual) return;
    int s = -1; uint8_t c = 0;
    if (contentSpeaker(g, s, c, false)) { g.side = s; g.conf = c; return; }
    if (g.nFeat >= 3 && st[0].nProf && st[1].nProf) {
      float d0 = profDist(g, st[0]), d1 = profDist(g, st[1]);
      float lo = d0 < d1 ? d0 : d1, hi = d0 < d1 ? d1 : d0;
      if (lo < 2.0f && hi - lo > 1.5f) { g.side = d0 < d1 ? 0 : 1; g.conf = (uint8_t) (hi - lo > 3 ? 70 : 55); return; }
    }
    g.side = -1; g.conf = 0;
  }

  int sideOfCall(const char* c) {
    for (int s = 0; s < 2; s++) if (st[s].call.n && !strcmp(st[s].call.v, c)) return s;
    return -1;
  }

  // chi trasmette, dal contenuto. Ritorna true se deciso.
  bool contentSpeaker(Msg& g, int& side, uint8_t& conf, bool final) {
    char spk[WLEN] = "", adr[WLEN] = "";
    uint8_t c = 0;
    // "X DE Y" / "DE Y": parla Y
    for (int j = 0; j < g.nw; j++) {
      if (strcmp(g.w[j].t, "DE")) continue;
      if (j + 1 < g.nw && (g.w[j + 1].kind == K_CALL || g.w[j + 1].kind == K_MYCALL)) {
        strcpy(spk, g.w[j + 1].t); c = 95;
        if (j > 0 && (g.w[j - 1].kind == K_CALL || g.w[j - 1].kind == K_MYCALL)) strcpy(adr, g.w[j - 1].t);
        break;
      }
    }
    // "CQ ... IK1ABC" senza DE: parla chi chiama
    if (!c) {
      bool cq = false;
      for (int j = 0; j < g.nw; j++) {
        if (!strcmp(g.w[j].t, "CQ")) cq = true;
        else if (cq && (g.w[j].kind == K_CALL || g.w[j].kind == K_MYCALL)) { strcpy(spk, g.w[j].t); c = 75; break; }
      }
    }
    // comincia col nominativo dell'altro, senza DE: parla chi non e' nominato
    if (!c && final && g.nw > 0) {
      int j = 0;
      while (j < g.nw && (!strcmp(g.w[j].t, "R") || !strcmp(g.w[j].t, "RR"))) j++;
      if (j < g.nw && (g.w[j].kind == K_CALL || g.w[j].kind == K_MYCALL)) {
        int s = sideOfCall(g.w[j].t);
        if (s >= 0) {
          strcpy(adr, g.w[j].t);
          if (st[1 - s].call.n) strcpy(spk, st[1 - s].call.v);
          side = 1 - s; conf = 75;
          strncpy(g.speaker, spk, WLEN); strncpy(g.addressee, adr, WLEN);
          return true;
        }
      }
    }
    if (!c) return false;
    strncpy(g.speaker, spk, WLEN); strncpy(g.addressee, adr, WLEN);
    int s = sideOfCall(spk);
    if (s < 0) {
      int a = adr[0] ? sideOfCall(adr) : -1;
      if (a >= 0) s = 1 - a;
      else if (!st[0].call.n && !st[1].call.n) s = 0;                 // il primo che si presenta va a sinistra
      else if (!st[0].call.n || !st[1].call.n) s = st[0].call.n ? 1 : 0;
      else s = -2;                                                     // terzo nominativo: nuovo QSO
    }
    if (s == -2) { if (!final) return false; side = -2; conf = c; return true; }
    side = s; conf = c;
    return true;
  }

  void assignFromContent(Msg& g, bool quiet) {
    if (g.manual) return;
    int s = -1; uint8_t c = 0;
    if (contentSpeaker(g, s, c, true) && s >= 0) { g.side = s; g.conf = c; return; }
    (void) quiet;
  }

  void closeMsg(Msg& g, uint32_t now) {
    endWord(g);
    g.open = false; g.t1 = now;
    if (g.nw == 0) { count--; head = (head + MAXM - 1) % MAXM; version++; return; }   // vuoto: si toglie
    if (!g.manual) {
      int s = -1; uint8_t c = 0;
      bool byContent = contentSpeaker(g, s, c, true);
      if (byContent && s == -2) {
        // terzo nominativo: nuovo QSO. Resta la stazione nominata come destinatario (se c'e'),
        // l'altra viene sostituita.
        int keep = g.addressee[0] ? sideOfCall(g.addressee) : -1;
        int repl = keep >= 0 ? 1 - keep : (profDist(g, st[0]) < profDist(g, st[1]) ? 0 : 1);
        qsoId++;
        Station kept = keep >= 0 ? st[keep] : Station();
        st[0].clear(); st[1].clear();
        if (keep >= 0) st[keep] = kept;
        g.qso = qsoId;
        g.qsoStart = true;
        s = repl;
      }
      if (byContent && s >= 0) { g.side = s; g.conf = c; }
      else {
        // profilo del segnale
        float d0 = profDist(g, st[0]), d1 = profDist(g, st[1]);
        Msg* prev = nullptr;
        for (int i = count - 2; i >= 0; i--) { Msg& q = at(i); if (!q.divider && q.side >= 0) { prev = &q; break; } }
        if (d0 < 90 && d1 < 90 && fabsf(d0 - d1) > 1.5f && (d0 < 2.5f || d1 < 2.5f)) { g.side = d0 < d1 ? 0 : 1; g.conf = 65; }
        else if ((d0 < 1.5f) != (d1 < 1.5f) && (d0 < 90) != (d1 < 90)) { g.side = d0 < 1.5f ? 0 : 1; g.conf = 55; }
        else if (prev) { g.side = 1 - prev->side; g.conf = 35; }   // si alterna col precedente
        else { g.side = 0; g.conf = 25; }
        if (g.side >= 0 && st[g.side].call.n && !g.speaker[0]) strncpy(g.speaker, st[g.side].call.v, WLEN);
      }
    }
    rebuild();
    version++;
  }

  // Ricalcola stazioni e fase da tutti i passaggi del QSO attuale
  void rebuild() {
    Station keep[2] = {st[0], st[1]};
    for (int s = 0; s < 2; s++) { st[s].call.clear(); st[s].name.clear(); st[s].qth.clear(); st[s].rst.clear(); st[s].ref.clear(); st[s].loc.clear(); st[s].nProf = 0; st[s].tone = st[s].lvl = st[s].wpm = 0; st[s].msgs = 0; }
    Phase ph = PH_NONE;
    for (int i = 0; i < count; i++) {
      Msg& g = at(i);
      if (g.divider || g.qso != qsoId || g.open || g.side < 0) continue;
      Station& S = st[g.side];
      Station& O = st[1 - g.side];
      S.msgs++;
      if (g.speaker[0] && isCall(g.speaker) && (g.conf >= 70 || g.manual)) S.call.set(g.speaker);
      if (g.addressee[0] && isCall(g.addressee) && !O.call.n) O.call.set(g.addressee);
      if (g.nFeat >= 3 && (g.conf >= 55 || g.manual)) {
        float a = 1.0f / (S.nProf + 1);
        S.tone += (g.tone() - S.tone) * a; S.lvl += (g.lvl() - S.lvl) * a; S.wpm += (g.wpm() - S.wpm) * a;
        S.nProf++;
      }
      bool cq = false, bye = false, exch = false;
      for (int j = 0; j < g.nw; j++) {
        const char* w = g.w[j].t;
        const char* nx = j + 1 < g.nw ? g.w[j + 1].t : "";
        if (!strcmp(w, "CQ")) cq = true;
        if (inL(w, BYE)) bye = true;
        const char* nx2 = j + 2 < g.nw ? g.w[j + 2].t : "";
        if ((!strcmp(w, "NAME") || !strcmp(w, "NM") || !strcmp(w, "OP")) && nx[0] && !inL(nx, KEYS) && !isCall(nx) && !hasUnk(nx)) {
          S.name.set(nx); exch = true;
          if (!strcmp(nx, nx2)) S.name.set(nx);          // NAME JEAN JEAN: ripetuto = confermato
        }
        if (!strcmp(w, "QTH") && nx[0] && !inL(nx, KEYS) && !hasUnk(nx)) {
          S.qth.set(nx); exch = true;
          if (!strcmp(nx, nx2)) S.qth.set(nx);
        }
        // "TU MARIO", "GM MARIO": il nome dell'altro ripetuto da questa stazione lo conferma
        if (O.name.n && !strcmp(w, O.name.v) && j > 0 && strcmp(g.w[j - 1].t, "NAME") && strcmp(g.w[j - 1].t, "OP")) O.name.set(w);
        if (isRst(w)) { S.rst.set(w); exch = true; }
        if (g.w[j].kind == K_REF) S.ref.set(w);
        if (g.w[j].kind == K_LOC) S.loc.set(w);
      }
      if (cq && !exch) ph = PH_CQ;
      else if (bye && (ph == PH_EXCH || ph == PH_BYE || exch)) ph = PH_BYE;
      else if (exch) ph = PH_EXCH;
      else if (g.addressee[0] || g.speaker[0]) ph = (ph == PH_NONE || ph == PH_CQ) ? PH_CALL : ph;
    }
    // il nominativo si tiene anche se nessun passaggio lo conferma piu' (es. dopo correzioni)
    for (int s = 0; s < 2; s++) if (!st[s].call.n && keep[s].call.n) st[s].call = keep[s].call;
    phase = ph;
  }
};

} // namespace brain
