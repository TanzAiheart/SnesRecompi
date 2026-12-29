/* How replacement art keeps to the guest's colours: a change of three signed
 * 5-bit steps, added to the live colour. Shared by sprite_art.c and map_art.c. */
#ifndef SNES_ART_COLOR_H
#define SNES_ART_COLOR_H

#include <stdbool.h>
#include <stdint.h>

static inline int ArtChannel(unsigned color, int i) { return (int)(color >> (5 * i) & 31); }

/* How strong the live palette is against the art's, per channel, / 256. Only
 * the colours in `count` say so (bit 0 is the clear one, never asked). */
static inline void ArtGain(const uint16_t *own, const uint16_t *live, unsigned count, int strength, int *gain) {
  for (int i = 0; i < 3; i++) {
    int n = 0, sa = 0, sb = 0, aa = 0, ab = 0;
    bool same = true;
    for (int c = 1; c < 16; c++) {
      if (!(count >> c & 1)) continue;
      const int x = ArtChannel(own[c], i), y = ArtChannel(live[c], i);
      n++; sa += x; sb += y; aa += x * x; ab += x * y;
      same &= x == y;
    }
    const int var = n * aa - sa * sa, cov = n * ab - sa * sb;
    const int full = same ? 256 : var > 0 && cov > 0 ? (int)((int64_t)cov * 256 / var) : 0;
    gain[i] = (full > 288 ? 288 : full) * strength / 256;
  }
}

static inline int ArtMoved(unsigned color, unsigned change, const int *gain, int i) {
  const int step = (int)(change >> (5 * i) & 31), by = (step ^ 16) - 16;
  return ArtChannel(color, i) + (by * gain[i] + (by < 0 ? -128 : 128)) / 256;
}

/* `color` with the art's change, and bit 15. */
static inline uint16_t ArtChanged(unsigned color, unsigned change, const int *gain) {
  unsigned out = 0x8000;
  for (int i = 0; i < 3; i++) {
    const int n = ArtMoved(color, change, gain, i);
    out |= (unsigned)(n < 0 ? 0 : n > 31 ? 31 : n) << (5 * i);
  }
  return (uint16_t)out;
}

#endif
