// cw_split.h - CW Sense Tab5 (dalla OLR Suite Tab5 v2.39): "parole attaccate".
// Aggiunta CW Sense: i nominativi gia' sentiti nel QSO (known[]) valgono come il proprio.
//
// Quando l'operatore (o il decoder) non lascia abbastanza pausa tra due parole, arrivano
// cose come "CQCQDEIU1OLR" o "TU73". Alla fine di ogni parola si prova a dividerla in pezzi
// riconoscibili: parole chiave del CW (CQ, DE, TU, 73, 5NN, POTA...), nominativi, RST.
//
// Regole prudenti (richiesta dell'utente: nomi, parole normali, locatori e nominativi veri
// devono restare interi):
//  - ogni pezzo deve essere riconosciuto, altrimenti la parola resta com'e';
//  - un locatore (JN35TB), un RST o una parola chiave interi non si toccano mai;
//  - ogni pezzo "costa" un punto: la divisione vince solo se vale piu' della parola intera
//    e almeno 2 punti. Le parole chiave deboli (ES, OP, GM, ANT...) da sole non bastano,
//    quindi "ANTES" o "GMOP" restano interi; servono pezzi forti (CQ, DE, TU, 73, RST,
//    nominativi). Un nominativo intero valido (IK2ABK, DL1ABC) resta intero perche' le sue
//    parti non sono pezzi riconosciuti.
//
// Funzioni pure (char*), nessuna dipendenza da Arduino: provate anche sul PC.
#pragma once
#include <string.h>
#include <ctype.h>

