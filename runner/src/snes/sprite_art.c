#include "sprite_art.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ppu.h"

enum { kSlots = 128, kMaxSize = 64, kTable = 512, kMaxPieces = 128, kTiles = 2048, kPictures = 512 };

typedef struct Piece { int16_t x, y; uint8_t size, slot, flip; uint64_t hash; } Piece;
typedef struct Drawing {
  uint32_t palette, first; /* of its pieces */
  uint16_t w, h, pieces, kind;
  const uint8_t *change;
} Drawing;
typedef struct Entry { uint64_t hash; uint32_t drawing; uint16_t piece; } Entry;

typedef struct Rule { uint64_t key; uint16_t change; } Rule;

/* A sprite as the guest has it this frame. */
typedef struct Live {
  int x, y, size;
  uint8_t flip, palette, shown;
  uint64_t hash;
  int16_t next; /* in its place's list */
} Live;

struct SnesSpriteArt {
  uint8_t *file;
  uint32_t palette_count, drawing_count, piece_count;
  uint16_t (*palettes)[8][16];
  Drawing *drawings;
  Piece *pieces;
  Entry *index;
  /* Drawings that are a background tile too. */
  Entry *tiles;
  uint32_t tile_count;
  uint16_t tile_art[kTiles * 8], tile_colors[kPictures][64], tile_below[kPictures][64];
  uint8_t tile_seen[kTiles * 8];
  /* Whether a tile of kind 2 has its art in this picture, and had in the last. */
  bool own_now, own_before;
  Live live[kSlots];
  int16_t place[kTable];
  uint16_t colors[kSlots][kMaxSize * kMaxSize];
  const uint16_t *shown[kSlots];
  /* How strong the live palette is against a drawing's, per channel, / 256. */
  struct { uint32_t key; int gain[3]; } gains[64];
  unsigned count_shown, count_art;
  int strength; /* / 256 */
  /* The text layer's rules, and its rows as colour numbers, made when asked for. */
  Rule *rules;
  uint32_t rule_count[4];
  uint16_t text_palette[8][4];
  struct { uint16_t live[3]; bool set; int gain[3]; } text_gains[8];
  uint32_t frame, row_frame[512], row_from[512];
  uint8_t rows[512][512];
  /* The five rows around the line being drawn, and the answers last given:
   * most of a text box is the same dot in the same surroundings. */
  const uint8_t *near[5];
  uint32_t near_frame, near_from;
  unsigned near_row;
  struct { uint64_t key; uint32_t change; } known[1024]; /* 0x10000: set; 0x8000: a rule */
};

static unsigned U16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t U32(const uint8_t *p) { return U16(p) | (uint32_t)U16(p + 2) << 16; }

static int CompareEntries(const void *a, const void *b) {
  const Entry *x = a, *y = b;
  if (x->hash != y->hash) return x->hash < y->hash ? -1 : 1;
  if (x->drawing != y->drawing) return x->drawing < y->drawing ? -1 : 1;
  return (int)x->piece - (int)y->piece;
}

uint64_t SnesSpriteArtHash(const uint16_t *vram, unsigned page, unsigned tile, unsigned size) {
  uint64_t h = 0xcbf29ce484222325u, any = 0;
  for (unsigned r = 0; r < size / 8; r++)
    for (unsigned c = 0; c < size / 8; c++) {
      /* The page is 16x16 tiles: rows and columns wrap within it. */
      const unsigned t = ((tile + 16 * r) & 0xf0) | ((tile + c) & 15);
      for (unsigned i = 0; i < 16; i++) {
        const uint16_t v = vram[(page + t * 16 + i) & 0x7fff];
        any |= v;
        h = (h ^ v) * 0x100000001b3u;
      }
    }
  return any ? h : 0;
}

