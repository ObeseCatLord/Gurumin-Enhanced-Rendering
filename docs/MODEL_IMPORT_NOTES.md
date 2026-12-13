# Model import (shelved 2026-12-12)

Goal: put any 3D model (OBJ/FBX/glTF) on Parin or another character, keeping the game's skeleton and animations.
Status: the converter works end to end. Parin round trips through Blender and looks perfect in game, and an
imported NPC (Pamela, `char08`) loads, animates and holds the drill. Fit quality is not good enough yet (see
"Open problems"). Nothing here is in a release or the README.

## Tools

- `tools/character_model.py`
  - `export <template.it3> <out.glb>` writes the skeleton as one armature, with every mesh skinned to it and the
    textures embedded. Types 0/1/888/889 are readable in Python; 666/667 textures are left out.
  - `import <template.it3> <edited.glb> <out.it3> [--texture-prefix NAME]` keeps the template's skeleton,
    animations and `BON2` skin data, and replaces only the `VPA2` meshes and `MAT4` materials. New textures are
    written as `NAME_<n>.iti` next to the output.
- `tools/blender_fit_character.py` runs in Blender (`"E:\Blender 5\blender.exe" --background --python ... --
  <template.it3> <model> <out.glb> [--height H] [--turn DEG] [--keep NAMES] [--no-arm-match] [--preview PNG]`).
  - It deletes the template's body, head and face meshes, then scales the model (default height = 2 × hip height).
  - It binds with automatic weights, using only the bones the game skins. Parin's physics bones (osage, hair,
    chack) are left out.
  - Arm matching poses a copy of the armature like the model's arms, binds there, then bends the model into the
    template's pose.
  - It limits each vertex to 2 bones before export.
- Test: put `char02b0.it3` and its `.iti` files in `mod\<name>\` and set `CostumeLook=0` (Normal Clothes model).
  Autotest script: `tests/autotest/model_walk.txt`.

## Format facts (confirmed in game)

- Skinned vertices are stored in the bind-pose space of the skin's root bone (`BON2` root name): `Bip01` for
  Parin's body `char02b.lwo`, `bone-head-root` for her head `char02bh.lwo`. Rigid meshes are stored in their
  node's space.
- **A vertex has at most 2 bones.** Floats 20–21 are links and floats 24–25 are weights. Floats 22–23 and 26–27
  are other data, nonzero in some NPC models; leave them 0.
- A stored link is a palette register offset: `3 × (index into the BON2 link list + 1)`. Register 0 is the mesh's
  own matrix.
- Vertex floats: 0–3 position (w=1), 4–7 normal (w=1), 8–11 colour, 12–13 UV (top-down V), 14–15 material
  number (Parin's head has 1.0 with one material; harmless as 0), 16–19 emissive (0,0,0,1).
- Pack header (0x70 bytes after the vertex count): centre, radius, int at 0x14 = material, int at 0x1c = vertex
  count, bounds min/max at 0x20/0x30. The index count is written twice.
- `BON2`: root name[64], link count, then four packed blocks: link names (count × 64), bone names (68 × 64),
  inverse bones (68 matrices), bind poses (68 matrices). Reusing the template's chunk unchanged works.
- `MAT4` record (0x180 bytes): name at 0, textures at 0x40/0x80/0xc0/0x100 (main, alpha, -, detail), colour at
  0x140.
- ExecUnpack packing: literal-only chunks of up to 0x7ff0 bytes are accepted. The header is unpacked size, then
  chunk count. One array may hold up to 0x3ee100 bytes (about 36,000 vertices per pack).
- `.iti` types 0/1 store pixels **blue first**: `drill3.iti` is gold when read as BGR. The raw copy after the
  JPEG in 888/889 is red first. gurumin-decomp's `tools/iti_tool.py` reads and writes types 0/1 as RGB, which is
  wrong (follow-up).
- The game caches meshes by file and node name (`FUN_10169840`), so a replacement must be a complete file.
- Parin faces −Y with her left at +X. In Blender this matches the front view.

## Open problems (where to pick up)

1. **Stray shards and stretched panels.** Pamela's hair is a separate loose piece and gets stretched. Tommy (GTA
   OBJ) tears at his shirt. Loose mesh islands get weights from Blender's heat weighting that do not follow
   their neighbours. Ideas:
   - weight each loose island by the bones nearest to its centre (one or two bones, rigid);
   - or transfer weights from Parin's own body mesh (Blender Data Transfer, nearest face) instead of heat
     weighting.
2. **Proportions.** Parin is chibi (hips at 49.5, head bone at about 90, total height with hair 135). Adult models
   have their head above her head bone. Option: scale the model's parts to the bone positions, or accept a short
   neck.
3. **Arm matching** rotates the arm around Parin's shoulder joint, which sits inside a wider model's chest.
   Sleeves made as separate pieces come off. Spreading the turn over clavicle and upper arm may help.
4. Head/body split: vertices go to `char02bh.lwo` when most of their weight is on head bones. A triangle across
   the seam goes to the side with 2 corners, which can leave a visible seam.
5. Not done yet: NPC templates (any skinned `.it3` should work, untested), custom outfits (`outfit.ini Model=`),
   README section, a launcher/configurator entry.

## Why not swap the whole model file?

Tried 2026-12-12: Pamela's unchanged `char08.it3` as `mod\Swap\char02b0.it3` (`CostumeLook=0`). The game closes
silently right after the save screen starts loading Parin's model (`run8`: map `mp_020` at 8.0 s, then the log
stops). Pamela also uses `Bip01 …` bone names, so the likely cause is nodes the player code looks up by name that
her file lacks: `face_char02bm/bf.lwo` (face animation), `head-root`/`bone-head-root`, the osage/hair IK bones,
`Bone_chack`, `head_top`/`chack_top`. A middle route worth trying: Pamela's skeleton and meshes plus empty
placeholder nodes with Parin's missing names. Find which lookup crashes first (decomp: player setup code that
calls `Node::Find` with those names).

## Test setup used

- Test copy: `E:\...\Gurumin A Monstrous Adventure EN`. Scratch: `E:\Claude Typing of the Dead\Gurumin\scratchpad\model_import\`
  (`walk.txt` script, `extra\mod\<name>\`, run shots). Keep scratch on E:, because C: is usually full.
- Command: `powershell -NoProfile -ExecutionPolicy Bypass -Command "& 'tools\autotest.ps1' -GameDir '<test copy>'
  -Script '<scratch>\walk.txt' -Out '<scratch>\runN' -Extra '<scratch>\extra' -Ini 'CostumeLook=0' -Timeout 180"`.
  The UNLCK save loads into Parin's room.
- `walk.txt`: wait for mode 0, press a, wait for mode 10, down, a, a (load the save), wait for map `mp_`, take a
  shot, walk with the stick, take more shots.
