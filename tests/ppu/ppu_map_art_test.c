/* Whole-map art (map_art.h): places, changed tiles, far cameras, fades, the file. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "snes/map_art.h"
#include "snes/ppu.h"
#include "snes/snes.h"

Snes *g_snes;
int snes_frame_counter;
unsigned char g_snesrecomp_last_hdmaen;
uint16_t WsShadowTile(int layer,int x,uint32_t y,uint16_t scroll,
                     uint16_t address,uint16_t tile) {
  (void)layer;(void)x;(void)y;(void)scroll;(void)address;return tile;
}
bool WsShadowLayerActive(int layer) {(void)layer;return false;}
uint32_t WsShadowWorldX(int layer) {(void)layer;return 0;}
uint32_t WsShadowWorldY(int layer) {(void)layer;return 0;}
uint32_t WsShadowScrollX(int layer) {(void)layer;return 0;}
uint32_t WsShadowScrollY(int layer) {(void)layer;return 0;}
uint32_t WsShadowPresentWorldY(int layer,int x) {(void)layer;(void)x;return 0;}
void WsShadowOnVramWrite(uint16_t address,uint16_t value) {(void)address;(void)value;}

enum { kColumns = 100, kRows = 60 };
static uint8_t file[65536];
static size_t size;
static void Put(uint64_t v, int n) { for (; n--; v >>= 8) file[size++] = (uint8_t)v; }
static Ppu machine, *ppu = &machine;
static uint32_t picture[256 * 240];
static uint16_t map[kRows][kColumns];
static const char *path;

static uint16_t TileAt(void *context, int layer, int column, int row) {
  (void)context; assert(layer == 0);
  return map[row][column];
}
static void Save(size_t n) { FILE *f = fopen(path, "wb"); assert(f && fwrite(file, 1, n, f) == n); fclose(f); }
static void Scroll(int x, int y) {
  ppu->hScroll[0] = (uint16_t)(x & 0x3ff); ppu->vScroll[0] = (uint16_t)(y & 0x3ff);
  for (int r = 0; r < 32; r++) for (int c = 0; c < 32; c++) {
    const int col = (x >> 3) + ((c - (x >> 3)) & 31), row = (y >> 3) + ((r - (y >> 3)) & 31);
    ppu->vram[0x6000 + r * 32 + c] = col < kColumns && row < kRows ? map[row][col] : 0;
  }
}
static void Draw(void) {
  PpuBeginDrawing(ppu, (uint8_t *)picture, 256 * 4, kPpuRenderFlags_NewRenderer);
  for (int y = 0; y <= 224; y++) ppu_runLine(ppu, y);
}
/* The red of a place of the map, seen from the camera; the first line isn't shown. */
static int Red(int cx, int cy, int x, int y) { return (int)(picture[(y - cy - 1) * 256 + x - cx] >> 19 & 31); }