/* The text layer's part, which ends the art. */
static bool Rules(SnesSpriteArt *art, const uint8_t *p, const uint8_t *end) {
  if (art->rules) return true;
  if (end - p < 88 || memcmp(p, "SNESTXT1", 8)) return false;
  uint64_t count = 0;
  p += 8;
  for (int i = 0; i < 32; i++, p += 2) art->text_palette[i >> 2][i & 3] = (uint16_t)U16(p);
  for (int i = 0; i < 4; i++, p += 4) count += art->rule_count[i] = U32(p);
  if (!count || (uint64_t)(end - p) != count * 10) return false;
  if (!(art->rules = malloc((size_t)count * sizeof(*art->rules)))) return false;
  Rule *r = art->rules;
  for (int list = 0; list < 4; list++)
    for (uint32_t i = 0; i < art->rule_count[list]; i++, r++, p += 10) {
      *r = (Rule){ U32(p) | (uint64_t)U32(p + 4) << 32, (uint16_t)U16(p + 8) };
      if (i && r[-1].key >= r->key) return false;
    }
  return true;
}

static bool Read(SnesSpriteArt *art, size_t size) {
  const uint8_t *p = art->file, *end = p + size;
  if (size < 16 || memcmp(p, "SNESOBA1", 8)) return false;
  art->palette_count = U32(p + 8);
  art->drawing_count = U32(p + 12);
  p += 16;
  if (!art->palette_count || art->palette_count > 65536 || !art->drawing_count ||
      art->drawing_count > 1u << 20 || (size_t)(end - p) < (size_t)art->palette_count * 256)
    return false;
  art->palettes = malloc((size_t)art->palette_count * sizeof(*art->palettes));
  art->drawings = calloc(art->drawing_count, sizeof(*art->drawings));
  if (!art->palettes || !art->drawings) return false;
  for (uint32_t i = 0; i < art->palette_count; i++)
    for (unsigned c = 0; c < 128; c++, p += 2) art->palettes[i][c >> 4][c & 15] = (uint16_t)U16(p);
  /* A pack's menu may follow (docs/SPRITE_ART.md): menu, "M7X1", two lengths. */
  if (end - p >= 12 && !memcmp(end - 12, "M7X1", 4)) {
    const uint64_t menu = (uint64_t)U32(end - 8) + U32(end - 4);
    if (menu > (uint64_t)(end - p - 12)) return false;
    end -= 12 + menu;
  }
  const uint8_t *body = p;
  for (int pass = 0; pass < 2; pass++) {
    uint32_t at = 0, tile = 0;
    p = body;
    for (uint32_t i = 0; i < art->drawing_count; i++) {
      if (end - p < 12) return false;
      Drawing *d = &art->drawings[i];
      d->palette = U32(p);
      d->w = (uint16_t)U16(p + 4); d->h = (uint16_t)U16(p + 6); d->pieces = (uint16_t)U16(p + 8);
      d->first = at;
      const unsigned kind = U16(p + 10);
      p += 12;
      if (d->palette >= art->palette_count || !d->pieces || d->pieces > kMaxPieces || !d->w ||
          !d->h || d->w > 512 || d->h > 512 ||
          (size_t)(end - p) < (size_t)d->pieces * 16 + 2u * d->w * d->h) return false;
      d->kind = (uint16_t)kind;
      if (kind == 1 || kind == 2) {
        if (d->pieces != 1 || d->w != 8 || d->h != 8 || p[4] != 8) return false;
        if (pass) art->tiles[tile] = (Entry){ U32(p + 8) | (uint64_t)U32(p + 12) << 32, i, 0 };
        tile++;
      }
      for (unsigned j = 0; j < d->pieces; j++, p += 16, at++) {
        if (!pass) continue;
        Piece *q = &art->pieces[at];
        q->x = (int16_t)U16(p); q->y = (int16_t)U16(p + 2);
        q->size = p[4]; q->slot = p[5] & 7; q->flip = p[6] & 3;
        q->hash = U32(p + 8) | (uint64_t)U32(p + 12) << 32;
        if (q->x < 0 || q->y < 0 || !q->size || q->size > kMaxSize || q->x + q->size > d->w ||
            q->y + q->size > d->h) return false;
        /* Kind 2 is no sprite: 0 is a hash none has. */
        art->index[at] = (Entry){ kind == 2 ? 0 : q->hash, i, (uint16_t)j };
      }
      d->change = p;
      p += 2u * d->w * d->h;
    }
    if (p != end && !Rules(art, p, end)) return false;
    if (!pass) {
      art->piece_count = at;
      art->pieces = malloc(at * sizeof(*art->pieces));
      art->index = malloc(at * sizeof(*art->index));
      art->tiles = malloc((tile + 1) * sizeof(*art->tiles));
      art->tile_count = tile;
      if (!art->pieces || !art->index || !art->tiles) return false;
    }
  }
  qsort(art->index, art->piece_count, sizeof(*art->index), CompareEntries);
  qsort(art->tiles, art->tile_count, sizeof(*art->tiles), CompareEntries);
  return true;
}

