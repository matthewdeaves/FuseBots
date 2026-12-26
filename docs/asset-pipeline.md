# Art and sound pipeline

All pictures and icons are generated from the scripts in `tools/art/`. The
sounds and the music are our own too: two programs of ours, in `tools/art/music`,
make them from text, and `sound.py` lays what they wrote out for the three tiers.
The outputs are committed, so building the game needs none of these tools.

    GAME_ART=/path/to/game-art.sh tools/art/build.sh   # everything (renders first)
    GAME_ART=... tools/art/build.sh --no-render        # reuse tools/art/out/render

One picture changed? Render what it needs (`--only PREFIX,PREFIX`), then make
its sheet in the palette there is, and the resources:

    game-art.sh blender -b -P tools/art/effects.py -- "$PWD/tools/art/out/render" --ppt 192 --samples 32 --only mark
    game-art.sh python3 tools/art/reduce.py marks      # or --se for all the Mac SE's
    game-art.sh sh tools/art/build.sh --resources

This gives exactly the committed sheets: the last thing `build.sh` does to them
is `reduce.py --again`, which is that same command for all of them, in the
palette as the menus left it. `reduce.py title` makes the title, its robots'
shut eyes and their breath; `titlebreath` that breath alone, `titlewind` the grass and stars.
Checked on 25 December 2026 by checksum, one command a sheet: tiles, players,
bombs, flame, powerups, icons, fx, shield, bigbots, marks, moods, life and title.

