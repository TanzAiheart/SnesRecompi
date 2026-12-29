#include "map_art.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art_color.h"
#include "ppu.h"

enum { kTiles = 2048, kSide = 64, kMaxCells = 1 << 20, kMaxBlock = 64 << 20 };

typedef struct Listed { uint32_t id, offset, size; } Listed;
typedef struct Known { uint32_t key, picture; } Known;

/* A place of the map with its art in the live colours. */
typedef struct Cell {
  uint32_t frame; /* checked for this picture */
  uint32_t loaded, stamp, key;
  int column, row;
  uint32_t picture; /* + 1; 0: as it is */
  uint8_t dot[64];
  uint16_t color[64];
} Cell;

struct SnesMapArt {
  FILE *file;
  uint32_t count;
  Listed *maps;
  /* The map read last. */
  uint8_t *block;
  uint32_t id, loaded, pictures;
  uint16_t palette[8][16], steady[8];
  int columns[2], rows[2];
  const uint8_t *place[2], *keys, *changes;
  Known *known; /* in order of key */
  int strength; /* / 256 */
  SnesMapArtView view;
  int slot[2]; /* the view's layer that a PPU layer shows, or -1 */
  uint32_t frame;
  uint16_t live[128];
  int gain[8][3];
  uint32_t stamp[8];
  uint32_t hash_frame[kTiles], hash[kTiles];
  unsigned count_shown, count_art;
  Cell cells[2][kSide * kSide];
};

static unsigned U16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t U32(const uint8_t *p) { return U16(p) | (uint32_t)U16(p + 2) << 16; }

static uint32_t TileHash(const uint16_t *words) {
  uint64_t h = 0xcbf29ce484222325u;
  for (int i = 0; i < 16; i++) h = (h ^ words[i]) * 0x100000001b3u;
  return (uint32_t)(h ^ h >> 32);
}
static uint32_t WithEntry(uint32_t hash, unsigned entry) {
  return (hash ^ (entry & 0xdc00u) << 8 ^ (entry & 0xdc00u) >> 10) * 0x9e3779b1u;
}
uint32_t SnesMapArtKey(const uint16_t *words, unsigned entry) { return WithEntry(TileHash(words), entry); }

static int CompareKnown(const void *a, const void *b) {
  const Known *x = a, *y = b;
  if (x->key != y->key) return x->key < y->key ? -1 : 1;
  return x->picture < y->picture ? -1 : x->picture > y->picture;
}

static bool ReadAt(FILE *f, uint32_t at, void *to, size_t size) {
  return !fseek(f, (long)at, SEEK_SET) && fread(to, 1, size, f) == size;
}

SnesMapArt *SnesMapArtLoad(const char *path) {
  FILE *f = path && *path ? fopen(path, "rb") : NULL;
  if (!f) return NULL;
  SnesMapArt *art = calloc(1, sizeof(*art));
  if (!art) { fclose(f); return NULL; }
  art->file = f;
  art->strength = 256;
  uint8_t head[12], *list = NULL;
  long size = -1;
  bool ok = !fseek(f, 0, SEEK_END) && (size = ftell(f)) > 12 && ReadAt(f, 0, head, 12) &&
            !memcmp(head, "SNESMAP1", 8) && (art->count = U32(head + 8)) && art->count <= 65536 &&
            (art->maps = malloc(art->count * sizeof(*art->maps))) && (list = malloc(art->count * 12u)) &&
            ReadAt(f, 12, list, art->count * 12u);
  for (uint32_t i = 0; ok && i < art->count; i++) {
    const uint8_t *p = list + i * 12;
    Listed *m = &art->maps[i];
    *m = (Listed){ U32(p), U32(p + 4), U32(p + 8) };
    ok = m->size <= kMaxBlock && (uint64_t)m->offset + m->size <= (uint64_t)size && (!i || m[-1].id < m->id);
  }
  free(list);
  if (!ok) { SnesMapArtDestroy(art); return NULL; }
  return art;
}

static void Forget(SnesMapArt *art) {
  free(art->block); free(art->known);
  art->block = NULL; art->known = NULL;
  art->pictures = 0;
}

void SnesMapArtDestroy(SnesMapArt *art) {
  if (!art) return;
  Forget(art);
  if (art->file) fclose(art->file);
  free(art->maps); free(art);
}

unsigned SnesMapArtMaps(const SnesMapArt *art) { return art ? art->count : 0; }