static SnesSpriteArt *Take(uint8_t *file, size_t size) {
  SnesSpriteArt *art = file ? calloc(1, sizeof(*art)) : NULL;
  if (!art) { free(file); return NULL; }
  art->file = file;
  art->strength = 256;
  if (!Read(art, size)) { SnesSpriteArtDestroy(art); return NULL; }
  return art;
}

SnesSpriteArt *SnesSpriteArtParse(const void *data, size_t size) {
  uint8_t *copy = size ? malloc(size) : NULL;
  if (copy) memcpy(copy, data, size);
  return Take(copy, size);
}

SnesSpriteArt *SnesSpriteArtLoad(const char *path) {
  FILE *f = path && *path ? fopen(path, "rb") : NULL;
  if (!f) return NULL;
  uint8_t *data = NULL;
  long size = -1;
  if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET) &&
      (data = malloc((size_t)size)) && fread(data, 1, (size_t)size, f) != (size_t)size) {
    free(data);
    data = NULL;
  }
  fclose(f);
  return Take(data, size > 0 ? (size_t)size : 0);
}

void SnesSpriteArtDestroy(SnesSpriteArt *art) {
  if (!art) return;
  free(art->rules); free(art->tiles); free(art->index); free(art->pieces); free(art->drawings); free(art->palettes);
  free(art->file); free(art);
}

unsigned SnesSpriteArtDrawings(const SnesSpriteArt *art) { return art ? art->drawing_count : 0; }

void SnesSpriteArtCounts(const SnesSpriteArt *art, unsigned *shown, unsigned *with_art) {
  *shown = art->count_shown;
  *with_art = art->count_art;
}

void SnesSpriteArtSetStrength(SnesSpriteArt *art, int percent) {
  art->strength = (percent < 0 ? 0 : percent > 100 ? 100 : percent) * 256 / 100;
}

static unsigned Place(int x, int y) {
  return ((unsigned)(x & 511) * 31u + (unsigned)(y & 255) * 131u) % kTable;
}

static int Find(const SnesSpriteArt *art, int x, int y, int size, uint8_t flip, uint64_t hash) {
  for (int s = art->place[Place(x, y)]; s >= 0; s = art->live[s].next) {
    const Live *l = &art->live[s];
    if (l->hash == hash && !((l->x ^ x) & 511) && !((l->y ^ y) & 255) && l->size == size &&
        l->flip == flip) return s;
  }
  return -1;
}

/* Where piece `q` of the drawing is, with the whole drawing turned by `turn`. */
static int PieceX(const Drawing *d, const Piece *q, unsigned turn) {
  return turn & 1 ? d->w - q->x - q->size : q->x;
}
static int PieceY(const Drawing *d, const Piece *q, unsigned turn) {
  return turn & 2 ? d->h - q->y - q->size : q->y;
}

