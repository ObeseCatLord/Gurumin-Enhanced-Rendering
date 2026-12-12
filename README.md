# Gurumin Enhanced Rendering

[![Gurumin Enhanced Rendering gameplay preview: ultrawide rendering, proportional HUD and free camera](docs/media/preview.gif)](https://github.com/ObeseCatLord/gurumin-enhanced-rendering/blob/main/docs/media/showcase.mp4)

[![Gurumin Enhanced Rendering VR preview: headset view in diorama scale](docs/media/vr-preview-house.gif)](https://github.com/ObeseCatLord/gurumin-enhanced-rendering/blob/main/docs/media/vr-showcase.mp4)

A rendering and camera mod for **Gurumin: A Monstrous Adventure**, Steam version
1.4. I don't know if this works on the GOG version.

[Download](https://github.com/ObeseCatLord/gurumin-enhanced-rendering/releases/latest)

> **Steam Frame: play Gurumin in VR, standalone on the headset.** Copy the mod
> into the game folder on your Frame and Gurumin starts in VR, using the Frame's
> own controllers, at the headset's recommended 1728×1728 per eye and 72 Hz.
> No launch options, no PC. [Steam Frame setup →](#steam-frame)

Also Consider:
These mods add the PSP only outfits to the PC version

[PSP Outfits English Voices](https://www.mediafire.com/file/njpt5i7l36fwwnp/Gurumin_PSP_Outfits_ENG.zip/file)

[PSP Outfits Japanese Voices](https://www.mediafire.com/file/cfdv3526znwlg8t/Gurumin_PSP_Outfits_JP.zip/file)

I recommend mods from [Tenome](https://github.com/Tenome/Gurumin-Modding) which include script fixes, Japanese voice acting, and other enhancements

TLDR:
- Install a fresh copy of Gurumin
- Install the [Enhanced Rendering Mod](https://github.com/ObeseCatLord/Gurumin-Enhanced-Rendering/releases)
- Install the PSP Outfits ([JP](https://www.mediafire.com/file/cfdv3526znwlg8t/Gurumin_PSP_Outfits_JP.zip/file) or [EN](https://www.mediafire.com/file/njpt5i7l36fwwnp/Gurumin_PSP_Outfits_ENG.zip/file))
- Install the [Script Fixes](https://github.com/Tenome/Gurumin-Modding/releases)
- Play the game

## Features

- Actual higher internal rendering resolution, including hor+ ultrawide
- Interpolates animations and everything for higher than 30 Hz framerates else while gameplay keeps its original 30 Hz simulation.
- Right stick free camera as an option. The game isn't made with it in mind, can look weird in town
- Higher Resolution Shadows, with optional soft edges
- FXAA
- Supersampling (150% or 200% render scale) for real anti-aliasing on fast GPUs
- Optional third person stable VR support at either life size or diorama scales
- Steam Frame support for VR play
- HD texture packs: replace any texture with a larger image, plus an export of
  every game texture sorted by character, enemy, map and type with an HTML index
- Mod files: scripts, models, music and other game files in a `mod` folder are
  loaded instead of the game's own, so mods install without overwriting anything
- Costume look (transmog): Parin can wear any unlocked costume's look while
  keeping the stats and abilities of the costume she has equipped
- Costume voices from the PSP version for the Kimono, Nurse, Work Uniform,
  Workout Gear, Leopard and Swimsuit costumes and the PSP outfits

## Install — copy into the game folder

Extract the ZIP and copy the contents of its single release folder into the
Gurumin game directory, next to `gurumin.exe`. Windows needs no installer.
Updates preserve your existing settings. The same ZIP works on Windows and Linux.

You can use the optional installer to automatically find and install the mod for you, if you are too lazy to drag & drop it
On Linux/Steam Deck, set this per-game Steam launch option once:

```text
WINEDLLOVERRIDES="d3d9=n,b" %command%
```

The optional Linux installer can do this automatically. Close Steam while it
updates that setting. If you already use other launch options, the installer
preserves supported wrappers, arguments and other DLL overrides.

If the separate PSP outfits mod is also installed, retain both overrides:

```text
WINEDLLOVERRIDES="d3d9=n,b;dinput8=n,b" %command%
```

### Configure the game

Start Gurumin normally through Steam. Open **Graphics / Audio** in the game's
settings window and choose your resolution, cap and camera settings. **More
settings** provides shadow resolution, AA and texture filtering. Choose **Start
Game** or **Close** to save; Cancel/Escape discard changes. Restart to apply.

The original **Filtering** dropdown includes anisotropic levels through **16×**.
Requests are limited to the GPU's supported maximum. Set **World textures** to
**Native filtering** to use it; **Nearest (pixelated)** overrides filtering for
the selected texture category.

**Parin's costume look** (also under **More settings**) picks the costume model
Parin wears. The default, *Same as equipped*, keeps the game's behaviour. Any
other choice changes her model, her voice and her helmet rules: stats,
abilities and effects still follow the costume equipped in game. With the
Princess look, for example, Parin can wear the Crown over a Leopard Suit, and
the Princess lines play. Wardrobe changes keep showing the chosen look. A
costume that is not unlocked in your game shows the equipped costume instead;
the Kimono and Santa looks are offered all year. The PSP Samurai look holds its
sword (the drill keeps working as the drill). Popon is not offered, and an
equipped Popon or Samurai is never replaced, because the game finds extra parts
of their models by costume number. The PSP outfits are listed when their models
are installed (in `3ddata` by the PSP Outfits mod, or in `mod`).

**Seasonal outfits** (also under **More settings**) controls the Kimono and the
PSP Santa outfit. The game offers them in the closet only on their dates: the
Kimono on January 1–3, the Santa outfit on December 24 from 19:00 and on
December 25. *In the closet all year* offers both on every day (the Santa
outfit needs the PSP outfit files).

**PSP outfits without the PSP Outfits DLL.** When the PSP Outfits mod's
`dinput8.dll` is not in the game folder, this mod does its work: the closet
unlocks and closet flags of the PSP map script (the Script Fixes `map.itm`), the
check that takes off an outfit that is locked, out of season or missing its
files, the Samurai's sword (`spscop2.it3`) and its name, and the Santa outfit's
helmet rule. Only the outfit files are needed, for example in `mod\PSP Outfits`:

```
python tools/psp_outfits_to_mod.py Gurumin_PSP_Outfits_ENG.zip "<game folder>"
```

copies the zip's models there and its voices into `PSP Voices English` or
`PSP Voices Japanese` (by the zip's name; see PSP outfit voices below), and
leaves its `dinput8.dll` out. Run it for both zips to have both languages. It
also leaves out the zip's `bin\map.itm`, because a copy in `mod` would replace
the game folder's script, which may be newer (Script Fixes). Add `--with-map`
when the game folder still has the original `map.itm`. With
the DLL in the game folder, the DLL keeps doing this work as before.

**Custom outfits.** An `outfit.ini` anywhere in a mod folder adds an outfit
(numbers 19 to 63) or changes a PSP outfit (13 to 18). One file per outfit;
put it in a folder with the outfit's files:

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
`GuruminModern.ini` (the launcher list shows the game's and PSP outfits). The
model loads when it exists, and stats and effects follow the equipped costume as
with every look. A map script can also equip one with `KaguTest(20070, <Number>)`;
without the PSP Outfits DLL, an outfit number whose `outfit.ini` or model is
missing is taken off again at the next model load, so a save never loads a model
that is not there.
`GuruminModern.log` lists each outfit file read and why one is not used.

**Text font** (also under **More settings**) draws the dialogue boxes, speech
bubbles, menus and subtitles with a TrueType font at your screen resolution
instead of the game's 17-pixel bitmap font, which turns blocky when scaled to
1080p or 4K. *MS PGothic (sharp)* keeps the original look (the bitmap font was
made from it), only crisp. The list starts with a few common fonts and then
offers every other TrueType or OpenType font installed in Windows. To use a font
without installing it, make a `fonts` folder next to `gurumin.exe` and put its
`.ttf`, `.otf` or `.ttc` files there; the mod loads them for the game only and
they appear in the list under their family name. Latin fonts are usually
narrower, so their letters are spaced out (within limits) to keep every line
where the game puts it. A font must have the letters the game's text uses;
Latin-only fonts get plain ASCII instead of the full-width forms. The game's
layout, line breaks and colours do not change. INI keys: `SharpText`,
`SharpTextFont` (a font family name), `SharpTextBold`. Only the characters the
game's text can hold (Shift-JIS) are drawn.

**In-game settings.** Press **F9** or click both sticks to open the panel.
In VR, hold both stick clicks to open the panel in the headset. A quick tap
recenters. In-game settings include shadow edges, texture filtering, and
sharp text size and edge. Flat mode also exposes FXAA and free camera options.
*Save as defaults* writes them to `GuruminModern.ini`. While the panel is
open the game ignores the keyboard and pad (it keeps running, so open it
somewhere safe). Settings that need a restart stay in the launcher.

**Translations beyond Shift-JIS.** The game's text is Shift-JIS, which lacks
letters such as ñ, ü, ß, ł or ő. A translation can still use them: each such
character is written as an unassigned Shift-JIS code, and `text\characters.tsv`
next to `gurumin.exe` (UTF-8, one `<code in hex><TAB><character>` line each)
tells the mod which character each code stands for. The mod draws those
characters into the game's own font when it loads, so they work with the
original bitmap font and with sharp text, and the game's layout uses their real
widths. Scripts left as UTF-8 text in a language pack and `menus.tsv` get
their codes from the mod itself (see "Adding a new translation");
`tools/unicode_text.py encode translated.txt game.txt --map characters.tsv`
does the same for encoded files and keeps the map up to date (`decode` goes
back). Up to 628 extra characters fit, enough for alphabetic
scripts; Hangul does not fit.

**Text size** and **Text edge** (also under **More settings**) adjust sharp
fonts: the letters can be drawn at 90% to 120% of the original size (the lines
stay where the game puts them), and thin Latin fonts read better with a black
*Outline* or *Drop shadow* behind light text. INI keys: `SharpTextSize` (90,
100, 110 or 120), `SharpTextEdge` (0 none, 1 outline, 2 drop shadow).

**Supersampling** (also under **More settings**) renders the game at 150% or
200% of the window size and scales each frame down to it, which smooths edges,
thin lines and shimmering detail far better than FXAA. At 200% a 1080p window
is rendered at 4K, so it needs a fast GPU. It works in a window or borderless;
with exclusive fullscreen selected, the game opens as a borderless window of the
same size instead. VR ignores this setting and uses the OpenXR runtime's
recommended eye resolution, subject to the game’s safety cap. Set VR
resolution in SteamVR or your OpenXR runtime. INI key: `RenderScale` (100, 150 or 200).

**Shadow edges** (also under **More settings**) softens the characters'
shadows: *Soft* and *Softer* blur each shadow before the game projects it onto
the ground, so its outline fades instead of showing hard steps. The cost is
small and does not grow with the shadow resolution. INI key: `ShadowSoftness`
(0 sharp, 1 soft, 2 softer).

**HD textures** (also under **More settings**) replace the game's textures with
your own images. Each folder in `textures` next to `gurumin.exe` is a texture
pack; a PNG or JPEG in it (in any sub-folder) replaces the game texture of the
same name, so `textures\MyPack\char02b2.png` replaces Parin's `char02b2.iti`.
Replacements can be larger than the originals (2x, 4x, ...) and are kept in
32-bit colour with mipmaps. Missing, corrupt, oversized, or unsupported
replacements fall back to the original texture. Choose **Off** to use the
original textures everywhere. To see what there is
to replace, pick *Texture packs + export game textures* and start the game
once: `textures\_export` then holds every texture as PNG, sorted into folders by
character (Parin, Kuruto, Pepper, ...), enemy, boss, map area, effects,
interface and so on, and `textures\_export\index.html` shows them all with the
models that use each one and a filter box. A few textures are packed in a format
only the game can decode; they are exported when the game first loads them.
Copy the ones you want into your pack folder and edit them there. INI keys:
`Textures` (0 off, 1 packs, 2 packs + export) and `TexturePacks` (pack folders
in order of priority, comma-separated; `*` = all, alphabetical).
`textures\README.txt` is written on the first start with the same notes.

**Mod files** (also under **More settings**) load files from a `mod` folder next
to `gurumin.exe` instead of the game's own files, so a mod installs without
overwriting anything: `mod\Script Fix\bin\map.itm` replaces `bin\map.itm`,
`mod\Outfits\char02b13.it3` replaces `3ddata\char02b13.it3`. A file is matched
by its name alone (no two game files share a name), so sort the files into
folders as you like; delete a file to get the game's own back.
- Scripts and tables (`.itm`) and music (`.de2`) are checked the way the game
  checks them (`.itm` checksums, the name-keyed `.de2` header). A file that would
  fail, and make the game refuse it or close itself, is skipped and the game's
  own file is used; `GuruminModern.log` says which and why.
- Texture packs keep priority: a PNG in `textures\<pack>` replaces a texture's
  pixels after its `.iti` file is read, so it wins over an `.iti` in `mod`.
  PNG and JPEG images in `mod` are a texture pack of the lowest priority.
- `.txt`, `.ini`, `.md`, `.dll`, `.exe` and `.log` files and names starting with a
  dot are ignored, so a mod's readme can sit next to its files.
- Sub-folders are searched up to 16 levels deep. Linked folders (junctions and
  symbolic links) inside `mod` are not followed; list another folder in
  `ModFolders` instead.
- The PSP Outfits mod's models (`3ddata\char02b13.it3` to `char02b18.it3`,
  `spscop*.it3`), voices (`wav\pspv*.itm`) and `bin\map.itm` can go in `mod`;
  its `dinput8.dll` is optional (see *PSP outfits without the PSP Outfits DLL*).
  Other programs that read game files (such as that DLL) get the replacements too.
- `outfit.ini` files describe custom outfits (see *Custom outfits*).
- *mod folder + log opened files* writes `GuruminModern-files.log`: every file
  the game opens and the replacement it got, to find the name to replace.

INI keys: `ModFiles` (0 off, 1 on, 2 on and log) and `ModFolders` (folders next
to the game or full paths, comma-separated; the first wins when two have the
same file). `mod\README.txt` is written on the first start with the same notes.
The files the game opens before the launcher shows use the saved settings; a
change in the launcher applies to everything read after it.

**Languages.** Text and voices can each come from a language pack in
`languages\<Language>\text` and `languages\<Language>\voices` next to the game.
Pick them in the launcher (More settings, Language) or with F9 in the game:
voices change at once, text the next time the game starts (the game reads its
map script and font once). A pack holds the files that differ from the English
game; anything it lacks comes from the game, and a pack wins over `mod` files of
the same name. `tools/make_language_pack.py` builds one from another language's
install, for example the Japanese release:

```
python tools/make_language_pack.py --game <English game> --from <Japanese game> --language Japanese --script-fixes <English Script Fix bin\map.txt> --itm-tool <gurumin-decomp>\tools\itm_tool.py
```

It copies 126 text files (scripts, fonts, area title cards, speech balloons,
the opening video) and 1162 voice files. Pictures that are not the size of the
English one (the title screen, item icons, boss banners, story movies) stay
English, because the English `game.exe` draws them with its own layout; and with `--script-fixes` merges the English Script Fix
into the Japanese map script (`tools/port_script_fixes.py`), so the PSP outfits
and fixes stay; the lines the fixes add are in Japanese from
`tools/script_fix_japanese.tsv` (the PSP release's own lines where it has them),
except the cast interviews, which stay English. Menus and help text are built
into the English `game.exe` and stay English.

Ready-made patches for the Steam release (a folder laid out like the game, or a
flat folder of files) become packs with `--patch`, once per folder:

```
python tools/make_language_pack.py --game <English game> --patch "<Korean text>" --language Korean
python tools/make_language_pack.py --game <English game> --patch "<French PSP dub>" --language French
```

The tool matches files to the game's by name and leaves out readmes, spare
copies in the wrong folder (for example a second `map.itm` in `3ddata`) and
pictures of another size. A script you edit yourself (for example in the
gurumin-decomp tools' script editor) needs no tool: save the `.itm` anywhere
under `languages\<Language>\text`. Text must be Shift-JIS, which the game's font
draws, or use the codes of a font the pack brings (`ddfont8.dat`, as the Korean
patch does). A Simplified Chinese patch is in GBK: add `--encoding gbk --itm-tool
<gurumin-decomp tools/itm_tool.py>` and the tool turns its scripts into
Shift-JIS. Chinese characters Shift-JIS lacks (about 600 in the Steam patch) get
spare codes listed in the pack's `text\characters.tsv`, which the mod draws with
a Windows Chinese font (Microsoft YaHei, SimHei or SimSun).

**Adding a new translation (example: Spanish).** A translation is a folder of
translated game scripts; players only unzip it, no tools needed. Scripts can
stay as plain text: the mod encodes them when the game starts and gives letters
Shift-JIS lacks (á é í ó ú ñ ü ¿ ¡ and up to 628 others) codes of their own,
drawn into the game's font. To make one:

1. Open the script editor: the Dialogue tab of gurumin-decomp's mod tools
   (`GuruminModTools.exe` or `python tools/gurumin_tools_gui.py`). Set the game
   folder, tick **Save as a language pack**, type `Spanish` under Language and
   press **Load**. It lists every dialogue line, choice, name and cutscene
   subtitle with a preview in the game's font.
2. Translate and press **Save**. The tool writes the changed scripts as UTF-8
   text into the game folder:

   ```
   languages\Spanish\text\bin\map.itm.txt        (dialogue, choices, names)
   languages\Spanish\text\3ddata\open1_1.itm.txt (cutscene subtitles, one file per scene)
   ```

   Keep lines about as long as the English ones (the preview's red line marks
   the longest line in the game); the game breaks lines where the script does.
   Without the tool, any text editor works on a script decoded with
   gurumin-decomp's `tools/itm_tool.py decode` (`map.txt` or `map.itm.txt`):
   translate only the strings in `Message(...)` and `SelText(...)` and the
   subtitle field of `##0123,ZIM,<text>,...` lines, and save as UTF-8. Write a
   comma in a subtitle as `^` (the fields are separated by commas; the editor
   does this for you). Text
   that is not UTF-8 is read as Shift-JIS, and an encoded `.itm` in the same
   place also works (a `.itm.txt` beside it wins).
3. Translate the menus (optional). The menus, help lines and messages built
   into `game.exe` come from `languages\Spanish\text\menus.tsv`, one
   `English<TAB>translation` line each, saved as UTF-8. Make the list of all
   189 lines with:

   ```
   python tools/menu_strings.py "<game>\game.exe" menus.tsv
   ```

   Fill in the second column (lines left empty stay English; run the tool again
   on the same file after an update to add new lines and keep yours). Labels in
   a box of fixed width (Name, Difficulty) should stay about as long as the
   English.
4. The pack is then:

   ```
   languages\Spanish\text\bin\map.itm.txt
   languages\Spanish\text\3ddata\open1_1.itm.txt   (and the other cutscene scripts)
   languages\Spanish\text\menus.tsv                 (optional: the menus)
   languages\Spanish\voices\                       (optional: a dub, wav\*.itm names)
   ```

   `GuruminModern.log` lists each script the mod encoded, and any letter it had
   no code left for.

5. Pick Spanish in the launcher (More settings, Language, Text language) and
   play. Files the pack lacks stay English, so a pack can be translated a bit
   at a time. To share it, zip the `languages\Spanish` folder; players unzip it
   into the game folder and pick it the same way.

Lines that appear in Windows message boxes (Warning, Confirm, the graphics
level names) show garbled when translated, unless Windows uses Japanese for
non-Unicode programs; leave those English. Pictures with
words (title cards, speech balloons) can be translated too if they keep the
English picture's size. A translation already made as a patch for the Steam
release becomes a pack with `make_language_pack.py --patch`, as above.

**Videos.** The opening (`3ddata\op.avi`) and the two credits videos
(`be.avi`, `ed.avi`) show in game: the game decodes them but never draws them,
so the DLL draws each frame full screen, letterboxed. They need no codec: the
DLL gives DirectShow Windows' own MPEG-4 decoder (the `Mpeg4s Decoder DMO`),
also for `be.avi` and `ed.avi`, whose `FMP4` tag Windows would not match by
itself. `GuruminModern.log` names the filters each video opened with.

**HD movies.** `.mmv` movies (map backgrounds, title cards, `logo.mmv`) made at
exactly 2x or 4x their original width and height play at the original size on
screen with the extra detail. Make them with the gurumin-decomp tools
(`tools/mmv_tool.py encode <frames> <out.mmv> --template <original.mmv>`, or the
Movies tab of `gurumin_tools_gui.py`) and put them in `mod`. The movie marks
itself as HD in its palette's spare bytes; without this DLL the game would draw
it 2x or 4x too large.

**Costume voices** come from the PSP version and play as they did there, for
the costume Parin is drawn in: the Nurse, Swimsuit and Santa lines always, the
others with their helmet (Kimono with the Magic Hood, Work Uniform with the
Helmet, Workout Gear with the Headband, Leopard with the Headdress, Vampire with
the Vampire Kit, Samurai with the Samurai Helm, Princess with the Crown, Armor
with the Gas Mask, Witch with the Ribbon). The Leopard Suit now takes its
Headdress, and the Santa outfit refuses helmets as on the PSP. The voice files
for the PC costumes ship with the game; the PSP outfit voices come with the PSP
Outfits mod. The mod adds their sound table rows when the game's map file lacks
them.

**Costume files.** Each costume's model is in `3ddata`, its voice files are in
`wav` and its rows are in the sound table of `bin\map.itm`. Lines 151–165 of the
sound table are Parin's attack and hurt lines. A costume's set replaces them
while she wears its helmet (or always, where no helmet is listed).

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

The voice sets of costumes 1–6 are the PC
game's own. Before this mod, the PC game never played the sets of costumes
7–12; the mod plays them with the PSP version's rules.

**Files needed for the PSP outfits.** Install the
PSP Outfits mod (English or Japanese voices, linked at the top of this page).
It brings these files, which this mod needs for costumes 13–18:

- `dinput8.dll` (the PSP Outfits mod itself: unlocks, the Samurai sword and
  the voice remap), in the game folder
- `3ddata\char02b13.it3` to `3ddata\char02b18.it3` (the six models)
- `3ddata\spscop2.it3` (the Samurai's sword, used in place of Popon's
  `spscop.it3`)
- `wav\pspv1331.itm` to `wav\pspv1420.itm` (90 voice files, 15 per outfit)

The sound table rows for the `pspv` files (rows 964–1053 of `bin\map.itm`) are
optional. The PSP Outfits mod's own `map.itm`, and Tenome's Script Fixes from
10.20.2026 on, include them. When the installed `map.itm` lacks them (older
Script Fixes builds), this mod adds them in memory at start-up. It adds the
rows for costumes 7–12 in the same way, into the empty rows from 1054 on, and
never changes `map.itm` on disk.

**PSP outfit voices** (More settings) chooses the voices of costumes 13–18:

- *PSP Outfits mod files* (default): the `pspv` files as installed (English or
  Japanese, whichever zip you installed). Without them, the English voice
  folder, then the Japanese one.
- *English (game files)*: the English PSP lines that ship unused with the Steam
  game (`vse28` Vampire, `vse24` Samurai, `vse25` Princess, `vse23` Armor,
  `vse29` Witch).
- *English PSP* or *Japanese PSP*: the `pspv` files in a `PSP Voices English`
  or `PSP Voices Japanese` folder anywhere in a mod folder, for example
  `mod\PSP Outfits\PSP Voices Japanese\wav\pspv1331.itm`. Keep both to switch
  between them; only the chosen folder is used. `tools/psp_outfits_to_mod.py`
  puts the ENG zip's voices in the English folder and the JP zip's in the
  Japanese one.

The Santa outfit's lines are on neither PSP disc, so it always uses the `pspv`
files. The costume look list marks costumes as "(locked)" once the
game has run with the mod and saved your unlocks. Without the PSP outfit files, costumes 13–18
are not offered as looks; costumes 0–12 work with the PC game's files alone.


## VR mode

Tick **VR (OpenXR)** in the launcher's *Display / Camera / VR* group, or start the
game with `-vr` (e.g. in Steam's launch options after `%command%`) to use VR for
that launch only. Pick **Life size scale** (stand in the world behind Parin),
**Diorama scale** (the level as a tabletop model in front of you) or
**First person** (see the world through Parin's eyes). VR is off by
default (except on a [Steam Frame](#steam-frame)) and nothing VR-related runs
when it is off.

Start your OpenXR runtime (SteamVR, or Monado/WiVRn e.g. via Envision) before or
after the game; the mod launches its small OpenXR host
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

### First person

With **First person** chosen, your head is Parin's: you look around freely,
the left stick walks her where you look, and there is no camera to steer: the
right stick snap-turns you in 30° steps (choose *Smooth* under *First-person
turn* in the launcher's *More graphics and VR settings*, or
`VRFirstPersonSnapTurn=0`; *Smooth turn speed* sets its speed,
`VRSmoothTurnSpeed`, 45 to 270 degrees per second). Parin always faces where you look, so attacks go where you are
looking and pushing the left stick sideways strafes; pulling it back lets her
turn to walk away, and holding GUARD while moving dodges in the stick's
direction (`VRFirstPersonDodge=0` keeps her facing where you look;
`VRFirstPersonStrafe=0` lets her turn toward where she walks,
`VRFirstPersonTurnParin=0` stops her turning with your head while standing).
You can lean and look around, but your view stays within 20 cm of her body:
step further in your room and the room moves with you instead, so the view
stays with her and out of walls (walking in your room does not walk her).
Entering an area, respawning or leaving a scripted scene starts the view on
her again (`VRFirstPersonLeash`, in metres; 0 removes the limit).
Hold the right stick straight up or
down to raise or lower your eye height; it is saved as `VRFirstPersonHeight`
(game units above her feet, about 100 per metre). Click both sticks to
recenter. Parin herself is hidden from your eyes except her drill, which you
see in her hand; her shadow stays (`VRFirstPersonHideParin`: 0 shows all of
her, 1 hides only her head).
Her equipment (hats, goggles) is hidden too. During play the map and money
counters leave the HUD panel and sit on your left palm: turn your wrist palm
up towards your eyes to read them (*First-person wrist HUD* in *More graphics
and VR settings* picks the left or right palm or turns it off, `VRPalmHud`;
`VRPalmWidth` sets its width, 0.32 m). The bubbles and icons the game shows
over enemies and over the current target, and the speech popups over
characters (an enemy's heart bubble), are drawn at the character, in both
eyes, rather than on the panel (`VRWorldMarkers`, 0 keeps them on the panel). The Menu button corner is left out; the top
of the HUD stays where it was, and menus, dialogue and shop boxes that reach
into those corners show the whole HUD as before.
Scripted scenes switch to the life-size third-person
view, so you still see what the scene shows, and you return to Parin's eyes
when gameplay resumes; set `VRFirstPersonCutscenes=1` to stay in her eyes.

The HUD floats in front of you and follows your head with a soft, trailing lag;
menus, the title and loading screens appear on a larger virtual screen.
Both eyes are rendered in a single pass of the game's scene. Advanced options
(scale, rig distance/height, snap turning, render scale, HUD size) are listed in
`GuruminModern.ini`.

Linux / Proton notes:
- Use DXVK (the Proton default); Proton's OpenXR bridge needs it.
- If the game cannot find Monado/WiVRn, add
  `PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1` before `%command%`, e.g.
  `PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1 WINEDLLOVERRIDES="d3d9=n,b" %command%`.
- Eye images go to the runtime without a CPU copy under Proton. Native Windows
  D3D9 cannot share them, so Windows uses a slower CPU copy (lower the
  per-eye resolution in the OpenXR runtime if frame rate suffers).

Screen fades and the iris transition darken your whole view in both eyes;
cinematic letterbox bars are left out in VR. The camera rig never moves on its
own to avoid walls, so in tight rooms you may see through a wall until you turn
the rig with the right stick.

The game keeps running when its window is not focused. While VR is active the
desktop window is not updated (a covered window would be throttled by the
compositor and slow the game); set `VRDesktopMirror=1` to mirror the eyes there.

The eyes clip much closer than the game's own camera (`VRNearPlane`, 5 game
units instead of 20), so a wall you walk up to stays solid, and use a 24-bit
depth buffer to keep distant surfaces stable (`VRDepth24`). Large pieces of
scenery centred beside or behind your head stay drawn while part of them is
in view, and the map and scenery meshes are no longer cut down to the narrow
cone the game draws for the flat screen. Grass and other chunked map meshes
are drawn for each eye.

VR limitations: water reflections are rendered once, from the centre of your
head, rather than per eye.

### Steam Frame

Gurumin runs on the Steam Frame itself (the Windows game through Proton), and
the mod starts it in VR there by default. On any other device VR stays off
unless you enable it.

1. Install Gurumin on the Frame from your Steam library.
2. On the Frame, switch to **Desktop** (the **+** launcher), download the
   release ZIP in the browser, and open it in **Dolphin**.
3. Copy the contents of the ZIP's release folder (including `GuruminVR`) into
   the game folder: in Steam, **Gurumin → Manage → Browse local files**.
   No launch options or installer are needed on the Frame.
4. Back in the headset, start Gurumin and pick **Skip Configuration and Play**
   (or **Play**, then **Start Game** in the settings window). The game appears
   behind the Steam menu; close the menu to start playing.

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
options; to keep it flat, untick **VR (OpenXR)** in the settings window or set
`VREnabled=0` in `GuruminModern.ini`.

## Compatibility and limitations

- This release targets Steam 1.4/build 603361, not every retail executable.
- High resolutions are subject to GPU texture limits and memory availability;
  unsupported output/resource requests fall back to desktop windowed output.
- FXAA is spatial AA. HUD text and menus are outside the gameplay filter;
  world-space markers already rendered into the scene are included. Unsupported
  native effect paths retain their native shader and sampling behavior.
- **Out of town only** is enabled by default. With Free camera enabled, this
  keeps the native camera in the main town outdoors; rooms, shops and outdoor
  dungeons still allow freecam. Turn it off to orbit around the town camera
  anchors too. Movement follows the rotated view while town freecam is active.
  **Free camera** itself remains off by default; **Invert X** remains on.
- **Camera distance**: with Free camera enabled, zoom in and out with
  PageUp/PageDown or Ctrl+mouse wheel, with or without a gamepad. The plain
  wheel zooms too when the game's own *Rotate Camera With Wheel* option is off
  (launcher, Keyboard & Mouse). The distance stays where you leave it and is
  saved as `CameraDistance` in `GuruminModern.ini`; walls stop a zoomed-out
  camera. Set `CameraStickZoom=1` to make right stick up/down zoom instead of
  raising and lowering the camera, so its height stays fixed. Keys and wheel
  behaviour: `CameraZoomInKey`, `CameraZoomOutKey`, `CameraWheelZoom`.
- The game remains a 30 Hz simulation; interpolation smooths rendering rather
  than converting its entire gameplay and animation system to a new tick rate.

## Build and tests

Build the x86 D3D9 proxy using MinGW-w64 GCC/G++:

```sh
./build.sh
python3 -m unittest discover -s tests -p '*_test.py'
python3 tools/package.py
```

The packager builds the x64 Windows launcher and downloads the official Python
embeddable runtime with a pinned SHA-256. It creates one Windows/Linux ZIP and
`SHA256SUMS` under `release/`. Existing precompiled, mod-owned FXAA shader bytecode
is checked in; `tools/compile_edge_aa.sh` rebuilds it in an explicit Wine prefix.

Stock-executable integration tests require your own game files:

```sh
GURUMIN_STOCK_DIR='/path/to/Gurumin A Monstrous Adventure' python3 tests/install_test.py
```

The fixture accepts stock executables or verified `.guruminfix-original` sidecars.
It creates temporary copies and never changes the live installation. The C++
portable tests are under `tests/` (`outfits_test.cpp` covers the `outfit.ini`
rules); `native_render_test.cpp` exercises the actual
proxy with a fake game image under Windows or Wine, and `mod_files_test.cpp` runs
the mod files code on real folders, PSP voice folders included (build lines at
the top of each file). See `MODLOG.md` for
reverse-engineering and validation notes.

### Unattended in-game tests

`tools/autotest.ps1` runs the game from a test script without anyone at the
keyboard (the screen may even be locked) and puts the game folder back
afterwards:

```powershell
powershell -ExecutionPolicy Bypass -File tools\autotest.ps1 -GameDir 'D:\Games\Gurumin' -Script tests\autotest\gameplay.txt
python tools\contact_sheet.py build\autotest\<run>
```

The runner copies `dist\d3d9.dll` into the game folder, starts `gurumin.exe`,
presses *Start Game* and waits for the script to finish. It backs up
`d3d9.dll`, `GuruminModern.ini`, `GuruminModern.log`, `config.ini` and
`system.sav` first and restores them afterwards, checking their hashes.
`-Ini Key=Value` changes mod settings for one run, and `-Extra <folder>` copies
files such as a texture pack into the game folder for the run only. The mod
reads the script named by the `GURUMIN_AUTOTEST` environment variable and plays
it through the game's own pad input. It saves the frames the script asks for as
PNG files and logs the map changes; nothing of this runs without the variable.
Commands: `wait`, `press`, `hold`, `stick`, `shot`, `until map`, `until mode`,
`log`, `unicode-menu` (the built-in Unicode test labels) and `quit` (see
`src/autotest_script.hpp`). `tests/autotest/` has scripts for the title screen,
for loading the last save into gameplay, and `unicode_menu.txt`, which needs
`tests/autotest/characters.tsv` copied to `text\characters.tsv` in the game.

## Credits and license

Created by **ObeseCatLord**.
Costume looks, PSP costume voices and year-round seasonal outfits contributed
by **Tenome** with Claude Code assistance.
Implementation and reverse-engineering assistance: OpenAI Codex; design reviews: Astra.
Original mod code is MIT licensed. MinHook, NVIDIA FXAA and the Khronos OpenXR
loader/headers retain their respective licenses; the bundled Windows Python runtime retains the PSF license. See
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). No generated art/audio is used.
Gurumin and its game assets belong to their respective owners.
