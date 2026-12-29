# Replacement art for whole maps

`runner/src/snes/map_art.c` draws the first two layers of a Mode 1 picture with art made
for a whole map, from a file the player adds. The same tile can look different in every
place, so a picture has no seams and no visible grid.

- **Places.** The title says before each picture which map it is, which PPU layer shows
  each of its layers, where their cameras are and what tilemap word is at a place
  (`SnesMapArtView`). A dot's place comes from the camera and the live scroll near it, so shakes,
  line effects and any picture width work.
- **Only while it fits.** The file has a key for what the guest showed at a place when the art was
  made: the tile's dots, palette and flips. If that changed, the art made for the same
  tile elsewhere on the map is used, else the place stays as it is. Dot by dot, a colour number that
  doesn't agree with the map's (a mosaic, a layer policy) stays too.
- **Colour.** As in `SPRITE_ART.md`: the change to a dot's own colour, scaled by the live palette's
  contrast. Colours that the title moves all the time are listed in the file and
  left out of that measure, so cycling water doesn't make the ground around it flicker.
- **Memory.** Only the list of maps is kept; a map is read from the file when it is shown.
  Its places are worked out once and kept until their tile or palette changes.
- Priority, windows, colour math and brightness are the guest's own. Guest state is read, never
  written, and without a file the renderer takes its usual path.

```c
SnesMapArt *art = SnesMapArtLoad(path);
SnesMapArtSetStrength(art, 50);       /* percent */
SnesMapArtBind(art, &view, g_ppu);    /* before each picture */
```

The format is in `map_art.h`. As a pack it ends with a menu, as a sprite pack does.