/* How well the drawing fits: 256 and up when every piece that should show is
 * there, less when most of them are (a title may swap or hide one for a
 * frame), 0 when it is not this drawing. */
static unsigned Fits(const SnesSpriteArt *art, const Drawing *d, int x, int y, unsigned turn) {
  unsigned there = 0, missing = 0;
  for (unsigned j = 0; j < d->pieces; j++) {
    const Piece *q = &art->pieces[d->first + j];
    const int px = x + PieceX(d, q, turn), py = y + PieceY(d, q, turn);
    if (Find(art, px, py, q->size, q->flip ^ (uint8_t)turn, q->hash) >= 0) there++;
    else if (px >= 0 && px + q->size <= 256 && py >= 0 && py + q->size <= 224) missing++;
  }
  if (!missing) return there ? 255 + there : 0;
  return there >= 2 && there > missing ? 1 + 254 * there / (there + missing) : 0;
}

static int Channel(unsigned c, int i) { return (int)(c >> (5 * i) & 31); }

static const int *Gain(SnesSpriteArt *art, const Ppu *ppu, uint32_t palette, unsigned slot,
                       unsigned live) {
  const uint32_t key = (palette << 7 | slot << 4 | live) + 1;
  unsigned at = key * 2654435761u >> 26;
  if (art->gains[at].key == key) return art->gains[at].gain;
  art->gains[at].key = key;
  const uint16_t *a = art->palettes[palette][slot], *b = &ppu->cgram[live * 16];
  for (int i = 0; i < 3; i++) {
    int sa = 0, sb = 0, aa = 0, ab = 0;
    bool same = true;
    for (int c = 1; c < 16; c++) {
      const int x = Channel(a[c], i), y = Channel(b[c], i);
      sa += x; sb += y; aa += x * x; ab += x * y;
      same &= x == y;
    }
    const int var = 15 * aa - sa * sa, cov = 15 * ab - sa * sb;
    int gain = same ? 256 : var > 0 && cov > 0 ? (int)((int64_t)cov * 256 / var) : 0;
    art->gains[at].gain[i] = (gain > 288 ? 288 : gain) * art->strength / 256;
  }
  return art->gains[at].gain;
}

static int Moved(unsigned color, unsigned change, const int *gain, int i) {
  const int step = (int)(change >> (5 * i) & 31), by = (step ^ 16) - 16;
  return Channel(color, i) + (by * gain[i] + (by < 0 ? -128 : 128)) / 256;
}

/* `color` with the art's change; `live` palettes count from the backgrounds'. */
static uint16_t Changed(unsigned color, unsigned change, const int *gain) {
  unsigned out = 0x8000;
  for (int i = 0; i < 3; i++) {
    const int n = Moved(color, change, gain, i);
    out |= (unsigned)(n < 0 ? 0 : n > 31 ? 31 : n) << (5 * i);
  }
  return (uint16_t)out;
}

/* How far below black that is, per channel. */
static uint16_t Below(unsigned color, unsigned change, const int *gain) {
  unsigned out = 0;
  for (int i = 0; i < 3; i++) {
    const int n = Moved(color, change, gain, i);
    out |= (unsigned)(n >= 0 ? 0 : n < -31 ? 31 : -n) << (5 * i);
  }
  return (uint16_t)out;
}

/* How far the live palettes are from the drawing's. */
static int Distance(const SnesSpriteArt *art, const Ppu *ppu, const Drawing *d, int x, int y,
                    unsigned turn) {
  int far = 0;
  unsigned done = 0;
  for (unsigned j = 0; j < d->pieces; j++) {
    const Piece *q = &art->pieces[d->first + j];
    if (done >> q->slot & 1) continue;
    const int s = Find(art, x + PieceX(d, q, turn), y + PieceY(d, q, turn), q->size,
                       q->flip ^ (uint8_t)turn, q->hash);
    if (s < 0) continue;
    done |= 1u << q->slot;
    const uint16_t *a = art->palettes[d->palette][q->slot], *b = &ppu->cgram[128 + art->live[s].palette * 16];
    for (int c = 1; c < 16; c++)
      for (int i = 0; i < 3; i++) far += abs(Channel(a[c], i) - Channel(b[c], i));
  }
  return far;
}