void SnesMapArtSetStrength(SnesMapArt *art, int percent) {
  const int strength = (percent < 0 ? 0 : percent > 100 ? 100 : percent) * 256 / 100;
  if (strength == art->strength) return;
  art->strength = strength;
  memset(art->stamp, 0, sizeof(art->stamp)); /* every colour again */
}

void SnesMapArtCounts(const SnesMapArt *art, unsigned *shown, unsigned *with_art) {
  *shown = art->count_shown;
  *with_art = art->count_art;
}

static bool Unpack(SnesMapArt *art, uint32_t size) {
  const uint8_t *p = art->block, *end = p + size;
  if (size < 284) return false;
  for (int i = 0; i < 128; i++, p += 2) art->palette[i >> 4][i & 15] = (uint16_t)U16(p);
  for (int i = 0; i < 8; i++, p += 2) art->steady[i] = (uint16_t)U16(p);
  uint32_t cells = 0;
  for (int l = 0; l < 2; l++, p += 4) {
    art->columns[l] = (int)U16(p);
    art->rows[l] = (int)U16(p + 2);
    const uint64_t n = (uint64_t)art->columns[l] * (uint64_t)art->rows[l];
    if (n > kMaxCells) return false;
    cells += (uint32_t)n;
  }
  art->pictures = U32(p);
  p += 4;
  if (!art->pictures || art->pictures > 65535 ||
      (uint64_t)(end - p) != (((uint64_t)cells * 2 + 3) & ~3ull) + (uint64_t)art->pictures * 132) return false;
  art->place[0] = p;
  art->place[1] = p + 2 * (size_t)(art->columns[0] * art->rows[0]);
  for (uint32_t i = 0; i < cells; i++) if (U16(p + 2 * i) > art->pictures) return false;
  p += ((size_t)cells * 2 + 3) & ~(size_t)3;
  art->keys = p;
  art->changes = p + 4 * (size_t)art->pictures;
  if (!(art->known = malloc(art->pictures * sizeof(*art->known)))) return false;
  for (uint32_t i = 0; i < art->pictures; i++) art->known[i] = (Known){ U32(art->keys + 4 * i), i };
  qsort(art->known, art->pictures, sizeof(*art->known), CompareKnown);
  return true;
}

/* A map without art, or a bad one, is remembered as such: no second try. */
static bool Show(SnesMapArt *art, uint32_t id) {
  if (art->loaded && art->id == id) return art->pictures != 0;
  Forget(art);
  art->id = id;
  art->loaded++;
  memset(art->stamp, 0, sizeof(art->stamp));
  uint32_t lo = 0, hi = art->count;
  while (lo < hi) {
    const uint32_t mid = (lo + hi) / 2;
    if (art->maps[mid].id < id) lo = mid + 1; else hi = mid;
  }
  if (lo == art->count || art->maps[lo].id != id) return false;
  const Listed *m = &art->maps[lo];
  if (!(art->block = malloc(m->size ? m->size : 1)) || !ReadAt(art->file, m->offset, art->block, m->size) ||
      !Unpack(art, m->size)) {
    Forget(art);
    return false;
  }
  return true;
}

static void Frame(void *context, const Ppu *ppu) {
  SnesMapArt *art = context;
  art->frame++;
  art->count_shown = art->count_art = 0;
  for (int p = 0; p < 8; p++) {
    if (art->stamp[p] && !memcmp(&art->live[p * 16], &ppu->cgram[p * 16], 32)) continue;
    memcpy(&art->live[p * 16], &ppu->cgram[p * 16], 32);
    ArtGain(art->palette[p], &art->live[p * 16], art->steady[p], art->strength, art->gain[p]);
    art->stamp[p] = art->frame;
  }
}

static uint32_t Picture(const SnesMapArt *art, int slot, int column, int row, uint32_t key) {
  const uint32_t at = U16(art->place[slot] + 2 * (size_t)(row * art->columns[slot] + column));
  if (at && U32(art->keys + 4 * (at - 1)) == key) return at;
  uint32_t lo = 0, hi = art->pictures;
  while (lo < hi) {
    const uint32_t mid = (lo + hi) / 2;
    if (art->known[mid].key < key) lo = mid + 1; else hi = mid;
  }
  return lo < art->pictures && art->known[lo].key == key ? art->known[lo].picture + 1 : 0;
}

