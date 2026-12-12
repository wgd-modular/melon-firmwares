/*
SURESTE — sounds of the Sureste sound bank for Melon / MOD2 (XIAO RP2350), redesigned as families

A sound is a family: POT1 moves the timbre along an axis inside it. Built so far:
 1 lamellophones: POT1 moves from sanza through likembe to mbira
 2 gamelan family: POT1 moves from gamelan through Bali bells to singing bowls
 3 handpan family: POT1 moves from handpan to handpan with gu
 4 bars family: POT1 moves from wood bar through Oaxaca marimba and balafon to brass bar
 5 box strings: ronroco > charango > guitarron    6 harps and zithers: kora > koto > santur
All six families are built (see sureste_engine.h and MANUAL.md).
Up to four notes ring at once: a new trigger never cuts the tails.

Hardware:
POT3+CV  A2       Pitch, read at each trigger: CV 1V/oct, POT3 transposes
                  (C1 with POT3 fully left and no CV, about C1..B5). Three pitch modes: the
                  scale of the sound (as in Sureste, root C), semitones
                  (chromatic) or free (not quantised).
POT1     A0       Read at each trigger. Strike strength (centre = the bank's
                  reference strike; mostly timbre, the level moves ~3 dB), except in
                  the lamellophones, where it is the position on the axis sanza >
                  likembe > mbira and the strike stays at the reference.
POT2     A1       Decay, x0.02 (muted, ~40 ms) to x1 (the bank's decay, ~1.5 s);
                  centre ~0.2 s. It also acts on ringing notes
IN1      GPIO7    Trigger
IN2      GPIO0    Second trigger. Pairs: second instrument, same strike and level.
                  Single sounds: accented, +0.6 strike strength, about 3 dB louder
                  than IN1 notes.
                  IN1 and IN2 together (IN2 up to 5 ms early) play two notes; in
                  gamelan and guitarron the IN2 note follows 18 ms later, like a
                  strum, in the other sounds both start together.
BUTTON   GPIO6    Release before 2 s: next sound (applied 300 ms later, waiting for a
                  double click). Release after 2 s or more: previous sound (LED dim
                  white from 2 s). Held and POT3 turned: scale of the sound, 11 zones
                  along POT3: own scale, major, minor, major pentatonic, minor
                  pentatonic, Hirajoshi, Shur, Slendro, equiheptatonic, chromatic,
                  free; each sound keeps its choice and a short rising run is heard.
                  Double click, second press held, POT3 turned: tonic (C to B) for
                  the whole module; it acts only in the scale modes.
OUT      GPIO1    Audio PWM
LED      GPIO5    WS2812B: colour of the sound, flashes with each note

Core 1 runs the audio interrupt (36,621 Hz). Core 0 reads the controls and
prepares each new note before handing it over. Send 'b' over USB serial for
a timing report of every sound.

Engines: ports of the Sureste bank by Joaquín Contreras Soto.
Audio output and control layout follow String Mouth by s0ca (CC0).
CC0 1.0.
*/

#include <Arduino.h>
#include <EEPROM.h>
#include <Adafruit_NeoPixel.h>
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/sync.h"

#define ESP_FAST __attribute__((section(".time_critical.sureste")))
#include "sureste_engine.h"
#include "sureste_gains.h"

static const uint MEL_AUDIO = 1;
static const uint MEL_IRQ = 2;
static const uint MEL_LED = 5;
static const uint MEL_BUTTON = 6;
static const uint MEL_IN2 = 0;
static const uint MEL_IN1 = 7;

// Audio rate 36,621 Hz at any clock. Build with 200 MHz and -O2 (see README):
// at the default 150 MHz / -Os the heaviest pairs leave little headroom.
static const int IRQ_WRAP = (int)((double)F_CPU / 36621.09 + 0.5) - 1;
static const float FS = (float)F_CPU / (IRQ_WRAP + 1);
// Audio output stage. AUDIO_SYNC 1: the PWM carrier has the sample rate (wrap = IRQ_WRAP, about 12.4 bits instead of 10:
// roughly 14 dB less quantisation noise), both slices start together with the audio one LEAD cycles ahead, and the
// level is written at the very start of the interrupt (the sample computed in the previous one), so the output
// timing does not depend on how long each interrupt takes. AUDIO_SYNC 0: the original stage (wrap 1023, free running).
#ifndef AUDIO_SYNC
#define AUDIO_SYNC 1   // synchronized 12-bit output stage (lower noise floor); 0 = original 10-bit stage
#endif
#if AUDIO_SYNC
static const int PWM_WRAP = IRQ_WRAP;
static const int AUDIO_LEAD = 300;
#else
static const int PWM_WRAP = 1023;
#endif
static const int AUDIO_MID = (PWM_WRAP + 1) / 2;
static const float AUDIO_AMP = (float)AUDIO_MID * (430.0f / 512.0f);   // same output amplitude as always
static volatile uint16_t g_outLevel = (uint16_t)AUDIO_MID;

static const int MAX_PLAYING = 4;
static const int POOL = 8;  // playing + fading + two being prepared
static const int FADE_SAMPLES = 128;

