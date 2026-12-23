# Gurumin Enhanced Rendering

[![Gurumin Enhanced Rendering gameplay preview: ultrawide rendering, proportional HUD and free camera](docs/media/preview.gif)](https://github.com/ObeseCatLord/gurumin-enhanced-rendering/blob/main/docs/media/showcase.mp4)

[![Gurumin Enhanced Rendering VR preview: headset view in diorama scale](docs/media/vr-preview-house.gif)](https://github.com/ObeseCatLord/gurumin-enhanced-rendering/blob/main/docs/media/vr-showcase.mp4)

A rendering, camera and modding mod for **Gurumin: A Monstrous Adventure**,
version 1.4 from Steam or GOG.

[Download the latest release](https://github.com/ObeseCatLord/gurumin-enhanced-rendering/releases/latest)

> **Steam Frame: play Gurumin in VR, standalone on the headset.** Copy the mod
> into the game folder on your Frame and Gurumin starts in VR, using the Frame's
> own controllers, at the headset's recommended 1728×1728 per eye and 72 Hz.
> No launch options, no PC. [Steam Frame setup →](#steam-frame)

## Recommended setup

1. Install a fresh copy of Gurumin from Steam or GOG.
2. Install this mod (see [Install](#install)).
3. Optional: the [PSP-only outfits.](https://www.mediafire.com/file/iskytsljc77s73f/PSP-Outfits-Bilingual.zip/file)
4. Optional: [Tenome's Gurumin mods](https://github.com/Tenome/Gurumin-Modding/releases):
   script fixes, Japanese voice acting and other enhancements.
5. Optional: Install a [language pack](https://www.mediafire.com/folder/rn7i8n2kbhlat/Other+Languages) to play in Japanese, Chinese, Korean, or French (text or dub might not be available).
6. Play.

## Contents

- [Features](#features)
- [Install](#install)
- [Settings](#settings)
- [Graphics and camera](#graphics-and-camera)
- [Sharp text](#sharp-text)
- [Textures, mod files and movies](#textures-mod-files-and-movies)
- [Costumes and outfits](#costumes-and-outfits)
- [Languages and translations](#languages-and-translations)
- [Speedrun timer](#speedrun-timer)
- [Ghost Parin](#ghost-parin)
- [Collection tracker and play statistics](#collection-tracker-and-play-statistics)
- [Mutators](#mutators)
- [Randomizer](#randomizer)
- [VR mode](#vr-mode)
- [Compatibility and limitations](#compatibility-and-limitations)
- [Build and tests](#build-and-tests)
- [Credits and license](#credits-and-license)

## Features

- Real higher internal resolution, including hor+ ultrawide.
- Smooth frame rates above 30 Hz: animation and everything else is
  interpolated while gameplay keeps its original 30 Hz simulation.
- Optional right-stick free camera.
- Supersampling (150% or 200%), FXAA, higher-resolution shadows with optional
  soft edges, anisotropic filtering.
- Sharp text: dialogue, menus and subtitles drawn with a TrueType font at
  screen resolution.
- HD texture packs, plus an export of every game texture with an HTML index.
- A `mod` folder whose files load instead of the game's, so mods install
  without overwriting anything, with a mod manager in the launcher to switch
  mods on and off and set their order.
- Music packs: OGG, FLAC, MP3 or WAV files with loop points replace the
  game's tracks. A sound test in the title screen's Sound Settings plays every
  track, including three that only the PSP game has.
- Language packs for text and voices, with drop-in plain-text translations.
- A speedrun timer with splits and best-run comparison, plus a LiveSplit
  autosplitter, and Ghost Parin: race a see-through replay of your best run.
- A collection tracker (chests, dungeon clears and ranks) and lifetime play
  statistics.
- Mutators: tiny or giant Parin, low or moon gravity, one-hit kills, double
  or one-hit damage. A seeded randomizer for chests, enemy drops and prices.
- The opening and credits videos show in game, with no codec to install.
- Costume looks (transmog), outfit colours, PSP costume voices, PSP outfits and custom outfits.
- VR (OpenXR) at life size, diorama scale or first person, including Steam
  Frame standalone.

## Install

Extract the ZIP and copy the contents of its single release folder into the
Gurumin game folder, next to `gurumin.exe`. Updates keep your settings. The
same ZIP works on Windows and Linux, for the Steam and the GOG release. An
optional installer finds the game folder (Steam libraries, and on Windows the
GOG install) and copies the files for you. It checks that the game is a
supported 1.4 build first. On GOG it never changes `gurumin.exe`.

**GOG on Linux:** run `gurumin.exe` under Wine or Proton (for example in
Heroic or Lutris) with the DLL override `WINEDLLOVERRIDES="d3d9=n,b"`.

**Linux and Steam Deck:** set this Steam launch option for Gurumin once:

```text
WINEDLLOVERRIDES="d3d9=n,b" %command%
```

The optional Linux installer sets it for you (close Steam first); it keeps
your other launch options, wrappers and DLL overrides. The combined PSP pack
only needs the d3d9 override above. If you kept the legacy PSP Outfits DLL,
keep both overrides:

```text
WINEDLLOVERRIDES="d3d9=n,b;dinput8=n,b" %command%
```

**Steam Frame:** see [Steam Frame](#steam-frame).

## Settings

Start Gurumin (through Steam, or `gurumin.exe` for GOG). The game's settings
window (the launcher) has the
mod's options:

- **Graphics / Audio**: resolution, frame cap and camera.
- **More settings**: everything else in this README (shadows, anti-aliasing,
  filtering, text, textures, mod files, languages, costumes).

**Start Game** or **Close** saves; Cancel or Escape discards. Settings are
stored in `GuruminModern.ini` next to the game, which also lists advanced keys.

**In-game panel.** Press **F9** or click both sticks to open it (in VR, hold
both stick clicks; a quick tap recenters). It has shadow edges, texture
filtering, sharp text size and edge, language, FXAA, speedrun and progress
settings, and the free camera in flat mode. *Save as defaults* writes them to `GuruminModern.ini`. The game
keeps running and ignores keyboard and pad while the panel is open, so open it
somewhere safe. Settings that need a restart stay in the launcher.

## Graphics and camera

**Supersampling** renders the game at 150% or 200% of the window size and
scales each frame down, which smooths edges, thin lines and shimmering detail
far better than FXAA. At 200% a 1080p window is rendered at 4K, so it needs a
fast GPU. It works windowed or borderless; exclusive fullscreen opens as a
borderless window of the same size instead. In VR, set the rendering resolution in
SteamVR or your OpenXR runtime. The game uses the runtime's recommended
eye size at startup, subject to `VRMaxEyeSize` and swapchain limits.
If the runtime responds late, the game uses the cached or default size.
Desktop supersampling is ignored in either case.
INI key: `RenderScale` (100, 150 or 200).

**Shadow edges**: *Soft* and *Softer* blur each character shadow before the
game projects it, so its outline fades instead of showing hard steps. The cost
is small and does not grow with the shadow resolution. INI key:
`ShadowSoftness` (0 sharp, 1 soft, 2 softer).

**Filtering**: the game's Filtering list goes up to **16×** anisotropic
(limited to what the GPU supports). Set **World textures** to **Native
filtering** to use it; **Nearest (pixelated)** forces point sampling for that
texture category.

**Free camera** (off by default) turns the camera with the right stick.
**Out of town only** (on by default) keeps the game's camera in the town
outdoors, where the game was not made for a free camera; rooms, shops and
dungeons still allow it. Movement follows the rotated view. **Invert X** is on
by default.

**Camera distance**: with Free camera on, zoom with PageUp/PageDown or
Ctrl+mouse wheel. The plain wheel zooms too when the game's own *Rotate Camera
With Wheel* option is off (launcher, Keyboard & Mouse). The distance is saved
as `CameraDistance`; walls stop a zoomed-out camera. `CameraStickZoom=1` makes
right stick up/down zoom instead of raising the camera. Other keys:
`CameraZoomInKey`, `CameraZoomOutKey`, `CameraWheelZoom`.

## Sharp text

**Text font** draws the dialogue boxes, speech bubbles, menus and subtitles
with a TrueType font at screen resolution instead of the game's 17-pixel bitmap
font, which turns blocky at 1080p or 4K. *MS PGothic (sharp)* keeps the
original look (the bitmap font was made from it), only crisp. The list offers a
few common fonts, then every TrueType or OpenType font installed in Windows.

To use a font without installing it, make a `fonts` folder next to
`gurumin.exe` and put its `.ttf`, `.otf` or `.ttc` files there; the mod loads
them for the game only, and they appear in the list under their family name.

Each line starts where the game puts it and keeps the font's own letter
spacing; fonts wider than the bitmap font are tightened to fit. Layout, line
breaks and colours do not change. A font must have the letters the game's text
uses; Latin-only fonts get plain ASCII instead of the full-width forms the game
stores.

**Text size** draws the letters at 90% to 120% of the original size (lines stay
where they are). **Text edge** puts a black *Outline* or *Drop shadow* behind
light text, which helps thin Latin fonts.

INI keys: `SharpText`, `SharpTextFont` (a family name), `SharpTextBold`,
`SharpTextSize` (90, 100, 110 or 120), `SharpTextEdge` (0 none, 1 outline,
2 drop shadow).

## Textures, mod files and movies

### HD texture packs

Each folder in `textures` next to `gurumin.exe` is a texture pack. A PNG or
JPEG in it (in any sub-folder) replaces the game texture of the same name:
`textures\MyPack\char02b2.png` replaces Parin's `char02b2.iti`. Replacements
can be larger than the originals (2x, 4x, ...) and keep 32-bit colour with
mipmaps. Missing, corrupt, oversized or unsupported images fall back to the
original.

To see what there is to replace, pick *Texture packs + export game textures*
and start the game once. `textures\_export` then holds every texture as PNG,
sorted by character, enemy, boss, map area, effects, interface and so on, and
`textures\_export\index.html` shows them all with the models that use each one.
A few textures use a format only the game decodes; they are exported when the
game first loads them. Copy the ones you want into your pack and edit them
there.

The game is a 32-bit program. When less than 384 MB of its address space is
left, further textures keep the game's own size and the log says so; use
smaller images or fewer packs then.

INI keys: `Textures` (0 off, 1 packs, 2 packs + export) and `TexturePacks`
(pack folders by priority, comma-separated; `*` = all, alphabetical).
`textures\README.txt` is written on the first start with the same notes.

### Mod files

Files in a `mod` folder next to `gurumin.exe` load instead of the game's own,
so a mod installs without overwriting anything:
`mod\Script Fix\bin\map.itm` replaces `bin\map.itm`, and
`mod\Outfits\char02b13.it3` replaces `3ddata\char02b13.it3`. Files are matched
by name alone (no two game files share a name), so sort them into folders as
you like. Delete a file to get the game's own back.

- Scripts and tables (`.itm`) and music (`.de2`) are checked the way the game
  checks them. A file that would fail, and make the game refuse it or close, is
  skipped and the game's own file is used; `GuruminModern.log` says which and why.
- A texture pack PNG wins over an `.iti` in `mod`. PNG and JPEG images in
  `mod` are a texture pack of the lowest priority.
- `.txt`, `.ini`, `.md`, `.dll`, `.exe` and `.log` files and names starting
  with a dot are ignored, so a mod's readme can sit next to its files.
- Sub-folders are searched up to 16 levels deep. Linked folders (junctions,
  symbolic links) are not followed; list another folder in `ModFolders`
  instead.
- Other programs that read game files (such as the PSP Outfits DLL) get the
  replacements too.
- *mod folder + log opened files* writes `GuruminModern-files.log`: every file
  the game opens and the replacement it got, to find the name to replace.

#### Mod manager

Each folder inside `mod` is a mod. *Manage mods...* under More settings (in
the Mods group) lists them:

- Double-click a mod, or untick *Use this mod*, to switch it off. Its files,
  images, music, outfits and PSP voices are then not used.
- *Move up* and *Move down* set the order: when two mods have the same file,
  the one higher in the list wins. New mods join the bottom of the list in
  alphabetical order.
- Files lying directly in `mod` (not in a mod's folder) win over every mod.
- The box on the right shows the mod's `description.txt` or `readme.txt`;
  *Open folder* opens it in Explorer.

Changes apply when you accept the main settings window. A mod that is moved
away keeps its place and switch for when it comes back.

INI keys: `ModFiles` (0 off, 1 on, 2 on and log), `ModFolders` (folders next
to the game or full paths, comma-separated; the first wins when two have the
same file), and the mod manager's `ModOrder` (mods first-wins) and `ModsOff`
(mods switched off), both lists of folder names separated by `|`. Files the game opens before the launcher shows use the saved
settings. `mod\README.txt` is written on the first start.

### Music

A music file named after a game track, anywhere in `mod`, plays instead of
that track: `mod\My Music\bgm05.ogg` replaces `bgm\bgm05.de2` (Tees and the
lake). OGG, FLAC, MP3 and WAV files work, at any sample rate, mono or stereo.

- **Loops.** A file loops between its `LOOPSTART` and `LOOPEND` tags (or
  `LOOPSTART` and `LOOPLENGTH`), in samples, the tags most game music rips and
  RPG Maker use. A WAV file may use its `smpl` loop instead. Without loop
  points the whole file loops. Tracks the game plays once (the opening and
  ending) still play once.
- **OGG and FLAC** files are decoded once into a WAV file in a `.music cache`
  folder beside them (the game's own OGG player freezes the game). Starting a
  track for the first time takes a moment; delete the folder to free the space.
- The game's `.de2` stays in place: the game checks it before playing.
  The music-synced dancing and the spectrum bars still follow the original
  track's beat.
- `GuruminModern.log` names each replaced track, its sample rate and its loop.

| File | Where it plays |
|---|---|
| `bgm01` | Opening |
| `bgm02` | Ending |
| `bgm03` | Title screen, name entry |
| `bgm04` | Minigame grounds |
| `bgm05` | Tees, Ghost Home, the lake and fountain |
| `bgm06` | Shop |
| `bgm07` | World map |
| `bgm08` | Ghost scenes (light-hearted) |
| `bgm09` | Phantom scenes (suspicious) |
| `bgm10` | Minigames |
| `bgm11` | Poco's dance |
| `bgm12` | Unease, fog |
| `bgm14` | Crisis (Puku dragon) |
| `bgm15` | Jingle: pulling the drill |
| `bgm17`, `bgm18` | Potato Ruins, normal and hard sides |
| `bgm20`, `bgm21`, `bgm26`, `bgm27` | Radis Forest and Pimento Mountain, both sides (the table notes say these were swapped between the two areas) |
| `bgm22` | Radis Forest boss |
| `bgm23`, `bgm24`, `bgm25` | Spina Cave, other side, boss |
| `bgm28` | Pimento Mountain boss |
| `bgm29`, `bgm30` | Eggplant, other side |
| `bgm31`, `bgm43`, `bgm45` | Eggplant bosses |
| `bgm32`, `bgm38` | Tokalon battles |
| `bgm33` | God of Destruction |
| `bgm35`, `bgm40` | Epilogue (farewell, normal) |
| `bgm36` | Stage clear |
| `bgm39` | Flashback |
| `bgm42` | Making up after Tokalon |
| `bgm44` | Shop (vocal) |
| `bgm46` | Tokalon's seal breaking |
| `bgm99` | Silence |

The descriptions are translated from the notes in the game's track table
(`#BGMTable` in `bin\map.txt`); to be sure which track plays in a scene, play
there with *mod folder + log opened files* and look for `bgm\` in
`GuruminModern-files.log`.

### Sound test

*Sound Settings* on the title screen has a **Music** row below *Play Voice*.
It opens a list of the game's tracks in the game's own menu style. Pick a
track to play it; its name shows in the corner. Going back returns to Sound
Settings and starts the music that played before. The list shows each track
the game has a `.de2` file for, plus any track a music pack adds.

The PSP game has three tracks the PC game lacks: `bgm16` (no note in the
table), `bgm19` (the Potato Ruins boss theme, cut and replaced by Rocky 2)
and `bgm37` (grave Phantom scenes). The game never plays them, but the sound
test lists them once they are in a music pack. `tools/psp_music.py` makes them
(in the download: `Optional installers\tools\psp_music.py`)
from your own PSP disc image with 7-Zip and ffmpeg, as FLAC files tagged with
the loop points from the PC game's track table:

```powershell
python tools\psp_music.py "Gurumin - A Monstrous Adventure (USA).iso" "<game folder>\mod\PSP Music"
```

The files come from your disc, so don't share them.

### Videos

The opening (`3ddata\op.avi`) and the two credits videos (`be.avi`, `ed.avi`)
show in game. The game decodes them but never draws them, so the mod draws each
frame full screen, letterboxed. No codec is needed: the mod gives DirectShow
Windows' own MPEG-4 decoder (the `Mpeg4s Decoder DMO`), also for `be.avi` and `ed.avi`, whose `FMP4` tag
Windows would not match by itself. The opening video plays after the second
opening scene, not at New Game. `GuruminModern.log` names the filters each
video opened with.

### HD movies

`.mmv` movies (map backgrounds, title cards, `logo.mmv`) made at exactly 2x or
4x their original size play at the original size on screen with the extra
detail. Make them with the gurumin-decomp tools (`tools/mmv_tool.py encode
<frames> <out.mmv> --template <original.mmv>`, or the Movies tab of
`gurumin_tools_gui.py`) and put them in `mod`. The movie marks itself as HD in
its palette's spare bytes; without this mod the game would draw it too large.

## Costumes and outfits

### Costume look

**Parin's costume look** picks the model Parin wears. The default, *Same as
equipped*, keeps the game's behaviour. Any other choice changes her model, her
voice and her helmet rules, while stats, abilities and effects follow the
costume equipped in game. With the Princess look, for example, Parin can wear
the Crown over a Leopard Suit, and the Princess lines play. Wardrobe changes keep showing the chosen look.

- A look that is not unlocked in your game shows the equipped costume instead;
  the list marks it "(locked)" once the game has run with the mod and saved
  your unlocks. The Kimono and Santa looks are offered all year.
- The PSP Samurai look holds its sword (the drill still works as the drill).
- Popon is not offered, and an equipped Popon or Samurai is never replaced,
  because the game finds extra parts of their models by costume number.
- PSP outfits are listed when their models are installed (in `3ddata` by the
  PSP Outfits mod, or in `mod`). Without them, costumes 13–18 are not offered.

**Seasonal outfits**: the game offers the Kimono only on January 1–3 and the
PSP Santa outfit on December 24 from 19:00 and December 25. *In the closet all
year* offers both every day (Santa needs the PSP outfit files).

### Outfit colours

**Outfit colours** recolours Parin's costume. The presets rotate the costume's
hues (60–300 degrees) or make it pastel, vivid, dark or grey; *Custom* uses
`OutfitHue` (degrees), `OutfitSaturation` and `OutfitBrightness` (percent,
0–300) from `GuruminModern.ini`.

- The mod changes the copy of her textures the game loads into memory; no file
  changes, and HD texture pack replacements keep their own colours.
- Her face and hair textures are left out, and light peach pixels in the
  costume textures keep their colour because they are her arms and legs. Peach
  parts of a costume therefore stay peach.
- The colours apply when her textures next load (an area change or a
  costume change) or when the game restarts.

### Costume voices

The PSP version's costume voices play as they did there, for the costume Parin
is drawn in: the Nurse, Swimsuit and Santa lines always, the others with their
helmet (Kimono with the Magic Hood, Work Uniform with the Helmet, Workout Gear
with the Headband, Leopard with the Headdress, Vampire with the Vampire Kit,
Samurai with the Samurai Helm, Princess with the Crown, Armor with the Gas
Mask, Witch with the Ribbon). The Leopard Suit now takes its Headdress, and the
Santa outfit refuses helmets as on the PSP. Before this mod the PC game never
played the sets of costumes 7–12.

Each costume's model is in `3ddata`, its voice files are in `wav`, and its rows
are in the sound table of `bin\map.itm` (rows 151–165 are Parin's attack and
hurt lines; a costume's set replaces them).

| # | Costume | Model (`3ddata`) | Voices (`wav`) | Lines need | Files from |
|---|---|---|---|---|---|
| 0 | Normal Clothes | `char02b0.it3` | `vse02_*` | — | PC game |
| 1 | Monkey Suit | `char02b1.it3` | `vse03_*` | Monkey Hat | PC game |
| 2 | Pajamas | `char02b2.it3` | `vse05_*` | Nightcap | PC game |
| 3 | Chinese Dress | `char02b3.it3` | `vse07_*` | Hair Buns | PC game |
| 4 | Gothic Lolita Maid | `char02b4.it3` | `vse06_*` | Maid Hat | PC game |
| 5 | School Uniform | `char02b5.it3` | `vse04_*` | Cat Ears | PC game |
| 6 | Popon | `char02b6.it3`, `spscop.it3` | `vse40_*` | — | PC game |
| 7 | Kimono | `char02b7.it3` | `vse31_*`, `vse01_*` | Magic Hood | PC game |
| 8 | Nurse Outfit | `char02b8.it3` | `vse21_*`, `vse01_*` | — | PC game |
| 9 | Work Uniform | `char02b9.it3` | `vse22_*`, `vse01_*` | Helmet | PC game |
| 10 | Workout Gear | `char02b10.it3` | `vse27_*`, `vse01_*` | Headband | PC game |
| 11 | Leopard Suit | `char02ba1.it3` | `vse20_*`, `vse01_*`, `vse02_*` | Headdress | PC game |
| 12 | Swimsuit | `char02ba2.it3` | `vse26_*`, `vse01_*` | — | PC game |
| 13 | Vampire Outfit | `char02b13.it3` | `pspv1331`–`pspv1345` | Vampire Kit | PSP Outfits mod |
| 14 | Samurai Outfit | `char02b14.it3`, `spscop2.it3` | `pspv1346`–`pspv1360` | Samurai Helm | PSP Outfits mod |
| 15 | Princess Dress | `char02b15.it3` | `pspv1361`–`pspv1375` | Crown | PSP Outfits mod |
| 16 | Armor | `char02b16.it3` | `pspv1376`–`pspv1390` | Gas Mask | PSP Outfits mod |
| 17 | Witch Outfit | `char02b17.it3` | `pspv1391`–`pspv1405` | Ribbon | PSP Outfits mod |
| 18 | Santa Outfit | `char02b18.it3` | `pspv1406`–`pspv1420` | — | PSP Outfits mod |

### PSP outfits

Costumes 13–18 need the PSP Outfits mod's files (see
[Recommended setup](#recommended-setup)):

- `3ddata\char02b13.it3` to `char02b18.it3` (the six models)
- `3ddata\spscop2.it3` (the Samurai's sword)
- `wav\pspv1331.itm` to `pspv1420.itm` (90 voice files, 15 per outfit)
- optionally `dinput8.dll`, the PSP Outfits mod itself

The sound table rows for the `pspv` files (rows 964–1053 of `bin\map.itm`) are
in the PSP Outfits mod's `map.itm` and in Tenome's Script Fixes from 10.20.2026
on. When the installed `map.itm` lacks them, this mod adds them in memory at
start-up, and the rows for costumes 7–12 into the empty rows from 1054. It
never changes `map.itm` on disk. Without the PSP files, costumes 0–12 work with
the PC game's files alone.

**Without the PSP Outfits DLL.** When its `dinput8.dll` is not in the game
folder, this mod does its work: the closet unlocks and flags of the PSP map
script, taking off an outfit that is locked, out of season or missing its
files, the Samurai's sword and its name, and the Santa outfit's helmet rule.
Only the outfit files are needed, for example in `mod\PSP Outfits`. In the
download the tool is in `Optional installers\tools`:

```
python tools/psp_outfits_to_mod.py "Gurumin PSP Outfits ENG.zip" "<game folder>" --also "Gurumin PSP Outfits JP.zip" --with-map
```

This creates one **PSP Outfits** entry in Manage mods. The first archive
supplies the shared models, textures and closet script. Each archive supplies
its own voices. You can omit --also and its filename to install one language.
Neither DLL from the downloads is installed. If a legacy PSP dinput8.dll is
already installed, move it out of the game folder to use the built-in hooks.

Use --with-map for the stock game to get the reward scenes and closet.
Omit it if you already use a newer compatible script such as Script Fixes.
To keep that script with a prebuilt pack, leave out only the pack's
mod\PSP Outfits\bin\map.itm. The loader selects one whole script at a time.

**PSP outfit voices** chooses the voices of costumes 13–18.

- *Follow voice language* (default) uses Japanese for the Japanese voice
  setting and English otherwise. Loose mod overrides win in this mode.
  Missing PSP lines fall back individually to the other folder. Japanese
  appears under Voices even without a full Japanese game pack. Only lines
  supplied by mods change in that case. Text is independent.
- *English (game files)*: the English PSP lines that ship unused with the
  Steam game (`vse28` Vampire, `vse24` Samurai, `vse25` Princess, `vse23`
  Armor, `vse29` Witch).
- *English PSP* or *Japanese PSP*: the `pspv` files in a `PSP Voices English`
  or `PSP Voices Japanese` folder anywhere in a mod folder, for example
  `mod\PSP Outfits\PSP Voices Japanese\wav\pspv1331.itm`. Keep both to switch
  between them.

The Santa outfit's lines are on neither PSP disc, so it always uses the `pspv`
files.

### Custom outfits

An `outfit.ini` anywhere in a mod folder adds an outfit (numbers 19 to 63) or
changes a PSP outfit (13 to 18). Use one file per outfit, in a folder with the
outfit's files:

```ini
[Outfit]
Number=21                ; required: 19..63, or 13..18 to change a PSP outfit
Name=Pirate Coat
Model=pirate.it3         ; default char02b<Number>.it3, from mod or 3ddata
Unlock=always            ; always (default), christmas, newyear, or a bit 0..15
                         ;   of the game's unlock word
Tool=popon               ; holds Popon's scope tool, like the Samurai's sword
ToolModel=cutlass.it3    ; used instead of spscop.it3 (needs Tool=popon)
ToolName=Old Cutlass     ; shown instead of "Drill" (needs Tool=popon)
Helmets=no               ; refuses helmets, like the Santa outfit
Voices=p00,p01,p02,p03,p04,p05,p06,p07,p08,p09,p10,p11,p12,p13,p14
                         ; 15 wav\*.itm files for the voice ids 151..165
VoiceHelmet=any          ; any (default) or the helmet item they need
```

A custom outfit is a look: pick it with `CostumeLook=<Number>` in
`GuruminModern.ini`. Stats and effects follow the equipped costume, as with
every look. A map script can also equip one with `KaguTest(20070, <Number>)`.
Without the PSP Outfits DLL, an outfit whose `outfit.ini` or model is missing
is taken off at the next model load. That needs this mod: before you remove
Gurumin Enhanced Rendering, put on one of the game's own costumes and save, or
the plain game looks for a model it does not have.
`GuruminModern.log` lists each outfit file read and why one is not used.

### Localized lines, motions and scenes

Give each custom line one unique base name in the outfit's Voices list.
Use the same filename for every recording of that line. For example, a
single Pirate mod can contain the following files.

```
mod\Pirate\outfit.ini
mod\Pirate\pirate.it3
mod\Pirate\Voice Lines\English\p00.itm
mod\Pirate\Voice Lines\Japanese\p00.itm
mod\Pirate\Voice Lines\English\p01.itm
```

Put the files directly inside each language folder. Supply all 15 names
from the example above for a complete outfit. The launcher and F9 discover
languages from enabled mods. A Japanese selection uses Japanese p00 and
English p01 here. A missing translation falls back to English, then ordinary
files in mod order. Changes affect future file opens. Restart if the game
already cached a sound. Keep the same internal sound names across languages.

A compatible motion file such as motionzP.it3 can replace the matching game
asset. This affects every character or scene using that file while the mod
is enabled. Preserve the skeleton and motion IDs.

For dialogue and scripted scenes, supply bin\map.itm or put the complete
decoded script in Scripts\map.itm.txt inside the mod. Use one format per
script. The loader encodes the text at startup like a language pack. Ordinary
readmes are ignored. Restart to reload scripts. Text packs take priority.
Combine changes to the same script before distribution. Enabling a mod
does not automatically bind a scene or motion to wearing its outfit.

## Languages and translations

### Choosing a language

Text and voices can each come from a language pack: `languages\<Language>\text`
and `languages\<Language>\voices` next to the game. Pick them in the launcher
(More settings, Language) or with F9 in the game. Voices change at once; text
changes the next time the game starts, because the game reads its scripts and
font once. A pack holds only the files that differ from the English game, so a
pack can be partial, and a pack wins over `mod` files of the same name.

### Packs from other releases

`tools/make_language_pack.py` builds a pack from another language's install of
the game, for example the Japanese release:

```
python tools/make_language_pack.py --game <English game> --from <Japanese game> --language Japanese --script-fixes <English Script Fix bin\map.txt> --itm-tool <gurumin-decomp>\tools\itm_tool.py
```

It copies 126 text files (scripts, fonts, area title cards, speech balloons,
the opening video) and 1162 voice files. With `--script-fixes` it merges the
English Script Fix into the Japanese map script (`tools/port_script_fixes.py`),
so the PSP outfits and fixes stay; the lines the fixes add come in Japanese
from `tools/script_fix_japanese.tsv` (the PSP release's own lines where it
has them), except the cast interviews, which stay English.

Ready-made patches for the Steam release (a folder laid out like the game, or a
flat folder of files) become packs with `--patch`, once per folder:

```
python tools/make_language_pack.py --game <English game> --patch "<Korean text>" --language Korean
python tools/make_language_pack.py --game <English game> --patch "<French PSP dub>" --language French
```

The tool matches files by name and leaves out readmes, spare copies in the
wrong folder (for example a second `map.itm` in `3ddata`) and pictures of
another size. Encoded scripts must be Shift-JIS, which the game's font draws,
or use the codes of a font the pack brings (`ddfont8.dat`, as the Korean patch
does). A Simplified Chinese patch is in GBK: add `--encoding gbk --itm-tool
<gurumin-decomp tools/itm_tool.py>` and its scripts become Shift-JIS. The
Chinese characters Shift-JIS lacks (about 600 in the Steam patch) get spare
codes in the pack's `text\characters.tsv`, drawn with a Windows Chinese font
(Microsoft YaHei, SimHei or SimSun).

Pictures whose size differs from the English one (the title screen, item
icons, boss banners, story movies) stay English, because the English
`game.exe` draws them with its own layout.

### Making a new translation (example: Spanish)

A translation is a folder of translated scripts; players only unzip it. Scripts
can stay as plain text: the mod encodes them when the game starts and gives
letters Shift-JIS lacks (á é í ó ú ñ ü ¿ ¡ and up to 628 others) codes of their
own, drawn into the game's font.

1. Open the script editor: the Dialogue tab of gurumin-decomp's mod tools
   (`GuruminModTools.exe` or `python tools/gurumin_tools_gui.py`). Set the game
   folder, tick **Save as a language pack**, type `Spanish` under Language and
   press **Load**. It lists every dialogue line, choice, name and cutscene
   subtitle with a preview in the game's font.
2. Translate and press **Save**. The editor writes the changed scripts as UTF-8
   text into the game folder, following the English game's text rules:

   ```
   languages\Spanish\text\bin\map.itm.txt         (dialogue, choices, names)
   languages\Spanish\text\3ddata\open1_1.itm.txt  (cutscene subtitles, one file per scene)
   ```

   Keep lines about as long as the English ones (the preview's red line marks
   the longest line in the game); the game breaks lines where the script does.
3. Optional: translate the menus. The menus, help lines and messages built
   into `game.exe` come from `languages\Spanish\text\menus.tsv`, one
   `English<TAB>translation` line each, in UTF-8. Make the list of all 189
   lines with:

   ```
   python tools/menu_strings.py "<game folder>" menus.tsv
   ```

   In the download the tool is in `Optional installers\tools`. The GOG game
   folder works too. Only these menu texts can be translated: the mod skips
   (and logs) lines with file names or other internal texts of the game.

   Fill in the second column; empty lines stay English. Running the tool again
   on the same file after an update adds new lines and keeps yours. Labels in a
   box of fixed width (Name, Difficulty) should stay about as long as the
   English.
4. Pick Spanish in the launcher (More settings, Language, Text language) and
   play. `GuruminModern.log` lists each script the mod encoded and any letter
   it had no code left for. To share the translation, zip the
   `languages\Spanish` folder; players unzip it into the game folder.

The finished pack:

```
languages\Spanish\text\bin\map.itm.txt
languages\Spanish\text\3ddata\*.itm.txt   (the cutscene scripts you translated)
languages\Spanish\text\menus.tsv           (optional: the menus)
languages\Spanish\voices\                 (optional: a dub, wav\*.itm names)
```

**Editing by hand.** Any text editor works on a script decoded with
gurumin-decomp's `tools/itm_tool.py decode` (`map.txt` or `map.itm.txt`).
Translate only the strings in `Message(...)` and `SelText(...)` and the
subtitle field of `##0123,ZIM,<text>,...` lines, and save as UTF-8. In
subtitles write a comma as `^`, because the fields are separated by commas. Text
that is not UTF-8 is read as Shift-JIS. An encoded `.itm` in the same place also
works; a `.itm.txt` beside it wins.

**Limits.** Lines shown in Windows message boxes (Warning, Confirm, the
graphics level names) appear garbled when translated unless Windows uses
Japanese for non-Unicode programs; leave those English. Pictures with words
(title cards, speech balloons) can be translated if they keep the English
picture's size.

### Characters beyond Shift-JIS

The game's text is Shift-JIS, which lacks letters such as ñ, ü, ß, ł or ő. The
mod stores each such letter as an unused Shift-JIS code and draws it into the
game's own font when the game loads, so it works with the bitmap font and with
sharp text, and the layout uses its real width. Up to 628 extra characters fit,
enough for alphabetic scripts; Hangul does not fit.

Plain-text scripts and `menus.tsv` get their codes automatically. For files
encoded by other tools, `text\characters.tsv` (next to `gurumin.exe` or in a
pack's `text` folder; UTF-8, one `<code in hex><TAB><character>` line each)
says which character each code stands for, and
`tools/unicode_text.py encode translated.txt game.txt --map characters.tsv`
writes such files and keeps the map up to date (`decode` goes back).

## Speedrun timer

*Timer* under *Speedrun* in More settings (`SpeedrunTimer` in
`GuruminModern.ini`) turns it on: *On screen* shows it in the top right
corner, *Hidden (LiveSplit)* only feeds LiveSplit. It times a run like the
speedrun.com Any% rules, in real time:

- **Start:** confirming Parin's name in a new game.
- **Splits:** every stage clear point (*Stage clears*, the default), or every
  area change (*Every area change*, `SpeedrunSplits=1`). The panel shows the
  last split and how far ahead (green) or behind (red) of your best run you
  are there.
- **End:** Pino's "great" line in the last cutscene before the credits; the
  time turns gold.
- Going back to the title screen abandons a running run.

Finished runs are saved in the `speedrun` folder next to the game:
`last run.tsv`, and `best stage clears.tsv` or `best areas.tsv` when the run
beats the best one (one `<seconds><TAB><split name>` line per split). Delete a
best file to start over.

**LiveSplit:** add a *Scriptable Auto Splitter* to your layout and pick
`Optional installers\tools\livesplit\Gurumin.asl`. It starts, splits, ends and
resets (optional) with the mod's timer, also when the timer is hidden, and can
use the mod's time as Game Time. It reads the run from a small block in the
mod's `d3d9.dll` (`LiveSplitBlock` in `src/speedrun.hpp`).

Limits: the end is when Pino's voice line starts, a moment after the final
input that the rules name; leaderboard times still come from your video.
With the game's *Play Voice* off, the Steam version takes the end from the
scene script instead; on GOG the timer then does not end, so keep voices on.
Stage clear splits and the end were found in the game's scripts and have not
been checked through a whole run yet. The on-screen timer and LiveSplit also work in VR.

## Ghost Parin

*Ghost Parin* under *Speedrun* in More settings and in the F9 menu
(`GhostParin` in `GuruminModern.ini`) races you against a see-through Parin
replaying an earlier run:

- **Race the whole run** (`GhostParin=1`): she is where you were at the same
  run time, and shows while she is in your area.
- **Race each area** (`GhostParin=2`): each time you enter an area she starts
  with you, from her own entry into that area (the same visit number), so you
  compare the route of every room.

She replays your best finished run, or your last run until one has finished.
She is hidden in event scenes. Both VR eyes use the same recording.

**Race other players:** put their `.ghost` file (their `ghost best run.ghost`,
renamed as you like) in `speedrun\ghosts` and pick it under *Race against*
(`GhostFile`). Each time you enter an area a small panel under the timer shows
the difference for five seconds, green when you are ahead: in *Race the whole
run*, your run time against the ghost's when it entered the same area; in
*Race each area*, the time you spent in the area you just left against the
ghost's.

Runs are recorded while the speedrun timer runs (from the name entry of a new
game), also when the timer is off or hidden as long as Ghost Parin is on.
Switched on in the middle of a run, it starts with the next one. The
`speedrun` folder keeps `ghost recording.ghost` during a run,
`ghost last run.ghost` once it ends or is abandoned, and
`ghost best run.ghost` for the fastest finished run. A recording takes about
20 MB an hour. Delete the files to start over.

How it works: every model node of Parin's drawn in the scene gives its world
matrix, and a skinned node its bone palette, about 30 times a second
(`src/ghost.hpp`, format and rules in `src/ghost_rules.hpp`). After each of
her nodes is drawn, the mod draws it again with the ghost's matrices, blended
with a pale blue tint and without depth writes. She is drawn in what Parin
wears now; parts the recorded run did not have (after a costume, helmet or
drill change) are left out.

## Collection tracker and play statistics

Under *Speedrun and progress* in More settings and in the F9 menu:

- **Collection** (`CollectionTracker`): a small panel on the right with the
  chests opened in this area and in the whole game, the dungeons cleared, how
  many have an S rank or better, and in a dungeon your best rank and time
  there. *Show at each area entry* (`1`) shows it for six seconds after you
  enter an area (once its event scene ends); *Always shown* (`2`) keeps it up
  outside event scenes. Chests count the game's permanent chests (65); the
  ones that refill are left out. The numbers come from your save, so they
  include what you found before installing the mod.
- **Play statistics** (`PlayStatistics=1`): counts, for all your play
  together, time playing, enemies defeated, chests opened, damage taken, game
  overs, extra lives used, money earned and spent, areas entered and distance
  walked (outside event scenes, at an estimated 100 units a metre). They are
  kept in `stats\play statistics.ini`; delete it to start over. Nothing is
  counted while the setting is off.

**F8** opens a larger panel in the middle of the screen with both (and this
save's own play clock) until you press F8 again.

How it works (`src/collection.hpp`, rules in `src/collection_rules.hpp`): the
game loads every map's object rows at start; a chest row (`ABOX`) names its
script flag, which the game arms with the chest's item when the map loads and
marks (bit 31) when Parin opens it. Dungeon clears and records are script
flags 2260-2292 and 1200-1263. Enemies defeated hook `Enemy_Defeat`; damage
shares the mutators' hook on `Player_TakeDamage`; money, chests and distance
are polled each frame.

### Rank meter

**Rank meter** (*Speedrun and progress* in More settings, and the F9 menu)
shows a panel on the left during a dungeon's time run: the rank the result
card would give if the run ended now, and each part of it. Green parts earn
their point; red ones have missed it.

- **Enemies** and **Chests and jars**: how many you have against the 90 %
  goal; each goal is worth a point.
- **Game overs**: any game over gives C.
- **Find everything**: shown until every enemy, chest and jar of the
  dungeon's goal is done. Only then do time, damage and accuracy count, one
  point each.
- **Time** against the dungeon's goal time, **Damage** against a fifth of
  Parin's maximum health, **Accuracy** against the dungeon's goal (the game's
  score: hits per attack, with a bonus for the other attack mode).

The letters run C, B, A, A+, S, S+, S++, S+++, as on the result card. The
formula is the game's own (`Script_ValueCommand`, result card); the goals
are each dungeon's own values from `map.itm`. Chests and jars of the room you
are in are counted the way the game counts them when you leave the room.

## Mutators

*Mutators* in More settings and in the F9 menu (where they change at once)
bend the game's rules:

- **Parin's size** (`ParinSize`): *Tiny* or *Giant*. Only her look changes; she
  walks, collides and fits through doors as usual. Scenes show her at that
  size too.
- **Gravity** (`Gravity`): *Low* (half) or *Moon* (a quarter) for Parin: she
  rises higher and falls slower. Jumps can reach places the game never meant
  her to, so you can get stuck; walk off or reload.
- **Enemies** (`OneHitKills`): *One-hit kills*: any hit of Parin's defeats an
  enemy.
- **Damage taken** (`DamageTaken`): *Double*, or *One hit and Parin is out*.

Mutators are not allowed in speedrun.com runs; turn them off for timed runs.
Checked in game: size and gravity (Steam and GOG). One-hit kills and damage
taken are built on the game's damage code but not yet seen against an enemy.

## Randomizer

*Randomizer* under *Mutators* in More settings and in the F9 menu
(`Randomizer=1`) shuffles, from a seed:

- **Chests:** the snacks and oils of 50 chests (Cookie, Chocolate, Power Oil,
  Shortcake, Energy Oil) trade places, so the game has the same items in other
  chests. Chests with quest items, medals, helmets or mystery bags never
  change, so the story cannot get stuck.
- **Enemy drops:** each ordinary enemy kind drops three random snacks, oils or
  coins (2% chance each, where the game had one 2% Cookie). Bosses and
  townspeople keep theirs.
- **Prices:** every item costs 50% to 150% of its usual price, in steps of 10.

`RandomizerSeed` in `GuruminModern.ini` picks the seed; `0` (the default)
uses the day's date, so everyone playing that day gets the same game. The same
seed always gives the same shuffle. Turning the randomizer off puts the game's
chests, drops and prices back; a chest it already re-armed in your save keeps
its shuffled item until you open it.

How it works (`src/randomizer.hpp`, rules in `src/randomizer_rules.hpp`): the
game loads every map's object rows and every enemy kind's record once at
start. The mod changes the chest rows' item, the enemy records' three drop
items and the item table's prices before the first map is set up, and gives
already-armed, unopened chests of a loaded save their new item.

## VR mode

Tick **VR (OpenXR)** in the launcher's *Display / Camera / VR* group, or start
the game with `-vr` (in Steam's launch options after `%command%`) for one
launch. Pick **Life size scale** (stand in the world behind Parin), **Diorama
scale** (the level as a tabletop model in front of you) or **First person**
(see through Parin's eyes). VR is off by default, except on a
[Steam Frame](#steam-frame), and nothing VR-related runs when it is off.

Start your OpenXR runtime (SteamVR, or Monado/WiVRn, for example via Envision)
before or after the game; the mod launches its small OpenXR host
(`GuruminVR\gurumin_vr_host.exe`) and reconnects if the runtime starts later.

| Action | Gamepad | VR controllers |
|---|---|---|
| Move Parin (relative to where you look) | Left stick | Left stick |
| Turn the camera rig around Parin | Right stick left/right | Right stick left/right |
| Raise / lower the rig | Right stick up/down | Right stick up/down |
| Recenter | Tap both stick clicks | Tap both stick clicks |
| In-game settings | Hold both stick clicks | Hold both stick clicks |
| Game buttons | As configured in the launcher | A/B/X/Y, grips = LB/RB, triggers = LT/RT, left menu = Start, right menu = Back |
| Attack (second button) | — | Left grip, instead of LB (`VRLeftBumperAttack=0` keeps LB) |

The HUD floats in front of you and follows your head with a soft lag; menus,
the title and loading screens appear on a larger virtual screen. Both eyes are
rendered in a single pass of the game's scene. Advanced options (scale, rig
distance and height, snap turning, eye size limit, HUD size) are listed in
`GuruminModern.ini`.

**Speedrun and progress in VR.** Hold both stick clicks to open settings.
Choose *Speedrun timer*, *Ghost Parin*, *Collection tracker*, *Play statistics*
or *Rank meter*. With collection or statistics enabled, choose *Show / hide
progress* to toggle the larger F8 panel. When a panel extends into the palm
HUD area the full HUD stays in front of you. FXAA filters each eye separately
and leaves the floating panels sharp.

Update `d3d9.dll` and the entire `GuruminVR` folder together. The game and
host now exchange the runtime's eye size limits. Head tracking and the VR
rig control the view, and OpenXR controls frame pacing. Desktop free camera,
wheel zoom and frame cap settings remain specific to flat play.

### First person

Your head is Parin's: you look around freely, the left stick walks her where
you look, and the right stick snap-turns you in 30° steps (*First-person turn*
in *More graphics and VR settings* switches to *Smooth*, `VRFirstPersonSnapTurn=0`;
`VRSmoothTurnSpeed` sets 45 to 270 degrees per second).

- Parin faces where you look, so attacks go there and the stick strafes;
  pulling it back lets her turn to walk away, and GUARD while moving dodges
  in the stick's direction (`VRFirstPersonDodge=0`, `VRFirstPersonStrafe=0`,
  `VRFirstPersonTurnParin=0` change this).
- You can lean and look around within 20 cm of her body; step further and the
  room moves with you, so the view stays with her and out of walls
  (`VRFirstPersonLeash`, in metres; 0 removes the limit). Entering an area,
  respawning or leaving a scripted scene puts the view back on her.
- Hold the right stick straight up or down to change your eye height, saved as
  `VRFirstPersonHeight` (game units above her feet, about 100 per metre).
- Parin and her equipment are hidden from your eyes except her drill; her
  shadow stays (`VRFirstPersonHideParin`: 0 shows all of her, 1 hides only her
  head).
- During play the map and money counters sit on your left palm: turn your
  wrist palm up to read them (*First-person wrist HUD* picks the left or right
  palm or off, `VRPalmHud`; `VRPalmWidth` sets the width, 0.32 m).
- The HUD panel leaves out the Menu button corner; menus, dialogue and shop
  boxes that reach into the corners show the whole HUD as before.
- Bubbles and icons over enemies and the current target, and speech popups over
  characters, are drawn at the character in both eyes (`VRWorldMarkers=0`
  keeps them on the panel).
- Scripted scenes switch to the life-size third-person view and return to her
  eyes when gameplay resumes (`VRFirstPersonCutscenes=1` stays in her eyes).

### VR notes

- Screen fades and the iris transition darken your whole view; cinematic
  letterbox bars are left out.
- The camera rig never moves on its own to avoid walls, so in tight rooms you
  may see through a wall until you turn the rig.
- The game keeps running when its window is not focused. The desktop window is
  not updated in VR (a covered window would be throttled by the compositor and
  slow the game); `VRDesktopMirror=1` mirrors the eyes there.
- The eyes clip much closer than the game's camera (`VRNearPlane`, 5 game units
  instead of 20) and use a 24-bit depth buffer (`VRDepth24`). Large scenery
  beside or behind your head stays drawn, and map meshes are not cut down to
  the flat screen's view cone. Grass and other chunked map meshes are drawn
  for each eye.
- Water reflections are rendered once, from the centre of your head.
- Linux / Proton: use DXVK (the Proton default), which Proton's OpenXR bridge
  needs. If the game cannot find Monado/WiVRn, add
  `PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1` before `%command%`, for example
  `PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1 WINEDLLOVERRIDES="d3d9=n,b" %command%`. Eye images reach the runtime without a CPU copy under Proton;
  native Windows D3D9 cannot share them, so Windows uses a slower CPU copy
  (lower the per-eye resolution if the frame rate suffers).

### Steam Frame

Gurumin runs on the Steam Frame itself (the Windows game through Proton), and
the mod starts it in VR there by default.

1. Install Gurumin on the Frame from your Steam library.
2. On the Frame, switch to **Desktop** (the **+** launcher), download the
   release ZIP in the browser and open it in **Dolphin**.
3. Copy the contents of the ZIP's release folder (including `GuruminVR`) into
   the game folder: in Steam, **Gurumin → Manage → Browse local files**. No
   launch options or installer are needed.
4. Back in the headset, start Gurumin and pick **Skip Configuration and Play**
   (or **Play**, then **Start Game** in the settings window). The game appears
   behind the Steam menu; close the menu to play.

| Action | Steam Frame controllers |
|---|---|
| Move Parin (relative to where you look) | Left stick |
| Turn / raise the camera rig | Right stick |
| A / B / X / Y | A / B / X / Y (right controller) |
| Start (pause menu) / Back | Menu (right) / View (left) |
| D-pad | D-pad (left controller) |
| LB / RB | Bumpers or grips; the left ones attack instead of LB (`VRLeftBumperAttack`) |
| LT / RT | Triggers |
| Recenter | Tap both stick clicks |
| In-game settings | Hold both stick clicks |

To play flat on the Frame for one launch, add `-novr` to Gurumin's launch
options; to stay flat, untick **VR (OpenXR)** or set `VREnabled=0`.

## Compatibility and limitations

- This release targets version 1.4: the Steam `game.exe` (build 603361) and the
  GOG `gurumin.exe` (the same code without the Steam API). Other retail
  executables, such as the older GOG 1.2 release with `APP.dll`, start without
  the mod's features.
- On GOG, features tied to Steam (Steam Input, the Steam on-screen keyboard
  for name entry in VR) are absent. VR mode and the separate PSP Outfits mod
  have not been tested on GOG.
- High resolutions are limited by GPU texture limits and memory; requests the
  GPU cannot meet fall back to desktop windowed output.
- FXAA is spatial anti-aliasing. HUD text and menus are outside it; markers
  already rendered into the scene are included. Effects the mod does not
  handle keep the game's own shaders and sampling.
- The game stays a 30 Hz simulation; interpolation smooths rendering rather
  than changing the game's tick rate.
- The free camera can look odd in places the game was not designed for.

## Build and tests

Build the x86 D3D9 proxy with MinGW-w64 GCC/G++:

```sh
./build.sh
python3 -m unittest discover -s tests -p '*_test.py'
python3 tools/package.py
```

The packager builds the x64 Windows launcher and downloads the official Python
embeddable runtime with a pinned SHA-256. It writes one Windows/Linux ZIP and
`SHA256SUMS` under `release/`. The precompiled FXAA shader bytecode is checked
in; `tools/compile_edge_aa.sh` rebuilds it with Microsoft's `d3dcompiler_43.dll`
(on Windows, or in a Wine prefix with the native DLL installed: Wine's built-in
compiler writes bytecode that Windows' Direct3D 9 rejects).

For a Linux simulation, start Monado with `SIMULATED_ENABLE=1` and follow
the build and run commands in `tests/monado_smoke.cpp`. It checks the three
camera modes against live stereo poses and submits a projection and quad
through Khronos hello_xr. This test runs independently of the Windows host.
The D3D9 fixture in `tests/antialias_test.cpp` checks eye isolation, HUD
placement, coverage alpha and graphics state restoration.

Integration tests against the stock executable need your own game files:

```sh
GURUMIN_STOCK_DIR='/path/to/Gurumin A Monstrous Adventure' python3 tests/install_test.py
```

The fixture accepts stock executables or verified `.guruminfix-original`
sidecars, works on temporary copies and never changes the live installation.
The C++ tests are under `tests/` (build lines at the top of each file):
`settings_test.cpp` covers the pure rules, `ghost_test.cpp` the ghost
recording format and playback, `randomizer_test.cpp` the randomizer
rules, `outfit_colour_test.cpp` the outfit colours, `rank_meter_test.cpp` the rank meter, `collection_test.cpp` the collection
tracker and play statistics rules, `outfits_test.cpp` the `outfit.ini`
rules, `native_render_test.cpp` runs the proxy with a fake game image under
Windows or Wine, and `mod_files_test.cpp` runs the mod files code on real
folders, PSP voice folders included. `MODLOG.md` has the reverse-engineering and validation notes.

### GOG addresses

The sources use the Steam build's addresses. `src/gog_addresses.hpp` maps each
one to the GOG build, and `gameAddress()` in `src/display.cpp` looks them up when
the GOG build is running. When code gains a new game address, regenerate the
table from your own copies of both executables (needs `pip install pefile capstone`):

```sh
GURUMIN_STEAM_EXE='/path/to/Steam/game.exe' GURUMIN_GOG_EXE='/path/to/GOG/gurumin.exe' \
  python3 tools/gog/make_address_table.py
```

It matches every address it finds in `src/` by the surrounding code or data and
stops on any address it cannot place. `tests/game_build_test.cpp` checks the
table. A game address the table lacks is written to `GuruminModern.log` as
"GOG build: no address for Steam RVA ...". Write a table row or field as the
table's address plus an offset (`game<int>(Table, row * size)`), so that only
the table address needs a GOG entry.

### Unattended in-game tests

`tools/autotest.ps1` runs the game from a test script with nobody at the
keyboard (the screen may be locked) and puts the game folder back afterwards:

```powershell
powershell -ExecutionPolicy Bypass -File tools\autotest.ps1 -GameDir 'D:\Games\Gurumin' -Script tests\autotest\gameplay.txt
python tools\contact_sheet.py build\autotest\<run>
```

The runner copies `dist\d3d9.dll` into the game folder, starts `gurumin.exe`,
presses *Start Game* and waits for the script to finish. It backs up
`d3d9.dll`, `GuruminModern.ini`, `GuruminModern.log`, `config.ini` and
`system.sav` first and restores them afterwards, checking their hashes.
`-Ini Key=Value` changes mod settings for one run, and `-Extra <folder>` copies
files such as a texture pack into the game folder for the run only.

The mod reads the script named by the `GURUMIN_AUTOTEST` environment variable
and plays it through the game's own pad input, saving the frames it asks for as
PNG files and logging map changes; none of this runs without the variable.
Commands: `wait`, `press`, `hold`, `stick`, `shot`, `until map`, `until mode`,
`log`, `unicode-menu` (the built-in Unicode test labels) and `quit` (see
`src/autotest_script.hpp`). `tests/autotest/` has scripts for the title screen,
for loading the last save into gameplay, and `unicode_menu.txt`, which needs
`tests/autotest/characters.tsv` copied to `text\characters.tsv` in the game.

## Credits and license

Created by **ObeseCatLord**.
Costume looks, PSP costume voices, year-round seasonal outfits, language packs,
sharp text and translation support contributed by **Tenome** with Claude Code
assistance.
Implementation and reverse-engineering assistance: OpenAI Codex; design
reviews: Astra.
Original mod code is MIT licensed. MinHook, NVIDIA FXAA, the Khronos OpenXR
loader/headers, stb_vorbis and dr_flac keep their own licenses; the bundled Windows Python runtime
keeps the PSF license. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). No
generated art or audio is used. Gurumin and its game assets belong to their
respective owners.
