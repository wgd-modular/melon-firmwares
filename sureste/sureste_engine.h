// Sureste engines for Melon: real-time ports of the percussive voices of the
// Sureste sound bank (Esporas/banco-sonidos.html, by Joaquín Contreras Soto).
//
// The bank renders every note offline into a 3.5 s buffer and normalises it to
// a 0.8 peak. Here every voice runs sample by sample. The normalisation gains
// come from a table measured offline with this same code (dev/calib.cpp writes
// sureste_gains.h), indexed by engine, pitch and strike strength.
//
// With vel = 1 and decay = 1 an engine follows the bank's reference sound.
// vel goes up to 2 (accent) and changes timbre as well as level: brighter excitation,
// more upper partials, overtones that ring longer, more nail on the strings.
//
// Signal chain of one engine:
//   source (modes and/or strings) -> pitch warp (glide/bend) -> + attack
//   transient -> x n1 -> body filters -> onset ramp -> + late transient ->
//   nonlinear stage (buzz, saturation, rattles) -> x n2
// n1 is the bank's first normalisation for engines whose nonlinear stage
// depends on level; n2 is the final one.
//
// Portable C++: compiles for the RP2350 and for the desktop harness in dev/.

#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#ifndef ESP_FAST
#define ESP_FAST
#endif

namespace esp {

static const float PI_F = 3.14159265358979f;
static const float NOTE_SEC = 3.5f;  // bank note length; modal T60s are relative to it
static const int ARENA = 8192;       // string delay memory per voice (floats)
static const int KS_MAX = 2048;      // longest string (~18 Hz at 36.6 kHz)
static const int EXC_MAX = 512;
static const int MAX_MODES = 20;
static const int MAX_STR = 12;
static const int WARP_LEN = 512, WARP_MASK = 511, WARP_LOOK = 384;  // room for the koto's accented bend

enum Engine : uint8_t {
  HANDPAN = 0, HANDPAN_GU, GAMELAN, GAMBALI, BALAFON, LIKEMBE, SANZA, MBIRA,
  RONROCO, CHARANGO, KORA, KOTO, GUITARRON, DIABLITOS, PIZZ, SANTUR,
  METAL, MADERA, MARIMBA_OAX, CUENCOS,  // modales tipo Rings y cuencos (2026-11-21)
  LAMELO,  // lamelófonos: sanza -> likembé -> mbira según la posición de P1 (2026-12-04)
  GAMELAN_FAM,  // gamelán -> campanas de Bali -> cuencos según la posición de P1 (2026-12-04)
  HANDPAN_FAM,  // handpan -> handpan con gu según la posición de P1 (2026-12-04)
  BARRAS,  // barras: madera -> marimba de Oaxaca -> balafón -> metal según la posición de P1 (2026-12-04)
  CUERDAS,  // cuerdas de caja: ronroco -> charango -> guitarrón según la posición de P1 (2026-12-04)
  ARPAS,  // arpas y cítaras: kora -> koto -> santur según la posición de P1 (2026-12-04)
  NUM_ENGINES, NO_ENGINE = 0xFF
};

static const char* const ENGINE_NAMES[NUM_ENGINES] = {
  "handpan", "handpan_gu", "gamelan", "gambali", "balafon", "likembe", "sanza", "mbira",
  "ronroco", "charango", "kora", "koto", "guitarron", "diablitos", "pizz", "santur",
  "metal", "madera", "marimba_oaxaca", "cuencos", "lamelo", "gamelan_fam", "handpan_fam", "barras", "cuerdas", "arpas"};

// What the button steps through. In a pair, accented notes play b.
// Only sounds that are already built as a family (P1 moves the timbre along an axis) are listed.
// Families still to build (their engines stay in this file and in the git history):
//   handpan > handpan + gu | gamelan > Bali bells > metal > bowls | madera > Oaxaca marimba > balafon
//   ronroco > charango > guitarron | kora > koto > santur
// LAMELO: sanza -> likembé -> mbira, GAMELAN_FAM: gamelan -> Bali bells -> bowls, HANDPAN_FAM: handpan -> handpan + gu,
// BARRAS: wood bar -> Oaxaca marimba -> balafon -> brass bar, CUERDAS: ronroco -> charango -> guitarron,
// ARPAS: kora -> koto -> santur (all done, 2026-12-04). The pizzicato was left out.
struct Sound { uint8_t a, b; };
static const Sound SOUNDS[] = {{LAMELO, NO_ENGINE}, {GAMELAN_FAM, NO_ENGINE}, {HANDPAN_FAM, NO_ENGINE}, {BARRAS, NO_ENGINE}, {CUERDAS, NO_ENGINE}, {ARPAS, NO_ENGINE}};
static const int NUM_SOUNDS = sizeof(SOUNDS) / sizeof(SOUNDS[0]);

// Sounds whose POT1 is a position on an axis (the strike stays at the reference strength).
static inline bool hasAxis(uint8_t e) { return e == LAMELO || e == GAMELAN_FAM || e == HANDPAN_FAM || e == BARRAS || e == CUERDAS || e == ARPAS; }
// The three engines of a family whose gain tables are blended along the axis (log2); false for the others.
static inline bool famTriple(uint8_t e, uint8_t* t) {
  switch (e) {
    case LAMELO:  t[0] = SANZA;    t[1] = LIKEMBE; t[2] = MBIRA;    return true;
    case CUERDAS: t[0] = RONROCO;  t[1] = CHARANGO; t[2] = GUITARRON; return true;
    case ARPAS:   t[0] = KORA;     t[1] = KOTO;    t[2] = SANTUR;   return true;
    default: return false;
  }
}
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float hpmCurve(float t, float c, float mx) { return t <= 0.5f ? c * t * 2.0f : c + (mx - c) * (t - 0.5f) * 2.0f; }
static inline float hpmBrillo(float t) { return hpmCurve(t, 0.70f, 2.40f); }
static inline float hpmParc(float t) { return hpmCurve(t, 0.90f, 3.60f); }
static inline float hash01(double s) { double v = sin(s) * 43758.5453; return (float)(v - floor(v)); }


// Engines whose bank render normalises before a level-dependent stage.
static inline bool usesN1(uint8_t e) { return e == BALAFON || e == LIKEMBE || e == SANZA || e == MBIRA || e == LAMELO; }
// Engines whose final gain only pulls the level down (bank applyBuzz).
static inline bool finalIfOver(uint8_t e) { return e == BALAFON || e == LIKEMBE || e == SANZA; }

struct Rng {
  uint32_t s;
  inline float uni() { s = s * 1664525u + 1013904223u; return (float)(s >> 8) * (1.0f / 16777216.0f); }
  inline float bip() { return uni() * 2.0f - 1.0f; }
};

enum ModeKind : uint8_t { FUND = 0, OVER, BODY };
struct Mode { float cw, a1, a2, g, y1, y2, t60; uint8_t kind; };

struct Peak {
  float b0, b1, b2, a1, a2, x1, x2, y1, y2;
  void set(float sr, float f0, float Q, float gainDB) {
    float A = powf(10.0f, gainDB / 40.0f), w0 = 2.0f * PI_F * f0 / sr;
    float al = sinf(w0) / (2.0f * Q), c = cosf(w0), a0 = 1.0f + al / A;
    b0 = (1.0f + al * A) / a0; b1 = -2.0f * c / a0; b2 = (1.0f - al * A) / a0;
    a1 = -2.0f * c / a0; a2 = (1.0f - al / A) / a0;
    x1 = x2 = y1 = y2 = 0.0f;
  }
  void setHP(float sr, float f0, float Q) {  // 2nd-order high-pass, same structure
    float w0 = 2.0f * PI_F * f0 / sr, al = sinf(w0) / (2.0f * Q), c = cosf(w0), a0 = 1.0f + al;
    b0 = (1.0f + c) * 0.5f / a0; b1 = -(1.0f + c) / a0; b2 = b0;
    a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
    x1 = x2 = y1 = y2 = 0.0f;
  }
  ESP_FAST inline float run(float x) {
    float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    return y;
  }
};

// Karplus-Strong string from the bank's ks2Render. The bank tunes the string by
// resampling the finished buffer; here a first-order allpass in the loop gives
// the fractional delay (Jaffe & Smith).
struct KsString {
  float* buf;
  int N, idx, wait;
  // live pitch: the loop becomes a delay line of variable length (read pointer between the samples)
  int cap, w;                // capacity of the buffer and write position (variable mode)
  bool varMode;
  float Lc, Lt, outPrev, ratioCur, mulLast;
  int fadeN, fadeI;  // fade-in for a string that starts late (its loop starts mid-wave)
  float f, rho, t60, gain, apC, apX1, apY1;
  bool bypass;  // added after the body filters (santur's sympathetic halo)