enum : uint8_t { V_FREE = 0, V_PREP, V_READY, V_PLAY, V_FADE };

static esp::Voice voices[POOL];
static volatile uint8_t vstate[POOL];
static volatile uint32_t vorder[POOL];
static int vfade[POOL];
static float vmidi0[POOL];      // CV pitch (semitones, not quantised) at the strike
static float vq[POOL];          // pitch of the strike (quantised), MIDI semitones
static float vf0[POOL];         // the attracted pitch of the CV at the strike
static uint8_t vinstr[POOL], vsel[POOL];   // sound and scale option of the strike
static float vcents[POOL];      // retune applied so far, in ln(ratio)
static bool vtrack[POOL];
static uint32_t g_order = 0;

static uint sliceAudio, sliceIRQ;
static Adafruit_NeoPixel g_rgb(1, MEL_LED, NEO_GRB + NEO_KHZ800);

static volatile uint8_t g_instr = 0;
static volatile float g_level = 0.0f;
// Pitch selection of each sound (button held + POT3): 0 = the sound's own scale,
// 1..8 = a scale of the list, 9 = chromatic, 10 = free (not quantised).
static const uint8_t SEL_FACTORY = 0, SEL_CHROMATIC = 9, SEL_FREE = 10, SEL_COUNT = 11;
static uint8_t g_scaleSel[esp::NUM_ENGINES];  // one per sound, indexed by its first engine so a reordering does not move it; kept in the EEPROM
static uint8_t g_tonic = 0;                  // 0..11 semitones above C, for the whole module
static float g_decayMul = 1.0f, g_decayApplied = 1.0f;
static uint32_t g_seed = 0x5EED1234u;

// EEPROM: byte 0 magic, 1 sound, 2 unused (old pitch mode), 3 tonic, 4.. scale selection per sound
static const int EE_SIZE = 32;
static const int EE_TONIC = 3, EE_SEL = 4;
static const uint8_t EE_MAGIC = 0xE9;
static bool g_dirty = false;
static uint32_t g_changedMs = 0;

static const uint32_t COLORS[esp::NUM_SOUNDS] = {
  0xFFD000,  // lamellophones (sanza > likembe > mbira): yellow
  0xFF2AA0,  // gamelan family (gamelan > Bali bells > bowls): magenta
  0x20C8FF,  // handpan family (handpan > handpan + gu): cyan
  0x9A5A28,  // bars family (wood > Oaxaca marimba > balafon > brass): wood brown
  0xFF7A00,  // box strings (ronroco > charango > guitarron): amber
  0xFF3010,  // harps and zithers (kora > koto > santur): red
};

static inline float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

static float readNorm(uint8_t pin) {
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(pin);
  return (float)(sum >> 3) * (1.0f / 4095.0f);
}

// ── audio, core 1 ────────────────────────────────────────────────────────────
void __not_in_flash_func(audio_isr)() {
  pwm_clear_irq(sliceIRQ);
#if AUDIO_SYNC
  pwm_set_chan_level(sliceAudio, PWM_CHAN_B, g_outLevel);  // the previous sample, at a fixed time
#endif

  // take notes that core 0 finished preparing; steal the oldest if full
  for (int i = 0; i < POOL; i++) {
    if (vstate[i] != V_READY) continue;
    int playing = 0, oldest = -1;
    for (int j = 0; j < POOL; j++) {
      if (vstate[j] != V_PLAY) continue;
      playing++;
      if (oldest < 0 || (int32_t)(vorder[j] - vorder[oldest]) < 0) oldest = j;
    }
    if (playing >= MAX_PLAYING && oldest >= 0) { vstate[oldest] = V_FADE; vfade[oldest] = FADE_SAMPLES; }
    vstate[i] = V_PLAY;
  }

  float mix = 0.0f;
  for (int i = 0; i < POOL; i++) {
    uint8_t st = vstate[i];
    if (st == V_PLAY) {
      mix += voices[i].process();
      if (voices[i].finished()) vstate[i] = V_FREE;
    } else if (st == V_FADE) {
      mix += voices[i].process() * ((float)vfade[i] / FADE_SAMPLES);
      if (--vfade[i] <= 0) vstate[i] = V_FREE;
    }
  }

  // Output level: back to the original 430 scale (JKO 2026-11-18: the +2.4 dB
  // version, 508 and x1.12, ran too hot into his Eurorack mixer and it
  // saturated a little). Gentle limiter above 0.8 (three loud notes can stack).
  float a = fabsf(mix);
  if (a > 0.8f) {
    float over = a - 0.8f;
    float lim = 0.8f + over / (1.0f + over * 4.0f);
    mix = mix < 0.0f ? -lim : lim;
  }
  float lev = g_level;
  lev += (a - lev) * (a > lev ? 0.02f : 0.0004f);
  g_level = lev;

  if (mix > 1.0f) mix = 1.0f;
  if (mix < -1.0f) mix = -1.0f;
  uint16_t lv = (uint16_t)(mix * AUDIO_AMP + (float)AUDIO_MID);
#if AUDIO_SYNC
  g_outLevel = lv;
#else
  pwm_set_chan_level(sliceAudio, PWM_CHAN_B, lv);
#endif
}