int main(int argc, char **argv) {
  assert(argc == 2);
  path = argv[1];
  ppu_reset(ppu);
  ppu->inidisp = 15; ppu->bgmode = 1; ppu->screenEnabled[0] = 1;
  ppu->bgXsc[0] = 0x60; ppu->bgTileAdr = 0;
  /* Tile 1: number 1 on the left, 2 on the right. Tile 2: all 3. */
  for (int y = 0; y < 8; y++) { ppu->vram[16 + y] = 0x0ff0; ppu->vram[32 + y] = 0xffff; }
  static const uint16_t colors[4] = { 0, 10, 20, 16 };
  memcpy(&ppu->cgram[2 * 16], colors, sizeof colors);
  for (int r = 0; r < kRows; r++) for (int c = 0; c < kColumns; c++) map[r][c] = (uint16_t)(1 | 2 << 10);
  map[40][90] = 1 | 2 << 10 | 0x4000;
  map[41][90] = 2 | 2 << 10;

  /* Pictures: +4 red (tile 1), +6 on the turned tile's left half only, -5 (tile 1
   * at one place), +1 for tile 2 made for another place. */
  memcpy(file, "SNESMAP1", 8); size = 8;
  Put(2, 4); Put(7, 4); Put(36, 4); Put(0, 4); Put(9, 4); Put(0, 4); Put(0, 4);
  const size_t block = size;
  for (int i = 0; i < 128; i++) Put(i >= 32 && i < 36 ? colors[i - 32] : 0, 2);
  for (int i = 0; i < 8; i++) Put(0xfffe, 2);
  Put(kColumns, 2); Put(kRows, 2); Put(0, 2); Put(0, 2); Put(4, 4);
  for (int r = 0; r < kRows; r++) for (int c = 0; c < kColumns; c++)
    Put(r == 40 && c == 90 ? 2 : r == 42 && c == 90 ? 3 : r == 41 && c == 90 ? 1 : 1, 2);
  const uint32_t plain = SnesMapArtKey(&ppu->vram[16], map[0][0]);
  assert(plain == SnesMapArtKey(&ppu->vram[16], map[0][0] | 0x2000) && plain != SnesMapArtKey(&ppu->vram[16], map[40][90]));
  Put(plain, 4); Put(SnesMapArtKey(&ppu->vram[16], map[40][90]), 4); Put(plain, 4); Put(SnesMapArtKey(&ppu->vram[32], map[41][90]), 4);
  for (int i = 0; i < 64; i++) Put(0x8004, 2);
  for (int i = 0; i < 64; i++) Put((i & 7) < 4 ? 0x8006 : 0, 2);
  for (int i = 0; i < 64; i++) Put(0x801b, 2);
  for (int i = 0; i < 64; i++) Put(0x8001, 2);
  for (int i = 0; i < 4; i++) { file[24 + i - 4] = (uint8_t)((size - block) >> (8 * i)); file[28 + i] = (uint8_t)(size >> (8 * i)); }
  Save(size);

  SnesMapArt *art = SnesMapArtLoad(path);
  assert(art && SnesMapArtMaps(art) == 2);
  const int cx = 517, cy = 215;
  SnesMapArtView view = { .map = 7, .layers = { { 0, cx, cy }, { -1, 0, 0 } }, .tile = TileAt };
  Scroll(cx, cy);
  static uint32_t bare[256 * 240];
  Draw(); memcpy(bare, picture, sizeof bare);
  assert(Red(cx, cy, 700, 300) == 20 && Red(cx, cy, 696, 300) == 10);

  SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 700, 300) == 24 && Red(cx, cy, 696, 300) == 14);
  /* The turned tile shows number 2 first; its right half has no art. */
  assert(Red(cx, cy, 720, 322) == 26 && Red(cx, cy, 725, 322) == 10);
  /* Its own place on the map, and a tile that takes the art made for it elsewhere. */
  assert(Red(cx, cy, 720, 340) == 5 && Red(cx, cy, 725, 340) == 15 && Red(cx, cy, 722, 330) == 17);
  unsigned shown, with; SnesMapArtCounts(art, &shown, &with);
  assert(shown == with && shown >= 33 * 28);

  /* The camera is a few dots ahead of the scroll, or behind it. */
  view.layers[0].camera_x += 5; view.layers[0].camera_y -= 7;
  SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 720, 340) == 5);
  view.layers[0].camera_x -= 5; view.layers[0].camera_y += 7;

  /* The guest changes a tile's dots: none of its art. */
  ppu->vram[16 + 3] ^= 0x0100;
  SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 700, 300) == 20);
  ppu->vram[16 + 3] ^= 0x0100;

  /* A fade halves the change, half strength too; one colour alone shows none. */
  for (int i = 1; i < 4; i++) ppu->cgram[32 + i] = colors[i] / 2;
  SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 700, 300) == 12);
  memcpy(&ppu->cgram[32], colors, sizeof colors);
  SnesMapArtSetStrength(art, 50); SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 700, 300) == 22);
  SnesMapArtSetStrength(art, 100);
  for (int i = 1; i < 4; i++) ppu->cgram[32 + i] = 31;
  SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 700, 300) == 31);
  memcpy(&ppu->cgram[32], colors, sizeof colors);

  /* Another map, one with a bad block, no view: all as it is. */
  for (int t = 0; t < 3; t++) {
    view.map = t == 0 ? 8 : 9;
    SnesMapArtBind(art, t == 2 ? NULL : &view, ppu); Draw();
    assert(!memcmp(bare, picture, sizeof bare));
  }
  view.map = 7;
  SnesMapArtBind(art, &view, ppu); Draw();
  assert(Red(cx, cy, 720, 340) == 5);
  SnesMapArtBind(NULL, NULL, ppu);
  SnesMapArtDestroy(art);

  /* Cut short anywhere, it is not taken. */
  const size_t whole = size;
  for (size_t cut = 0; cut < whole; cut += cut < 400 ? 1 : 997) { Save(cut); assert(!SnesMapArtLoad(path)); }
  puts("map art ok");
  return 0;
}