static void Dress(SnesSpriteArt *art, const Ppu *ppu, const Drawing *d, int x, int y, unsigned turn) {
  for (unsigned j = 0; j < d->pieces; j++) {
    const Piece *q = &art->pieces[d->first + j];
    int s = Find(art, x + PieceX(d, q, turn), y + PieceY(d, q, turn), q->size,
                 q->flip ^ (uint8_t)turn, q->hash);
    if (s < 0 || art->shown[s]) continue;
    const Live *l = &art->live[s];
    const int *gain = Gain(art, ppu, d->palette, q->slot, 8u + l->palette);
    const uint16_t *colors = &ppu->cgram[128 + l->palette * 16];
    const unsigned page = (ppu->oam[2 * s + 1] & 0x100) ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu);
    const unsigned tile = ppu->oam[2 * s + 1] & 0xff;
    uint16_t *out = art->colors[s];
    for (int r = 0; r < q->size; r++)
      for (int c = 0; c < q->size; c++, out++) {
        /* The dot's own colour number, and its place in the drawing. */
        const int tr = l->flip & 2 ? q->size - 1 - r : r, tc = l->flip & 1 ? q->size - 1 - c : c;
        const unsigned t = ((tile + 16u * (unsigned)(tr >> 3)) & 0xf0) | ((tile + (unsigned)(tc >> 3)) & 15);
        const uint16_t *v = &ppu->vram[(page + t * 16 + (unsigned)(tr & 7)) & 0x7fff];
        const unsigned plane2 = ppu->vram[(page + t * 16 + (unsigned)(tr & 7) + 8) & 0x7fff], bit = 7 - (tc & 7);
        const unsigned dot = (*v >> bit & 1) | (*v >> (bit + 8) & 1) << 1 | (plane2 >> bit & 1) << 2 |
                             (plane2 >> (bit + 8) & 1) << 3;
        const int ax = q->x + (turn & 1 ? q->size - 1 - c : c), ay = q->y + (turn & 2 ? q->size - 1 - r : r);
        const unsigned change = U16(d->change + 2 * (ay * d->w + ax));
        *out = dot && (change & 0x8000) ? Changed(colors[dot], change, gain) : 0;
      }
    /* Titles stack the same piece; every copy in these colours takes the art. */
    const uint16_t *shown = art->colors[s];
    const Live one = *l;
    for (; s >= 0; s = art->live[s].next) {
      const Live *o = &art->live[s];
      if (art->shown[s] || o->x != one.x || o->y != one.y || o->size != one.size || o->flip != one.flip ||
          o->palette != one.palette || o->hash != one.hash) continue;
      art->shown[s] = shown;
      art->count_art++;
    }
  }
}