/* The place as the guest has it in this picture. */
static void Look(SnesMapArt *art, const Ppu *ppu, Cell *c, int layer, int slot, int column, int row) {
  const unsigned entry = art->view.tile(art->view.context, slot, column, row);
  const uint16_t *vram = PpuRenderVram(ppu);
  const unsigned at = (PPU_bgTileAdr(ppu, layer) + (entry & 0x3ff) * 16) & 0x7fff, tile = at >> 4;
  const unsigned palette = entry >> 10 & 7;
  if (art->hash_frame[tile] != art->frame) {
    art->hash_frame[tile] = art->frame;
    art->hash[tile] = TileHash(&vram[tile * 16]);
  }
  const uint32_t key = WithEntry(art->hash[tile], entry);
  const bool same = c->loaded == art->loaded && c->column == column && c->row == row && c->key == key &&
                    c->stamp == art->stamp[palette];
  c->frame = art->frame;
  if (!same) {
    c->loaded = art->loaded; c->column = column; c->row = row; c->key = key;
    c->stamp = art->stamp[palette];
    c->picture = Picture(art, slot, column, row, key);
    if (c->picture) {
      const uint8_t *change = art->changes + 128 * (size_t)(c->picture - 1);
      for (unsigned i = 0; i < 64; i++, change += 2) {
        const unsigned x = entry & 0x4000 ? i & 7 : 7 - (i & 7), y = entry & 0x8000 ? 7 - (i >> 3) : i >> 3;
        const unsigned a = vram[at + y] >> x, b = vram[at + y + 8] >> x;
        const unsigned dot = (a & 1) | (a >> 7 & 2) | (b & 1) << 2 | (b >> 7 & 2) << 2;
        const unsigned by = U16(change);
        c->dot[i] = (uint8_t)(dot ? palette * 16 + dot : 0);
        c->color[i] = dot && (by & 0x8000) ? ArtChanged(art->live[palette * 16 + dot], by, art->gain[palette]) : 0;
      }
    }
  }
  art->count_shown++;
  art->count_art += c->picture != 0;
}

/* A dot whose number doesn't agree with the map's stays as it is: a layer
 * policy, a mosaic or the guest itself put something else there. */
static uint16_t Dot(void *context, const Ppu *ppu, uint16_t pixel, int x) {
  SnesMapArt *art = context;
  const int layer = pixel >> 8 & 15, slot = art->slot[layer];
  if (slot < 0) return 0;
  /* The camera says where on the map; the scroll, which wraps, is near it. */
  const int cx = art->view.layers[slot].camera_x, cy = art->view.layers[slot].camera_y;
  const int mx = cx + (int8_t)(uint8_t)(ppu->hScroll[layer] - cx) + x;
  const int my = cy + (int8_t)(uint8_t)(ppu->vScroll[layer] - cy) + ppu->tileArtLine;
  if (mx < 0 || my < 0) return 0;
  const int column = mx >> 3, row = my >> 3;
  if (column >= art->columns[slot] || row >= art->rows[slot]) return 0;
  Cell *c = &art->cells[slot][(row & (kSide - 1)) * kSide + (column & (kSide - 1))];
  if (c->frame != art->frame || c->column != column || c->row != row) Look(art, ppu, c, layer, slot, column, row);
  const unsigned i = (unsigned)(my & 7) * 8 + (unsigned)(mx & 7), number = pixel & 255;
  if (!c->picture || c->dot[i] != number) return 0;
  /* Colours the guest changes down the screen. */
  if (ppu->cgram[number] != art->live[number] && c->color[i])
    return ArtChanged(ppu->cgram[number], U16(art->changes + 128 * (size_t)(c->picture - 1) + 2 * i),
                      art->gain[number >> 4]);
  return c->color[i];
}

void SnesMapArtBind(SnesMapArt *art, const SnesMapArtView *view, Ppu *ppu) {
  ppu->mapArt = NULL;
  if (!art || !view || PPU_mode(ppu) != 1 || PPU_bigTiles(ppu, 0) || PPU_bigTiles(ppu, 1) || !Show(art, view->map)) return;
  art->view = *view;
  art->slot[0] = art->slot[1] = -1;
  for (int s = 0; s < 2; s++) {
    const int layer = view->layers[s].layer;
    if (layer >= 0 && layer < 2 && art->columns[s] && art->rows[s]) art->slot[layer] = s;
  }
  if (art->slot[0] < 0 && art->slot[1] < 0) return;
  ppu->mapArtContext = art;
  ppu->mapArtFrame = Frame;
  ppu->mapArt = Dot;
}