  int init(Rng& r, float* mem, int memLeft, float sr, float freq, float pluckPos, float bright,
           float t60s, float g, float detCents, float noise, float delayMs) {
    f = freq * powf(2.0f, detCents / 1200.0f);
    float Nreal = sr / f;
    N = (int)floorf(Nreal + 0.4f);  // loop = N - 0.5 (average) + allpass 0.1..1.1
    if (N < 4) N = 4;
    if (N > KS_MAX) N = KS_MAX;
    bypass = false;
    if (N > memLeft) { N = 0; gain = 0.0f; return 0; }
    // spare room so the string can be lengthened (a lower pitch) while it rings: a fifth of what is left,
    // up to one more loop; a note in the lowest octave may get less and then stops following earlier
    int extra = (memLeft - N) / 5;
    if (extra > N + 4) extra = N + 4;
    if (extra < 0) extra = 0;
    cap = N + extra;
    varMode = false; ratioCur = 1.0f; mulLast = 1.0f; outPrev = 0.0f;
    buf = mem;
    float frac = Nreal + 0.5f - (float)N;
    apC = (1.0f - frac) / (1.0f + frac);
    apX1 = apY1 = 0.0f;
    float pp = clampf(pluckPos, 0.02f, 0.5f);
    int D = (int)lrintf((float)N * pp);
    if (D < 1) D = 1;
    noise = clampf(noise, 0.0f, 1.0f);
    float cut = fminf(1.0f, 0.08f + bright * 0.9f), lp = 0.0f, triMean = 0.0f;
    static float noiseTmp[KS_MAX];
    for (int i = 0; i < N; i++) { lp += cut * (r.bip() - lp); noiseTmp[i] = lp; }
    for (int i = 0; i < N; i++) triMean += (i < D) ? (float)i / D : (float)(N - i) / (N - D);
    triMean /= N;
    for (int i = 0; i < N; i++) {
      float tri = (i < D) ? (float)i / D : (float)(N - i) / (N - D);
      buf[i] = (1.0f - noise) * (tri - triMean) * 1.6f + noise * (noiseTmp[i] - noiseTmp[(i - D + N) % N]);
    }
    t60 = t60s;
    gain = g;
    idx = 0;
    wait = (int)lrintf(fmaxf(0.0f, delayMs) * sr / 1000.0f);
    fadeN = wait > 0 ? (int)lrintf(sr * 0.002f) : 0;
    fadeI = 0;
    setDecay(1.0f);
    return cap;
  }
  // a wide fingertip: round the initial shape with two circular box filters
  // of width frac * N (fewer high harmonics from the first sample)
  void soften(float frac) {
    int w = (int)lrintf(frac * N);
    if (N == 0 || w < 2) return;
    static float tmp[KS_MAX];
    for (int pass = 0; pass < 2; pass++) {
      float acc = 0.0f;
      for (int i = 0; i < w; i++) acc += buf[i];
      for (int i = 0; i < N; i++) {
        tmp[(i + w / 2) % N] = acc / w;
        acc += buf[(i + w) % N] - buf[i];
      }
      for (int i = 0; i < N; i++) buf[i] = tmp[i];
    }
  }
  void setDecay(float mul) { mulLast = mul; if (N) rho = powf(10.0f, -3.0f / (fmaxf(0.05f, t60 * mul) * f * ratioCur)); }
  // The loop becomes a delay line of variable length. The samples of the ring go in order
  // (oldest first) to the start of the buffer; the same averaging as before keeps the sound.
  void toVar(float sr) {
    if (varMode || N == 0) return;
    static float tmp[KS_MAX];
    for (int i = 0; i < N; i++) tmp[i] = buf[(idx + i) % N];
    for (int i = 0; i < N; i++) buf[i] = tmp[i];
    w = N; if (w >= cap) w = 0;
    Lc = Lt = (float)N;
    varMode = true;
  }
  // ratio = current pitch / pitch of the strike
  void retune(float sr, float ratio) {
    if (N == 0) return;
    toVar(sr);
    ratioCur = ratio;
    float Lw = sr / (f * ratio) + 0.5f;        // loop length for this pitch (the averaging gives -0.5)
    Lt = fminf((float)(cap - 2), fmaxf(3.0f, Lw));
    setDecay(mulLast);                         // the decay time stays the same in seconds
  }
  ESP_FAST inline float runVar() {
    Lc += (Lt - Lc) * 0.02f;
    float rd = (float)w - Lc;
    if (rd < 0.0f) rd += (float)cap;
    int i0 = (int)rd; float fr = rd - (float)i0;
    int i1 = i0 + 1; if (i1 >= cap) i1 -= cap;
    int i2 = i1 + 1; if (i2 >= cap) i2 -= cap;
    float b0 = buf[i0], b1 = buf[i1], b2 = buf[i2];
    float cur = b0 + (b1 - b0) * fr;          // the sample that leaves the loop
    float nxt = b1 + (b2 - b1) * fr;          // the one after it (newer), as the ring averaged them
    float y = rho * 0.5f * (cur + nxt);
    buf[w] = y;
    if (++w >= cap) w = 0;
    if (fadeI < fadeN) { float t = (float)fadeI++ / fadeN; return cur * gain * t * t * (3.0f - 2.0f * t); }
    return cur * gain;
  }
  ESP_FAST inline float run() {
    if (wait > 0) { wait--; return 0.0f; }
    if (varMode) return runVar();
    int nx = idx + 1; if (nx >= N) nx = 0;
    float cur = buf[idx];
    float x = rho * 0.5f * (cur + buf[nx]);
    float y = apC * x + apX1 - apC * apY1;
    apX1 = x; apY1 = y;
    buf[idx] = y;
    idx = nx;
    if (fadeI < fadeN) { float t = (float)fadeI++ / fadeN; return cur * gain * t * t * (3.0f - 2.0f * t); }
    return cur * gain;
  }
};

// Bank applyBuzz: impulses at threshold crossings ring two metal resonators.
struct BuzzCfg { float th, gain, f1, r1, f2, r2; bool sparse; };
static const BuzzCfg BUZZ_NYEN = {0.08f, 8.0f, 4200.0f, 0.97f, 6800.0f, 0.97f, true};
static const BuzzCfg BUZZ_MIR  = {0.10f, 1.1f, 1900.0f, 0.90f, 3100.0f, 0.93f, false};
static const BuzzCfg BUZZ_MACH = {0.14f, 1.4f, 3300.0f, 0.96f, 5200.0f, 0.97f, true};

// Organic variation, the signature of Sureste: no two strikes are the same.
// Per note: strike strength (timbre) +-ORG_VEL, level 0..-ORG_LEVEL (0 to -2 dB),
// overtone balance +-ORG_PARC (where the finger or mallet lands), pluck point
// +-ORG_POS and nail noise +-ORG_NAIL on strings, and a start 0..ORG_TIME_MS late.
#ifndef ORG_VEL
#define ORG_VEL 0.08f
#endif
#ifndef ORG_LEVEL
#define ORG_LEVEL 0.22f
#endif
#ifndef ORG_PARC
#define ORG_PARC 0.20f
#endif
#ifndef ORG_POS
#define ORG_POS 0.06f
#endif
#ifndef ORG_NAIL
#define ORG_NAIL 0.25f
#endif
#ifndef ORG_TIME_MS
#define ORG_TIME_MS 3.0f
#endif
#ifndef PIZZ_EDGE_DB
#define PIZZ_EDGE_DB 5.0f
#endif
#ifndef PIZZ_MIN_DECAY
#define PIZZ_MIN_DECAY 0.12f
#endif
#ifndef PIZZ_NASAL
#define PIZZ_NASAL 0  // nasal zone + two-stage fundamental (on test)
#endif
#ifndef PIZZ_NASAL_HZ
#define PIZZ_NASAL_HZ 1050.0f
#endif
#ifndef PIZZ_NASAL_DB
#define PIZZ_NASAL_DB 12.0f
#endif
#ifndef PIZZ_VIB_CENTS
#define PIZZ_VIB_CENTS 0.0f  // left-hand vibrato, cents (0 = off; on test)
#endif
#ifndef PIZZ_GLIDE
#define PIZZ_GLIDE 6.0f
#endif
#ifndef PIZZ_ONSET_MS
#define PIZZ_ONSET_MS 10.0f
#endif
#ifndef PIZZ_THUMP
#define PIZZ_THUMP 0.0f
#endif
#ifndef BUZZ_BOOST
#define BUZZ_BOOST 4.0f
#endif
#ifndef BUZZ_CEIL
#define BUZZ_CEIL 0.15f
#endif
struct Buzz {
  float th, g, b1, b2, s1, d1, d2, s2, p1, p2, q1, q2, gate;
  bool above, sparse, soft;  // soft: the accent's louder buzz gets a soft ceiling
  void init(float sr, float amt, const BuzzCfg& c, float boost = 1.0f) {
    th = c.th * (1.15f - amt * 0.5f);
    g = amt * c.gain * boost;
    float w1 = 2.0f * PI_F * c.f1 / sr, w2 = 2.0f * PI_F * c.f2 / sr;
    b1 = 2.0f * c.r1 * cosf(w1); b2 = -c.r1 * c.r1; s1 = sinf(w1);
    d1 = 2.0f * c.r2 * cosf(w2); d2 = -c.r2 * c.r2; s2 = sinf(w2);
    p1 = p2 = q1 = q2 = 0.0f; gate = 1.0f; above = false; sparse = c.sparse; soft = boost > 1.0f;
  }
  ESP_FAST inline float run(float s, Rng& r) {
    float a = fabsf(s), x = 0.0f;
    if (a > th) {
      if (!above) {
        if (sparse && r.uni() < 0.25f) gate = r.uni() < 0.6f ? 1.0f : 0.15f;
        x = (a - th) * (0.7f + 0.6f * r.uni()) * gate;
      }
      above = true;
    } else above = false;
    float ya = x + b1 * p1 + b2 * p2; p2 = p1; p1 = ya;
    float yb = x + d1 * q1 + d2 * q2; q2 = q1; q1 = yb;
    float z = (ya * s1 + yb * s2) * g;
    if (soft) z = BUZZ_CEIL * tanhf(z * (1.0f / BUZZ_CEIL));
    return s + z;
  }
};

// Two-pole resonator used for the mbira's tin rattles and the handpan's "tok".
struct Reso {
  float a1, a2, g, y1, y2;
  void set(float sr, float f, float r) { float w = 2.0f * PI_F * f / sr; a1 = 2.0f * r * cosf(w); a2 = -r * r; g = sinf(w); y1 = y2 = 0.0f; }
  ESP_FAST inline float run(float x) { float y = x + a1 * y1 + a2 * y2; y2 = y1; y1 = y; return y; }
};

// One engine of one note.
struct Sub {
  uint8_t eng;
  float sr, freq, vel;
  Rng rng;
  int n, ns;  // output time, source time (ahead when warping)
  float n1, n2, lastA;

  Mode modes[MAX_MODES];
  int nModes;
  // live pitch (Libre mode): base angle and gain of every mode, base frequency of every ring
  bool rtInit = false;
  float rtW0[MAX_MODES], rtGk[MAX_MODES], rPf0[24], lastMul = 1.0f;
  float exc[EXC_MAX];
  int burstLen;

  KsString str[MAX_STR];
  int nStr;
  float byp;
  float* mem;
  int memLeft;

  Peak peaks[8];
  int nPeaks;
  bool hasMellow;
  float mz, mFc0, mFc1, mE, mDecay16, mA;
  int onsetN;

  bool hasWarp;
  float wbuf[WARP_LEN];
  int wIdx;
  float lag, glideC, glideE, glideK, bendC, bendT, bendW;
  // left-hand vibrato (pizzicato): the fingertip that stops the string rocks in
  // place; it starts after the pluck and slows down as the note dies
  bool vibOn;
  float vibPh, vibR0, vibR1, vibDepth, vibDelay, vibCents, vibAmp;
  bool accent;

  bool hasBuzz;
  Buzz buzz;

  // ── banco de filtros tipo Rings (Mutable Instruments, Emilie Gillet, MIT; rings/dsp/resonator.cc) ──
  // Metal, Madera y Marimba de Oaxaca. Mismo cálculo que el prototipo en JavaScript (tools/instrumento-overlay.html, fabricaRings).
  static const int RMAX = 24;
  int nRings, rCap;  // rCap: most resonators one note may use (the bars family lowers it to save CPU)
  float rPf[RMAX], rQ[RMAX], rG[RMAX], rR[RMAX], rH[RMAX], rA[RMAX], rS1[RMAX], rS2[RMAX];
  float exG, exR, exH, exS1, exS2, exImp, malLp, malAmp, malA;
  // membrana del resonador (marimba de Oaxaca): ruido por la envolvente de la tecla, dos resonadores a 2,1 y 3,4 kHz
  bool hasMemb; float mB1, mB2, mD1, mD2, mP1, mP2, mQ1, mQ2, mTh, mCant;

  // engine-specific
  float morph;   // position of P1 on the axis of the family sounds (0..1)
  float atkC, atkA;  // generic attack noise of the string families: low-pass coefficient and level
  float famGain; // BARRAS: level equalisation along the axis
  float lateW;   // weight of the sanza's finger "tuc" and thump (late())
  float tA, tB, bod, reg, lp;
  int trN;  // transient length
  Reso tok;
  float tokNivel, tokE, tokK;
  float satDrv, satNrm;
  bool latOn;
  float latAmt, latEa, latKa, latEd, latKd;
  Reso lat[3];
  bool latAbove;
  float latGate;

  // ── set-up helpers ────────────────────────────────────────────────────────
  float overtoneT() const { return 0.6f + 0.4f * vel; }  // accent: overtones ring longer
  float ksBright() const { return (vel - 1.0f) * 0.2f; }  // accent: brighter string
  float ksNoise() const { return 0.5f + 0.5f * vel; }     // accent: more nail
  float ksT60() const { return 0.85f + 0.15f * vel; }     // accent: rings a little longer

  void addMode(float f, float g, float tRel, uint8_t kind) {
    if (nModes >= MAX_MODES || f > sr * 0.45f || f <= 0.0f || g <= 0.0f) return;
    if (kind == OVER) g *= 1.0f + ORG_PARC * rng.bip();  // organic: overtone balance
    Mode& m = modes[nModes++];
    float w = 2.0f * PI_F * f / sr;
    m.cw = cosf(w);
    m.g = g * sinf(w);
    m.t60 = tRel * NOTE_SEC * (kind == OVER ? overtoneT() : 1.0f);
    m.kind = kind;
    m.y1 = m.y2 = 0.0f;
    // coefficients right away: a warp lookahead may run source() before
    // setDecay (the pizzicato is the first modal engine with a warp)
    float r = expf(-6.91f / (m.t60 * sr));
    m.a1 = 2.0f * r * m.cw;
    m.a2 = -r * r;
  }
  void makeBurst(float sec, float cut) {
    cut = fminf(1.9f, cut);
    burstLen = (int)lrintf(sr * sec);
    if (burstLen < 8) burstLen = 8;
    if (burstLen > EXC_MAX) burstLen = EXC_MAX;
    float l = 0.0f;
    for (int i = 0; i < burstLen; i++) {
      l += cut * (rng.bip() - l);
      exc[i] = l * (0.5f + 0.5f * cosf(PI_F * i / burstLen));
    }
  }
  KsString* addString(float f, float pos, float bright, float t60, float g, float det, float noise, float delayMs) {
    if (nStr >= MAX_STR) return nullptr;
    KsString& s = str[nStr];
    pos *= 1.0f + ORG_POS * rng.bip();      // organic: pluck point
    noise *= 1.0f + ORG_NAIL * rng.bip();   // organic: fingertip or nail
    int used = s.init(rng, mem, memLeft, sr, f, pos, clampf(bright, 0.0f, 1.0f), t60, g, det, noise, delayMs);
    if (!used) return nullptr;
    mem += used; memLeft -= used; nStr++;
    return &s;
  }
  void setMellow(float fc0, float fc1, float tau) {
    hasMellow = true;
    mFc0 = fc0; mFc1 = fc1; mE = 1.0f; mz = 0.0f;
    mDecay16 = expf(-16.0f / (tau * sr));
    mA = expf(-2.0f * PI_F * fc0 / sr);
  }
  // bend: rises to bendCents at bendTime (s) and falls back, width bendWidth (s)
  void setWarp(float glideCents, float tau, float bendCents, float bendTime = 0.18f, float bendWidth = 0.12f) {
    hasWarp = true;
    glideC = glideCents; glideE = 1.0f; glideK = expf(-1.0f / (tau * sr));
    bendC = bendCents; bendT = bendTime; bendW = bendWidth;
  }