static void setup_audio() {
  gpio_set_function(MEL_AUDIO, GPIO_FUNC_PWM);
  sliceAudio = pwm_gpio_to_slice_num(MEL_AUDIO);
  pwm_set_clkdiv(sliceAudio, 1.0f);
  pwm_set_wrap(sliceAudio, PWM_WRAP);
  pwm_set_chan_level(sliceAudio, PWM_CHAN_B, AUDIO_MID);
#if !AUDIO_SYNC
  pwm_set_enabled(sliceAudio, true);
#endif

  gpio_set_function(MEL_IRQ, GPIO_FUNC_PWM);
  sliceIRQ = pwm_gpio_to_slice_num(MEL_IRQ);
  pwm_clear_irq(sliceIRQ);
  pwm_set_irq_enabled(sliceIRQ, true);
  irq_set_exclusive_handler(PWM_IRQ_WRAP, audio_isr);
  irq_set_priority(PWM_IRQ_WRAP, 0x00);
  irq_set_enabled(PWM_IRQ_WRAP, true);
  pwm_set_clkdiv(sliceIRQ, 1.0f);
  pwm_set_wrap(sliceIRQ, IRQ_WRAP);
  pwm_set_chan_level(sliceIRQ, PWM_CHAN_A, IRQ_WRAP / 2);
#if AUDIO_SYNC
  pwm_set_counter(sliceIRQ, 0);
  pwm_set_counter(sliceAudio, AUDIO_LEAD);  // the audio period ends AUDIO_LEAD cycles before the interrupt
  pwm_set_mask_enabled((1u << sliceAudio) | (1u << sliceIRQ));
#else
  pwm_set_enabled(sliceIRQ, true);
#endif
}

void setup1() {
  // the interrupt is registered on the core that enables it
  while (!rp2040.fifo.available()) tight_loop_contents();
  rp2040.fifo.pop();
  setup_audio();
}

void loop1() { tight_loop_contents(); }

// ── notes, core 0 ────────────────────────────────────────────────────────────
// A2 = POT3 + CV through an inverting stage. As in the Braids firmware of this
// repository, the full ADC range spans ~5 V, i.e. ~5 octaves at 1V/oct.
static const float CV_OCTAVES = 8.3f * (33.0f / 55.0f) * 0.992f;
static const int NOTE_BOTTOM = 24;  // C1 with POT3 fully left and no CV

static float readA2Counts() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogRead(A2);
  return 4095.0f - (float)sum / 16.0f;
}

// 0..1 knob to strike strength 0..1.5, centre = 1 (the bank's strike)
static inline float strength(float x) { return (x < 0.5f) ? x * 2.0f : 1.0f + (x - 0.5f); }

// Prepare a note in a free voice; it stays silent until released.
static int prepare_note(float freq, float vel, bool accent, float morph) {
  int slot = -1;
  for (int i = 0; i < POOL; i++) if (vstate[i] == V_FREE) { slot = i; break; }
  if (slot < 0) return -1;  // triggers faster than the pool can recycle
  vstate[slot] = V_PREP;
  g_seed = g_seed * 1664525u + 1013904223u + micros();
  voices[slot].noteOn(FS, g_instr, freq, vel, accent, g_seed, g_decayMul, ESP_GAINS, morph);
  return slot;
}

static void release_notes(int a, int b) {
  if (a >= 0) vorder[a] = ++g_order;
  if (b >= 0) vorder[b] = ++g_order;
  __dmb();
  if (a >= 0) vstate[a] = V_READY;  // the audio core takes both on the same sample
  if (b >= 0) vstate[b] = V_READY;
}

static void start_note(float freq, float vel, bool accent) { release_notes(prepare_note(freq, vel, accent, 0.5f), -1); }

// IN2 rising edges are timestamped by an interrupt, so short clock pulses are
// not missed and an IN2 edge that comes with IN1 is played together with it.
static volatile uint32_t g_in2RiseUs = 0;
static volatile bool g_in2Pending = false;  // an IN2 edge not yet played
static void in2_rise() { g_in2RiseUs = micros(); g_in2Pending = true; }
static const uint32_t TOGETHER_US = 5000;   // IN2 up to 5 ms before IN1 counts as together
static const uint32_t IN2_WAIT_US = 300;    // IN2 alone waits this long for IN1
// IN1 + IN2 together: in these sounds the IN2 note follows like a strum;
// in the others both notes start on the same sample.
static uint32_t g_rand = 2463534242u;
static inline uint32_t rand_u() { g_rand ^= g_rand << 13; g_rand ^= g_rand >> 17; g_rand ^= g_rand << 5; return g_rand >> 5; }
static float strumMs(uint8_t sound) {
  switch (esp::SOUNDS[sound].a) {
    case esp::GUITARRON: return 18.0f;  // strummed
    default:
      // the families with a timbre axis: a strum of 12..25 ms, different on every hit
      return esp::hasAxis(esp::SOUNDS[sound].a) ? 12.0f + 13.0f * (rand_u() & 1023) / 1023.0f : 0.0f;
  }
}

