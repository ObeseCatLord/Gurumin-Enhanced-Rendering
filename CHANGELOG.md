# Changelog

## Unreleased

**VR**

- Gamepad input no longer sticks to, or fights with, the VR controllers.
- First person: without a tracked controller the map and money stay on the HUD
  panel instead of disappearing.
- Closing VR from SteamVR no longer starts SteamVR again. The game goes on
  flat. A VR helper that stops unexpectedly is noticed at once.
- An eye size too large for the runtime no longer restarts the VR helper over
  and over. The right size is used at the next start.
- Short lock misses no longer flash black or lose the shared images.

**Settings, mods and languages**

- The installer no longer writes the resolution into `VRPalmWidth` and
  `VRDioramaHeight`. Values damaged that way are ignored.
- *Reset* keeps the settings the launcher does not show (camera speeds, zoom
  keys, texture packs, mod order) and leaves VR on for the Steam Frame.
- Long mod lists are no longer cut in the middle of a name (8 times the room).
- A language or ghost whose files are missing stays selected in More settings.
- Changing mods in the launcher reloads outfits. Folder and file names that the
  system's code page lacks no longer become unusable paths. Saves, `.tsv` and
  `.ghost` files in a mod are ignored.
- With one track in several formats, the first mod always wins.
- `menus.tsv` lines that are not menu texts are skipped. Translating them could
  break the game.
- Letters added to the game's own font are drawn correctly.
- A damaged WAV file no longer freezes the game.

**Gameplay extras**

- Speedrun timer: the run now also ends with the game's voices off (Steam).
  Best times and ghosts survive a full disk or a crash while saving.
- Switching Ghost Parin on in the middle of a run no longer records a false
  best run. Damaged ghost files are read up to the damage.
- Play statistics count only while they are switched on.
- Damage settings apply after the game's own rules, so *one hit* also works
  with the Swimsuit and guard items.

**Graphics**

- Models made of several parts no longer jitter with smooth motion.
- Memory use stays level in long sessions, and large texture packs stop loading
  before the 32-bit game runs out of memory.
- A failed texture export or HD movie texture no longer ends the game or
  scrambles the picture. Exiting with FXAA on is safe.

**Tools**

- `menu_strings.py` and `psp_outfits_to_mod.py` accept the GOG game folder, and
  the download includes `psp_music.py`.

## 1.23.0 — 2026-12-16

- **Outfit voices.** Combine English and Japanese PSP downloads in one mod.
  Voices follow your selected language by default, with per-line fallback.
  Custom mods can supply localized lines and editable scene scripts.