  // ── engines ───────────────────────────────────────────────────────────────
  void setupHandpan() {
    float a = hpmBrillo(0.5f); a += (2.40f - a) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    const float tC = 0.30f;
    makeBurst(0.010f, 0.06f + a * 0.74f);
    addMode(freq, 1.0f, 0.60f, FUND);
    addMode(freq * 2.0f, 0.30f + parc * 0.45f, 0.90f, OVER);
    addMode(freq * 3.0f, 0.12f + parc * 0.40f, 0.60f, OVER);
    addMode(freq * 4.0f, parc * 0.18f, 0.35f, OVER);
    addMode(freq * 5.9f, parc * 0.10f, 0.20f, OVER);
    float dHz = 2.5f + tC * 4.0f;
    addMode(freq + dHz, tC * 0.70f, 0.75f, FUND);
    addMode(freq * 3.0f + dHz, (0.12f + parc * 0.4f) * tC * 0.8f, 0.75f, OVER);
  }
  void setupHandpanGu() {
    float a = hpmBrillo(0.5f); a += (2.40f - a) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    const float tC = 0.30f;
    makeBurst(0.010f, 0.06f + a * 0.74f);
    float jit = rng.bip() * 2.0f;  // whole-note jitter, cents
    auto det = [&](float c) { return powf(2.0f, (jit + c) / 1200.0f); };
    addMode(freq * 1.0f * det(0),   1.0f,                 0.46f, FUND);
    addMode(freq * 2.0f * det(-5),  0.30f + parc * 0.45f, 0.70f, OVER);
    addMode(freq * 3.0f * det(0),   0.12f + parc * 0.40f, 0.90f, OVER);
    addMode(freq * 4.0f * det(-15), parc * 0.18f,         0.80f, OVER);
    addMode(freq * 5.9f * det(-15), parc * 0.10f,         0.24f, OVER);
    addMode(60.0f * det(0), 0.35f * vel * vel, 0.20f, BODY);  // gu cavity
    addMode((freq + 6.0f) * det(0), tC * 0.70f, 0.75f, FUND);
    addMode((freq * 3.0f + 11.6f) * det(0), (0.12f + parc * 0.4f) * tC * 0.8f, 0.75f, OVER);
    // sympathetic pads of a D3 Kurd handpan, fixed pitches
    static const float kurd[9] = {146.83f, 220.00f, 233.08f, 261.63f, 293.66f, 329.63f, 349.23f, 392.00f, 440.00f};
    float symG = 0.06f * (0.5f + 0.5f * vel);
    for (int i = 0; i < 9; i++) addMode(kurd[i], symG, 0.65f, FUND);
    // "tok" of the dome: noise burst through a 280 Hz resonator
    tok.set(sr, 280.0f, expf(-PI_F * 280.0f / (5.0f * sr)));
    tokNivel = 0.20f * (0.6f + 0.4f * vel);
    tokE = 1.0f; tokK = expf(-1.0f / (sr * 0.012f));
    trN = (int)lrintf(sr * 0.04f);
  }
  void setupGamelan() {
    float a = hpmBrillo(0.5f); a += (2.40f - a) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    addMode(freq,          1.0f,                 0.90f, FUND);
    addMode(freq * 2.756f, 0.10f + parc * 0.35f, 0.18f, OVER);
    addMode(freq * 3.01f,  0.05f + parc * 0.15f, 0.30f, OVER);
    addMode(freq * 5.404f, 0.04f + parc * 0.18f, 0.10f, OVER);
    addMode(freq * 5.0f,   0.03f + parc * 0.08f, 0.12f, OVER);
    float dHz = hpmCurve(0.5f, 0.50f, 1.00f) * 8.0f;  // ombak 4 Hz
    addMode(freq + dHz,          0.5f,                          0.85f, FUND);
    addMode(freq * 2.756f + dHz, (0.10f + parc * 0.35f) * 0.5f, 0.18f, OVER);
    makeBurst(0.006f, 0.06f + a * 0.74f);
  }
  void setupGambali() {
    float bri = hpmBrillo(0.5f); bri += (2.40f - bri) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    float j = (float)(sin((double)freq * 91.7) * 0.5 + 0.5);
    float pj = 4.75f + j * 0.45f;
    addMode(freq,                       1.0f,                 0.90f, FUND);
    addMode(freq * (2.6f + j * 0.2f),   0.25f + parc * 0.30f, 0.55f, OVER);
    addMode(freq * pj,                  0.10f + parc * 0.20f, 0.40f, OVER);
    addMode(freq * (pj + 0.14f),        0.10f + parc * 0.20f, 0.40f, OVER);
    addMode(freq * (8.7f + j * 0.8f),   parc * 0.06f,         0.25f, OVER);
    addMode(freq * (15.8f + j * 1.6f),  parc * 0.04f,         0.25f, OVER);
    addMode(freq + hpmCurve(0.5f, 0.65f, 1.00f) * 10.0f, 0.5f, 0.85f, FUND);  // ombak 6.5 Hz
    makeBurst(0.002f, 0.10f + bri * 0.80f);
  }
  void setupBalafon() {
    float bri = hpmBrillo(0.5f); bri += (2.40f - bri) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    addMode(freq,          1.0f,                 0.90f, FUND);
    addMode(freq * 2.756f, 0.10f + parc * 0.30f, 0.25f, OVER);
    addMode(freq * 5.404f, 0.05f + parc * 0.14f, 0.12f, OVER);
    addMode(freq * 8.933f, 0.03f + parc * 0.07f, 0.07f, OVER);
    makeBurst(0.008f, 0.05f + bri * 0.50f);
    hasBuzz = true; buzz.init(sr, 0.5f, BUZZ_MIR);
  }
  void likembeModes() {
    float bri = hpmBrillo(0.5f); bri += (2.40f - bri) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    float j = (float)(sin((double)freq * 127.1) * 0.5 + 0.5);
    addMode(freq,                       1.0f,                 0.95f, FUND);
    addMode(freq * (4.6f + j * 0.9f),   0.08f + parc * 0.16f, 0.10f, OVER);
    addMode(freq * (13.2f + j * 1.6f),  0.03f + parc * 0.08f, 0.05f, OVER);
    addMode(150.0f + freq * 0.22f,      0.10f,                0.06f, BODY);
    makeBurst(0.003f, 0.10f + bri * 0.60f);
  }
  void setupLikembe() {
    likembeModes();
    hasBuzz = true; buzz.init(sr, 0.5f, BUZZ_MACH);
  }
  void setupMbira() {
    const float tC = 0.55f;
    likembeModes();
    satDrv = 1.35f + 0.5f * 0.5f; satNrm = tanhf(satDrv);
    float rPres = hash01(freq * 0.7), rLen = hash01(freq * 1.31), rAmt = hash01(freq * 2.17);
    latOn = accent || rPres > 0.32f;  // about two notes in three carry the tins; accents always
    latAmt = (1.5f + tC * 2.6f) * (0.55f + rAmt * 0.9f) * (accent ? 1.5f : 1.0f);
    latEa = 1.0f; latKa = expf(-1.0f / (0.008f * sr));
    latEd = 1.0f; latKd = expf(-1.0f / (((0.16f + tC * 0.4f) * (0.5f + rLen * 1.5f)) * (accent ? 1.6f : 1.0f) * sr));
    lat[0].set(sr, 3300.0f, 0.975f); lat[1].set(sr, 5600.0f, 0.975f); lat[2].set(sr, 7800.0f, 0.975f);
    latAbove = false; latGate = 1.0f;
  }
  void setupSanza() {
    const float tC = 0.3f;
    tA = 0.5f; tB = 0.5f;
    float tf = fminf(0.95f, 1.0f / NOTE_SEC);
    float bri = 0.20f + tA * 0.30f + vel * 0.08f;
    bod = 0.5f + tB * 0.7f;
    float beatHz = 0.3f + tC * 0.9f;
    float jd = (float)sin((double)freq * 53.3);
    float f0 = freq * powf(2.0f, jd * 12.0f / 1200.0f);
    float j = (float)(sin((double)freq * 127.1) * 0.5 + 0.5);
    addMode(f0,                      1.0f,                tf,         FUND);
    addMode(f0 + beatHz,             0.35f,               tf * 0.9f,  FUND);
    addMode(f0 * (3.6f + j * 0.5f),  0.11f + bod * 0.06f, tf * 0.22f, OVER);
    addMode(f0 * (5.0f + j * 0.4f),  0.07f + bod * 0.04f, tf * 0.16f, OVER);
    addMode(300.0f, 0.20f * bod, 0.040f, BODY);
    addMode(500.0f, 0.12f * bod, 0.030f, BODY);
    makeBurst(0.004f, 0.10f + bri * 0.35f);
    setMellow(clampf(f0 * 8.0f, 2200.0f, 4500.0f), clampf(f0 * 5.0f, 1400.0f, 2600.0f), 0.05f);
    peaks[nPeaks++].set(sr, 300.0f, 1.0f, 3.0f * bod);
    trN = (int)lrintf(sr * 0.030f);
    lp = 0.0f;
    hasBuzz = true; buzz.init(sr, accent ? 0.6f : 0.15f, BUZZ_MIR, accent ? BUZZ_BOOST : 1.0f);  // accent: the membrane wakes up
    lateW = 1.0f;
  }
  // ── String families: ronroco > charango > guitarron (CUERDAS) and kora > koto > santur (ARPAS) ──
  // Each instrument is described as a patch: its strings (up to 8), the gains of the body filters of the
  // family, the mellow low-pass, the pitch glide / bend and the attack noise. The patch of every point
  // is built with the formulas of setupRonroco, setupGuitarron, setupKora, setupKoto and setupSantur,
  // and the two neighbouring patches of the axis are interpolated field by field. A string that is not
  // there at one point comes in with its gain from zero. The charango point plays at the note's pitch
  // (in the pairs it was an octave above).
  struct StrSlot { float ratio, pos, bright, t60, g, det, noise, delay; bool bypass; };
  struct StrPatch {
    StrSlot s[8];
    float pkDb[8];
    float mel0, mel1, melTau;        // mellow cut-offs (Hz) and time constant; 16 kHz = open
    float glide, glideTau, bend, bendT, bendW;
    float atkC, atkA, atkMs, onsetMs;
  };
  static void patchInit(StrPatch& P) {
    for (int k = 0; k < 8; k++) P.s[k] = {1.0f, 0.2f, 0.5f, 1.0f, 0.0f, 0.0f, 0.3f, 0.0f, false};
    for (int k = 0; k < 8; k++) P.pkDb[k] = 0.0f;
    P.mel0 = P.mel1 = 16000.0f; P.melTau = 0.05f;
    P.glide = 0.0f; P.glideTau = 0.05f; P.bend = 0.0f; P.bendT = 0.18f; P.bendW = 0.12f;
    P.atkC = 0.5f; P.atkA = 0.0f; P.atkMs = 2.0f; P.onsetMs = 0.0f;
  }
  // body filters of each family: frequency (negative = times the note), Q
  static const float* famPeakF(int fam) {
    static const float F[2][8] = {{250.0f, 430.0f, 1100.0f, 3400.0f, -1.0f, 0, 0, 0},
                                  {170.0f, 330.0f, 1800.0f, 2800.0f, 893.0f, 1550.0f, -2.0f, 0}};
    return F[fam];
  }
  static const float* famPeakQ(int fam) {
    static const float Q[2][8] = {{1.2f, 1.5f, 1.0f, 0.7f, 1.0f, 1.0f, 1.0f, 1.0f},
                                  {1.0f, 0.9f, 1.3f, 1.1f, 1.4f, 0.9f, 1.2f, 1.0f}};
    return Q[fam];
  }
  void fillRonroco(StrPatch& P, float a, float b, float c) {
    patchInit(P);
    float k = clampf((a - 0.35f) / 0.6f, 0.0f, 1.0f);  // 0 ronroco, 1 charango
    float bright = fminf(1.0f, (0.36f + a * 0.48f + 0.10f + (vel - 1.0f) * 0.30f) * (0.85f + 0.25f * k));
    float pos = 0.34f - 0.18f * k;
    float oct = (0.50f + b * 0.58f) * (0.7f + 0.3f * vel) * (0.6f + 1.6f * k);
    float nz = ksNoise();
    float t60 = fmaxf(0.4f, fminf(NOTE_SEC * 0.95f, 4.2f * powf(300.0f / freq, 0.35f))) * ksT60() * (1.3f - 0.75f * k);
    float bc = 1200.0f * log2f((freq + 0.5f + c * 1.0f) / freq);
    P.s[0] = {1.0f, pos,        bright,                      t60 * 0.92f, 0.42f,                  -bc / 2, 0.13f * nz, 0.0f, false};
    P.s[1] = {1.0f, pos + 0.09f, bright * 0.9f,              t60 * 1.22f, 0.34f,                   bc / 2, 0.16f * nz, 1.5f, false};
    P.s[2] = {2.0f, pos,        fminf(1.0f, bright * 0.95f), t60 * 0.85f, 0.55f * oct,             bc * 0.5f, 0.12f * nz, 0.0f, false};
    P.s[3] = {1.0f, pos * 0.5f, fminf(1.0f, bright * 1.4f),  t60 * 0.9f,  0.010f + a * 0.008f,     0.0f,   0.10f * nz, 0.0f, false};
    P.pkDb[0] = 3.0f * (1.3f - 0.9f * k); P.pkDb[1] = 2.1f * (1.3f - 0.9f * k); P.pkDb[2] = -0.6f; P.pkDb[3] = 3.8f;
    float nylFc = clampf(freq * 12.0f, 4200.0f, 7500.0f) * (0.75f + 0.6f * k);
    P.mel0 = nylFc * 1.2f; P.mel1 = nylFc; P.melTau = 0.06f;
    P.onsetMs = 15.0f;
  }
  void fillGuitarron(StrPatch& P) {
    patchInit(P);
    const float a = 0.5f, b = 0.5f;
    float reg_ = clampf((freq - 90.0f) / 240.0f, 0.0f, 1.0f);
    float bright = fminf(1.0f, 0.62f + reg_ * 0.22f + a * 0.14f + vel * 0.04f) + ksBright();
    const float pos = 0.15f;
    float t60 = NOTE_SEC * 0.9f * ksT60(), nz = ksNoise();
    float uNoise = (0.32f + reg_ * 0.23f) * nz;
    static const float uni[4][2] = {{-7, 1.20f}, {-2, 0.86f}, {3, 1.12f}, {8, 0.84f}};
    static const int ui[4] = {0, 1, 3, 4};   // slots of the four unisons
    for (int k = 0; k < 4; k++)
      P.s[ui[k]] = {1.0f, pos, bright, t60 * uni[k][1], 0.22f, uni[k][0], uNoise, k * 3.5f + rng.uni() * 2.0f, false};
    static const float oc[3][2] = {{-5, 1.15f}, {4, 0.88f}, {-1, 1.05f}};
    static const int oi[3] = {2, 5, 6};      // slots of the three octave strings
    for (int k = 0; k < 3; k++)
      P.s[oi[k]] = {2.0f, pos, fminf(1.0f, bright * 0.97f), t60 * 0.9f * oc[k][1], 0.20f + b * 0.08f, oc[k][0], 0.55f * nz,
                    13.0f + k * 3.5f + rng.uni() * 2.0f, false};
    P.s[7] = {3.0f, pos, bright, t60 * 0.85f, 0.09f, 3.0f, 0.55f * nz, 24.0f + rng.uni() * 2.0f, false};
    P.glide = 7.0f + vel * 8.0f; P.glideTau = 0.05f;
    P.atkC = 0.5f; P.atkA = 0.10f * (1.2f - reg_ * 0.5f) * (0.5f + vel * 0.5f); P.atkMs = 2.0f;
    P.pkDb[4] = -(6.0f + reg_ * 7.0f);       // notch at the fundamental
    float fcWarm = clampf(freq * 9.0f, 680.0f, 6500.0f);
    P.mel0 = fcWarm * 1.35f; P.mel1 = fcWarm; P.melTau = 0.05f;
  }
  void fillKora(StrPatch& P) {
    patchInit(P);
    const float a = 0.55f, b = 0.5f;
    float bright = fminf(1.0f, 0.30f + a * 0.32f + vel * 0.10f) * 0.8f + ksBright();
    float t60 = fmaxf(0.5f, fminf(NOTE_SEC * 0.95f, 3.2f * powf(280.0f / freq, 0.3f))) * ksT60() * 1.3f;
    float bc = 1200.0f * log2f((freq + 0.5f) / freq), nz = ksNoise();
    P.s[0] = {1.0f, 0.11f, bright,         t60 * 0.92f, 0.50f, -bc / 2, 0.22f * nz, 0.0f, false};
    P.s[1] = {1.0f, 0.11f, bright * 0.97f, t60 * 1.22f, 0.34f,  bc / 2, 0.22f * nz, 0.0f, false};
    P.glide = 14.0f + vel * 16.0f; P.glideTau = 0.07f;
    float body = 0.5f + b * 0.5f;
    P.pkDb[0] = 6.3f * body; P.pkDb[1] = 3.5f * body; P.pkDb[2] = -14.0f; P.pkDb[3] = 7.0f;
    float nylFc = clampf(freq * 11.0f, 3200.0f, 7000.0f) * 0.7f;
    P.mel0 = nylFc * 1.25f; P.mel1 = nylFc; P.melTau = 0.06f;
  }
  void fillKoto(StrPatch& P) {
    patchInit(P);
    const float a = 0.55f, b = 0.5f, c = 0.25f;
    float bright = fminf(1.0f, 0.28f + a * 0.35f + vel * 0.12f + 0.15f) + ksBright();
    float t60 = NOTE_SEC * 0.85f * ksT60() * 0.75f;
    float bc = 1200.0f * log2f((freq + 0.6f) / freq), nz = ksNoise();
    P.s[0] = {1.0f, 0.185f, bright,         t60 * 0.92f, 0.50f, -bc / 2, 0.35f * nz, 0.0f, false};
    P.s[1] = {1.0f, 0.185f, bright * 0.97f, t60 * 1.18f, 0.34f,  bc / 2, 0.35f * nz, 0.0f, false};
    // no oshide here: IN2 does not bend the string, it moves the timbre along the axis of the family
    P.glide = 10.0f + vel * 10.0f; P.glideTau = 0.055f; P.bend = c * 80.0f;
    P.atkC = 0.9f; P.atkA = 0.08f * (0.3f + vel * 0.7f); P.atkMs = 2.0f;
    P.pkDb[4] = -16.0f; P.pkDb[5] = 7.0f + b * 5.0f;
    P.onsetMs = 5.0f;
  }
  void fillSantur(StrPatch& P) {
    patchInit(P);
    const float a = 0.5f, b = 0.45f, c = 0.5f;
    float bright = fminf(1.0f, 0.80f + a * 0.16f + vel * 0.04f) + ksBright();
    float det = 1.2f + b * 4.0f;
    float t60 = NOTE_SEC * 0.9f * ksT60(), nz = ksNoise();
    static const float spread[4] = {-1.5f, -0.5f, 0.6f, 1.4f};
    for (int k = 0; k < 4; k++)
      P.s[k] = {1.0f, 0.18f + k * 0.008f, fminf(1.0f, bright * (1.0f - k * 0.015f)), t60 * (1.0f - k * 0.01f), 0.28f, spread[k] * det, 0.75f * nz, 0.0f, false};
    P.s[4] = {1.5f, 0.2f, bright * 0.7f, t60 * 1.1f, 0.09f * c, 0.0f, 0.5f, 0.0f, true};   // sympathetic halo, added after the body filters
    P.s[5] = {2.0f, 0.2f, bright * 0.7f, t60 * 1.1f, 0.06f * c, 0.0f, 0.5f, 0.0f, true};
    P.atkC = 1.0f; P.atkA = 0.10f * (0.5f + vel * 0.5f); P.atkMs = 1.2f;
    P.pkDb[6] = 11.0f;
  }
  void fillPatch(int which, StrPatch& P) {
    switch (which) {
      case 0: fillRonroco(P, 0.35f, 0.6f, 0.4f); break;
      case 1: fillRonroco(P, 0.95f, 0.65f, 0.4f); break;
      case 2: fillGuitarron(P); break;
      case 3: fillKora(P); break;
      case 4: fillKoto(P); break;
      default: fillSantur(P); break;
    }
  }
  static StrSlot lerpSlot(const StrSlot& A, const StrSlot& B, float x) {
    auto L = [](float a, float b, float t) { return a + (b - a) * t; };
    if (A.g <= 1e-6f) { StrSlot o = B; o.g = B.g * x; return o; }
    if (B.g <= 1e-6f) { StrSlot o = A; o.g = A.g * (1.0f - x); return o; }
    StrSlot o;
    o.ratio = L(A.ratio, B.ratio, x); o.pos = L(A.pos, B.pos, x); o.bright = L(A.bright, B.bright, x);
    o.t60 = L(A.t60, B.t60, x); o.g = L(A.g, B.g, x); o.det = L(A.det, B.det, x); o.noise = L(A.noise, B.noise, x);
    o.delay = L(A.delay, B.delay, x); o.bypass = x < 0.5f ? A.bypass : B.bypass;
    return o;
  }
  void setupStrFam(int pa, int pb, int pc) {
    float m = clampf(morph, 0.0f, 1.0f);
    float x = m <= 0.5f ? m * 2.0f : (m - 0.5f) * 2.0f;
    StrPatch A, B;
    fillPatch(m <= 0.5f ? pa : pb, A);
    fillPatch(m <= 0.5f ? pb : pc, B);
    auto L = [](float a, float b, float t) { return a + (b - a) * t; };
    int fam = pa == 0 ? 0 : 1;
    for (int k = 0; k < 8; k++) {
      StrSlot sl = lerpSlot(A.s[k], B.s[k], x);
      if (sl.g < 0.003f) continue;
      KsString* h = addString(freq * sl.ratio, sl.pos, sl.bright, sl.t60, sl.g, sl.det, sl.noise, sl.delay);
      if (h) h->bypass = sl.bypass;
    }
    const float* pf = famPeakF(fam); const float* pq = famPeakQ(fam);
    for (int k = 0; k < 8; k++) {
      float db = L(A.pkDb[k], B.pkDb[k], x);
      if (fabsf(db) < 0.05f || pf[k] == 0.0f) continue;
      float fc = pf[k] < 0.0f ? -pf[k] * freq : pf[k];
      if (fc < sr * 0.45f) peaks[nPeaks++].set(sr, fc, pq[k], db);
    }
    float m0 = L(A.mel0, B.mel0, x), m1 = L(A.mel1, B.mel1, x);
    if (m0 < 15999.0f || m1 < 15999.0f) setMellow(m0, m1, L(A.melTau, B.melTau, x));
    setWarp(L(A.glide, B.glide, x), L(A.glideTau, B.glideTau, x), L(A.bend, B.bend, x), L(A.bendT, B.bendT, x), L(A.bendW, B.bendW, x));
    atkC = L(A.atkC, B.atkC, x); atkA = L(A.atkA, B.atkA, x);
    if (atkA > 0.0f) { trN = (int)lrintf(sr * L(A.atkMs, B.atkMs, x) * 0.001f); if (trN < 8) trN = 8; lp = 0.0f; }
    onsetN = (int)lrintf(sr * L(A.onsetMs, B.onsetMs, x) * 0.001f);
    // level along the axis: the same loudness (rms of the first 0.2 s at C4) at the three points
    static const float GP[2][3] = {{0.92f, 0.61f, 1.34f}, {0.52f, 1.06f, 1.40f}};
    const float* gp = GP[fam];
    famGain = m <= 0.5f ? L(gp[0], gp[1], x) : L(gp[1], gp[2], x);
  }
  // Bars family on one axis (P1 = m), four points of the Rings bank: 0 wood bar, 1/3 Oaxaca marimba,
  // 2/3 balafon, 1 brass bar. The eight parameters of setupRings are interpolated, so the cost is that of
  // one voice. The balafon point is a fit to the bank's balafon (free-bar ratios 2.76 / 5.40 / 8.93 are
  // structure 0.775, with gourd resonator and a membrane a little stronger than the marimba's), not the same engine; the brass bar
  // is limited to 16 resonators (it needed 24 at the lowest notes).
  void setupBarras() {
    static const float PT[4][8] = {  // structure, brightness, position, release, resonator, its T60, mallet, membrane
      {0.91f,  0.40f, 0.22f, 0.75f, 0.0f, 1.0f, 0.50f, 0.0f},   // wood bar
      {0.91f,  0.42f, 0.20f, 1.00f, 0.6f, 1.6f, 0.35f, 0.0f},   // Oaxaca marimba
      {0.775f, 0.40f, 0.30f, 3.50f, 0.6f, 1.6f, 0.30f, 0.0f},   // balafon (fit; a stronger membrane lifts the peak far over the normalised one)
      {0.78f,  0.45f, 0.12f, 2.50f, 0.0f, 1.0f, 0.00f, 0.0f}};  // brass bar
    float m = clampf(morph, 0.0f, 1.0f);
    float seg = m * 3.0f;
    int i = (int)seg; if (i > 2) i = 2;
    float x = seg - (float)i;
    float p[8];
    for (int k = 0; k < 8; k++) p[k] = PT[i][k] + (PT[i + 1][k] - PT[i][k]) * x;
    rCap = 16;
    setupRings(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    // level along the axis: the same loudness (rms of the first 0.2 s at C4) at the four points
    static const float GP[4] = {1.00f, 0.89f, 0.69f, 0.73f};
    famGain = GP[i] + (GP[i + 1] - GP[i]) * x;
  }
  // Handpan family on one axis (P1 = m): 0 handpan, 1 handpan with gu. Every quantity of setupHandpan and
  // setupHandpanGu is interpolated: the overtones' detune and decay, the beating twins, the gu cavity
  // (60 Hz), the nine sympathetic pads and the "tok" of the dome come in with m.
  void setupHandpanFam() {
    float m = clampf(morph, 0.0f, 1.0f);
    auto L = [](float a, float b, float x) { return a + (b - a) * x; };
    float a = hpmBrillo(0.5f); a += (2.40f - a) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    const float tC = 0.30f;
    makeBurst(0.010f, 0.06f + a * 0.74f);
    famGain = 0.71f;  // -3 dB: the longest tails of the six families, they stack the most
    float jit = rng.bip() * 2.0f * m;  // whole-note jitter of the gu version, cents
    auto det = [&](float c) { return powf(2.0f, (jit + c * m) / 1200.0f); };
    addMode(freq * det(0),     1.0f,                 L(0.60f, 0.46f, m), FUND);
    addMode(freq * 2.0f * det(-5),  0.30f + parc * 0.45f, L(0.90f, 0.70f, m), OVER);
    addMode(freq * 3.0f * det(0),   0.12f + parc * 0.40f, L(0.60f, 0.90f, m), OVER);
    addMode(freq * 4.0f * det(-15), parc * 0.18f,         L(0.35f, 0.80f, m), OVER);
    addMode(freq * 5.9f * det(-15), parc * 0.10f,         L(0.20f, 0.24f, m), OVER);
    addMode(60.0f * det(0), 0.35f * vel * vel * m, 0.20f, BODY);  // gu cavity
    float dHz = 2.5f + tC * 4.0f;
    addMode((freq + L(dHz, 6.0f, m)) * det(0),         tC * 0.70f,                          0.75f, FUND);
    addMode((freq * 3.0f + L(dHz, 11.6f, m)) * det(0), (0.12f + parc * 0.4f) * tC * 0.8f,  0.75f, OVER);
    // sympathetic pads of a D3 Kurd handpan, fixed pitches
    static const float kurd[9] = {146.83f, 220.00f, 233.08f, 261.63f, 293.66f, 329.63f, 349.23f, 392.00f, 440.00f};
    float symG = 0.06f * (0.5f + 0.5f * vel) * m;
    for (int i = 0; i < 9; i++) addMode(kurd[i], symG, 0.65f, FUND);
    // "tok" of the dome: noise burst through a 280 Hz resonator
    if (m > 0.0f) {
      tok.set(sr, 280.0f, expf(-PI_F * 280.0f / (5.0f * sr)));
      tokNivel = 0.20f * (0.6f + 0.4f * vel) * m * m;
      tokE = 1.0f; tokK = expf(-1.0f / (sr * 0.012f));
      trN = (int)lrintf(sr * 0.04f);
    }
  }
  // Gamelan family on one axis (P1 = m): 0 gamelan, 0.5 Bali bells, 1 singing bowls. The three are
  // lists of modes (a fundamental and its beating twin, up to five overtones and the twins of the
  // overtones), so every quantity of setupGamelan, setupGambali and setupCuencos is interpolated slot by
  // slot and the cost is that of one voice with 11 modes.
  void setupGamelanFam() {
    float m = clampf(morph, 0.0f, 1.0f);
    float t = fminf(1.0f, m * 2.0f), u = fmaxf(0.0f, m * 2.0f - 1.0f);
    auto L = [](float a, float b, float x) { return a + (b - a) * x; };
    auto P = [&](float g, float b, float c) { return m <= 0.5f ? L(g, b, t) : L(b, c, u); };  // value along the axis
    float a = hpmBrillo(0.5f); a += (2.40f - a) * vel * 0.7f;
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    float j = (float)(sin((double)freq * 91.7) * 0.5 + 0.5);
    float pj = 4.75f + j * 0.45f;
    // bowls: their decay depends on the pitch (the bank's rel = 2.5 s at 220 Hz)
    float t60c = clampf(2.5f * powf(220.0f / freq, 0.35f), 0.3f, 8.0f) / NOTE_SEC;
    static const float RC[5] = {1.0f, 2.71f, 5.25f, 8.7f, 12.6f}, AC[5] = {1.0f, 0.55f, 0.3f, 0.16f, 0.08f};
    static const float CC[5] = {1.0f, 0.5f, 0.28f, 0.16f, 0.1f};
    const float split = 0.35f + 0.5f * 1.9f;                 // the bowls' beating spread
    float dk[5];
    for (int k = 0; k < 5; k++) dk[k] = split * powf(RC[k], 0.6f);
    // fundamental and its twin
    addMode(freq + P(0.0f, 0.0f, -0.5f * dk[0]), 1.0f, P(0.90f, 0.90f, 0.98f * t60c), FUND);
    addMode(freq + P(4.0f, 6.5f, 0.5f * dk[0]),  0.5f, P(0.85f, 0.85f, 1.02f * t60c), FUND);
    // overtones: gamelan, Bali bells, bowls
    float ratio[4] = {P(2.756f, 2.6f + j * 0.2f, RC[1]), P(3.01f, pj, RC[2]), P(5.404f, pj + 0.14f, RC[3]), P(5.0f, 8.7f + j * 0.8f, RC[4])};
    float ov[4]  = {P(0.10f + parc * 0.35f, 0.25f + parc * 0.30f, AC[1]), P(0.05f + parc * 0.15f, 0.10f + parc * 0.20f, AC[2]),
                    P(0.04f + parc * 0.18f, 0.10f + parc * 0.20f, AC[3]), P(0.03f + parc * 0.08f, parc * 0.06f, AC[4])};
    float tw[4]  = {P(0.5f * (0.10f + parc * 0.35f), 0.0f, 0.5f * AC[1]), P(0.0f, 0.0f, 0.5f * AC[2]),
                    P(0.0f, 0.0f, 0.5f * AC[3]), P(0.0f, 0.0f, 0.5f * AC[4])};
    float tOv[4] = {P(0.18f, 0.55f, 0.5f * t60c), P(0.30f, 0.40f, CC[2] * t60c), P(0.10f, 0.40f, CC[3] * t60c), P(0.12f, 0.25f, CC[4] * t60c)};
    for (int k = 0; k < 4; k++) {
      float fk = freq * ratio[k];
      float dsh = 0.5f * dk[k + 1];
      addMode(fk + P(0.0f, 0.0f, -dsh), ov[k], tOv[k], OVER);
      addMode(fk + P(4.0f, 4.0f, dsh),  tw[k], tOv[k] * (m > 0.5f ? 1.04f : 1.0f), OVER);   // the bowls' twin rings 4 % longer
    }
    float r5 = 15.8f + j * 1.6f;                                  // the Bali bells' highest overtone
    addMode(freq * r5, P(0.0f, parc * 0.04f, 0.0f), 0.25f, OVER);
    makeBurst(P(0.006f, 0.002f, 0.003f), P(0.06f + a * 0.74f, 0.10f + a * 0.80f, 0.08f + 0.5f * 0.6f));
  }
  // Lamellophones on one axis (P1 = m): 0 sanza (bamboo tongues, wooden body, membrane buzz),
  // 0.5 likembé (metal tongues, machine buzz), 1 mbira (likembé with saturation and the
  // tins). Every quantity of setupSanza, setupLikembe and setupMbira is interpolated, so the
  // cost is that of one voice.
  void setupLamelo() {
    float m = clampf(morph, 0.0f, 1.0f);
    float t = fminf(1.0f, m * 2.0f);          // sanza -> likembé
    float u = fmaxf(0.0f, m * 2.0f - 1.0f);   // likembé -> mbira
    auto lerp = [](float a, float b, float x) { return a + (b - a) * x; };
    float briL = hpmBrillo(0.5f); briL += (2.40f - briL) * vel * 0.7f;   // likembé
    float parc = hpmParc(0.5f); parc += (3.60f - parc) * vel * 0.7f;
    const float tf = fminf(0.95f, 1.0f / NOTE_SEC);                       // sanza
    tA = 0.5f; tB = 0.5f; bod = 0.5f + tB * 0.7f;
    float briS = 0.20f + tA * 0.30f + vel * 0.08f;
    float beatHz = 0.3f + 0.3f * 0.9f;
    float jd = (float)sin((double)freq * 53.3);
    float f0 = freq * powf(2.0f, jd * 12.0f * (1.0f - t) / 1200.0f);     // the sanza's tongue detune fades out
    float j = (float)(sin((double)freq * 127.1) * 0.5 + 0.5);
    addMode(f0,                  1.0f,                                   lerp(tf, 0.95f, t),         FUND);
    addMode(f0 + beatHz,         0.35f * (1.0f - t),                     lerp(tf * 0.9f, 0.95f, t),  FUND);
    addMode(f0 * lerp(3.6f + j * 0.5f, 4.6f + j * 0.9f, t),
            lerp(0.11f + bod * 0.06f, 0.08f + parc * 0.16f, t),          lerp(tf * 0.22f, 0.10f, t), OVER);
    addMode(f0 * lerp(5.0f + j * 0.4f, 13.2f + j * 1.6f, t),
            lerp(0.07f + bod * 0.04f, 0.03f + parc * 0.08f, t),          lerp(tf * 0.16f, 0.05f, t), OVER);
    addMode(300.0f,                  0.20f * bod * (1.0f - t), 0.040f, BODY);   // the sanza's wooden box
    addMode(500.0f,                  0.12f * bod * (1.0f - t), 0.030f, BODY);
    addMode(150.0f + freq * 0.22f,   0.10f * t,                0.06f,  BODY);   // the likembé's box
    makeBurst(lerp(0.004f, 0.003f, t), lerp(0.10f + briS * 0.35f, 0.10f + briL * 0.60f, t));
    if (t < 1.0f) {
      float c0 = clampf(f0 * 8.0f, 2200.0f, 4500.0f), c1 = clampf(f0 * 5.0f, 1400.0f, 2600.0f);
      setMellow(c0 * powf(16000.0f / c0, t), c1 * powf(16000.0f / c1, t), 0.05f);  // bamboo is dull; opens to 16 kHz
      peaks[nPeaks++].set(sr, 300.0f, 1.0f, 3.0f * bod * (1.0f - t));
      trN = (int)lrintf(sr * 0.030f);
      lateW = 1.0f - t;
      lp = 0.0f;
    }
    BuzzCfg c;
    c.th = lerp(BUZZ_MIR.th, BUZZ_MACH.th, t);       c.gain = lerp(BUZZ_MIR.gain, BUZZ_MACH.gain, t);
    c.f1 = lerp(BUZZ_MIR.f1, BUZZ_MACH.f1, t);       c.r1 = lerp(BUZZ_MIR.r1, BUZZ_MACH.r1, t);
    c.f2 = lerp(BUZZ_MIR.f2, BUZZ_MACH.f2, t);       c.r2 = lerp(BUZZ_MIR.r2, BUZZ_MACH.r2, t);
    c.sparse = t > 0.5f;
    if (u < 0.98f) {  // the mbira has no machine buzz: the tins take its place
      hasBuzz = true;
      buzz.init(sr, lerp(accent ? 0.6f : 0.15f, 0.5f, t) * (1.0f - u), c, accent ? lerp(BUZZ_BOOST, 1.0f, t) : 1.0f);
    }
    if (u > 0.02f) {                                  // mbira: saturation and the tins
      const float tC = 0.55f;
      satDrv = u * (1.35f + 0.5f * 0.5f); satNrm = tanhf(satDrv);
      float rPres = hash01(freq * 0.7), rLen = hash01(freq * 1.31), rAmt = hash01(freq * 2.17);
      latOn = accent || rPres > 1.0f - 0.68f * u;     // at u = 1: about two notes in three; accents always
      latAmt = (1.5f + tC * 2.6f) * (0.55f + rAmt * 0.9f) * (accent ? 1.5f : 1.0f) * u;
      latEa = 1.0f; latKa = expf(-1.0f / (0.008f * sr));
      latEd = 1.0f; latKd = expf(-1.0f / (((0.16f + tC * 0.4f) * (0.5f + rLen * 1.5f)) * (accent ? 1.6f : 1.0f) * sr));
      lat[0].set(sr, 3300.0f, 0.975f); lat[1].set(sr, 5600.0f, 0.975f); lat[2].set(sr, 7800.0f, 0.975f);
      latAbove = false; latGate = 1.0f;
    }
  }
  void setupRonroco(float f, float a, float b, float c) {
    float bright = 0.36f + a * 0.48f + 0.10f + (vel - 1.0f) * 0.30f;
    float pos = 0.34f - a * 0.06f;
    float oct = (0.50f + b * 0.58f) * (0.7f + 0.3f * vel);
    float nz = ksNoise();
    float t60 = fmaxf(0.4f, fminf(NOTE_SEC * 0.95f, 4.2f * powf(300.0f / f, 0.35f))) * ksT60();
    float beatHz = 0.5f + c * 1.0f;
    float bc = 1200.0f * log2f((f + beatHz) / f);
    addString(f, pos, bright, t60 * 0.92f, 0.42f, -bc / 2, 0.13f * nz, 0.0f);
    addString(f, pos + 0.09f, bright * 0.9f, t60 * 1.22f, 0.34f, bc / 2, 0.16f * nz, 1.5f);
    addString(f * 2.0f, pos, fminf(1.0f, bright * 0.95f), t60 * 0.85f, 0.55f * oct, bc * 0.5f, 0.12f * nz, 0.0f);
    addString(f, pos * 0.5f, fminf(1.0f, bright * 1.4f), t60 * 0.9f, 0.010f + a * 0.008f, 0.0f, 0.10f * nz, 0.0f);
    peaks[nPeaks++].set(sr, 250.0f, 1.2f, 3.0f);
    peaks[nPeaks++].set(sr, 430.0f, 1.5f, 2.1f);
    peaks[nPeaks++].set(sr, 1100.0f, 1.0f, -0.6f);
    peaks[nPeaks++].set(sr, 3400.0f, 0.7f, 3.8f);
    float nylFc = clampf(f * 12.0f, 4200.0f, 7500.0f);
    setMellow(nylFc * 1.2f, nylFc, 0.06f);
    onsetN = (int)lrintf(sr * 0.015f);
  }
  void setupKora() {
    const float a = 0.55f, b = 0.5f, c = 0.35f;
    float bright = fminf(1.0f, 0.30f + a * 0.32f + vel * 0.10f) + ksBright();
    float t60 = fmaxf(0.5f, fminf(NOTE_SEC * 0.95f, 3.2f * powf(280.0f / freq, 0.3f))) * ksT60();
    float bc = 1200.0f * log2f((freq + 0.5f) / freq), nz = ksNoise();
    addString(freq, 0.11f, bright,         t60 * 0.92f, 0.50f, -bc / 2, 0.22f * nz, 0.0f);
    addString(freq, 0.11f, bright * 0.97f, t60 * 1.22f, 0.34f, bc / 2,  0.22f * nz, 0.0f);
    setWarp(14.0f + vel * 16.0f, 0.07f, 0.0f);
    float body = 0.5f + b * 0.5f;
    peaks[nPeaks++].set(sr, 170.0f, 1.0f, 4.5f * body);
    peaks[nPeaks++].set(sr, 330.0f, 0.9f, 2.5f * body);
    peaks[nPeaks++].set(sr, 1800.0f, 1.3f, -14.0f);
    peaks[nPeaks++].set(sr, 2800.0f, 1.1f, 7.0f);
    float nylFc = clampf(freq * 11.0f, 3200.0f, 7000.0f);
    setMellow(nylFc * 1.25f, nylFc, 0.06f);
    // The bank adds the nyenyemo (bridge rings) here with buzz.init(sr, c,
    // BUZZ_NYEN). Left out on Melon at JKO's request: too loud in the mix.
    (void)c;
  }
  void setupKoto() {
    const float a = 0.55f, b = 0.5f, c = 0.25f;
    float bright = fminf(1.0f, 0.28f + a * 0.35f + vel * 0.12f) + ksBright();
    float t60 = NOTE_SEC * 0.85f * ksT60();
    float bc = 1200.0f * log2f((freq + 0.6f) / freq), nz = ksNoise();
    addString(freq, 0.185f, bright,         t60 * 0.92f, 0.50f, -bc / 2, 0.35f * nz, 0.0f);
    addString(freq, 0.185f, bright * 0.97f, t60 * 1.18f, 0.34f, bc / 2,  0.35f * nz, 0.0f);
    if (accent)  // oshide: the string pressed behind the bridge, a semitone up and back
      setWarp(10.0f + vel * 10.0f, 0.055f, 100.0f, 0.08f, 0.05f);
    else
      setWarp(10.0f + vel * 10.0f, 0.055f, c * 80.0f);
    trN = (int)lrintf(sr * 0.002f); if (trN < 8) trN = 8;
    lp = 0.0f;
    peaks[nPeaks++].set(sr, 893.0f, 1.4f, -16.0f);
    peaks[nPeaks++].set(sr, 1550.0f, 0.9f, 7.0f + b * 5.0f);
    onsetN = (int)lrintf(sr * 0.005f);
  }
  void setupGuitarron() {
    const float a = 0.5f, b = 0.5f;
    reg = clampf((freq - 90.0f) / 240.0f, 0.0f, 1.0f);
    float bright = fminf(1.0f, 0.62f + reg * 0.22f + a * 0.14f + vel * 0.04f) + ksBright();
    const float pos = 0.15f;
    float t60 = NOTE_SEC * 0.9f * ksT60(), nz = ksNoise();
    float uNoise = (0.32f + reg * 0.23f) * nz;
    static const float uni[4][2] = {{-7, 1.20f}, {-2, 0.86f}, {3, 1.12f}, {8, 0.84f}};
    for (int k = 0; k < 4; k++)
      addString(freq, pos, bright, t60 * uni[k][1], 0.22f, uni[k][0], uNoise, k * 3.5f + rng.uni() * 2.0f);
    static const float oc[3][2] = {{-5, 1.15f}, {4, 0.88f}, {-1, 1.05f}};
    for (int k = 0; k < 3; k++)
      addString(freq * 2.0f, pos, fminf(1.0f, bright * 0.97f), t60 * 0.9f * oc[k][1], 0.20f + b * 0.08f, oc[k][0],
                0.55f * nz, 13.0f + k * 3.5f + rng.uni() * 2.0f);
    addString(freq * 3.0f, pos, bright, t60 * 0.85f, 0.09f, 3.0f, 0.55f * nz, 24.0f + rng.uni() * 2.0f);
    setWarp(7.0f + vel * 8.0f, 0.05f, 0.0f);
    trN = (int)lrintf(sr * 0.002f); if (trN < 6) trN = 6;
    lp = 0.0f;
    peaks[nPeaks++].set(sr, freq, 1.0f, -(6.0f + reg * 7.0f));
    float fcWarm = clampf(freq * 9.0f, 680.0f, 6500.0f);
    setMellow(fcWarm * 1.35f, fcWarm, 0.05f);
  }
  void setupDiablitos() {
    const float a = 0.5f, b = 0.5f;
    float bright = fminf(1.0f, 0.85f + a * 0.13f + vel * 0.02f) + ksBright();
    float t60 = NOTE_SEC * 0.95f * ksT60(), nz = ksNoise();
    static const float semis[4] = {0, 12, 19, 24}, det[4] = {-4, 3, -2, 5};
    for (int k = 0; k < 4; k++) {
      float strum = k * 10.0f + (rng.uni() * 4.0f - 2.0f);
      addString(freq * powf(2.0f, semis[k] / 12.0f), 0.13f, bright, t60 * (1.0f - k * 0.02f),
                0.24f * (0.8f + b * 0.4f), det[k], 0.5f * nz, fmaxf(0.0f, strum));
    }
  }
  // Pizzicato as a harmonic modal engine: one resonator per harmonic, each with
  // its own level and decay. Calibrated on the soft pizzicatos JKO marked in a
  // recording (0.28, 13.26, 13.50, 14.30 s): in a real string box every
  // harmonic dies at its own rate (the body radiates some regions faster), and
  // that uneven decay is what a Karplus-Strong string could not do.
  // Level by harmonic number (fingertip excitation, dB, mean of the references)
  // and decay by absolute frequency (body, dB/s, smoothed from the references).
  static float pizzRate(float f) {
    // dB/s over the first 20 dB of each harmonic. Above 600 Hz from pizzicato3
    // (violin E5): most partials ring 60-170 dB/s, some body regions die fast
    // (~2 kHz, ~3.3 kHz, ~5.9 kHz). Below 600 Hz from the first recording.
    static const float F[] = {60, 150, 270, 530, 659, 1317, 1976, 2634, 3293, 3952, 4610, 5269, 5927, 6586, 9000};
    static const float R[] = {50, 55, 65, 65, 61, 60, 350, 146, 300, 169, 141, 110, 350, 220, 300};
    const int n = sizeof(F) / sizeof(F[0]);
    if (f <= F[0]) return R[0];
    for (int i = 1; i < n; i++)
      if (f < F[i]) {
        float t = logf(f / F[i - 1]) / logf(F[i] / F[i - 1]);
        return R[i - 1] + (R[i] - R[i - 1]) * t;
      }
    return R[n - 1];
  }
  void setupPizz() {
    // levels in the first 30 ms of the attack, from pizzicato3.mp3 (violin E5,
    // strikes at 0.28, 1.32, 2.30, 6.20 s; JKO 2026-11-17): bright, the high
    // partials ring almost as long as the fundamental
    static const float LVL[18] = {0.0f, -3.0f, -20.0f, -9.0f, -13.0f, -22.0f, -28.0f, -27.0f, -38.0f,
                                  -49.0f, -52.0f, -55.0f, -53.0f, -56.0f, -61.0f, -63.0f, -66.0f, -70.0f};
    // Nasal body zone (JKO, strike at 0.28 s): partials that land near ~1.05 kHz
    // stay up (-25..-30 dB for 200-300 ms) and waver, like the resonance heard
    // when these strings are bowed. (A twin partial a few Hz away for roughness
    // was tried and removed: it sounded like a partial outside the note.)
    for (int k = 1; k <= 14; k++) {  // 15-18 sit at -60 dB or lower: not worth their cost
      float fk = freq * k;
      if (fk > 6000.0f) break;  // exact harmonics (a detune per partial made the attack sound airy)
      float lz = log2f(fk / PIZZ_NASAL_HZ) / 0.22f;
      float nas = (PIZZ_NASAL && k > 1) ? expf(-lz * lz) : 0.0f;  // 0..1, how deep in the nasal zone
      float lvl = LVL[k - 1] + (k > 1 ? (vel - 1.0f) * 4.0f * (k - 1) / 7.0f : 0.0f);  // harder strike: brighter
      lvl += PIZZ_NASAL_DB * nas;
      if (k >= 5) lvl += PIZZ_EDGE_DB;  // the pluck's edge: they must sound inside the 12 ms onset
      float rate = pizzRate(fk) * (1.0f - 0.75f * nas) * ((PIZZ_NASAL && k == 1) ? 0.6f : 1.0f) * (1.0f + 0.12f * rng.bip());  // dB/s; the fundamental's tail is slow
      float t60 = 60.0f / rate, g = powf(10.0f, lvl / 20.0f);
      addMode(fk, g, t60 / NOTE_SEC, k == 1 ? FUND : OVER);
      if (PIZZ_NASAL && k == 1)  // two-stage fundamental: a quick first drop of ~8 dB, then the slow tail
        addMode(fk, g * 1.5f, (60.0f / 260.0f) / NOTE_SEC, FUND);
    }
    // clean excitation: a short smooth pulse (a noise burst gave each harmonic a
    // random level and an airy attack); the fingertip is the 12 ms onset below
    burstLen = 6;
    for (int i = 0; i < burstLen; i++) exc[i] = 0.5f - 0.5f * cosf(2.0f * PI_F * (i + 1) / (burstLen + 1));
    trN = (int)lrintf(sr * 0.014f);
    // the box hardly radiates the lowest fundamentals (cello / double bass)
    peaks[nPeaks++].setHP(sr, 150.0f, 0.6f);
    peaks[nPeaks++].setHP(sr, 150.0f, 0.6f);
    onsetN = (int)lrintf(sr * PIZZ_ONSET_MS / 1000.0f);  // fingertip: 10-20 ms rise measured
    // gut string pulled by the finger: starts a few cents sharp and settles
    setWarp(PIZZ_GLIDE * (0.7f + 0.3f * vel), 0.06f, 0.0f);
    vibOn = PIZZ_VIB_CENTS > 0.0f;
    vibPh = 0.0f; vibCents = 0.0f; vibAmp = 1.0f;
    vibR0 = 5.5f + 1.5f * rng.uni();                        // Hz at the start
    vibR1 = 2.5f + 1.0f * rng.uni();                        // Hz it slows down to
    vibDepth = PIZZ_VIB_CENTS * (0.6f + 0.6f * rng.uni());  // cents
    vibDelay = 0.07f + 0.09f * rng.uni();                   // s after the pluck
  }
  void setupSantur() {
    const float a = 0.5f, b = 0.45f, c = 0.5f;
    float bright = fminf(1.0f, 0.80f + a * 0.16f + vel * 0.04f) + ksBright();
    float det = 1.2f + b * 4.0f;
    float t60 = NOTE_SEC * 0.9f * ksT60(), nz = ksNoise();
    static const float spread[4] = {-1.5f, -0.5f, 0.6f, 1.4f};
    for (int k = 0; k < 4; k++)
      addString(freq, 0.18f + k * 0.008f, fminf(1.0f, bright * (1.0f - k * 0.015f)), t60 * (1.0f - k * 0.01f),
                0.28f, spread[k] * det, 0.75f * nz, 0.0f);
    trN = (int)lrintf(sr * 0.0012f); if (trN < 6) trN = 6;
    peaks[nPeaks++].set(sr, freq * 2.0f, 1.2f, 11.0f);
    KsString* h;
    if ((h = addString(freq * 1.5f, 0.2f, bright * 0.7f, t60 * 1.1f, 0.09f * c, 0.0f, 0.5f, 0.0f))) h->bypass = true;
    if ((h = addString(freq * 2.0f, 0.2f, bright * 0.7f, t60 * 1.1f, 0.06f * c, 0.0f, 0.5f, 0.0f))) h->bypass = true;
  }

  // rigidez de los parciales según Structure (lut_stiffness de Rings)
  static float ringsRigidez(float st) {
    if (st < 0.25f) return -(0.25f - st) * 0.25f;
    if (st < 0.3f) return 0.0f;
    if (st < 0.9f) { float g = (st - 0.3f) / 0.6f; return 0.01f * powf(10.0f, g * 2.005f) - 0.01f; }
    float g = (st - 0.9f) / 0.1f; return 1.5f - cosf(g * g * PI_F) / 2.0f;
  }
  static inline float svfStep(float g, float r, float h, float x, float& s1, float& s2, float& lp) {
    float hp = (x - (r + g) * s1 - s2) * h, bp = g * hp + s1;
    s1 = g * hp + bp; lp = g * bp + s2; s2 = g * bp + lp;
    return bp;
  }
  void ringsCoef(int i, float qMul) {
    float q = 1.0f + rPf[i] * rQ[i] * qMul;
    float g = tanf(PI_F * fminf(rPf[i], 0.499f)), r = 1.0f / q;
    rG[i] = g; rR[i] = r; rH[i] = 1.0f / (1.0f + r * g + g * g);
  }
  // estructura, brillo (brightness del parche), pos (toma), rel (T60 de la fundamental en 220 Hz; la ley de registro lo escala),
  // res/resT (resonador de la tecla: peso y veces el T60), mazo (golpe de mazo), memb (cantidad de zumbido de la membrana)
  void setupRings(float estructura, float brillo, float pos, float rel, float res, float resT, float mazo, float memb) {
    float f0 = freq / sr;
    float relSec = rel * clampf(powf(220.0f / freq, 0.4f), 0.35f, 2.2f);
    float q = fmaxf(60.0f, relSec * sr * PI_F / 6.91f);
    float q0 = q;
    float rig = ringsRigidez(estructura), est = 1.0f, arm = f0;
    float att = powf(1.0f - estructura, 8.0f);
    float b = brillo * brillo * (1.0f - 0.2f * att);
    float qLoss = b * (2.0f - b) * 0.85f + 0.15f;
    float qRate = estructura * (2.0f - estructura) * 0.1f;
    nRings = 0;
    for (int i = 0; i < 64; i++) {
      float pf = arm * est;
      if (pf >= 0.49f) break;
      float t60 = 6.91f * (1.0f / (PI_F * pf) + q / PI_F) / sr;
      if ((i < 3 || t60 > 0.012f) && nRings < rCap) {
        int k = nRings++;
        rPf[k] = pf; rQ[k] = q; rA[k] = 0.5f + 0.5f * cosf(2.0f * PI_F * pos * i);
        rS1[k] = rS2[k] = 0.0f; ringsCoef(k, 1.0f);
      }
      est += rig; rig *= rig < 0 ? 0.93f : 0.98f;
      qLoss += qRate * (1.0f - qLoss); arm += f0; q *= qLoss;
    }
    if (res > 0.0f && nRings < RMAX) {            // resonador de la tecla: un modo más en f0, de mayor Q
      int k = nRings++; float qr = q0 * resT;
      rPf[k] = f0; rQ[k] = qr; rA[k] = res * (1.0f + f0 * q0) / (1.0f + f0 * qr);
      rS1[k] = rS2[k] = 0.0f; ringsCoef(k, 1.0f);
    }
    // excitación: impulso por un pasabajos (Q 1,5) a f0·2^((c−0,5)·8), c = b(2−b)
    float c = brillo * (2.0f - brillo), fcEx = fminf(f0 * powf(2.0f, (c - 0.5f) * 8.0f), 0.499f);
    exImp = 0.25f * powf(2.0f, fcEx * fcEx * 2.0f) / fcEx;
    exG = tanf(PI_F * fcEx); exR = 1.0f / 1.5f; exH = 1.0f / (1.0f + exR * exG + exG * exG); exS1 = exS2 = 0.0f;
    burstLen = (int)fminf(4096.0f, ceilf(14.0f * 1.5f / (PI_F * fcEx)) + 16.0f);
    // golpe de mazo: ruido de 12 ms con pasabajos a ~5·f0
    trN = mazo > 0.0f ? (int)(sr * 0.012f) : 0; malAmp = mazo; malLp = 0.0f;
    malA = fminf(0.9f, 2.0f * PI_F * fminf(freq * 5.0f, 4000.0f) / sr);
    hasMemb = memb > 0.0f;
    if (hasMemb) {
      float w1 = 2.0f * PI_F * 2100.0f / sr, w2 = 2.0f * PI_F * 3400.0f / sr, r1 = 0.92f, r2 = 0.93f;
      mB1 = 2.0f * r1 * cosf(w1); mB2 = -r1 * r1; mD1 = 2.0f * r2 * cosf(w2); mD2 = -r2 * r2;
      mP1 = mP2 = mQ1 = mQ2 = 0.0f; mCant = memb; mTh = 0.06f / n2;
    }
  }
  void ringsDecay(float mul) { for (int i = 0; i < nRings; i++) ringsCoef(i, mul); }
  // cuencos tibetanos: modos de un cascarón (1, 2,71, 5,25, 8,7, 12,6), cada uno un par casi igual (el batido)
  void setupCuencos() {
    static const float R[5] = {1.0f, 2.71f, 5.25f, 8.7f, 12.6f}, A[5] = {1.0f, 0.55f, 0.3f, 0.16f, 0.08f}, CAIDA[5] = {1.0f, 0.5f, 0.28f, 0.16f, 0.1f};
    const float dureza = 0.35f + 0.5f * 1.3f, split = 0.35f + 0.5f * 1.9f, rel = 2.5f;
    float t60 = fmaxf(0.3f, fminf(8.0f, rel * powf(220.0f / freq, 0.35f)));
    for (int k = 0; k < 5; k++) {
      float fk = freq * R[k], ak = A[k] * fminf(2.2f, powf(dureza, k * 0.9f)), dk = split * powf(R[k], 0.6f);
      for (int j = 0; j < 2; j++) {
        float f = fk + (j ? 0.5f : -0.5f) * dk, T = t60 * CAIDA[k] * (j ? 1.02f : 0.98f);
        addMode(f, ak * (j ? 0.5f : 1.0f), T / NOTE_SEC, k == 0 ? FUND : OVER);
      }
    }
    makeBurst(0.003f, 0.08f + 0.5f * 0.6f);
  }

  void start(float sampleRate, uint8_t engine, float f, float v, uint32_t seed, float* arena, int arenaLeft,
             float gain1, float gain2, bool acc = false, float morphPos = 0.5f) {
    sr = sampleRate; eng = engine; freq = f; vel = v; rng.s = seed; accent = acc; morph = morphPos; lateW = 0.0f; famGain = 1.0f; atkA = 0.0f; atkC = 0.0f;
    n = ns = 0; nModes = nStr = nPeaks = 0; burstLen = 0; onsetN = 0; trN = 0;
    hasMellow = hasWarp = hasBuzz = latOn = vibOn = false; nRings = 0; hasMemb = false; rCap = RMAX;
    satDrv = 0.0f; byp = 0.0f; lastA = 0.0f; lp = 0.0f; rtInit = false; lastMul = 1.0f;
    mem = arena; memLeft = arenaLeft;
    n1 = gain1; n2 = gain2;
    switch (eng) {
      case HANDPAN:    setupHandpan(); break;
      case HANDPAN_GU: setupHandpanGu(); break;
      case GAMELAN:    setupGamelan(); break;
      case GAMBALI:    setupGambali(); break;
      case BALAFON:    setupBalafon(); break;
      case LIKEMBE:    setupLikembe(); break;
      case SANZA:      setupSanza(); break;
      case MBIRA:      setupMbira(); break;
      case RONROCO:    setupRonroco(freq, 0.35f, 0.6f, 0.4f); break;
      case CHARANGO:   setupRonroco(freq * 2.0f, 0.95f, 0.65f, 0.4f); break;
      case KORA:       setupKora(); break;
      case KOTO:       setupKoto(); break;
      case GUITARRON:  setupGuitarron(); break;
      case DIABLITOS:  setupDiablitos(); break;
      case PIZZ:       setupPizz(); break;
      case METAL:      setupRings(0.78f, 0.45f, 0.12f, 2.5f, 0.0f, 1.0f, 0.0f, 0.0f); break;
      case MADERA:     setupRings(0.91f, 0.40f, 0.22f, 0.75f, 0.0f, 1.0f, 0.5f, 0.0f); break;
      case MARIMBA_OAX: setupRings(0.91f, 0.42f, 0.20f, 1.0f, 0.6f, 1.6f, 0.35f, 0.8f); break;
      case CUENCOS:    setupCuencos(); break;
      case LAMELO:     setupLamelo(); break;
      case GAMELAN_FAM: setupGamelanFam(); break;
      case HANDPAN_FAM: setupHandpanFam(); break;
      case BARRAS:     setupBarras(); break;
      case CUERDAS:    setupStrFam(0, 1, 2); break;
      case ARPAS:      setupStrFam(3, 4, 5); break;
      default:         setupSantur(); break;
    }
    if (hasWarp) {
      for (wIdx = 0; wIdx < WARP_LOOK; wIdx++) wbuf[wIdx & WARP_MASK] = source();
      lag = (float)WARP_LOOK;
    }
  }

  void setDecay(float mul) {
    // pizzicato: P2 starts at x0.12 (~120 ms) instead of x0.02 (JKO 2026-11-18:
    // the far left was far too short); the rest of the travel is spread up to x1
    if (eng == PIZZ) mul = PIZZ_MIN_DECAY + (1.0f - PIZZ_MIN_DECAY) * (mul - 0.02f) / 0.98f;
    lastMul = mul;
    for (int i = 0; i < nStr; i++) str[i].setDecay(mul);
    if (nRings) ringsDecay(mul);
    for (int i = 0; i < nModes; i++) {
      Mode& m = modes[i];
      float t = m.kind == BODY ? m.t60 : m.t60 * mul;
      float r = expf(-6.91f / (t * sr));
      m.a1 = 2.0f * r * m.cw;
      m.a2 = -r * r;
    }
  }

  // Follow a pitch change while the note rings: every mode and ring moves by `ratio`
  // (current pitch / pitch at the strike). Modes and rings change their
  // frequency, strings the length of their loop; the transient and body filters keep their own
  // frequencies. Runs on core 0, like setDecay.
  void retune(float ratio) {
    for (int i = 0; i < nStr; i++) str[i].retune(sr, ratio);
    if (!rtInit) {
      for (int i = 0; i < nModes; i++) {
        rtW0[i] = acosf(clampf(modes[i].cw, -1.0f, 1.0f));
        float sn = sinf(rtW0[i]);
        rtGk[i] = sn > 1e-4f ? modes[i].g / sn : 0.0f;
      }
      for (int i = 0; i < nRings && i < 24; i++) rPf0[i] = rPf[i];
      rtInit = true;
    }
    for (int i = 0; i < nModes; i++) {
      if (modes[i].kind == BODY) continue;                // the body of the instrument does not follow the string
      Mode& m = modes[i];
      float w = fminf(rtW0[i] * ratio, 2.8f);
      float r = sqrtf(fmaxf(0.0f, -m.a2));
      float cw = cosf(w);
      m.a1 = 2.0f * r * cw;
      m.cw = cw;
      if (rtGk[i] != 0.0f) m.g = rtGk[i] * sinf(w);
    }
    for (int i = 0; i < nRings && i < 24; i++) {
      rPf[i] = fminf(rPf0[i] * ratio, 0.45f);
      ringsCoef(i, lastMul);
    }
  }

  // ── audio ─────────────────────────────────────────────────────────────────
  ESP_FAST float source() {
    float s = 0.0f;
    // drop trailing modes once they are silent (the pizzicato's high partials
    // die within ~150 ms; this keeps its cost high only in the attack)
    if (nModes > 1 && (ns & 255) == 255 && ns > burstLen) {
      Mode& last = modes[nModes - 1];
      if (fabsf(last.y1) + fabsf(last.y2) < 1e-6f) nModes--;
    }
    if (nModes) {
      float x = (ns < burstLen) ? exc[ns] : 0.0f;
      for (int i = 0; i < nModes; i++) {
        Mode& m = modes[i];
        float y = x + m.a1 * m.y1 + m.a2 * m.y2;
        m.y2 = m.y1; m.y1 = y;
        s += y * m.g;
      }
    }
    if (nRings > 1 && (ns & 255) == 255 && ns > burstLen) {   // quita el último modo cuando ya no suena (evita números subnormales)
      if (fabsf(rS1[nRings - 1]) + fabsf(rS2[nRings - 1]) < 1e-7f) nRings--;
    }
    if (nRings) {
      float lp, x = 0.0f;
      if (ns < burstLen) { x = svfStep(exG, exR, exH, ns == 0 ? exImp : 0.0f, exS1, exS2, lp); x = lp * 0.125f; }
      for (int i = 0; i < nRings; i++) { float l2; s += rA[i] * svfStep(rG[i], rR[i], rH[i], x, rS1[i], rS2[i], l2); }
    }
    byp = 0.0f;
    for (int i = 0; i < nStr; i++) {
      float v = str[i].run();
      if (str[i].bypass) byp += v; else s += v;
    }
    ns++;
    return s;
  }

  // transients added before n1 and the body filters
  ESP_FAST float attack() {
    if (n >= trN) return 0.0f;
    if (atkA > 0.0f) {                                   // string families: the attack noise of the instrument at this point of the axis
      lp += atkC * (rng.bip() - lp);
      return lp * atkA * (1.0f - (float)n / trN);
    }
    if (nRings && malAmp > 0.0f) {                       // golpe de mazo de la madera y la marimba
      malLp += malA * (rng.bip() - malLp);
      return malAmp * (0.8f / n2) * malLp * expf(-(float)n / (0.0018f * sr));
    }
    switch (eng) {
      case HANDPAN_GU: case HANDPAN_FAM: {
        float src = n < burstLen ? rng.bip() : 0.0f;
        float e = tokE;
        tokE *= tokK;
        return tok.run(src) * tok.g * tokNivel * e;
      }
      case KOTO:
        lp += 0.9f * (rng.bip() - lp);
        return lp * 0.05f * (0.3f + vel * 0.7f) * (1.0f - (float)n / trN);
      case GUITARRON:
        lp += 0.5f * (rng.bip() - lp);
        return lp * 0.10f * (1.2f - reg * 0.5f) * (0.5f + vel * 0.5f) * (1.0f - (float)n / trN);
      case SANTUR:
        return rng.bip() * 0.10f * (0.5f + vel * 0.5f) * (1.0f - (float)n / trN);
      case PIZZ:
        // the fingertip's soft contact, fused with the string (no separate knock)
        return sinf(2.0f * PI_F * 300.0f * n / sr) * expf(-n / (sr * 0.003f)) * PIZZ_THUMP * (0.6f + vel * 0.4f);
      default:
        return 0.0f;
    }
  }

  // sanza: the finger's wooden "tuc" and the thump of the tongue base
  ESP_FAST float late() {
    if (lateW <= 0.0f || n >= trN) return 0.0f;
    float s = 0.0f;
    int tucN = (int)(sr * 0.014f);
    if (n < tucN) {
      lp += 0.25f * (rng.bip() - lp);
      float e = 1.0f - (float)n / tucN;
      s += lp * 1.3f * e * e * (0.7f + tA * 0.5f);
    }
    float e2 = 1.0f - (float)n / trN;
    s += sinf(2.0f * PI_F * 165.0f * n / sr) * 0.22f * e2 * e2 * (0.6f + bod * 0.3f);
    return s * lateW;
  }

  ESP_FAST float process() {
    float s;
    if (hasWarp) {
      wbuf[wIdx & WARP_MASK] = source();
      int newest = wIdx++;
      float p = (float)newest - lag;
      int i0 = (int)p;
      float fr = p - (float)i0;
      s = wbuf[i0 & WARP_MASK] * (1.0f - fr) + wbuf[(i0 + 1) & WARP_MASK] * fr;
      float cents = glideC * glideE;
      glideE *= glideK;
      if (bendC != 0.0f && n < (int)(sr * (bendT + 3.0f * bendW))) {
        float t = (float)n / sr - bendT;
        cents += bendC * expf(-(t * t) / (bendW * bendW));
      }
      if (vibOn && (n & 15) == 0) {
        float t = (float)n / sr;
        float rate = vibR1 + (vibR0 - vibR1) * expf(-t / 0.5f);  // slows down
        vibPh += 2.0f * PI_F * rate * 16.0f / sr;
        float on = t < vibDelay ? 0.0f : fminf(1.0f, (t - vibDelay) / 0.2f);  // eases in
        float env = on * expf(-t / 1.2f);                                    // fades with the note
        vibCents = vibDepth * env * sinf(vibPh);
        vibAmp = 1.0f + 0.06f * env * sinf(vibPh + 0.6f);  // timbre/level moves with it (< 1 dB)
      }
      if (vibOn) cents += vibCents;
      lag -= cents * 0.000577623f;  // rate - 1 for small cent values
      if (lag < 1.0f) lag = 1.0f;
    } else {
      s = source();
    }
    s += attack();
    if (vibOn) s *= vibAmp;
    s *= n1;
    lastA = s;
    for (int i = 0; i < nPeaks; i++) s = peaks[i].run(s);
    if (hasMellow) {
      if ((n & 15) == 0) {
        mE *= mDecay16;
        mA = expf(-2.0f * PI_F * (mFc1 + (mFc0 - mFc1) * mE) / sr);
      }
      mz = (1.0f - mA) * s + mA * mz;
      s = mz;
    }
    s += byp;
    if (n < onsetN) s *= 0.5f - 0.5f * cosf(PI_F * n / onsetN);
    s += late();
    if (satDrv > 0.0f) s = tanhf(s * satDrv) / satNrm;
    if (latOn) {
      latEa *= latKa; latEd *= latKd;
      float env = (1.0f - latEa) * latEd;
      float a = fabsf(s), x = 0.0f;
      if (a > 0.045f) {
        if (!latAbove) {
          if (rng.uni() < 0.5f) latGate = rng.uni() < 0.85f ? 1.0f : 0.35f;
          x = (a - 0.045f) * (0.7f + 0.6f * rng.uni()) * latGate;
        }
        latAbove = true;
      } else latAbove = false;
      float r = lat[0].run(x) * lat[0].g + lat[1].run(x) * lat[1].g + lat[2].run(x) * lat[2].g;
      s += r * latAmt * env;
    }
    if (hasBuzz) s = buzz.run(s, rng);
    if (hasMemb) {
      float x = fmaxf(0.0f, fabsf(s) - mTh) * rng.bip() * mCant;
      float ya = x + mB1 * mP1 + mB2 * mP2; mP2 = mP1; mP1 = ya;
      float yb = x + mD1 * mQ1 + mD2 * mQ2; mQ2 = mQ1; mQ1 = yb;
      if (fabsf(mP1) + fabsf(mQ1) < 1e-20f) { mP1 = mP2 = mQ1 = mQ2 = 0.0f; }
      s += (ya + yb) * 0.12f;
    }
    n++;
    return s * n2;
  }
};

// Gains measured offline: n1 and n2 per engine, on a grid of pitch and strike.
static const int G_MIDI0 = 24, G_MIDI_STEP = 4, G_NMIDI = 16;  // 24..84
static const int G_NVEL = 5;                                    // vel 0, 0.5, 1, 1.5, 2
typedef float GainTable[NUM_ENGINES][G_NMIDI][G_NVEL][2];

static inline void gainLookup(const GainTable& tab, uint8_t eng, float freq, float vel, float& g1, float& g2) {
  float midi = 69.0f + 12.0f * log2f(freq / 440.0f);
  float x = clampf((midi - G_MIDI0) / G_MIDI_STEP, 0.0f, G_NMIDI - 1.001f);
  float y = clampf(vel / 0.5f, 0.0f, G_NVEL - 1.001f);
  int xi = (int)x, yi = (int)y;
  float fx = x - xi, fy = y - yi;
  for (int k = 0; k < 2; k++) {
    // interpolate in log2 so steep gain changes stay smooth
    float a = log2f(tab[eng][xi][yi][k]), b = log2f(tab[eng][xi + 1][yi][k]);
    float c = log2f(tab[eng][xi][yi + 1][k]), d = log2f(tab[eng][xi + 1][yi + 1][k]);
    float v = (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
    (k == 0 ? g1 : g2) = exp2f(v);
  }
}

// One note: one or two engines that share the string memory.
struct Voice {
  Sub sub[2];
  uint8_t nSub;
  float w[2];
  float amp, level, sr;
  int n;
  int wait;  // samples of silence before the note starts (strum)
  float arena[ARENA];

  // accent: in a pair, play the second instrument (same strike and level)
  // morph: position of P1 for the sounds that move along an axis (LAMELO), 0..1
  void noteOn(float sampleRate, uint8_t sound, float f, float v, bool accent, uint32_t seed, float decayMul,
              const GainTable& tab, float morph = 0.5f) {
    sr = sampleRate;
    const Sound& s = SOUNDS[sound];
    // organic: this strike's own strength, level and timing
    Rng org; org.s = seed ^ 0xA5A5F00Du;
    v = clampf(v * (1.0f + ORG_VEL * org.bip()), 0.0f, 2.0f);
    float orgLevel = 1.0f - ORG_LEVEL * org.uni();  // only down (0..-2 dB): no new peaks
    int orgWait = (int)(org.uni() * ORG_TIME_MS * sampleRate / 1000.0f);
    bool useB = accent && s.b != NO_ENGINE;
    uint8_t engs[2] = {(uint8_t)(useB ? NO_ENGINE : s.a), (uint8_t)(useB ? s.b : NO_ENGINE)};
    float ws[2] = {1.0f, 1.0f};
    nSub = 0;
    int used = 0;
    for (int k = 0; k < 2; k++) {
      if (engs[k] == NO_ENGINE || ws[k] < 0.01f) continue;
      float g1, g2;
      gainLookup(tab, engs[k], f, v, g1, g2);
      float mu = 0.0f;  // LAMELO: weight of the mbira end
      uint8_t tri[3];
      if (famTriple(engs[k], tri)) {
        // final gain: the tables of the three engines of the family blended along the axis (log2)
        float a1, a2, b1, b2, c1, c2;
        gainLookup(tab, tri[0], f, v, a1, a2);
        gainLookup(tab, tri[1], engs[k] == CUERDAS ? f * 0.5f : f, v, b1, b2);  // the charango's table is for strings an octave above the note
        gainLookup(tab, tri[2], f, v, c1, c2);
        float mm = clampf(morph, 0.0f, 1.0f), tt = fminf(1.0f, mm * 2.0f);
        mu = fmaxf(0.0f, mm * 2.0f - 1.0f);
        g2 = mm <= 0.5f ? exp2f((1.0f - tt) * log2f(a2) + tt * log2f(b2)) : exp2f((1.0f - mu) * log2f(b2) + mu * log2f(c2));
        if (engs[k] != LAMELO) mu = 0.0f;  // only the lamellophones re-measure the level with the tins
      }
      Sub& u = sub[nSub];
      uint32_t sd = seed + 7919u * k;
      u.start(sr, engs[k], f, v, sd, arena + used, ARENA - used, g1, g2, accent, morph);
      if (u.nStr == 0) {
        // Modal engines: their level depends a lot on the random strike, so
        // the resonators of this very note (same seed) run for 25 ms to find
        // the peak; the gain after the level-dependent stage stays from the table.
        u.setDecay(decayMul);
        float pk = 0.0f;
        int len = (int)(sr * fmaxf(0.025f, 1.5f / f));  // at least 1.5 periods
        for (int i = 0; i < len; i++) pk = fmaxf(pk, fabsf(u.source()));
        // with a warp, start() already ran the first WARP_LOOK samples into
        // wbuf: the strike's highest peak is there
        if (u.hasWarp) for (int i = 0; i < WARP_LOOK; i++) pk = fmaxf(pk, fabsf(u.wbuf[i]));
        float g = 0.8f / fmaxf(pk, 1e-6f);
        // pizzicato: the body's high-pass thins the low notes; lift them part way back
        if (engs[k] == PIZZ && f < 200.0f) g *= fminf(2.0f, powf(200.0f / f, 0.8f));
        if (usesN1(engs[k])) g1 = g; else g2 = g;
        // bars family: the membrane adds to the peak after the measured stage (the peak grows ~x(1 + 0.75 * membrane)
        // in the bars; in the bank everything is normalised to 0.8 with the membrane included)
        if (engs[k] == BARRAS || engs[k] == HANDPAN_FAM) g2 = g * u.famGain / (1.0f + 0.75f * (u.hasMemb ? u.mCant : 0.0f));
        if (engs[k] == MBIRA || (engs[k] == LAMELO && mu > 0.0f)) {
          // the tins are drawn per note, so the final level is measured too
          u.start(sr, engs[k], f, v, sd, arena + used, ARENA - used, g1, 1.0f, accent, morph);
          u.setDecay(decayMul);
          pk = 0.0f;
          for (int i = 0; i < len; i++) pk = fmaxf(pk, fabsf(u.process()));
          float gm = 0.8f / fmaxf(pk, 1e-6f);
          float wm = fminf(1.0f, mu * 4.0f);  // LAMELO: the measured level takes over from the table as the tins come in
          g2 = engs[k] == MBIRA ? gm : exp2f((1.0f - wm) * log2f(g2) + wm * log2f(gm));
        }
        u.start(sr, engs[k], f, v, sd, arena + used, ARENA - used, g1, g2, accent, morph);
      } else {
        u.n2 *= u.famGain;  // string families: level equalisation along the axis
      }
      for (int i = 0; i < u.nStr; i++) used += u.str[i].cap;
      u.setDecay(decayMul);
      w[nSub++] = ws[k];
    }
    // P1 is mostly timbre (JKO 2026-11-18: it is always a knob, no CV): the level
    // moves only ~3 dB over the whole travel (0.7..1.0 up to strike 1.5). In a
    // single sound unaccented notes sit at x0.8, so an IN2 accent (+0.6 strike,
    // x1.0) is ~3 dB over an IN1 note at the centre. In a pair the accent is only
    // the change of instrument: both notes get the same strike and level.
    amp = (0.7f + 0.3f * fminf(1.0f, v / 1.5f)) * ((accent && !useB) ? 1.0f : 0.8f);
    amp *= orgLevel;
    level = 1.0f;
    n = 0;
    wait = orgWait;
  }
  void setDecay(float mul) { for (int k = 0; k < nSub; k++) sub[k].setDecay(mul); }
  void retune(float ratio) { for (int k = 0; k < nSub; k++) sub[k].retune(ratio); }
  ESP_FAST float process() {
    if (wait > 0) { wait--; return 0.0f; }
    float s = 0.0f;
    for (int k = 0; k < nSub; k++) s += sub[k].process() * w[k];
    s *= amp;
    float a = fabsf(s);
    level += (a - level) * (a > level ? 0.05f : 0.0005f);
    n++;
    return s;
  }
  bool finished() const { return n > (int)(sr * 0.15f) && level < 0.0002f; }
};

}  // namespace esp