// IN2 plays the same note at another point of the axis: P1 displaced by 15..40 % of the travel,
// to either side, and bounced back at the ends so that it never leaves 0..1.
static float displaced(float p1) {
  float d = 0.15f + 0.25f * (rand_u() & 1023) / 1023.0f;
  if (rand_u() & 0x400) d = -d;
  float q = p1 + d;
  if (q > 1.0f) q = 2.0f - q;
  if (q < 0.0f) q = -q;
  return esp::clampf(q, 0.0f, 1.0f);
}

// IN1 plays the sound (first instrument of a pair); IN2 plays an accented note
// (second instrument of a pair). Both together: two notes on the same sample.
// Scales of the Sureste instrument menu (index.html), in cents from the root.
struct Scale { uint8_t n; float c[7]; };
static const Scale SC_KURD = {7, {0, 200, 300, 500, 700, 800, 1000}};
static const Scale SC_SLEN = {5, {0, 240, 480, 720, 960}};
static const Scale SC_BALA = {7, {0, 171.4f, 342.9f, 514.3f, 685.7f, 857.1f, 1028.6f}};
static const Scale SC_MAY  = {7, {0, 200, 400, 500, 700, 900, 1100}};
static const Scale SC_MEN  = {7, {0, 200, 300, 500, 700, 800, 1000}};
static const Scale SC_PEM  = {5, {0, 300, 500, 700, 1000}};
static const Scale SC_PENT = {5, {0, 200, 400, 700, 900}};
static const Scale SC_HIRA = {5, {0, 200, 300, 700, 800}};
static const Scale SC_SHUR = {7, {0, 150, 300, 500, 700, 800, 1000}};
static const Scale* const SOUND_SCALE[esp::NUM_SOUNDS] = {
  &SC_BALA,  // lamellophones (the sanza's scale; the choice does not move with POT1)
  &SC_SLEN,  // gamelan family (Slendro)
  &SC_KURD,  // handpan family (Kurd)
  &SC_PENT,  // bars family (major pentatonic)
  &SC_PEM,   // box strings (minor pentatonic)
  &SC_MAY,   // harps and zithers (major)
};

// Scales offered with the button held + POT3 (selection 1..8; 0 is the sound's own).
static const Scale* const SCALE_LIST[8] = {
  &SC_MAY,   // 1 major
  &SC_KURD,  // 2 minor (natural; the same notes as Kurd)
  &SC_PENT,  // 3 major pentatonic
  &SC_PEM,   // 4 minor pentatonic
  &SC_HIRA,  // 5 Hirajoshi
  &SC_SHUR,  // 6 Shur
  &SC_SLEN,  // 7 Slendro
  &SC_BALA,  // 8 equiheptatonic
};

// Nearest note of a scale to a pitch in MIDI semitones; returns Hz. sel is 0 (the sound's
// own scale) or 1..8 (SCALE_LIST); the root is C raised by the tonic (semitones).
// Octaves are counted from C2 (MIDI 36, 65.406 Hz); lower notes give negative octaves.
// (Takes indices: the Arduino prototype generator does not know Scale.)
static float quantise(float midi, uint8_t sound, uint8_t sel, uint8_t tonic) {
  const Scale& sc = sel == 0 ? *SOUND_SCALE[sound] : *SCALE_LIST[sel - 1];
  float rel = midi - 36.0f - (float)tonic;  // from the tonic's C2
  float oct = floorf(rel / 12.0f);
  float cents = (rel - oct * 12.0f) * 100.0f;
  float best = 0.0f, bestD = 1e9f;
  for (int i = 0; i <= sc.n; i++) {
    float c = (i < sc.n) ? sc.c[i] : 1200.0f;  // the next root closes the octave
    float d = fabsf(c - cents);
    if (d < bestD) { bestD = d; best = c; }
  }
  return 65.406f * powf(2.0f, (oct * 1200.0f + best + (float)tonic * 100.0f) / 1200.0f);
}

// While a note rings its pitch follows the CV, pulled toward the notes of the scale: between two
// neighbouring notes the pitch moves along an S curve, flat near each note and steep around the
// middle, so it never stops dead and never jumps. ATTRACT is the exponent of the curve: 1 follows
// the CV exactly, larger values hold the notes harder (3 is a medium pull; tune by ear).
// Libre follows the CV exactly. Returns MIDI semitones.
static const float ATTRACT = 3.0f;
static float attract(float midi, uint8_t instr, uint8_t sel, uint8_t tonic) {
  if (sel == SEL_FREE) return midi;
  float L, U;
  if (sel == SEL_CHROMATIC) { L = floorf(midi); U = L + 1.0f; }
  else {
    const Scale& sc = sel == 0 ? *SOUND_SCALE[instr] : *SCALE_LIST[sel - 1];
    float rel = midi - 36.0f - (float)tonic;
    float oct = floorf(rel / 12.0f);
    float cents = (rel - oct * 12.0f) * 100.0f;
    float lo = 0.0f, hi = 1200.0f;
    for (int i = 0; i < sc.n; i++) { if (sc.c[i] <= cents) lo = sc.c[i]; else { hi = sc.c[i]; break; } }
    float base = 36.0f + (float)tonic + oct * 12.0f;
    L = base + lo / 100.0f; U = base + hi / 100.0f;
  }
  float x = esp::clampf((midi - L) / (U - L), 0.0f, 1.0f);
  float sx = x < 0.5f ? 0.5f * powf(2.0f * x, ATTRACT) : 1.0f - 0.5f * powf(2.0f * (1.0f - x), ATTRACT);
  return L + (U - L) * sx;
}

