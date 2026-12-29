/* Replacement art for whole Mode 1 maps, from a file the player adds.
 *
 * A title keeps a map as squares of small tiles; the file has one picture for
 * the whole of it, cut into the 8x8 places of the map. So the same tile can
 * look different in every place. For each place the file knows what the guest
 * showed there when the art was made. A place that shows something else now (an
 * opened chest, moving water) stays the guest's, or takes the art made for that
 * tile elsewhere on the map. For every dot the file has how far the art's colour
 * is from the dot's own; the change is added to what CGRAM holds, scaled by
 * the live palette's contrast, so fades and flashes carry over. Reads guest
 * state, never writes it. docs/MAP_ART.md.
 *
 * Little endian:
 *   "SNESMAP1", u32 maps
 *   maps:    u32 id, u32 offset from the file's start, u32 size; in order of id
 *   a map:   u16 colour[8][16], BGR555
 *            u16 steady[8]: a bit for each colour that doesn't move by itself
 *            u16 columns, rows of each of two layers, in tiles; 0 for a layer without art
 *            u32 pictures
 *            u16 place[rows][columns] of each layer: a picture's number + 1, or 0
 *            pad to 4 bytes
 *            u32 key[pictures]: SnesMapArtKey of the tile the picture is for
 *            u16 change[pictures][64]: as it is on screen, three signed 5-bit
 *            steps, red lowest; 0x8000 where the art has a dot
 *   and, in a pack, its menu (docs/SPRITE_ART.md)
 */
#ifndef SNES_MAP_ART_H
#define SNES_MAP_ART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Ppu;
typedef struct SnesMapArt SnesMapArt;

/* What the title says of the map on screen, before each picture. */
typedef struct SnesMapArtView {
  uint32_t map;
  struct {
    int layer;         /* the PPU's, 0 or 1; -1: this one takes no art */
    int camera_x, camera_y;
  } layers[2];
  /* The tilemap word at a place of the map, in tiles. */
  uint16_t (*tile)(void *context, int layer, int column, int row);
  void *context;
} SnesMapArtView;

/* NULL when the file is missing or not a sound one. Only the list of maps is
 * kept in memory; a map is read when it is shown first. */
SnesMapArt *SnesMapArtLoad(const char *path);
void SnesMapArtDestroy(SnesMapArt *art);
unsigned SnesMapArtMaps(const SnesMapArt *art);

/* How much of the change shows: 0 to 100, which it starts with. */
void SnesMapArtSetStrength(SnesMapArt *art, int percent);

/* Draw `ppu`'s next picture with the art. `art` or `view` NULL, or a map the
 * file doesn't have: as it is. `art` must outlive its use. */
void SnesMapArtBind(SnesMapArt *art, const SnesMapArtView *view, struct Ppu *ppu);

/* Places asked for in the last picture, and those with art. */
void SnesMapArtCounts(const SnesMapArt *art, unsigned *shown, unsigned *with_art);

/* `words`: a 4bpp tile's sixteen; `entry`: its tilemap word. Its number and
 * its priority don't count. */
uint32_t SnesMapArtKey(const uint16_t *words, unsigned entry);

#endif