`build.sh` works in four steps: the sheets in the art container (Blender 4.3,
python3, Pillow, numpy, DejaVu fonts), the menus' pieces (`ui/ui.sh
pieces`: ImageMagick, a C compiler with zlib), the sheets again in the final
palette, the resources. Where `blender` is on the PATH it makes only the first;
then run `ui.sh pieces tools/art/out/ui`, `reduce.py --again` and
`build.sh --resources`.

| Script | Makes |
|---|---|
| `scene.py` | Blender scenes: bombers and their moods, tiles, bombs, power-ups, icons (the Finder's 32 and 16 pixel ones too), title. The logo is Lato Black (`tools/art/sources/lato`), one mesh a letter |
| `effects.py` | Blender scenes: flame, dust, sparkle, smoke, chips, the sparks on fuses, the marks on bombs and floor, trophy and computer player |
| `flame.py` | The outline of the flame, computed so that neighbours join exactly; `effects.py` models it and the sheets are cut along it |
| `sparks.py` | Puts the sparks on the fuses; at 32 px pixel by pixel |
| `se_actors.py` | Mac SE bombers, 24 x 36, built from shapes and placed pose by pose |
| `se_art.py` | Mac SE tiles, bombs, marks, flame, power-ups, effects, icons, and the menus' signs and maps when they are off |
| `se_pics.py` | Mac SE title, 512 x 312 |
| `ui/` | The menus and the panel: Blender models (`ui.py`), the cut into sheets, their places in the palette (`uipal.c`), mock-ups and the check of the words (`ui.sh`); contract in `tools/art/MENUS.md` |
| `reduce.py` | The three tiers and the shared 8-bit palette |
| `music/make.sh` | The sounds and the music from text, in some two minutes: `music/sounds/fusebots.txt` says what is struck, rubbed and blown for each sound, `music/scores/` holds the tunes as notes and the instruments. The programs refuse what clicks, is out of tune or too loud. Needs a C compiler in a container (`CC_IMAGE`). `build.sh` runs it |
| `sound.py` | Lays out what `music/make.sh` made for the three tiers, and makes the whistle of a near miss. If that has not been run, only the whistle |
| `icon_art.py` | The Finder icons in black and white, pixel by pixel; the coloured ones are cut out with their outline |
| `resources.py` | `.r` files (PICT, clut, snd, icons) and `FuseBots.icns` |
| `mock.py` | Mock game screens and a contact sheet per tier in `notes/art/`, for judging the art in place |
| `../make-sdl-font.py` | `resources/font/ui.bmp` and `src/sdl_font.h` from `tools/art/sources/lato/` (Lato, SIL OFL 1.1; source and checksums in `resources/font/LICENSE.txt`) |

## Outputs

| Tier | Where |
|---|---|
| SDL / OS X, 64 px | `resources/gfx/sdl/*.bmp` (32-bit with alpha; title and backdrop 24-bit), `resources/sfx/sdl/*.wav` |
| 128 px, for windows of more than 64 px a tile | `resources/gfx/sdl128/*.bmp`, by `reduce.py --128 [MAP...]` from the same renders (and `ui.sh render tools/art/out/ui128 falling 4`): tiles a map each, players a robot each, folded so that no side is over 2048 (`ART_128_*`); flame, moods, bombs, powerups, shield, fx, marks, life and icons laid out as at 64; 6 bits a colour so that it packs to little more than half. Title, podium robots and menus have none: they are enlarged. About 7 MB in git each time they are drawn anew, so commit them rarely |
| Colour classic, 32 px | `resources/fusebots_art_colour.r`: `clut` 300, PICT 300-307, fx 308, shield 309, bigbots 310, marks 311, moods 312, titlelife 313, life 314 and the menus 320 on, magenta is transparent |
| Mac SE, 24 px | `resources/fusebots_art_se.r`: PICT 400-407, fx 408, shield 409, bigbots 419, marks 502 and titlelife 504, life 505, masks 410-415, fx 416, shield 417, bigbots 418, marks 512, life 515 (black = draw); the menus 420 on, masks 440 on |
| Classic sound | `resources/fusebots_snd.r` (1000 on), `resources/fusebots_snd_se.r` (1100 on: fewer takes, for a Mac with one voice). `include/sounds.def` lists the sounds, their takes and rank; the numbers follow its order |
| Classic music | `resources/music`: the notes and the short waves of each kind of Mac, which GameKit plays (`gk_music` in `CMakeLists.txt`, `src/sound_mac.c`). On colour Macs with Sound Manager 3 only |
| Icons | `resources/gfx/icons/FuseBots.icns`, `resources/fusebots_icons.r` (`ICN#`, `icl8`, `ics#`, `ics8` 128) |

Sheet layouts are those of `include/artdefs.h`. The fx and shield sheets are
`resources/gfx/sdl/fx.bmp` and `shield.bmp` on SDL. The power-up sheet has one
row of six frames for each of the six kinds; the shield sheet is one row, cells
T x 3T/2, drawn over the player (six bubble frames, then five of it breaking). The title picture holds the logo, and
`ART_TITLE_FREE_*` in `artdefs.h` is the part left calm for the menu.

The bigbots sheet (`sdl/bigbots.bmp` on SDL) is for the lobby and score
screens: the robots face on, seen from eye level. One row a colour, eleven
columns (rest, blink, breathe in; then the four frames of the winner's jump;
then slump, sigh, hands apart and hands together for the losers), cells
192 x 288 on SDL and twice the player cell on the classic Macs (64 x 96 and
48 x 72). The SDL and colour ones are a second, finer Blender render (`podium`
in `scene.py`): the render is the cell, so all columns share one scale and
floor. The Mac SE ones are drawn by `se_actors.py` at twice the scale with
dithered shading. In memory the colour sheet and its mask take about 300 KB and
the SE ones about 50 KB, only while the lobby or card is up; without them those
screens show the player sprites.

The life sheet is what stirs on the second wall of each map: the flowers nod, the valve turns and
steams, a light goes over the crystals. A cell holds only the dots that differ from the tile
(`artdefs.h`, `ART_LIFE_*`); the SE's are drawn by `se_art.py` after the renders.

The moods sheet (colour and SDL) has a row for each robot: four frames of a fidget of its own (Pip
scratches his head, Rusty twitches one ear and the other, Bolt nods to his
music, Zig's hat slips over his eyes), then two of worry beside a lit bomb.
Titlelife holds the title's four robots with their eyes shut, to copy over it;
titlebreath, SDL only, the same four breathing out in two frames. titlewind,
SDL only: six patches of grass leaning in two steps, six stars bright and dim,
made out of `title.bmp`.

Pillars, crates, drums and ice blocks are rendered without a floor, and
`reduce.py` stands them on their map's floor with a soft shadow that ends inside
the cell. A shadow that reaches the edge would be cut off in a hard line.

The Mac SE art is drawn by script at its final size, not reduced from the
renders, but for the menus (`resources/gfx/se/ui-*.png`, `backdrop.png`), which
are pictures to edit: flat black, white and two patterns, a black outline and a white halo. Mask 410 (tiles) is black
everywhere except around the crumble pieces.

The 1-bit pictures are version 1 PICTs holding a BitMap, the form original
QuickDraw on a Mac SE draws. `tests/test_art_resources.py` decodes the `.r`
files and compares them with their sources.