// The LED confirms a choice: every option has its own colour while the button is held.
// Scale: option 0 (the family's own) is white and options 1..10 use ten hues of the colour wheel.
// Tonic: the 12 tonics use twelve hues, paler than the scales.
static uint32_t hsv(float h, float sat) {
  h = fmodf(h, 360.0f) / 60.0f;
  int i = (int)h; float f = h - i;
  float v = 1.0f, p = v * (1.0f - sat), q = v * (1.0f - sat * f), t = v * (1.0f - sat * (1.0f - f));
  float r, g, b;
  switch (i) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break;
               case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; }
  return ((uint32_t)(r * 255) << 16) | ((uint32_t)(g * 255) << 8) | (uint32_t)(b * 255);
}
// The hues are shuffled so that neighbouring options never look alike (a warm one next to a cold one).
static uint32_t scale_colour(uint8_t sel) {
  static const uint8_t ORD[10] = {0, 5, 2, 7, 4, 9, 6, 1, 8, 3};  // hue = ORD * 36 degrees
  return sel == 0 ? 0xFFFFFF : hsv(ORD[(sel - 1) % 10] * 36.0f, 1.0f);
}
static uint32_t tonic_colour(uint8_t tonic) {
  static const uint8_t ORD[12] = {0, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10, 5};  // hue = ORD * 30 degrees
  return hsv(ORD[tonic % 12] * 30.0f, 0.55f);
}

enum : uint8_t { BM_NONE = 0, BM_SCALE, BM_TONIC };
static bool g_btnDown = false;
static uint32_t g_btnDownMs = 0;
static uint8_t g_btnMode = BM_NONE;      // gesture of the current press
static bool g_moved = false;             // the selection of this press has started
static bool g_baseSet = false;
static float g_baseCounts = 0.0f;
static int g_zone = -1;                  // zone applied during this press
static bool g_pendingNext = false;       // a short click waiting for a possible second press
static uint32_t g_pendingAt = 0;

// POT3 + CV counts that set the note. While a scale or tonic is chosen, and after it until POT3 comes
// back to where it was (pickup), the note keeps the value POT3 had when the choice began.
static const float PICKUP_TOL = 40.0f;   // counts (of 4095) around the frozen value that pick it up again
static bool g_pickup = false;
static float g_pickCounts = 0.0f;
static int g_pickSide = 0;
static float note_counts() {
  if (g_btnDown && g_btnMode != BM_NONE && g_baseSet) return g_baseCounts;
  float cur = readA2Counts();
  if (g_pickup) {
    int side = cur > g_pickCounts ? 1 : -1;
    if (fabsf(cur - g_pickCounts) < PICKUP_TOL || side != g_pickSide) g_pickup = false;  // reached or crossed
    else return g_pickCounts;
  }
  return cur;
}

static void play_note(bool in1, bool in2) {
  uint32_t trigUs = micros();
  delayMicroseconds(800);  // let a CV that changes with the trigger settle
  if (in1 && g_in2Pending && (int32_t)(g_in2RiseUs - (trigUs - TOGETHER_US)) >= 0) in2 = true;
  if (in2) g_in2Pending = false;
  // POT1: strike strength; in the sounds that move along an axis (lamellophones) it is the
  // position on that axis and the strike stays at the reference strength
  float p1 = readNorm(A0);
  bool axis = esp::hasAxis(esp::SOUNDS[g_instr].a);
  float vel = axis ? 1.0f : strength(p1);
  // while a scale or tonic is being chosen with POT3, the note stays where POT3 was when the selection began
  float noteCounts = note_counts();
  float midi = NOTE_BOTTOM + noteCounts * CV_OCTAVES * 12.0f / 4095.0f;
  float freq;
  uint8_t sel = g_scaleSel[esp::SOUNDS[g_instr].a];
  if (sel == SEL_CHROMATIC) freq = 440.0f * powf(2.0f, (roundf(midi) - 69.0f) / 12.0f);
  else if (sel == SEL_FREE) freq = 440.0f * powf(2.0f, (midi - 69.0f) / 12.0f);
  else freq = quantise(midi, g_instr, sel, g_tonic);
  int a = in1 ? prepare_note(freq, vel, false, p1) : -1;
  // pairs: IN2 changes instrument, no extra strength; single sounds: +0.6
  bool pair = esp::SOUNDS[g_instr].b != esp::NO_ENGINE;
  g_rand ^= micros();
  int b = in2 ? prepare_note(freq, pair ? vel : fminf(2.0f, vel + 0.6f), true, axis ? displaced(p1) : p1) : -1;
  // the ringing note follows the change of the CV since the strike, whatever the scale: the strike snaps, the bend does not
  float qMidi = 69.0f + 12.0f * log2f(freq / 440.0f), f0 = attract(midi, g_instr, sel, g_tonic);
  int vs[2] = {a, b};
  for (int k = 0; k < 2; k++) if (vs[k] >= 0) { int v = vs[k]; vmidi0[v] = midi; vq[v] = qMidi; vf0[v] = f0; vinstr[v] = g_instr; vsel[v] = sel; vcents[v] = 0.0f; vtrack[v] = true; }
  if (a >= 0 && b >= 0) voices[b].wait += (int)(FS * strumMs(g_instr) / 1000.0f);
  if (a >= 0 && b >= 0) { voices[a].amp *= 0.7f; voices[b].amp *= 0.7f; }  // two notes at once: -3 dB each so the sum does not saturate
  release_notes(a, b);
}

