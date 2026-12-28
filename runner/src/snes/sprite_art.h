/* Replacement art for sprites, from a file the player adds.
 *
 * The file holds whole drawings: the pieces a title puts one together from
 * (place, size, flips, a hash of the piece's tiles) and, for every dot, how
 * far the art's colour is from the dot's own. Once a frame the sprites in OAM
 * are matched against the drawings; a drawing counts only when all of its
 * pieces that should be on screen are there. Its difference is then added to
 * the colour the guest shows at that moment, scaled by how strong the guest's
 * palette is against the one the art was made with, so fades and flashes
 * carry over. Reads guest state, never writes it.
 *
 * Little endian:
 *   "SNESOBA1", u32 palettes, u32 drawings
 *   palettes: u16 colour[8][16], BGR555
 *   drawings: u32 palette, u16 w, h, pieces, kind (0, or 1: an 8x8 one that is
 *             a Mode 1 background tile too; 2: such a tile only, in these
 *             very colours or fading from them, whose change may go below black)
 *             pieces: s16 x, y; u8 size, slot, flip (1 x, 2 y), 0; u64 hash
 *             u16 change[h][w]: three signed 5-bit steps, red lowest;
 *             0x8000 where the art has a dot
 *   then, if there is art for the text layer (Mode 1's third):
 *   "SNESTXT1", u16 colour[8][4], u32 rules[4]
 *   rules: u64 key, u16 change, in four lists: by a dot and the 12 around it,
 *          the 8, the 4, and by the dot alone; each in order of key. A key
 *          takes the dots' colour numbers (0 to 31; 0 where the layer is
 *          clear) in the order of kAround: key = key * 0x100000001b3 ^ number
 *   and, in a pack, its menu (docs/SPRITE_ART.md)
 */
#ifndef SNES_SPRITE_ART_H
#define SNES_SPRITE_ART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Ppu;
typedef struct SnesSpriteArt SnesSpriteArt;

/* NULL when the file is missing or not a sound one. */
SnesSpriteArt *SnesSpriteArtLoad(const char *path);
SnesSpriteArt *SnesSpriteArtParse(const void *data, size_t size);
void SnesSpriteArtDestroy(SnesSpriteArt *art);
unsigned SnesSpriteArtDrawings(const SnesSpriteArt *art);

/* How much of the change shows: 0 to 100, which it starts with. */
void SnesSpriteArtSetStrength(SnesSpriteArt *art, int percent);

/* Draw `ppu`'s sprites with the art; NULL: as they are. The art must outlive
 * its use. */
void SnesSpriteArtBind(SnesSpriteArt *art, struct Ppu *ppu);

/* What the last frame matched: sprites that show a dot, and those with art. */
void SnesSpriteArtCounts(const SnesSpriteArt *art, unsigned *shown, unsigned *with_art);

uint64_t SnesSpriteArtHash(const uint16_t *vram, unsigned page, unsigned tile, unsigned size);

#endif