/* One background tile in one palette: its picture's number plus one, or 0. */
static unsigned Tile(SnesSpriteArt *art, Ppu *ppu, unsigned tile, unsigned palette, unsigned used) {
  const uint16_t *v = &ppu->vram[tile * 16], *live = &ppu->cgram[palette * 16];
  uint64_t hash = 0xcbf29ce484222325u;
  for (unsigned i = 0; i < 16; i++) hash = (hash ^ v[i]) * 0x100000001b3u;
  uint32_t lo = 0, hi = art->tile_count;
  while (lo < hi) {
    const uint32_t mid = (lo + hi) / 2;
    if (art->tiles[mid].hash < hash) lo = mid + 1; else hi = mid;
  }
  const Drawing *best = NULL;
  int best_far = 0;
  for (; lo < art->tile_count && art->tiles[lo].hash == hash; lo++) {
    const Drawing *d = &art->drawings[art->tiles[lo].drawing];
    const uint16_t *a = art->palettes[d->palette][art->pieces[d->first].slot];
    int far = 0;
    bool dimmed = true;
    for (int c = 1; c < 16; c++)
      for (int i = 0; i < 3; i++) {
        const int by = Channel(a[c], i) - Channel(live[c], i);
        far += abs(by);
        dimmed &= by >= 0;
      }
    /* Its own colours only, or a fade of them that it was there for. */
    if (d->kind == 2 && far && !(dimmed && art->own_before)) continue;
    if (!best || far < best_far) { best = d; best_far = far; }
  }
  if (!best) return 0;
  art->own_now |= best->kind == 2;
  const int *gain = Gain(art, ppu, best->palette, art->pieces[best->first].slot, palette);
  uint16_t *out = art->tile_colors[used], *below = art->tile_below[used];
  for (unsigned y = 0; y < 8; y++)
    for (unsigned x = 0; x < 8; x++, out++, below++) {
      const unsigned a = v[y] >> (7 - x), b = v[y + 8] >> (7 - x);
      const unsigned dot = (a & 1) | (a >> 7 & 2) | (b & 1) << 2 | (b >> 7 & 2) << 2;
      const unsigned change = U16(best->change + 2 * (y * 8 + x));
      *out = dot && (change & 0x8000) ? Changed(live[dot], change, gain) : 0;
      *below = *out && best->kind == 2 ? Below(live[dot], change, gain) : 0;
      if (*below) ppu->tileArtBelow = (const uint16_t (*)[64])art->tile_below;
    }
  return used + 1;
}

/* The tiles the first two layers of a Mode 1 picture may show. */
static void Tiles(SnesSpriteArt *art, Ppu *ppu) {
  if (!art->tile_count || PPU_mode(ppu) != 1) return;
  unsigned used = 0;
  bool any = false;
  memset(art->tile_seen, 0, sizeof(art->tile_seen));
  for (int layer = 0; layer < 2; layer++) {
    if (PPU_bigTiles(ppu, layer) || !((ppu->screenEnabled[0] | ppu->screenEnabled[1]) >> layer & 1)) continue;
    const unsigned words = 0x400u << (!!PPU_bgTilemapWider(ppu, layer) + !!PPU_bgTilemapHigher(ppu, layer));
    for (unsigned i = 0; i < words; i++) {
      const unsigned word = ppu->vram[(PPU_bgTilemapAdr(ppu, layer) + i) & 0x7fff];
      const unsigned tile = ((PPU_bgTileAdr(ppu, layer) >> 4) + (word & 0x3ff)) & (kTiles - 1);
      const unsigned at = tile * 8 + (word >> 10 & 7);
      if (art->tile_seen[at]) continue;
      art->tile_seen[at] = 1;
      const unsigned picture = used < kPictures ? Tile(art, ppu, tile, word >> 10 & 7, used) : 0;
      if (picture && !any) memset(art->tile_art, 0, sizeof(art->tile_art));
      if (!picture) continue;
      any = true;
      used++;
      art->tile_art[at] = (uint16_t)picture;
    }
  }
  if (!any) return;
  ppu->tileArtColors = (const uint16_t (*)[64])art->tile_colors;
  ppu->tileArt = art->tile_art;
}

