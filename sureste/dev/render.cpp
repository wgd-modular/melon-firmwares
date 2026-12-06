// Renders notes of every engine with the calibrated gains, as raw float32
// files cpp_<engine>_<midi>_<k>.f32, for compare.js.
// Build: c++ -O2 -std=c++17 -o render render.cpp     Run: ./render <dir>
#include <cstdio>
#include <cmath>
#include "../sureste_gains.h"
using namespace esp;
static const float SR = 150000000.0f / 4096.0f;
static Sub sub;
static float arena[ARENA];
int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : ".";
  const int midis[3] = {48, 60, 72};
  int len = (int)(SR * NOTE_SEC);
  static float out[200000];
  for (int e = 0; e < NUM_ENGINES; e++)
    for (int m = 0; m < 3; m++)
      for (int k = 0; k < 8; k++) {
        float f = 440.0f * powf(2.0f, (midis[m] - 69) / 12.0f), g1, g2;
        gainLookup(ESP_GAINS, e, f, 1.0f, g1, g2);
        sub.start(SR, e, f, 1.0f, 555u * (k + 1) + midis[m], arena, ARENA, g1, g2);
        sub.setDecay(1.0f);
        for (int i = 0; i < len; i++) out[i] = sub.process();
        char p[512];
        snprintf(p, sizeof p, "%s/cpp_%s_%d_%d.f32", dir, ENGINE_NAMES[e], midis[m], k);
        FILE* fp = fopen(p, "wb"); fwrite(out, 4, len, fp); fclose(fp);
      }
  return 0;
}