namespace cwsplit {

static const int MAXW = 24;

// Parole chiave forti: tipiche del CW, quasi mai dentro una parola normale.
static const char *const kStrong[] = {
  "CQ", "DE", "TU", "73", "72", "88", "5NN", "599", "UR", "RST", "QTH", "NAME", "TNX", "TKS",
  "FB", "QRZ", "QRZ?", "BK", "KN", "SK", "POTA", "SOTA", "WWFF", "IOTA", "TEST", "QSL", "QRP",
  "AGN", "PSE", "HR", "GL", "CUL", nullptr};
// Parole chiave deboli: frequenti nel CW ma corte, possono comparire per caso.
static const char *const kWeak[] = {
  "ES", "OP", "RIG", "ANT", "PWR", "WX", "GM", "GA", "GE", "GN", "HW", "NR", "ER", "SRI",
  "DR", "OM", "YL", "VY", "TX", "RX", "DX", nullptr};

static bool inList(const char *w, const char *const *list) {
  for (int i = 0; list[i]; i++) if (strcmp(w, list[i]) == 0) return true;
  return false;
}

static bool isLocatorC(const char *w) {
  int n = (int) strlen(w);
  if (n != 4 && n != 6 && n != 8) return false;
  if (w[0] < 'A' || w[0] > 'R' || w[1] < 'A' || w[1] > 'R') return false;
  if (!isdigit((unsigned char) w[2]) || !isdigit((unsigned char) w[3])) return false;
  if (n >= 6 && (w[4] < 'A' || w[4] > 'X' || w[5] < 'A' || w[5] > 'X')) return false;
  if (n == 8 && (!isdigit((unsigned char) w[6]) || !isdigit((unsigned char) w[7]))) return false;
  return true;
}

static bool isRstC(const char *w) {
  if (strlen(w) != 3) return false;
  if (w[0] < '1' || w[0] > '5') return false;
  for (int i = 1; i < 3; i++) if (!isdigit((unsigned char) w[i]) && w[i] != 'N') return false;
  return true;
}

// Stessa forma di CwSmart::isCallsign() (prefisso 1-3 caratteri con almeno una lettera,
// 1-2 cifre, suffisso 1-4 lettere, eventuali /P /QRP...). Ritorna la lunghezza del
// suffisso (1-4) se e' un nominativo, 0 altrimenti.
static int callsignSuffix(const char *w) {
  if (isLocatorC(w)) return 0;
  char b[MAXW];
  strncpy(b, w, sizeof(b) - 1);
  b[sizeof(b) - 1] = 0;
  char *parts[4];
  int np = 0;
  char *save = nullptr;
  for (char *t = strtok_r(b, "/", &save); t && np < 4; t = strtok_r(nullptr, "/", &save)) parts[np++] = t;
  if (np == 0) return 0;
  char *base = parts[0];
  for (int i = 1; i < np; i++) if (strlen(parts[i]) > strlen(base)) base = parts[i];
  int n = (int) strlen(base);
  if (n < 3 || n > 8) return 0;
  int ld = -1, digits = 0;
  for (int i = 0; i < n; i++) {
    if (!isalnum((unsigned char) base[i])) return 0;
    if (isdigit((unsigned char) base[i])) { ld = i; digits++; }
  }
  if (ld < 1 || digits > 2) return 0;
  int suf = n - ld - 1;
  if (suf < 1 || suf > 4) return 0;
  for (int i = ld + 1; i < n; i++) if (!isalpha((unsigned char) base[i])) return 0;
  int letters = 0;
  for (int i = 0; i < ld; i++) if (isalpha((unsigned char) base[i])) letters++;
  if (letters == 0 || ld > 3) return 0;
  return suf;
}

// Valore di un pezzo riconosciuto (0 = non riconosciuto).
static const char *const *s_known = nullptr;   // nominativi gia' sentiti (CW Sense)
static int s_nKnown = 0;
static int pieceScore(const char *p, const char *myCall) {
  if (myCall && myCall[0] && strcmp(p, myCall) == 0) return 4;
  for (int i = 0; i < s_nKnown; i++) if (s_known[i] && strcmp(p, s_known[i]) == 0) return 4;
  if (inList(p, kStrong)) return 3;
  if (isRstC(p)) return 3;
  int suf = callsignSuffix(p);
  if (suf) {
    // Come pezzo di una divisione si accettano solo nominativi di forma comune: prefisso
    // prima della cifra di 1-2 caratteri (I, IU, F, DL, 4X...). Prefissi di 3 lettere
    // ("OXF5ROX") nascono quasi sempre da un taglio sbagliato. Suffissi di 1 o 4 lettere
    // esistono ma sono meno probabili: valgono meno.
    const char *b = p;
    const char *sl = strchr(p, '/');
    if (sl && (int) (sl - p) < 3) b = sl + 1;   // "EA8/IK2ABK": conta la parte lunga
    int pre = 0;
    while (b[pre] && !isdigit((unsigned char) b[pre])) pre++;
    if (pre == 0 && isdigit((unsigned char) b[0])) { pre = 1; while (b[pre] && !isdigit((unsigned char) b[pre])) pre++; }
    if (pre > 2) return 0;
    if (suf == 1) return 0;   // "IK2A": quasi sempre un pezzo di nominativo tagliato
    return suf == 4 ? 1 : 2;
  }
  if (inList(p, kWeak)) return 1;
  return 0;
}

// Divide w (maiuscolo, max 23 caratteri) se conviene. myCall: proprio nominativo senza
// /P (puo' essere vuoto). cuts[]: posizioni dove inserire uno spazio (crescenti).
// Ritorna il numero di tagli (0 = parola lasciata intera).
static int splitImpl(const char *w, const char *myCall, int cuts[], int maxCuts);
static int split(const char *w, const char *myCall, int cuts[], int maxCuts,
                 const char *const *known = nullptr, int nKnown = 0) {
  s_known = known; s_nKnown = nKnown;
  int k = splitImpl(w, myCall, cuts, maxCuts);
  s_known = nullptr; s_nKnown = 0;
  return k;
}
static int splitCore(const char *w, const char *myCall, int cuts[], int maxCuts);
// CW Sense: una "K" (passo) attaccata in fondo si stacca se il resto e' riconosciuto
// ("F5ROXF5ROXK" -> F5ROX F5ROX K). Un nominativo che finisce per K (IK2ABK) resta intero,
// a meno che senza la K non sia un nominativo gia' sentito nel QSO.
static int splitImpl(const char *w, const char *myCall, int cuts[], int maxCuts) {
  int k = splitCore(w, myCall, cuts, maxCuts);
  if (k > 0) return k;
  int n = (int) strlen(w);
  if (n >= 4 && n < MAXW && w[n - 1] == 'K' && maxCuts > 1) {
    char stem[MAXW];
    memcpy(stem, w, n - 1); stem[n - 1] = 0;
    bool stemKnown = (myCall && myCall[0] && !strcmp(stem, myCall)) || inList(stem, kStrong);
    for (int i = 0; i < s_nKnown; i++) if (s_known[i] && !strcmp(stem, s_known[i])) stemKnown = true;
    if (stemKnown) { cuts[0] = n - 1; return 1; }
    int k2 = splitCore(stem, myCall, cuts, maxCuts - 1);
    if (k2 > 0) { cuts[k2] = n - 1; return k2 + 1; }
  }
  return 0;
}
static int splitCore(const char *w, const char *myCall, int cuts[], int maxCuts) {
  int n = (int) strlen(w);
  if (n < 3 || n >= MAXW) return 0;
  for (int i = 0; i < n; i++) {
    char c = w[i];
    if (!(isupper((unsigned char) c) || isdigit((unsigned char) c) || c == '/' || c == '?')) return 0;
  }
  // parola intera gia' riconosciuta come locatore/RST/parola chiave: non si tocca
  if (isLocatorC(w) || isRstC(w) || inList(w, kStrong) || inList(w, kWeak)) return 0;
  if (myCall && myCall[0] && strcmp(w, myCall) == 0) return 0;
  for (int i = 0; i < s_nKnown; i++) if (s_known[i] && strcmp(w, s_known[i]) == 0) return 0;
  int whole = pieceScore(w, myCall);
  int wholeVal = whole ? whole - 1 : -1000;

  // Programmazione dinamica su (fine, inizio dell'ultimo pezzo): best[i][j] = miglior
  // valore per w[0..i) con l'ultimo pezzo w[j..i). Un pezzo uguale al precedente vale +2
  // ("F5ROXF5ROX" -> F5ROX F5ROX e non F5RO XF5ROX; "CQCQ" -> CQ CQ).
  const int NEG = -100000;
  static int best[MAXW + 1][MAXW + 1], prevJ[MAXW + 1][MAXW + 1], cnt[MAXW + 1][MAXW + 1];
  static int ps[MAXW + 1][MAXW + 1];   // punteggio del pezzo w[j..i)
  for (int i = 0; i <= n; i++) for (int j = 0; j <= n; j++) { best[i][j] = NEG; prevJ[i][j] = -1; cnt[i][j] = 0; ps[i][j] = 0; }
  char piece[MAXW];
  for (int j = 0; j < n; j++) for (int i = j + 1; i <= n; i++) {
    memcpy(piece, w + j, i - j);
    piece[i - j] = 0;
    ps[i][j] = pieceScore(piece, myCall);
  }
  for (int i = 1; i <= n; i++) {
    for (int j = 0; j < i; j++) {
      int s = ps[i][j];
      if (!s) continue;
      if (j == 0) { best[i][0] = s - 1; cnt[i][0] = 1; continue; }
      for (int k = 0; k < j; k++) {
        if (best[j][k] == NEG) continue;
        int v = best[j][k] + s - 1;
        if (j - k == i - j && memcmp(w + k, w + j, i - j) == 0) v += 2;
        if (v > best[i][j] || (v == best[i][j] && cnt[j][k] + 1 < cnt[i][j])) { best[i][j] = v; prevJ[i][j] = k; cnt[i][j] = cnt[j][k] + 1; }
      }
    }
  }
  int bj = -1, bv = NEG;
  for (int j = 1; j < n; j++) if (best[n][j] > bv || (best[n][j] == bv && bj >= 0 && cnt[n][j] < cnt[n][bj])) { bv = best[n][j]; bj = j; }
  if (bj < 0 || bv == NEG) return 0;
  if (bv < 2 || bv <= wholeVal) return 0;
  // ricostruisce i tagli (posizioni di inizio dei pezzi dopo il primo)
  int tmp[MAXW], k = 0;
  { int i = n, j = bj; while (j > 0) { tmp[k++] = j; int pj = prevJ[i][j]; i = j; j = pj; } }
  if (k < 1 || k > maxCuts) return 0;
  for (int t = 0; t < k; t++) cuts[t] = tmp[k - 1 - t];
  // Un nominativo intero valido (IK2ABK) si divide solo se comincia con una parola chiave
  // forte o un RST attaccati ("DEF5ROX" -> DE F5ROX, "TU5NN" -> TU 5NN), mai a meta'.
  if (whole) {
    memcpy(piece, w, cuts[0]);
    piece[cuts[0]] = 0;
    if (!inList(piece, kStrong) && !isRstC(piece)) return 0;
  }
  return k;
}

} // namespace cwsplit