/* A row of the text layer: palette * 4 + dot, 0 where it is clear. */
static const uint8_t *Row(SnesSpriteArt *art, const Ppu *ppu, unsigned y) {
  y &= 511;
  uint8_t *out = art->rows[y];
  const uint32_t from = ppu->bgXsc[2] | (uint32_t)PPU_bgTileAdr(ppu, 2) << 8;
  if (art->row_frame[y] == art->frame && art->row_from[y] == from) return out;
  art->row_frame[y] = art->frame;
  art->row_from[y] = from;
  unsigned map = PPU_bgTilemapAdr(ppu, 2) + ((y >> 3 & 31) << 5);
  if ((y & 256) && PPU_bgTilemapHigher(ppu, 2)) map += PPU_bgTilemapWider(ppu, 2) ? 0x800 : 0x400;
  for (unsigned c = 0; c < 64; c++, out += 8) {
    const unsigned word = ppu->vram[(map + (c & 31) + (c > 31 && PPU_bgTilemapWider(ppu, 2) ? 0x400 : 0)) & 0x7fff];
    const unsigned bits = ppu->vram[(PPU_bgTileAdr(ppu, 2) + (word & 0x3ff) * 8 + (word & 0x8000 ? 7 - (y & 7) : y & 7)) & 0x7fff];
    for (unsigned x = 0; x < 8; x++) {
      const unsigned at = word & 0x4000 ? x : 7 - x, dot = (bits >> at & 1) | (bits >> (at + 7) & 2);
      out[x] = (uint8_t)(dot ? (word >> 8 & 0x1c) | dot : 0);
    }
  }
  return art->rows[y];
}

static const int *TextGain(SnesSpriteArt *art, const Ppu *ppu, unsigned palette) {
  const uint16_t *live = &ppu->cgram[palette * 4 + 1], *own = &art->text_palette[palette][1];
  if (art->text_gains[palette].set && !memcmp(art->text_gains[palette].live, live, 6))
    return art->text_gains[palette].gain;
  memcpy(art->text_gains[palette].live, live, 6);
  art->text_gains[palette].set = true;
  for (int i = 0; i < 3; i++) {
    int sa = 0, sb = 0, aa = 0, ab = 0;
    for (int c = 0; c < 3; c++) {
      const int x = Channel(own[c], i), y = Channel(live[c], i);
      sa += x; sb += y; aa += x * x; ab += x * y;
    }
    const int var = 3 * aa - sa * sa, cov = 3 * ab - sa * sb, gain = var > 0 && cov > 0 ? cov * 256 / var : 0;
    art->text_gains[palette].gain[i] = (gain > 288 ? 288 : gain) * art->strength / 256;
  }
  return art->text_gains[palette].gain;
}

/* The text layer is typed as the title goes, so its art goes by a dot's
 * surroundings, the closest rule there is, instead of by whole tiles. */
static uint16_t Text(void *context, const Ppu *ppu, uint16_t pixel, unsigned x, unsigned y) {
  static const int8_t kAround[13][2] = { { 0, 0 }, { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 },
    { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 }, { 0, -2 }, { 0, 2 }, { -2, 0 }, { 2, 0 } };
  static const uint8_t kEnd[4] = { 13, 9, 5, 1 };
  SnesSpriteArt *art = context;
  const uint16_t color = ppu->cgram[pixel & 255];
  const uint32_t from = ppu->bgXsc[2] | (uint32_t)PPU_bgTileAdr(ppu, 2) << 8;
  if (art->near_frame != art->frame || art->near_row != y || art->near_from != from) {
    for (int i = 0; i < 5; i++) art->near[i] = Row(art, ppu, y + (unsigned)i - 2);
    art->near_frame = art->frame; art->near_row = y; art->near_from = from;
  }
  uint64_t keys[4], key = 0;
  for (int i = 0, list = 3; i < 13; i++) {
    key = key * 0x100000001b3u ^ art->near[kAround[i][1] + 2][(x + (unsigned)kAround[i][0]) & 511];
    if (i + 1 == kEnd[list]) keys[list--] = key;
  }
  const unsigned at = (unsigned)(key * 0x9e3779b97f4a7c15u >> 54);
  if (art->known[at].key != key || !art->known[at].change) {
    art->known[at].key = key;
    art->known[at].change = 0x10000;
    const Rule *r = art->rules;
    for (int list = 0; list < 4; r += art->rule_count[list++]) {
      uint32_t lo = 0, hi = art->rule_count[list];
      while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (r[mid].key < keys[list]) lo = mid + 1; else hi = mid;
      }
      if (lo == art->rule_count[list] || r[lo].key != keys[list]) continue;
      art->known[at].change |= r[lo].change;
      break;
    }
  }
  const uint32_t change = art->known[at].change;
  return change & 0x8000 ? Changed(color, change & 0x7fff, TextGain(art, ppu, pixel >> 2 & 7)) & 0x7fff : color;
}

