# Art and sound pipeline

All pictures, sounds and icons are generated from the scripts in `tools/art/`.
The outputs are committed, so building the game needs none of these tools.

    GAME_ART=/path/to/game-art.sh tools/art/build.sh   # everything (renders first)
    GAME_ART=... tools/art/build.sh --no-render        # reuse tools/art/out/render

`build.sh` runs in place if `blender` is on the PATH (Blender 4.3, python3,
Pillow, numpy, DejaVu fonts).

| Script | Makes |
|---|---|
| `scene.py` | Blender scenes: bombers, tiles, bombs, power-ups, icons, title, backdrop |
| `flame.py` | Flame pieces, computed so that neighbours join exactly |
| `pixel16.py` | Mac SE sprites and tiles, drawn pixel by pixel |
| `reduce.py` | The three tiers and the shared 8-bit palette |
| `sound.py` | Effects and the two tunes, synthesised |
| `resources.py` | `.r` files (PICT, clut, snd, icons) and `BomberTalk.icns` |
| `mock.py` | Mock game screens in `notes/art/`, for judging the art in place |

## Outputs

| Tier | Where |
|---|---|
| SDL / OS X, 64 px | `resources/gfx/sdl/*.bmp` (32-bit with alpha; title and backdrop 24-bit), `resources/sfx/sdl/*.wav` |
| Colour classic, 32 px | `resources/bombertalk_art_colour.r`: `clut` 300, PICT 300-307, magenta is transparent |
| Mac SE, 16 px | `resources/bombertalk_art_se.r`: PICT 400-407, masks 410-415 (black = draw) |
| Classic sound | `resources/bombertalk_snd.r` (1000-1009, title loop 1020), `resources/bombertalk_snd_se.r` (1100-1109) |
| Icons | `resources/gfx/icons/BomberTalk.icns`, `resources/bombertalk_icons.r` (`ICN#`, `icl8`, `ics#`, `ics8` 128) |

Sheet layouts are those of `include/artdefs.h`. Mask 410 (tiles) is black
everywhere except around the crumble pieces.

The 1-bit pictures are version 1 PICTs holding a BitMap, the form original
QuickDraw on a Mac SE draws. `tests/test_art_resources.py` decodes the `.r`
files and compares them with their sources; no real Mac has drawn them yet.

## The previous pipeline

`tools/build-asset.sh`, `scripts/embed-gfx.py`, `resources/gfx/assets.json`
and `resources/bombertalk_gfx*.r` are the 1.x art. They stay until the classic
build stops referring to them.
