# Changelog

## 1.9.0 — 2026-12-11

- **Mod files.** Files in a `mod` folder next to the game (any sub-folder) are
  loaded instead of the game's files of the same name, so script fixes, outfit
  models and music install without overwriting game files. Scripts (`.itm`) and
  music (`.de2`) that would fail the game's own checks are skipped in favour of
  the game's file instead of closing the game. Texture packs keep priority;
  images in `mod` are a texture pack of the lowest priority. New *Mod files*
  row under More settings (`ModFiles`, `ModFolders`); *mod folder + log opened
  files* lists every file the game opens in `GuruminModern-files.log`.
  Sub-folders are searched up to 16 levels deep; linked folders are not
  followed.
  Opens that can write, change metadata, or delete on close use the original
  path.

## 1.8.0 — 2026-12-10

- **In-game settings.** F9 or both stick clicks open a settings panel during
  play for the settings that apply at once (anti-aliasing, shadow edges,
  texture filtering, sharp text size and edge, free camera); *Save as defaults*
  writes them to `GuruminModern.ini`. In VR, hold both stick clicks to open
  the panel in the headset. A quick tap recenters.
- **Tidier More settings.** The dialog shows its settings in four groups
  (Graphics, Text, Parin's costumes, VR first person) in two columns instead of
  one long list.
- **Translations beyond Shift-JIS.** Characters listed in `text\characters.tsv`
  (up to 628, stored as unassigned Shift-JIS codes) are drawn into the game's
  font, for the bitmap font and sharp text alike; `tools/unicode_text.py`
  converts UTF-8 translations. The test runner has built-in Unicode menu labels.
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
  of the same size while it is on. VR uses the OpenXR runtime’s eye resolution
  subject to the game’s safety cap, regardless of the desktop RenderScale.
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

## 1.6.0 — 2026-12-10

- **Sharp text.** New *Text font* setting under More settings: dialogue, speech
  bubbles, menus and subtitles are drawn with a TrueType font at the screen
  resolution instead of the 17-pixel bitmap font (`SharpText`, `SharpTextFont`,
  `SharpTextBold`). *MS PGothic* keeps the original look, only crisp; the
  layout does not change. Off by default.
- **Custom text fonts.** The *Text font* list offers every installed
  TrueType/OpenType font, and font files placed in a `fonts` folder next to
  `gurumin.exe` are loaded for the game only (nothing is installed in Windows)
  and listed under their family name.

## 1.5.7 — 2026-12-10

- First upstream release with costume looks, PSP costume voices and year-round
  seasonal outfits from PR #6. The entries below record the fork's releases.
- The Samurai look falls back to the equipped costume if the PSP Outfits hooks
  it needs are unavailable.
- Restore costume voice mappings if the game reloads the sound table.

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