// The notes that are ringing follow the change of the CV since their strike, in any scale
// (a slew or glide on the CV bends them; the next strike snaps again). Only the modal
// families; the strings keep the pitch of the strike.
static void update_pitch() {
  static uint32_t last = 0;
  uint32_t now = millis();
  if (now - last < 2) return;
  last = now;
  if (g_btnDown && g_btnMode != BM_NONE) return;     // choosing a scale or tonic: the note stays
  bool any = false;
  for (int i = 0; i < POOL; i++) if (vstate[i] == V_PLAY && vtrack[i]) { any = true; break; }
  if (!any) return;
  float midi = NOTE_BOTTOM + note_counts() * CV_OCTAVES * 12.0f / 4095.0f;
  for (int i = 0; i < POOL; i++) {
    if (vstate[i] != V_PLAY || !vtrack[i]) continue;
    // pitch = the attracted CV; the gap between the strike (quantised) and the attracted CV at the
    // strike fades out over the first semitone the CV moves, so there is no jump at the start
    float d = fabsf(midi - vmidi0[i]);
    float pitch = attract(midi, vinstr[i], vsel[i], g_tonic) + (vq[i] - vf0[i]) * (1.0f - fminf(1.0f, d));
    float lr = esp::clampf(pitch - vq[i], -12.0f, 12.0f) * 0.05776227f;   // ln(2) / 12
    if (fabsf(lr - vcents[i]) < 0.0009f) continue;   // about 1.5 cents: ignore the jitter of the knob
    vcents[i] = lr;
    voices[i].retune(expf(lr));
  }
}

static void update_decay() {
  float p2 = readNorm(A1);
  g_decayMul = 0.02f * powf(50.0f, p2);  // x0.02 (muted) .. x1 of the bank's decay
  if (fabsf(g_decayMul / g_decayApplied - 1.0f) < 0.01f) return;
  g_decayApplied = g_decayMul;
  for (int i = 0; i < POOL; i++)
    if (vstate[i] == V_PLAY) voices[i].setDecay(g_decayMul);
}

// ── button, LED, settings ───────────────────────────────────────────────────
static uint32_t g_blinkStart = 0;
static uint8_t g_blinks = 0;
static uint32_t g_flashMs = 0;

static void blink(uint8_t n) { g_blinkStart = millis(); g_blinks = n; }

static void load_settings() {
  EEPROM.begin(EE_SIZE);
  if (EEPROM.read(0) != EE_MAGIC) return;
  uint8_t s = EEPROM.read(1);
  if (s < esp::NUM_SOUNDS) g_instr = s;
  uint8_t t = EEPROM.read(EE_TONIC);
  if (t < 12) g_tonic = t;
  for (int i = 0; i < esp::NUM_ENGINES; i++) {
    uint8_t v = EEPROM.read(EE_SEL + i);  // an unwritten byte (0xFF) falls back to the sound's own scale
    if (v < SEL_COUNT) g_scaleSel[i] = v;
  }
}

static void save_settings_if_idle() {
  if (!g_dirty || millis() - g_changedMs < 4000) return;
  for (int i = 0; i < POOL; i++) if (vstate[i] != V_FREE) return;  // flash writes pause the audio core
  EEPROM.write(0, EE_MAGIC);
  EEPROM.write(1, g_instr);
  EEPROM.write(EE_TONIC, g_tonic);
  for (int i = 0; i < esp::NUM_ENGINES; i++) EEPROM.write(EE_SEL + i, g_scaleSel[i]);
  EEPROM.commit();
  g_dirty = false;
}

// Button:
//  - release before 2 s: next sound (applied 300 ms after the release, to leave room for a double click)
//  - release after 2 s or more: previous sound (immediately)
//  - held, then POT3 turned: scale selection, 11 zones along POT3 (the release does nothing else;
//    the note stays where POT3 was until the knob returns to that position: pickup)
//  - double click, the second press held, then POT3 turned: tonic, 12 zones (for the whole module)
// POT3 is read as a position: the zone under the knob is the choice. A press that
// lasts less than ARM_MS never starts a selection (a moving CV cannot eat a click).
static const uint32_t HOLD_PREV_MS = 2000, DOUBLE_MS = 300, ARM_MS = 200;
static const float MOVE_COUNTS = 120.0f;  // POT3 travel (of 4095) that starts a selection, ~1.7 semitones