static void Frame(void *context, Ppu *ppu) {
  SnesSpriteArt *art = context;
  memset(art->shown, 0, sizeof(art->shown));
  memset(art->place, 0xff, sizeof(art->place));
  memset(art->gains, 0, sizeof(art->gains));
  art->count_shown = art->count_art = 0;
  ppu->tileArt = NULL;
  ppu->tileArtBelow = NULL;
  ppu->textArt = art->rules ? Text : NULL;
  art->frame++;
  art->own_before = art->own_now;
  art->own_now = false;
  memset(art->text_gains, 0, sizeof(art->text_gains));
  /* A Mode 7 map's sprites have their own art (mode7_art.h). */
  if (PPU_mode(ppu) == 7 || PPU_objInterlace(ppu)) return;
  Tiles(art, ppu);
  for (int s = 0; s < kSlots; s++) {
    Live *l = &art->live[s];
    int x, y, w, h;
    PpuSpriteGeometry(ppu, s, &x, &y, &w, &h);
    const unsigned attr = ppu->oam[2 * s + 1];
    *l = (Live){ .x = x, .y = y >= 224 ? y - 256 : y, .size = w,
                 .flip = (uint8_t)(attr >> 14 & 3), .palette = (uint8_t)(attr >> 9 & 7) };
    if (w != h || w > kMaxSize || l->y >= 224 || l->y + l->size <= 0) continue;
    l->hash = SnesSpriteArtHash(ppu->vram, attr & 0x100 ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu),
                                attr & 0xff, (unsigned)w);
    if (!l->hash) continue;
    l->shown = 1;
    art->count_shown++;
    const unsigned place = Place(l->x, l->y);
    l->next = art->place[place];
    art->place[place] = (int16_t)s;
  }
  for (int s = 0; s < kSlots; s++) {
    const Live *l = &art->live[s];
    if (!l->shown || art->shown[s]) continue;
    uint32_t lo = 0, hi = art->piece_count;
    while (lo < hi) {
      const uint32_t mid = (lo + hi) / 2;
      if (art->index[mid].hash < l->hash) lo = mid + 1; else hi = mid;
    }
    const Drawing *best = NULL;
    unsigned best_there = 0, best_turn = 0;
    int best_x = 0, best_y = 0, best_far = 0;
    for (; lo < art->piece_count && art->index[lo].hash == l->hash; lo++) {
      const Drawing *d = &art->drawings[art->index[lo].drawing];
      const Piece *q = &art->pieces[d->first + art->index[lo].piece];
      if (q->size != l->size) continue;
      const unsigned turn = q->flip ^ l->flip;
      const int x = l->x - PieceX(d, q, turn), y = l->y - PieceY(d, q, turn);
      const unsigned there = Fits(art, d, x, y, turn);
      if (!there || there < best_there) continue;
      const int far = Distance(art, ppu, d, x, y, turn);
      if (there == best_there && best && far >= best_far) continue;
      best = d; best_there = there; best_turn = turn; best_x = x; best_y = y; best_far = far;
    }
    if (best) Dress(art, ppu, best, best_x, best_y, best_turn);
  }
}

void SnesSpriteArtBind(SnesSpriteArt *art, Ppu *ppu) {
  ppu->objectArt = art ? art->shown : NULL;
  ppu->objectArtFrame = art ? Frame : NULL;
  ppu->objectArtContext = art;
  ppu->tileArt = NULL;
  ppu->tileArtBelow = NULL;
  ppu->textArt = NULL;
}