- **Setup and builds.** Updated the outfit and language pack links and
  fixed a missing header in the VR antialiasing test. Thanks to Tenome (#13).

- **VR resolution.** VR follows the eye size recommended by SteamVR or the
  active OpenXR runtime. The launcher disables desktop supersampling for
  VR and keeps the saved percentage for flat play.

## 1.22.0 — 2026-12-14

- **VR speedrun and progress.** Use the timer, Ghost Parin, collection
  tracker, statistics and live rank meter in the headset. Hold both stick
  clicks to open settings and choose *Show / hide progress* for the F8 panel.
- **VR graphics.** FXAA works on each eye separately. Supersampling uses
  the OpenXR recommendation and respects the runtime and game size limits.
  Start your runtime before the game for supersampling.
- **Installation.** Replace `d3d9.dll` and the `GuruminVR`
  folder together because the game and host share a new memory layout.

## 1.21.1 — 2026-12-14

- **FXAA works on Windows.** Windows' Direct3D 9 rejected the FXAA shaders
  from the previous release. The shaders compiled with Microsoft’s compiler
  restore the *Anti-aliasing* setting on Windows.

## 1.21.0 — 2026-12-14

- **Shared ghost playback.** Blocks that declare more data than the recording
  format permits are rejected before decompression.

- **Outfit colours.** *Outfit colours* under *Parin's costumes* in More
  settings: rotate the hues of Parin's costume or make it pastel, vivid, dark
  or grey, or set your own hue, saturation and brightness in the INI. Her
  skin, face and hair keep their colour.
- **Live rank meter.** *Rank meter* under *Speedrun and progress* in More
  settings and the F9 menu: during a dungeon's time run, a panel shows the
  rank you would get now (C to S+++) and which parts earn their point:
  enemies, chests and jars, game overs, finding everything, time, damage and
  accuracy, against the dungeon's own goals.

## 1.20.0 — 2026-12-13

- **Ghost Parin.** *Ghost Parin* under *Speedrun* in More settings and the
  F9 menu: a see-through Parin replays your best finished run (or your last
  run until one finishes), either at the same run time (*Race the whole run*)
  or restarting with you at every area entry (*Race each area*). Runs are
  recorded in `speedrun\` while the timer runs, about 20 MB an hour.
- **Ghost racing.** Race another player's ghost: drop their `.ghost` file in
  `speedrun\ghosts` and pick it under *Race against*. On every area entry a
  panel shows how far ahead or behind the ghost you are.
- **Collection tracker.** *Collection* under *Speedrun and progress* in More settings and
  the F9 menu: chests opened in this area and overall, dungeons cleared, S
  ranks, and your best rank and time in the current dungeon, read from your
  save. Shown at each area entry or always.
- **Play statistics.** *Play statistics* under *Speedrun and progress*: lifetime counts of
  time playing, enemies defeated, chests opened, damage taken, game overs,
  extra lives, money earned and spent, areas entered and distance walked, in
  `stats\play statistics.ini`. F8 shows them with the collection in a larger
  panel. The tracker and the statistics panel are tested on Steam and GOG;
  the enemy, damage, money and chest counters are not yet seen in play.
- **Randomizer.** *Randomizer* under *Mutators* in More settings and the F9
  menu: from a seed (`RandomizerSeed`, 0 = the day's date), the snacks and
  oils of 50 chests trade places, ordinary enemies drop three random snacks,
  oils or coins, and prices range from 50% to 150%. Quest, medal, helmet and
  mystery bag chests never change. Tested on Steam and GOG that it applies
  (seed, 50 chests, 26 enemy kinds, prices); opening a shuffled chest and the
  new drops are not yet seen in play.

## 1.19.0 — 2026-12-13

- **Speedrun timer.** *Speedrun* in More settings and the F9 menu: a timer
  that starts when Parin's name is confirmed and ends at Pino's "great" line
  before the credits (speedrun.com Any% timing), with splits at every stage
  clear point or every area change, a comparison against your best run, and
  finished runs saved in `speedrun\`. `tools/livesplit/Gurumin.asl` is a
  LiveSplit autosplitter that follows it, also with the panel hidden. Tested
  on Steam and GOG from a new game into Tees Town (start, panel, hidden mode,
  the LiveSplit block); the clear splits and the end are not yet tested in a
  full run.
- **Mutators.** *Mutators* in More settings and the F9 menu: tiny or giant
  Parin (drawn size only), low or moon gravity, one-hit kills, and double or
  one-hit damage taken. Size and gravity are tested in game on Steam and GOG;
  the damage mutators are not yet tested against enemies. VR first person and
  the mutators now share one hook on the actor update (`actor_update.hpp`).

## 1.18.0 — 2026-12-13

- **GOG support.** The mod runs on the DRM-free GOG release (1.4,
  `gurumin.exe`) as well as on Steam. It recognises the build at start-up and
  translates its game addresses through a generated table
  (`src/gog_addresses.hpp`, `tools/gog/`). Tested on GOG: the launcher, the
  title and main menu, the sound test, and a new game through the opening
  into Tees Town at 1920×1080, with every hook installed. The optional installer finds the GOG install on Windows, accepts a GOG
  folder and leaves `gurumin.exe` unchanged. Steam-only parts (Steam Input and
  the Steam keyboard in VR name entry) are skipped on GOG.

## 1.17.0 — 2026-12-12

- **Mod manager.** *Manage mods...* under More settings lists the folders in
  `mod`: switch each one on or off, move it up or down (the higher mod wins
  when two have the same file) and read its `description.txt` or `readme.txt`.
  Files directly in `mod` win over all mods. Saved as `ModOrder` and `ModsOff`
  in `GuruminModern.ini`.
- **Mod file and language changes in the launcher apply at once.** The check
  that the game is the supported version read bytes the mod had already
  hooked, so changes made in the launcher only took effect at the next start.

## 1.16.1 — 2026-12-12

- **OGG and FLAC music files play.** Their decoded copies had names too long
  for the game's file opener (20 characters at most), so they played silence.
  Copies are now named like `bgm05-1a2b3c4d.wav`; old ones are removed when a
  track is decoded again.

## 1.16.0 — 2026-12-12

- **Sound test.** *Sound Settings* on the title screen has a new **Music**
  row. It opens a list of every track, drawn by the game's own menu code.
  Picking a track plays it, and going back restores the music. The three
  PSP-only tracks (`bgm16`, the cut Potato Ruins boss theme `bgm19`, and
  `bgm37`) play there once they are in a music pack;
  `tools/psp_music.py` makes them from your own PSP disc image.
- **Giga can be talked to in the developer room.** His body kept Parin too far
  away for the game's talk check; standing near him now shows "Talk" and runs
  his talk event (also through the Script Fix's talk point for him).

## 1.15.0 — 2026-12-12

- **Music packs.** `bgm05.ogg` (or `.flac`, `.mp3`, `.wav`) anywhere in `mod`
  plays instead of the game's `bgm\bgm05.de2`, at any sample rate, looping at
  its `LOOPSTART`/`LOOPEND` (or `LOOPLENGTH`) tags or a WAV `smpl` loop. OGG
  and FLAC files are decoded once into a `.music cache` folder beside them,
  because the game's own OGG player freezes the game. README *Music* lists
  which track plays where.

## 1.14.0 — 2026-12-12

- **Translations as plain text.** A language pack can hold its scripts as
  text: `text\bin\map.itm.txt` and `text\3ddata\<scene>.itm.txt`, as
  gurumin-decomp's script editor saves them in its new "Save as a language
  pack" mode (or `map.txt` from `itm_tool.py decode`). The mod encodes them
  when the game starts. UTF-8 text may use any letter: those Shift-JIS lacks
  get spare codes and are drawn into the game's font, so a translation needs no
  `itm_tool.py`, `unicode_text.py` or `characters.tsv`. `menus.tsv` gets codes
  the same way.
- **Speaker names in speech balloons look clean with sharp text.** The game
  draws the name in brown over four white copies; with sharp text each copy got
  its own black edge, a thin stroke inside the white halo. The copies now have
  no edge and join into one white outline.
- **README reorganised** into sections for settings, graphics, sharp text,
  mod files, costumes, languages and VR.

## 1.13.0 — 2026-12-12

- **Item captions no longer scroll.** On the status screen the "Lv. Effect:"
  ability list ran past its box at high resolutions (the game sized its window
  from the back buffer width) and scrolled. The abilities now wrap onto more
  lines at the "・" separators, starting under "Effect:", and get smaller only
  when three lines would not fit; the shop's caption scrolls as at 640x480.
- **Sharp text keeps the font's letter spacing.** Fonts narrower than the
  bitmap font (Noto Sans, for example) were spread to its width, which left
  gaps between letters; now a line starts where the game puts it and keeps the
  font's spacing (wider fonts are still tightened). Fix: a line with "%" (such
  as "10% Shop Discount") fell back to the bitmap font.
- **Sharp text no longer slows menus down.** Menus show more lines than the
  game's 32-line text cache holds, so the game redrew the same lines every
  frame (up to 600 a second, about 1 ms each at 1080p). Sharp text now keeps
  the lines it has drawn and reuses them, makes each only as wide as its text
  and draws a line in one call; a new line costs about a quarter of the time.

## 1.12.0 — 2026-12-12

- **PSP outfits without the PSP Outfits DLL.** When its `dinput8.dll` is not in
  the game folder, the mod does its work: closet unlocks and flags, the check
  that takes off a locked, out-of-season or missing outfit, the Samurai's sword
  and its name, and the Santa outfit's helmet rule. With the DLL, the DLL keeps
  doing it. `tools/psp_outfits_to_mod.py` copies the PSP Outfits zip's models
  and voices into `mod\PSP Outfits` (its `map.itm` only with `--with-map`, so a
  newer script in the game folder stays in use).
- **PSP outfit voices in both languages.** The PSP voice files can sit in
  `PSP Voices English` and `PSP Voices Japanese` folders in a mod folder, and the
  PSP outfit voices setting has *English PSP* and *Japanese PSP* to choose one.
- **Custom outfits.** An `outfit.ini` in a mod folder adds an outfit (19-63) or
  changes a PSP outfit (13-18): name, model, unlock, Popon's tool with its own
  model and name, helmet refusal and 15 voice lines. Custom outfits are looks
  (`CostumeLook=<number>`); a map script can also equip them.
- **Translated menus.** A language pack's `text\menus.tsv` (UTF-8,
  `English<TAB>translation`) translates the menus, help lines and messages
  built into `game.exe`. `tools/menu_strings.py` lists all 189 of them. The
  Japanese pack now gets the Japanese release's own menu wording
  (`tools/menus_japanese.tsv`, added by `make_language_pack.py`).

From upstream (ObeseCatLord's 1.8.0 and 1.9.0):

- **In-game settings in VR.** Hold both stick clicks to open the settings panel
  in the headset; a quick tap still recenters.
- **VR resolution from the OpenXR runtime.** VR uses the runtime's recommended
  eye resolution (set it in SteamVR or your OpenXR runtime), capped by
  `VRMaxEyeSize`; `VRRenderScale` is gone and desktop Supersampling does not
  apply in VR.
- **Soft shadows** follow the native D3D9 scene rules.
- **Mod files:** sub-folders are searched up to 16 levels deep and linked
  folders are not followed. Opens that can write, change metadata or delete on
  close use the original path.
 — 2026-12-11

- **Adding a translation.** The README has a step-by-step guide (example:
  Spanish) for making a language pack that players only unzip into the game
  folder and pick in the launcher.
- **Language packs from ready-made patches.** `tools/make_language_pack.py
  --patch <folder>` turns a translation patch made for the Steam release (Korean
  text, French PSP dub, ...) into a pack, leaving out readmes, spare copies and
  pictures of another size. `--english-map` names the original English map
  when the game's own was already changed.
- **Simplified Chinese.** GBK patches become packs with `--encoding gbk`.
  Chinese characters Shift-JIS lacks get spare codes, listed in the pack's own
  `text\characters.tsv`, and the DLL draws them with a Windows Chinese font
  (SimSun, Microsoft YaHei), crisp in the bitmap font and with sharp text.
- **Fix: kanji cut off.** The game gave every character whose second byte is
  0x50-0x57 (for example 天) the width of a digit, so about one kanji in 25 was
  squeezed and cut off, in Japanese too, and sharp text fell back to the bitmap
  font on those lines. Only the full-width digits get the digit width now.

## 1.10.1 — 2026-12-11

- **Fixed the title screen with a language pack.** `tools/make_language_pack.py`
  copied every file that differs, including pictures the English release redrew
  at another size (the title screen, item icons, boss banners, story movies).
  The English `game.exe` drew them blown up and cut off. Those pictures now stay
  English. Delete `languages\Japanese` and run the tool again to fix a pack
  built with 1.10.0.

## 1.10.0 — 2026-12-11

- **Languages.** Text and voices can each be switched to a language pack
  (`languages\<Language>\text`, `\voices`) in the launcher or with F9 (voices at
  once, text after a restart). `tools/make_language_pack.py` builds a Japanese
  pack from the Japanese release, with the English Script Fix merged into its
  map script. Menus stay English (they are built into `game.exe`).
- **Opening and ending videos.** `op.avi` (the opening), `be.avi` and `ed.avi`
  now show in game. The game decoded these videos but never drew them, so only
  the music played over a black screen; the DLL now draws each frame full
  screen, letterboxed. They also play without an installed codec (XviD, LAV):
  the DLL hands DirectShow Windows' own MPEG-4 decoder, which plays `be.avi` and
  `ed.avi` too (tagged `FMP4`, which Windows would not pick by itself).
- **HD movies.** An `.mmv` movie made at 2x or 4x its original size (gurumin-decomp
  `tools/mmv_tool.py encode ... --template original.mmv`) plays at the
  original size on screen with the extra detail, for example from the `mod`
  folder.

## 1.9.0 — 2026-12-11

- **Mod files.** Files in a `mod` folder next to the game (any sub-folder) are
  loaded instead of the game's files of the same name, so script fixes, outfit
  models and music install without overwriting game files. Scripts (`.itm`) and
  music (`.de2`) that would fail the game's own checks are skipped in favour of
  the game's file instead of closing the game. Texture packs keep priority;
  images in `mod` are a texture pack of the lowest priority. New *Mod files*
  row under More settings (`ModFiles`, `ModFolders`); *mod folder + log opened
  files* lists every file the game opens in `GuruminModern-files.log`.

## 1.8.0 — 2026-12-10

- **In-game settings.** F9 or both stick clicks open a settings panel during
  play for the settings that apply at once (anti-aliasing, shadow edges,
  texture filtering, sharp text size and edge, free camera); *Save as defaults*
  writes them to `GuruminModern.ini`.
- **Tidier More settings.** The dialog shows its settings in four groups
  (Graphics, Text, Parin's costumes, VR first person) in two columns instead of
  one long list.
- **Translations beyond Shift-JIS.** Characters listed in `text\characters.tsv`
  (up to 628, stored as unassigned Shift-JIS codes) are drawn into the game's
  font, for the bitmap font and sharp text alike; `tools/unicode_text.py`
  converts UTF-8 translations. Unattended tests gain a `poke` command.
- **Sharp text size and edge.** New *Text size* (90% to 120%) and *Text edge*
  (outline or drop shadow) settings under More settings for sharp fonts
  (`SharpTextSize`, `SharpTextEdge`).
- **Soft shadows.** New *Shadow edges* setting under More settings: *Soft* or
  *Softer* blurs each character shadow before it is projected, for soft
  outlines (`ShadowSoftness`).
- **Fix: higher-resolution shadows fell back to 256** when the shadow edge was
  larger than the screen's longer side (2048 at 1920x1080): the start-up depth
  buffer was not enlarged, only the one made after a device reset.
- **Supersampling.** New *Supersampling* setting under More settings: the game
  renders at 150% or 200% of the window size and each frame is scaled down to
  the window (`RenderScale`). Exclusive fullscreen becomes a borderless window
  of the same size while it is on.
- **Unattended tests:** a step after a `shot` now starts when the frame is
  saved, so short presses right after a shot are not lost.

## 1.7.0 — 2026-12-10

- **HD texture packs.** New *HD textures* setting under More settings. Folders
  in `textures` are texture packs: a PNG or JPEG named like a game texture
  replaces it, at any larger size, in 32-bit colour with mipmaps (`Textures`,
  `TexturePacks`). *Texture packs + export game textures* writes every texture
  as PNG to `textures\_export`, sorted into folders by character, enemy, boss,
  map area and type, with `index.html` listing the models that use each one.
- A missing or unusable pack image keeps the game's original texture, including
  when Direct3D refuses to bind a replacement.

## 1.6.2 — 2026-12-10

- **Fixed: oversized texture pack images.** An image larger than the graphics
  card allows is refused from its header before any memory is used, and
  running out of memory while loading a replacement keeps the game's own
  texture instead of risking a crash.

## 1.6.1 — 2026-12-10

- Upstream fixes from 1.5.7 and 1.6.0 (ObeseCatLord): the Samurai look falls
  back to the equipped costume if the PSP Outfits hooks it needs are missing;
  costume voice mappings are restored if the game reloads the sound table; the
  helmet stubs keep the CPU flags; font listing follows the GDI callback rules;
  sharp text falls back to the game's font when its texture cannot be used.

## 1.6.0 — 2026-12-10

- **HD texture packs.** New *HD textures* setting under More settings. Folders
  in `textures` are texture packs: a PNG or JPEG named like a game texture
  replaces it, at any larger size, in 32-bit colour with mipmaps (`Textures`,
  `TexturePacks`). *Texture packs + export game textures* writes every texture
  as PNG to `textures\_export`, sorted into folders by character, enemy, boss,
  map area and type, with `index.html` listing the models that use each one.

## 1.5.9 — 2026-12-10

- **Custom text fonts.** The *Text font* list now offers every installed
  TrueType/OpenType font, and font files placed in a `fonts` folder next to
  `gurumin.exe` are loaded for the game only (nothing is installed in Windows)
  and listed under their family name.

## 1.5.8 — 2026-12-10

- **Sharp text.** New *Text font* setting under More settings: dialogue, speech
  bubbles, menus and subtitles are drawn with a TrueType font at the screen
  resolution instead of the 17-pixel bitmap font (`SharpText`, `SharpTextFont`,
  `SharpTextBold`). *MS PGothic* keeps the original look, only crisp; the
  layout does not change. Off by default.

## 1.5.6 — 2026-12-10

- **Fixed: the Kimono and the Santa outfit can be worn all year** with *Seasonal
  outfits* on. The closet offered them, but changing into them was undone
  outside their dates (the game's New Year check for the Kimono, the PSP
  Outfits mod's Christmas check for the Santa outfit).

## 1.5.5 — 2026-12-10

- **Seasonal outfits all year.** *Seasonal outfits* under More settings offers
  the Kimono and the PSP Santa outfit in the closet on every day
  (`SeasonalOutfitsAllYear`). Off by default.

## 1.5.4 — 2026-12-10

- **Fixed: a crash at start with the Samurai look** once the Samurai outfit is
  unlocked. The title screen now shows the equipped costume; the look applies
  when the save is loaded.

## 1.5.3 — 2026-12-10

- **PSP outfit voices setting.** *PSP outfit voices* under More settings picks
  the PSP Outfits mod's files or the English PSP lines that ship unused with
  the Steam game (`PspOutfitVoices`); the Santa outfit has no English set.
- **Samurai Sword name with the Samurai look**, as for an equipped Samurai.
- **Locked costumes are marked** in the costume look list once the game has
  run with the mod (`KnownCostumeUnlocks`, written by the game).
- The log names the costumes (`equipped=5 (School Uniform) look=17 (Witch Outfit)`).

## 1.5.2 — 2026-12-10

- **Costume voices from the PSP version.** Kimono, Nurse, Work Uniform, Workout
  Gear, Leopard and Swimsuit get their PSP lines (files already in the game),
  and the PSP outfits' lines work again with map files that lack their rows
  (1.5.x played the Monkey Suit voices there). The Leopard Suit takes its
  Headdress; the Santa outfit refuses helmets.
- **Costume look: helmet rules follow the look** (the Crown with the Princess
  look over a Leopard Suit, for example), the **Samurai look** holds its sword,
  and the Kimono and Santa looks are offered all year.

## 1.5.1 — 2026-12-10

- **Costume look: voices follow the look.** Attack voices and costume lines
  (such as the PSP Vampire's) follow the chosen look, with the same helmet
  pairings as when that costume is worn. The PSP Samurai is no longer offered
  (its model needs Popon's scope parts by costume number).

## 1.5.0 — 2026-12-10

- **Costume look (transmog).** New *Parin's costume look* setting under More
  settings: wear any unlocked costume's model while the stats and abilities
  stay those of the costume equipped in game (`CostumeLook`).

## 1.4.1 — 2026-12-09

- **VR first person: the view stays with Parin.** Your head may stray at
  most 20 cm from her body; stepping further in your room moves the room
  with you, so the view no longer drifts away from her or into walls. The
  view starts on her again when you enter an area, respawn or leave a
  scripted scene, and turning pivots on your head (`VRFirstPersonLeash`).
  The game is never sent any movement: walking in your room does not walk
  her.
- **Wrist HUD.** While a dialogue or shop box reaches into the map, money or
  Menu corners, the whole HUD stays on its panel instead of losing those
  corners to the palm.
- **World map in VR.** The world map (the island over the clouds) is shown
  on the flat screen panel, with its own stick controls: in the headset, the
  view glided over the island with the map cursor (`VRFlatWorldMap`).
- **Steadier flat screen in VR.** The flat screen (world map, title, menus
  shown flat) stays still in the room while you look around it, and glides
  back in front of you once you look more than about 30 degrees away or move
  30 cm, instead of trailing every head movement.

## 1.4.0 — 2026-12-06

- **VR first person.** A third VR scale, *First person*, in the launcher's
  *Display / Camera / VR* group (`VRScale=2`): the headset is Parin's head.
  - All of Parin but her drill, including worn hats and goggles, is hidden
    from the eye views while her shadow stays (`VRFirstPersonHideParin`
    0/1/2).
  - The left stick walks where you look and Parin faces where you look, so
    sideways input strafes (`VRFirstPersonStrafe`). Pulling the stick back
    lets her turn to walk away, and holding GUARD while moving dodges in the
    stick's direction (`VRFirstPersonDodge`).
  - The right stick only turns you: in 30 degree steps or smoothly at 45 to
    270 degrees per second. Holding it straight up or down adjusts the eye
    height (`VRFirstPersonHeight`, saved).
  - Scripted scenes (an event script running or no gameplay HUD) use the
    life-size third-person view unless `VRFirstPersonCutscenes=1`.
  - The map and money counters move from the HUD panel to the left palm,
    shown when it faces your eyes (`VRPalmHud`, `VRPalmWidth`). The Menu
    button is left out during play; menus and dialogue keep the whole HUD
    panel. The OpenXR host reads the controllers' grip poses and sends the
    palm's pose with each frame request (protocol ABI 5); the game draws the
    palm part into the eyes, as SteamVR through Proton's wineopenxr rejects
    any frame with a second quad layer.
  - Parin's own dialogue lines, and lines with no speaker in the world, show
    on the HUD panel in front of you.
  - The launcher's *More graphics and VR settings* (formerly *More graphics
    settings*) chooses snap or smooth turning, the smooth turning speed and
    the wrist HUD's hand, or turns the wrist HUD off (`VRFirstPersonSnapTurn`,
    `VRSmoothTurnSpeed`, `VRPalmHud`).
- VR: LB (the left grip, and the left bumper on the Steam Frame) is a second
  attack button. It presses whichever pad button the launcher binds to
  ATTACK (A by default) instead of LB, which only turns the flat camera
  (`VRLeftBumperAttack=0` keeps LB).
- VR: the icon bubbles over enemies and the current target, and the speech
  popups over characters (such as an enemy's heart bubble), are drawn in
  each eye at the character, at the HUD's angular size, instead of on the
  floating panel placed for the left eye (`VRWorldMarkers`).
- VR under Proton (Steam Frame, Linux): the new game name screen takes the
  controllers. The game uses the pad there, and opens Steam's on-screen
  keyboard to type the name, only when it finds Steam's gamepad UI window,
  which it cannot see under Proton. In VR there it now always takes that
  path; if the keyboard does not show in the headset, releasing B closes it
  and keeps the default name. The in-game password prompt uses the same
  path. Windows keeps the game's own check.
- VR: water reflections are drawn per eye with that eye's mirrored view
  (each eye showed the flat camera's reflection at a different place).
- VR: full-screen menus such as the map keep their right-hand information on
  the headset's 4:3 screen instead of being pushed to the edge of the
  widescreen pass (outside what the headset shows).
- VR: the map's chunked meshes and the shaded scenery meshes are no longer
  limited to the game's 32-degree view cone (drawn for the flat screen), which
  turned scenery at the sides of the headset view into sky. Chunked map
  meshes (grass) are drawn once per eye with that eye's matrix instead of
  once across both eye regions.
- VR: fix pieces of scenery vanishing while in view. The game's cull ignores
  the size of an object whose centre is behind the camera, which in VR (close
  to the scenery, wide view) dropped walls and props centred beside or behind
  the head; such objects are now also tested as spheres against each eye.
- VR: the eyes clip at 5 game units instead of the game's 20 (`VRNearPlane`),
  so walls right in front of you are no longer cut open, with a 24-bit depth
  buffer (`VRDepth24`). Culling keeps the native near plane.

## 1.3.0 — 2026-11-23

- **Steam Frame support.** Gurumin runs standalone on the Steam Frame (Proton
  on Arm64) and starts in VR there by default; every other device keeps flat
  play unless VR is chosen. `-novr` plays flat for one launch. No launch options
  are needed on the Frame. Tested on a Frame: zero-copy stereo at the
  recommended 1728×1728 per eye, 72 frames per second in the measured scenes.
- Native Steam Frame controller bindings (`XR_VALVE_frame_controller_interaction`):
  A/B/X/Y, Menu = Start, View = Back, D-pad, bumpers and grips = LB/RB.
- The VR view keeps rendering while the SteamVR dashboard is open (visible but
  not focused); controls resume when it closes.
- Steam Frame: low-power waits instead of spinning, about halving CPU use.

## 1.2.0 — 2026-11-22

- Fix the scene being cropped to a 4:3 area with stale title-screen art beside
  it when the game's own Depth of Field option is on (issue #1). The two native
  depth-of-field copy quads now see the real viewport instead of the
  proportional HUD canvas.
- Free camera distance (issue #2): zoom with PageUp/PageDown or Ctrl+mouse
  wheel, with or without a gamepad; the plain wheel zooms when the game's
  *Rotate Camera With Wheel* is off. The distance stays where it is left and is
  saved (`CameraDistance`, 60–250%); walls stop a zoomed-out camera.
  `CameraStickZoom=1` makes right stick up/down zoom instead of tilting, so the
  camera height stays fixed.
  A zoomed camera also picks map cells from where it really is, so scenery
  stays complete; scripted scenes and demos keep their own framing.

## 1.1.0 — 2026-10-14

- Optional 6DoF OpenXR VR mode (default off; launcher toggle or `-vr`):
  third-person camera rig that follows Parin, Life size or Diorama scale,
  smooth right-stick orbit and rig height, head-relative left-stick movement,
  gamepad and VR controllers (Touch, Index, Vive, WMR, simple), recenter by
  clicking both sticks.
- Single-pass stereo: one scene traversal, each eye-dependent draw issued per
  eye region of a side-by-side target; eye-aware culling and all map zones drawn.
- HUD on a soft head-following panel; title, menus and loading on a virtual screen.
- Native screen fades and the iris transition cover the whole view in both eyes;
  cinematic letterbox bars are omitted in VR. The rig is never moved by walls.
- x64 OpenXR host (`GuruminVR/`) started by the game on Windows and Proton;
  zero-copy DXVK shared images under Proton, CPU copy on native Windows; host
  restarts automatically if the runtime starts later or stops.
- Optional installer manages the `GuruminVR` files and adopts a copied release.
- The game keeps running in VR without window focus, and skips the desktop
  window by default (`VRDesktopMirror=1` restores it) so a covered window can
  no longer throttle the headset. Back buffer MSAA is unused in VR and disabled.
- Culling and map cell selection follow the headset: the native camera used
  for visibility is the head with a frustum covering both eyes, so scenery such
  as the monster village is complete in every direction.
- HUD panel sits slightly below the gaze (`VRHudDrop`, 7°); diorama rig closer.
- Desktop: water reflections follow the interpolated camera instead of stepping
  at the 30 Hz camera tick at high frame rates.

## 1.0.4 — 2026-10-08

- Replace Interiors only with Out of town only, enabled by default, excluding
  just the main town exterior while allowing freecam in rooms and dungeons.
- Align fixed-camera freecam movement with the visible camera direction while
  retaining authored anchor following and native movement timing.
- Document the successfully tested GE-Proton10-34 Steam setup and combined
  renderer/outfit DLL overrides. The optional installer still configures launch
  options; selecting the compatibility tool remains a Steam setting.

## 1.0.3 — 2026-10-08

- Extend the native Filtering dropdown through 16× anisotropy, retaining its
  original configuration format and respecting GPU limits and nearest sampling.

## 1.0.2 — 2026-10-07

- Fix Linux installation refusing a closed Steam client because overlay or
  logging helpers survived shutdown. Verified installation on the actual system,
  correct per-game launch options, repeat-install idempotence and Astra recheck.

## 1.0.1 — 2026-10-07

- Copy the single release folder's contents directly into the game directory.
- Installers are optional; Linux launch settings remain documented and automatic
  through the optional installer.
- Fresh DLL-only installs choose the desktop resolution; copied updates and
  subsequent optional installs preserve preferences and verified recovery.

## 1.0 — 2026-10-07

Initial public release, **Gurumin Enhanced Rendering**.

- True higher internal resolution and Hor+ ultrawide output.
- Proportional HUD anchors, complete menu canvas and widescreen overlays.
- Render interpolation with unchanged native gameplay timing and selectable cap.
- Optional Steam Input dual-stick camera, X/Y inversion and interiors restriction.
- Configurable shadow resolution, pre-HUD FXAA and independent texture filtering.
- Reward-preview ABI, rigid-equipment shadows, camera-matrix consistency,
  authored camera turns and outdoor Manual camera fixes.
- One Windows/Linux ZIP: copy its folder contents into the game directory; optional installers provide Steam detection and drag/drop paths.
- Linux per-game Steam launch-setting setup and reversible, verified installation.
- Free camera and Interiors only default off; Invert X defaults on.