// Zone of POT3 counts among n, with 20 % of a zone of hysteresis around the current one.
static int zone_of(float counts, int n, int cur) {
  float w = 4096.0f / n;
  int z = (int)(counts / w);
  if (z < 0) z = 0;
  if (z > n - 1) z = n - 1;
  if (cur >= 0 && z != cur && counts >= cur * w - 0.2f * w && counts < (cur + 1) * w + 0.2f * w) return cur;
  return z;
}

static void handle_button() {
  static bool last = true, stable = true;
  static uint32_t changed = 0;
  bool raw = digitalRead(MEL_BUTTON);
  uint32_t now = millis();
  if (raw != last) { last = raw; changed = now; }
  if (now - changed >= 15 && raw != stable) {
    stable = raw;
    if (!stable) {                               // press
      g_btnDown = true; g_btnDownMs = now;
      g_btnMode = BM_NONE; g_moved = false; g_baseSet = false; g_zone = -1;
      if (g_pendingNext) {                       // second press inside the window: tonic
        g_pendingNext = false;
        g_btnMode = BM_TONIC;
        g_baseCounts = readA2Counts(); g_baseSet = true;
      }
    } else {                                     // release
      g_btnDown = false;
      bool used = g_btnMode != BM_NONE;
      if (used && g_baseSet) {                   // pickup: the note stays until POT3 comes back to its value
        float cur = readA2Counts();
        g_pickCounts = g_baseCounts; g_pickSide = cur > g_baseCounts ? 1 : -1;
        g_pickup = fabsf(cur - g_baseCounts) >= PICKUP_TOL;
      }
      g_btnMode = BM_NONE;
      if (!used) {
        if (now - g_btnDownMs < HOLD_PREV_MS) { g_pendingNext = true; g_pendingAt = now + DOUBLE_MS; }
        else {
          g_instr = (g_instr + esp::NUM_SOUNDS - 1) % esp::NUM_SOUNDS;
          g_dirty = true; g_changedMs = now;
          blink(1);
        }
      }
    }
  }
  if (g_pendingNext && !g_btnDown && (int32_t)(now - g_pendingAt) >= 0) {
    g_pendingNext = false;
    g_instr = (g_instr + 1) % esp::NUM_SOUNDS;
    g_dirty = true; g_changedMs = now;
    blink(1);
  }
  if (!g_btnDown) return;
  // pressed: look for the start of a selection and follow POT3
  if (!g_baseSet) {
    if (now - g_btnDownMs < ARM_MS) return;
    g_baseCounts = readA2Counts(); g_baseSet = true;
    return;
  }
  float counts = readA2Counts();
  if (!g_moved) {
    if (fabsf(counts - g_baseCounts) < MOVE_COUNTS) return;
    g_moved = true;
    if (g_btnMode == BM_NONE) g_btnMode = BM_SCALE;
  }
  if (g_btnMode == BM_SCALE) {
    int z = zone_of(counts, SEL_COUNT, g_zone);
    if (z != g_zone) {
      g_zone = z;
      g_scaleSel[esp::SOUNDS[g_instr].a] = (uint8_t)z;
      g_dirty = true; g_changedMs = now;
    }
  } else if (g_btnMode == BM_TONIC) {
    int z = zone_of(counts, 12, g_zone);
    if (z != g_zone) {
      g_zone = z;
      g_tonic = (uint8_t)z;
      g_dirty = true; g_changedMs = now;
    }
  }
}

static void update_led() {
  static uint32_t lastShow = 0, lastColor = 0xFFFFFFFF;
  uint32_t now = millis();
  if (now - lastShow < 16) return;
  float lvl = 0.08f + clamp01(g_level * 1.6f) * 0.92f;
  if (now - g_flashMs < 40) lvl = 1.0f;
  uint32_t c = COLORS[g_instr];
  if (g_btnDown && g_btnMode == BM_NONE && now - g_btnDownMs >= HOLD_PREV_MS) {
    c = 0xFFFFFF; lvl = 0.25f;  // releasing now goes to the previous sound
  } else if (g_btnDown && g_btnMode == BM_SCALE) {
    c = scale_colour(g_scaleSel[esp::SOUNDS[g_instr].a]); lvl = 0.8f;   // choosing a scale: colour of the option
  } else if (g_btnDown && g_btnMode == BM_TONIC) {
    c = tonic_colour(g_tonic); lvl = 0.8f;   // choosing the tonic: colour of the tonic
  }
  if (g_blinks) {
    uint32_t e = now - g_blinkStart;
    if (e / 220 >= g_blinks) g_blinks = 0;
    else { lvl = (e % 220) < 110 ? 1.0f : 0.0f; c = 0xFFFFFF; }
  }
  uint8_t r = ((c >> 16) & 0xFF) * lvl * 0.6f, g = ((c >> 8) & 0xFF) * lvl * 0.6f, b = (c & 0xFF) * lvl * 0.6f;
  uint32_t col = g_rgb.Color(r, g, b);
  if (col == lastColor) return;
  g_rgb.setPixelColor(0, col);
  g_rgb.show();
  lastColor = col;
  lastShow = now;
}

