# Art and sound pipeline

All pictures and icons are generated from the scripts in `tools/art/`; the sounds
are converted by them from CC0 recordings.
The outputs are committed, so building the game needs none of these tools.

    GAME_ART=/path/to/game-art.sh tools/art/build.sh   # everything (renders first)
    GAME_ART=... tools/art/build.sh --no-render        # reuse tools/art/out/render

`build.sh` runs in place if `blender` is on the PATH (Blender 4.3, python3,
Pillow, numpy, ffmpeg, DejaVu fonts).

| Script | Makes |
|---|---|
| `scene.py` | Blender scenes: bombers, tiles, bombs, power-ups, icons, title, backdrop |
| `flame.py` | SDL and colour flame pieces, computed so that neighbours join exactly |
| `se_actors.py` | Mac SE bombers, 24 x 36, built from shapes and placed pose by pose |
| `se_art.py` | Mac SE tiles, bombs, flame, power-ups, effects, icons |
| `se_pics.py` | Mac SE title and backdrop, 512 x 312 |
| `reduce.py` | The three tiers and the shared 8-bit palette |
| `sound.py` | Converts `tools/art/sources/` (CC0, credited in `resources/sfx/CREDITS.md`) to the tiers; synthesises only the countdown note |
| `resources.py` | `.r` files (PICT, clut, snd, icons) and `BomberTalk.icns` |
| `mock.py` | Mock game screens in `notes/art/`, for judging the art in place |

## Outputs

| Tier | Where |
|---|---|
| SDL / OS X, 64 px | `resources/gfx/sdl/*.bmp` (32-bit with alpha; title and backdrop 24-bit), `resources/sfx/sdl/*.wav` |
| Colour classic, 32 px | `resources/bombertalk_art_colour.r`: `clut` 300, PICT 300-307 and fx 308, magenta is transparent |
| Mac SE, 24 px | `resources/bombertalk_art_se.r`: PICT 400-407 and fx 408, masks 410-415 and fx 416 (black = draw) |
| Classic sound | `resources/bombertalk_snd.r` (1000-1010, title loop 1020), `resources/bombertalk_snd_se.r` (1100-1110) |
| Icons | `resources/gfx/icons/BomberTalk.icns`, `resources/bombertalk_icons.r` (`ICN#`, `icl8`, `ics#`, `ics8` 128) |

Sheet layouts are those of `include/artdefs.h`. The fx sheet is
`resources/gfx/sdl/fx.bmp` on SDL. The title picture holds the logo, and
`ART_TITLE_FREE_*` in `artdefs.h` is the part left calm for the menu.

The Mac SE art is drawn by script at its final size, not reduced from the
renders: flat black, white and two patterns, a black outline and a white halo. Mask 410 (tiles) is black
everywhere except around the crumble pieces.

The 1-bit pictures are version 1 PICTs holding a BitMap, the form original
QuickDraw on a Mac SE draws. `tests/test_art_resources.py` decodes the `.r`
files and compares them with their sources; no real Mac has drawn them yet.

## The previous pipeline

`tools/build-asset.sh`, `scripts/embed-gfx.py`, `resources/gfx/assets.json`
and `resources/bombertalk_gfx*.r` are the 1.x art. They stay until the classic
build stops referring to them.
