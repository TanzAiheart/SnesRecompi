/* Replacement art for sprites (sprite_art.h): matching, flips, fades and stacking. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes/sprite_art.h"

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

static uint8_t file[8192];
static size_t size;
static void Put(uint64_t v, int n) { for (; n--; v >>= 8) file[size++] = (uint8_t)v; }

static Ppu *ppu;
static uint32_t picture[2][256 * 240];

static void Sprite(int slot, int x, int y, unsigned tile, unsigned attr) {
  ppu->oam[slot * 2] = (uint16_t)((x & 255) | y << 8);
  ppu->oam[slot * 2 + 1] = (uint16_t)(tile | attr);
}
static void Draw(int into) {
  PpuBeginDrawing(ppu, (uint8_t *)picture[into], 256 * 4, kPpuRenderFlags_NewRenderer);
  for (int y = 0; y <= 224; y++) ppu_runLine(ppu, y);
}
static uint32_t At(int into, int x, int y) { return picture[into][y * 256 + x] & 0xffffff; }
static int Red(uint32_t c) { return (int)(c >> 16) >> 3; }

int main(void) {
  static Ppu machine;
  ppu = &machine;
  ppu_reset(ppu);
  ppu->inidisp = 15; ppu->bgmode = 1; ppu->screenEnabled[0] = 16;
  for (int i = 0; i < 128; i++) ppu->oam[i * 2] = 0xf000;
  /* Tile 1: colour 1 on the left half, 2 on the right. Tile 2: all colour 3. */
  for (int y = 0; y < 8; y++) { ppu->vram[16 + y] = 0x0ff0; ppu->vram[32 + y] = 0xffff; }
  static const uint16_t colors[4] = { 0, 10, 20, 16 };
  memcpy(&ppu->cgram[128 + 16], colors, sizeof colors);

  /* One drawing: the two tiles side by side. Red +4 on the left half of tile 1,
   * -4 on its right half, +2 on tile 2, and no art on tile 2's top row. */
  const uint64_t one = SnesSpriteArtHash(ppu->vram, 0, 1, 8), two = SnesSpriteArtHash(ppu->vram, 0, 2, 8);
  assert(one && two && one != two && !SnesSpriteArtHash(ppu->vram, 0, 5, 8));
  memcpy(file, "SNESOBA1", 8); size = 8;
  Put(1, 4); Put(1, 4);
  for (int i = 0; i < 128; i++) Put(i < 4 ? colors[i] : 0, 2);
  Put(0, 4); Put(16, 2); Put(8, 2); Put(2, 2); Put(0, 2);
  Put(0, 2); Put(0, 2); Put(8, 1); Put(0, 1); Put(0, 1); Put(0, 1); Put(one, 8);
  Put(8, 2); Put(0, 2); Put(8, 1); Put(0, 1); Put(0, 1); Put(0, 1); Put(two, 8);
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 16; x++) Put(x < 4 ? 0x8004 : x < 8 ? 0x801c : y ? 0x8002 : 0, 2);

  for (size_t cut = 0; cut < size; cut++) assert(!SnesSpriteArtParse(file, cut));
  SnesSpriteArt *art = SnesSpriteArtParse(file, size);
  assert(art && SnesSpriteArtDrawings(art) == 1);
  SnesSpriteArtDestroy(art);
  const size_t bare = size;     /* the same with a pack's menu behind it */
  Put(0x0a78, 2); memcpy(file + size, "M7X1", 4); size += 4; Put(2, 4); Put(0, 4);
  art = SnesSpriteArtParse(file, size);
  assert(art && !SnesSpriteArtParse(file, bare + 1));

  const unsigned attr = 1 << 9 | 0x3000;
  Sprite(3, 40, 50, 1, attr); Sprite(4, 48, 50, 2, attr);
  Sprite(7, 40, 50, 1, attr);   /* the same piece again, under it */
  Sprite(10, 100, 80, 2, attr); /* tile 2 without its neighbour: not the drawing */
  /* The drawing mirrored: tile 2 comes first. */
  Sprite(12, 160, 90, 2, attr | 0x4000); Sprite(13, 168, 90, 1, attr | 0x4000);
  Draw(0);
  uint16_t vram[32768], cgram[256], oam[256];
  memcpy(vram, ppu->vram, sizeof vram); memcpy(cgram, ppu->cgram, sizeof cgram); memcpy(oam, ppu->oam, sizeof oam);
  SnesSpriteArtBind(art, ppu);
  Draw(1);
  assert(!memcmp(vram, ppu->vram, sizeof vram) && !memcmp(cgram, ppu->cgram, sizeof cgram) && !memcmp(oam, ppu->oam, sizeof oam));
  int top = 0;
  while (top < 239 && !At(0, 40, top)) top++;
  assert(top < 60);
  const int m = top + 40;       /* the mirrored one's first line */
  assert(Red(At(0, 40, top)) == 10 && Red(At(1, 40, top + 1)) == 14 && Red(At(1, 47, top + 1)) == 16);
  assert(Red(At(1, 48, top + 1)) == 18 && Red(At(1, 48, top)) == 16);
  assert(At(1, 100, top + 30) == At(0, 100, top + 30));
  assert(Red(At(1, 160, m + 1)) == 18 && Red(At(1, 168, m + 1)) == 16 && Red(At(1, 175, m + 1)) == 14);
  unsigned shown, with;
  SnesSpriteArtCounts(art, &shown, &with);
  assert(shown == 6 && with == 5);
  for (int i = 0; i < 256 * 224; i++) assert(!picture[0][i] == !picture[1][i] || (picture[0][i] & 0xffffff));

  SnesSpriteArtSetStrength(art, 50);
  Draw(1);
  assert(Red(At(1, 40, top + 1)) == 12);
  SnesSpriteArtSetStrength(art, 100);
  /* A fade in CGRAM takes the change with it, and a one-colour flash all of it. */
  static const uint16_t half[4] = { 0, 5, 10, 8 };
  memcpy(&ppu->cgram[128 + 16], half, sizeof half);
  Draw(1);
  assert(Red(At(1, 40, top + 1)) == 7 && Red(At(1, 47, top + 1)) == 8);
  for (int c = 1; c < 16; c++) ppu->cgram[128 + 16 + c] = 0x7fff;
  Draw(1);
  assert(At(1, 40, top + 1) == 0xffffff && At(1, 47, top + 1) == 0xffffff);
  /* Unbound: as before. */
  memcpy(ppu->cgram, cgram, sizeof cgram);
  SnesSpriteArtBind(NULL, ppu);
  Draw(1);
  assert(!memcmp(picture[0], picture[1], sizeof picture[0]));
  SnesSpriteArtDestroy(art);

  /* A drawing that is a background tile too: tile 1, +4 everywhere. Tile 2 has none. */
  memcpy(file, "SNESOBA1", 8); size = 8;
  Put(1, 4); Put(1, 4);
  for (int i = 0; i < 128; i++) Put(i < 4 ? colors[i] : 0, 2);
  Put(0, 4); Put(8, 2); Put(8, 2); Put(1, 2); Put(1, 2);
  Put(0, 2); Put(0, 2); Put(8, 1); Put(0, 1); Put(0, 1); Put(0, 1); Put(one, 8);
  for (int i = 0; i < 64; i++) Put((i & 7) == 7 ? 0 : i >= 56 ? 0x8008 : 0x8004, 2);
  for (size_t cut = 0; cut < size; cut++) assert(!SnesSpriteArtParse(file, cut));
  art = SnesSpriteArtParse(file, size);
  assert(art);
  ppu->screenEnabled[0] = 1; ppu->bgXsc[0] = 0x40; ppu->bgTileAdr = 0; /* the map at 0x4000 */
  memcpy(&ppu->cgram[3 * 16], colors, sizeof colors);
  ppu->vram[0x4000 + 5 * 32 + 6] = 1 | 3 << 10;          /* at 48,40 */
  ppu->vram[0x4000 + 5 * 32 + 7] = 2 | 3 << 10;
  ppu->vram[0x4000 + 5 * 32 + 8] = 1 | 3 << 10 | 0xc000; /* turned both ways */
  ppu->hScroll[0] = 3; ppu->vScroll[0] = 2;
  Draw(0);
  memcpy(vram, ppu->vram, sizeof vram); memcpy(cgram, ppu->cgram, sizeof cgram);
  SnesSpriteArtBind(art, ppu);
  Draw(1);
  assert(!memcmp(vram, ppu->vram, sizeof vram) && !memcmp(cgram, ppu->cgram, sizeof cgram));
  int row = 0;
  while (row < 200 && !At(0, 45, row)) row++;
  assert(row > 30 && row < 45);
  assert(Red(At(0, 45, row)) == 10 && Red(At(1, 45, row)) == 14 && Red(At(1, 45, row + 7)) == 18);
  assert(Red(At(1, 51, row)) == 24 && Red(At(1, 52, row)) == 20);      /* its last column has no art */
  assert(At(1, 53, row) == At(0, 53, row) && Red(At(0, 53, row)) == 16);
  assert(Red(At(1, 61, row + 1)) == 20 && Red(At(1, 62, row)) == 28 && Red(At(1, 68, row)) == 18 && Red(At(1, 68, row + 1)) == 14);
  int moved = 0;
  for (int i = 0; i < 256 * 224; i++) moved += picture[0][i] != picture[1][i];
  assert(moved == 2 * 56);
  ppu->bgmode = 3;                                       /* only Mode 1 */
  Draw(1);
  assert(!ppu->tileArt);
  ppu->bgmode = 1;
  SnesSpriteArtBind(NULL, ppu);
  Draw(1);
  assert(!ppu->tileArt && !memcmp(picture[0], picture[1], sizeof picture[0]));
  SnesSpriteArtDestroy(art);

  /* Kind 2: a tile only, in its own colours only, and below black it takes from
   * the layer it is added to. Tile 1, 16 less, over tile 2 on the other screen. */
  file[8 + 8 + 256 + 10] = 2;
  for (int i = 0; i < 64; i++) file[size - 128 + (size_t)i * 2] = 0x10, file[size - 127 + (size_t)i * 2] = 0x80;
  art = SnesSpriteArtParse(file, size);
  assert(art);
  ppu->hScroll[0] = ppu->hScroll[1] = 0; ppu->vScroll[0] = ppu->vScroll[1] = 0;
  ppu->screenEnabled[0] = 0x11; ppu->screenEnabled[1] = 2; ppu->bgXsc[1] = 0x48;
  ppu->vram[0x4800 + 5 * 32 + 6] = 2 | 3 << 10;
  ppu->cgwsel = 2; ppu->cgadsub = 1;
  Draw(0);
  SnesSpriteArtBind(art, ppu);
  Draw(1);
  row = 41;
  assert(Red(At(0, 48, row)) == 26 && Red(At(1, 48, row)) == 10);
  assert(Red(At(0, 55, row)) == 31 && Red(At(1, 55, row)) == 20);
  assert(Red(At(1, 64, row)) == 4 && !At(1, 71, row));   /* over nothing: black, no less */
  assert(At(0, 40, top + 1) == At(1, 40, top + 1));      /* tile 1 as a sprite */
  ppu->screenEnabled[0] = 2; ppu->screenEnabled[1] = 1; ppu->cgadsub = 2;
  Draw(1);
  assert(Red(At(1, 48, row)) == 10 && Red(At(1, 55, row)) == 20); /* the other way round */
  ppu->screenEnabled[0] = 1; ppu->screenEnabled[1] = 0; ppu->cgadsub = 0;
  ppu->cgram[3 * 16 + 2]++;                              /* not its colours */
  Draw(1);
  assert(!ppu->tileArt && Red(At(1, 48, row)) == 10);
  static const uint16_t dim[4] = { 0, 5, 10, 8 };
  memcpy(&ppu->cgram[3 * 16], dim, sizeof dim);          /* dimmer, but not on screen before */
  Draw(1);
  assert(!ppu->tileArt && Red(At(1, 48, row)) == 5);
  memcpy(&ppu->cgram[3 * 16], colors, sizeof colors);
  Draw(1);
  memcpy(&ppu->cgram[3 * 16], dim, sizeof dim);          /* a fade takes it along */
  Draw(1);
  assert(ppu->tileArt && !Red(At(1, 48, row)) && Red(At(1, 55, row)) == 2);
  memcpy(&ppu->cgram[3 * 16], colors, sizeof colors);
  SnesSpriteArtSetStrength(art, 50);
  Draw(1);
  assert(Red(At(1, 48, row)) == 2);
  ppu->cgwsel = 0;
  SnesSpriteArtBind(NULL, ppu);
  SnesSpriteArtDestroy(art);
  /* The text layer: a rule by a dot's surroundings wins over the one by the dot
   * alone, on the main and the sub screen, and a row of the layer may be typed anew. */
  ppu_reset(ppu);
  ppu->inidisp = 15; ppu->bgmode = 9; ppu->screenEnabled[0] = 4;
  for (int i = 0; i < 128; i++) ppu->oam[i * 2] = 0xf000;
  static const uint16_t text[4] = { 0, 20, 10, 5 };
  memcpy(&ppu->cgram[4 * 4], text, sizeof text);
  ppu->bgXsc[2] = 0x41; ppu->bgTileAdr = 0;              /* two screens wide, at 0x4000 */
  ppu->vram[1 * 8 + 3] = 0x0018;                         /* two dots of colour 1 in row 3 */
  ppu->vram[0x4000 + 5 * 32 + 6] = 1 | 4 << 10;
  ppu->vram[0x4400 + 5 * 32 + 1] = 1 | 4 << 10;          /* on the second screen */
  ppu->hScroll[2] = 40; ppu->vScroll[2] = 3;
  uint64_t alone = 17, around = 0;                       /* the left dot: only a right neighbour */
  static const uint8_t left[13] = { 17, 0, 0, 0, 17 };
  for (int i = 0; i < 13; i++) around = around * 0x100000001b3u ^ left[i];
  memcpy(file, "SNESOBA1", 8); size = 8;
  Put(1, 4); Put(1, 4);
  for (int i = 0; i < 128; i++) Put(i < 4 ? colors[i] : 0, 2);
  Put(0, 4); Put(8, 2); Put(8, 2); Put(1, 2); Put(0, 2);
  Put(0, 2); Put(0, 2); Put(8, 1); Put(0, 1); Put(0, 1); Put(0, 1); Put(one, 8);
  for (int i = 0; i < 64; i++) Put(0x8004, 2);
  const size_t plain = size;                             /* whole without a text part */
  memcpy(file + size, "SNESTXT1", 8); size += 8;
  for (int i = 0; i < 32; i++) Put(i >> 2 == 4 ? text[i & 3] : 0, 2);
  Put(1, 4); Put(0, 4); Put(0, 4); Put(1, 4);
  Put(around, 8); Put(0x8006, 2); Put(alone, 8); Put(0x801e, 2);
  for (size_t cut = 0; cut < size; cut++) {
    art = SnesSpriteArtParse(file, cut);
    assert(!art == (cut != plain));
    SnesSpriteArtDestroy(art);
  }
  art = SnesSpriteArtParse(file, size);
  assert(art);
  Draw(0);
  memcpy(vram, ppu->vram, sizeof vram); memcpy(cgram, ppu->cgram, sizeof cgram);
  SnesSpriteArtBind(art, ppu);
  Draw(1);
  assert(!memcmp(vram, ppu->vram, sizeof vram) && !memcmp(cgram, ppu->cgram, sizeof cgram));
  int line = 0;
  while (line < 200 && !At(0, 48 + 3 - 40, line)) line++;
  assert(line > 30 && line < 45);
  assert(Red(At(0, 11, line)) == 20 && Red(At(1, 11, line)) == 26 && Red(At(1, 12, line)) == 18);
  assert(Red(At(1, 256 + 8 + 3 - 40, line)) == 26 && Red(At(1, 256 + 8 + 4 - 40, line)) == 18);
  moved = 0;
  for (int i = 0; i < 256 * 224; i++) moved += picture[0][i] != picture[1][i];
  assert(moved == 4);
  ppu->vram[1 * 8 + 3] = 0x0008;                         /* the left dot goes */
  Draw(1);
  assert(!At(1, 11, line) && Red(At(1, 12, line)) == 18);
  ppu->vram[1 * 8 + 3] = 0x0018;
  static const uint16_t faded[4] = { 0, 10, 5, 2 };      /* half as bright: half the change */
  memcpy(&ppu->cgram[4 * 4], faded, sizeof faded);
  Draw(1);
  assert(Red(At(1, 11, line)) == 13 && Red(At(1, 12, line)) == 9);
  memcpy(&ppu->cgram[4 * 4], text, sizeof text);
  ppu->bgmode = 0;                                       /* only Mode 1 */
  memcpy(&ppu->cgram[64 + 4 * 4], text, sizeof text);
  Draw(1);
  assert(Red(At(1, 11, line)) == 20);
  ppu->bgmode = 9;
  SnesSpriteArtBind(NULL, ppu);
  Draw(1);
  assert(!ppu->textArt && !memcmp(picture[0], picture[1], sizeof picture[0]));
  SnesSpriteArtDestroy(art);
  puts("sprite art: ok");
  return 0;
}
