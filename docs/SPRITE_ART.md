# Replacement art for sprites

`runner/src/snes/sprite_art.c` draws a title's sprites with art from a file the
player adds. It works in every background mode but 7, whose maps have their own
(`GPU_HD_MODE7.md`), at any picture width and with every shader.

- **Matching.** The file lists whole drawings by their pieces: place, size, flips and
  a hash of the tiles. Once a picture, the sprites in OAM are matched with them. The
  drawing with the most pieces there wins, then the one whose palette is closest. A
  drawing that misses a few pieces still counts, so nothing changes back for a frame.
- **Colour.** The art is stored as the change to each dot's own colour. It is added
  to what CGRAM holds now, scaled by the live palette's contrast against the art's, so
  fades, tints and flashes carry over. A one-colour flash shows no change at all.
- **Background tiles.** A drawing of kind 1 is one 8x8 piece that the first two layers
  of a Mode 1 picture take too, for what a title draws there (item icons, say). Their
  tilemaps are searched once a picture; only a picture that shows one pays for it. A dot
  whose colour number doesn't agree with the map, because a layer policy moved it, stays
  as it is.
- **The rest stays the guest's.** Palette numbers, priority, windows, colour math and
  brightness are the sprite's own. Guest state is read, never written, and without a
  file the renderer takes its usual path.

```c
SnesSpriteArt *art = SnesSpriteArtLoad(path);
SnesSpriteArtSetStrength(art, 50);  /* percent */
SnesSpriteArtBind(art, g_ppu);      /* before each picture: a reset clears it */
```

The format is in `sprite_art.h`. As a pack it ends with a menu (`MenuPack`): the text,
`"M7X1"`, its u32 length and a u32 zero. Its settings are `own` ones, which
`GameMenu.Host.packSetting` hands to the title; name the file in `titlePacks()`.