// Timing report over USB serial: note-on time and the audio cost of four
// voices, per sound, at C2 with the reference strike (a pair: plain / accented).
// 'B': the same cost along P1 (every 0.1) for the families, at C2 and C4.
static void benchSweep() {
  int slot = POOL - 1;
  if (vstate[slot] != V_FREE) { Serial.println("busy, try again"); return; }
  vstate[slot] = V_PREP;
  Serial.println("sound  midi  m=0.0 .. 1.0  (cycles x4 voices, budget 5461)");
  for (int s = 0; s < esp::NUM_SOUNDS; s++) {
    if (!esp::hasAxis(esp::SOUNDS[s].a)) continue;
    for (int o = 0; o < 2; o++) {
      float fr = o ? 261.63f : 65.41f;
      Serial.printf("%2d  %s ", s + 1, o ? "C4" : "C2");
      for (int k = 0; k <= 10; k++) {
        voices[slot].noteOn(FS, s, fr, 1.0f, false, 4321u + k, 1.0f, ESP_GAINS, k / 10.0f);
        volatile float sink = 0.0f;
        uint32_t t1 = micros();
        for (int i = 0; i < 2000; i++) sink += voices[slot].process();
        uint32_t t2 = micros();
        Serial.printf(" %5lu", (unsigned long)((t2 - t1) * (F_CPU / 1000000UL) * MAX_PLAYING / 2000UL));
      }
      Serial.println();
    }
  }
  vstate[slot] = V_FREE;
}

static void bench() {
  int slot = POOL - 1;
  if (vstate[slot] != V_FREE) { Serial.println("busy, try again"); return; }
  vstate[slot] = V_PREP;
  Serial.printf("sound  noteOn_us  cycles_per_sample_x4_voices (budget %d)\n", IRQ_WRAP + 1);
  for (int s = 0; s < esp::NUM_SOUNDS * 2; s++) {
    bool acc = s & 1;
    if (acc && esp::SOUNDS[s / 2].b == esp::NO_ENGINE) continue;
    uint32_t t0 = micros();
    voices[slot].noteOn(FS, s / 2, 65.41f, 1.0f, acc, 1234u + s, 1.0f, ESP_GAINS);
    uint32_t t1 = micros();
    volatile float sink = 0.0f;
    for (int i = 0; i < 2000; i++) sink += voices[slot].process();
    uint32_t t2 = micros();
    Serial.printf("%2d%c  %6lu  %6lu\n", s / 2 + 1, acc ? '+' : ' ', (unsigned long)(t1 - t0),
                  (unsigned long)((t2 - t1) * (F_CPU / 1000000UL) * MAX_PLAYING / 2000UL));
    // the same note while it follows the CV (strings: variable-length loop; modes: coefficients as they are)
    voices[slot].noteOn(FS, s / 2, 65.41f, 1.0f, acc, 1234u + s, 1.0f, ESP_GAINS);
    voices[slot].retune(1.01f);
    uint32_t t3 = micros();
    for (int i = 0; i < 2000; i++) sink += voices[slot].process();
    uint32_t t4 = micros();
    Serial.printf("      following the CV: %6lu\n", (unsigned long)((t4 - t3) * (F_CPU / 1000000UL) * MAX_PLAYING / 2000UL));
  }
  vstate[slot] = V_FREE;
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  pinMode(MEL_BUTTON, INPUT_PULLUP);
  pinMode(MEL_IN1, INPUT);
  pinMode(MEL_IN2, INPUT);
  attachInterrupt(digitalPinToInterrupt(MEL_IN2), in2_rise, RISING);
  load_settings();
  g_rgb.begin();
  g_rgb.clear();
  g_rgb.show();
  update_decay();
  rp2040.fifo.push(1);  // start audio on core 1
}

void loop() {
  static bool lastTrig = false;
  bool trig = digitalRead(MEL_IN1) == HIGH;
  if (trig && !lastTrig) {
    play_note(true, false);
    g_flashMs = millis();
  }
  lastTrig = trig;
  if (g_in2Pending && (int32_t)(micros() - g_in2RiseUs) > (int32_t)IN2_WAIT_US) {
    play_note(false, true);  // no IN1 came with it: IN2 plays on its own
    g_flashMs = millis();
  }
  update_decay();
  update_pitch();
  handle_button();
  update_led();
  save_settings_if_idle();
  if (Serial.available()) { int ch = Serial.read(); if (ch == 'b') bench(); else if (ch == 'B') benchSweep(); else if (ch == 's') {
      Serial.printf("tonic %d, current sound %d\n", g_tonic, g_instr + 1);
      for (int k = 0; k < esp::NUM_SOUNDS; k++) Serial.printf("sound %d: scale option %d%s\n", k + 1, g_scaleSel[esp::SOUNDS[k].a], g_scaleSel[esp::SOUNDS[k].a] == SEL_FREE ? " (free)" : "");
    } }
}
