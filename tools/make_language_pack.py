r"""Build a language pack (languages\<Language>\text and \voices) for the Enhanced Rendering mod.

From another language's install of the game:

    make_language_pack.py --game <English game folder> --from <other game folder> --language Japanese
                          [--script-fixes <English Script Fix map.txt> --itm-tool <itm_tool.py>]

From ready-made patch folders (made for the Steam release, laid out like the game or flat; give --patch once per
folder, for example the text and the dub of one language):

    make_language_pack.py --game <English game folder> --patch "<French text>" --patch "<French PSP dub>"
                          --language French

Every file that differs from the English game goes into the pack: wav files into voices, everything else
(scripts, fonts, title cards, the opening video, menu pictures) into text. Pictures that are not the size of the
English one are left out, because the English game.exe draws them with its own layout (the English title screen,
boss and area banners). Programs, DLLs, readmes and settings files (gurumin.def, sound.itm) are left out too.

With --script-fixes, the fixes made to the English map script are merged into the pack's map script
(port_script_fixes.py), so the pack keeps the fixes and the PSP outfits. The merge needs the original English
map: when the game folder's bin\map.itm is already changed, name the original with --english-map. --itm-tool is
gurumin-decomp's tools/itm_tool.py. For Japanese, the lines the fixes add are translated by script_fix_japanese.tsv
next to this tool (--table names another); in other languages they stay English.
"""
import argparse
import hashlib
import importlib.util
import os
import shutil
import struct
import sys

import port_script_fixes

NOT_LANGUAGE_FILES = {"gurumin.def", "sound.itm"}
NOT_LANGUAGE_EXTENSIONS = {".exe", ".dll", ".gdf", ".jpg", ".ini", ".log", ".txt"}


def game_files(root):
    files = {}
    for folder, _, names in os.walk(root):
        for name in names:
            path = os.path.join(folder, name)
            files[os.path.relpath(path, root).lower()] = path
    return files


def same_content(a, b):
    if os.path.getsize(a) != os.path.getsize(b):
        return False
    return hashlib.md5(open(a, "rb").read()).digest() == hashlib.md5(open(b, "rb").read()).digest()


def picture_size(path):
    """(width, height) of a picture the English program lays out by its own coordinates, or None for other files.
    .mmv: u16 width and height after "MV". .iti: u32 width and height after the id. .itm: a BMP (trailer type 0)."""
    data = open(path, "rb").read()
    extension = os.path.splitext(path)[1].lower()
    if extension == ".mmv":
        return struct.unpack_from("<HH", data, 2)
    if extension == ".iti":
        return struct.unpack_from("<II", data, 4)
    if extension == ".itm" and len(data) >= 12 and struct.unpack_from("<i", data, len(data) - 12)[0] == 0:
        return len(data)   # scrambled BMP: the same size in bytes means the same width and height
    return None


def language_files(english_game, other_game):
    """(relative path, path in the other game, "text" or "voices") for every file that differs. Pictures of
    another size than the English one are left out: the English game.exe draws them with the English layout."""
    english = game_files(english_game)
    for relative, path in sorted(game_files(other_game).items()):
        name = os.path.basename(relative)
        if name in NOT_LANGUAGE_FILES or os.path.splitext(name)[1] in NOT_LANGUAGE_EXTENSIONS:
            continue
        if relative not in english or same_content(path, english[relative]):
            continue
        if picture_size(path) != picture_size(english[relative]):
            print("left out (picture of another size): " + relative)
            continue
        part = "voices" if relative.startswith("wav" + os.sep) else "text"
        yield relative, path, part


GAME_DATA_FOLDERS = ("3ddata", "bin", "wav")


def patch_files(english_game, patch):
    """(relative path, path in the patch, "text" or "voices") for a ready-made language patch: a folder laid out like
    the game (3ddata, bin, wav) or a flat folder of files. Files are matched to the game's by name. Left out: files
    the game does not have (readmes, spare copies), files in another folder than the game's file of that name, and
    pictures of another size than the English one. A voice patch (mostly wav files) also keeps voice lines the
    game lacks, which the PSP outfits use."""
    game_by_name = {}
    for relative in game_files(english_game):
        if relative.split(os.sep)[0] in GAME_DATA_FOLDERS:
            game_by_name.setdefault(os.path.basename(relative), relative)
    files = sorted(game_files(patch).items())
    matched = [game_by_name[os.path.basename(r)] for r, _ in files if os.path.basename(r) in game_by_name]
    voice_patch = sum(r.startswith("wav" + os.sep) for r in matched) * 2 > len(matched)
    for relative, path in files:
        name = os.path.basename(relative)
        game_relative = game_by_name.get(name)
        if game_relative is None:
            if voice_patch and name.endswith(".itm"):
                yield os.path.join("wav", name), path, "voices"
            else:
                print("left out (the game has no file of this name): " + relative)
            continue
        folder = os.path.dirname(relative)
        if folder and os.path.basename(folder) != os.path.dirname(game_relative):
            print("left out (the game has %s in %s): %s" % (name, os.path.dirname(game_relative), relative))
            continue
        if picture_size(path) != picture_size(os.path.join(english_game, game_relative)):
            print("left out (picture of another size): " + relative)
            continue
        yield game_relative, path, "voices" if game_relative.startswith("wav" + os.sep) else "text"


def load_itm_tool(path):
    spec = importlib.util.spec_from_file_location("itm_tool", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def decoded_lines(itm_tool, path):
    data = open(path, "rb").read()
    if path.lower().endswith(".txt"):
        plain = data
    else:
        plain, ok, _ = itm_tool.decode(data, "map.itm")
        if not ok:
            sys.exit("%s: checksum mismatch, not a map.itm" % path)
    return plain.decode("cp932").split("\r\n")


def fixed_map(args, other_map):
    itm_tool = load_itm_tool(args.itm_tool)
    english = decoded_lines(itm_tool, args.english_map or os.path.join(args.game, "bin", "map.itm"))
    fixed = decoded_lines(itm_tool, args.script_fixes)
    other = decoded_lines(itm_tool, other_map)
    out, report = port_script_fixes.port(english, fixed, other)
    table_path = args.table or (os.path.join(os.path.dirname(os.path.abspath(__file__)), "script_fix_japanese.tsv")
                                if args.language.lower() == "japanese" else None)
    if table_path:
        table, kept_scripts = port_script_fixes.read_table(table_path)
        out, unused = port_script_fixes.apply_table(port_script_fixes.keep_scripts(out, other, kept_scripts), table)
        for key in unused:
            print("table row not used: " + key)
    print("map.itm: %d script fix changes merged" % len(report))
    return itm_tool.encode("\r\n".join(out).encode("cp932"), "map.itm")


def placeholder_code(code):
    """Codes Shift-JIS leaves unassigned that have a record in the game's font (unicodePlaceholderCode)."""
    lead, trail = code >> 8, code & 0xFF
    if trail < 0x40 or trail == 0x7F or trail > 0xFC:
        return False
    return ((lead == 0x84 and trail >= 0xBF) or lead in (0x85, 0x86) or (lead == 0x87 and trail >= 0x9D)
            or (lead == 0x88 and trail <= 0x9E))


def spare_codes(used):
    """Codes a pack can give its own characters: the unassigned ones first, then rare kanji (0x9ffc down to
    0x889f) the pack's text does not use. All have a record in the game's font (languageCharacterCode)."""
    for code in range(0x8440, 0x889F):
        if placeholder_code(code):
            yield code
    for code in range(0x9FFC, 0x889E, -1):
        trail = code & 0xFF
        if 0x40 <= trail <= 0xFC and trail != 0x7F and code not in used:
            yield code


def shift_jis_codes(data):
    codes, i = set(), 0
    while i < len(data):
        if (0x81 <= data[i] <= 0x9F or 0xE0 <= data[i] <= 0xFC) and i + 1 < len(data):
            codes.add(data[i] << 8 | data[i + 1])
            i += 2
        else:
            i += 1
    return codes


def japanese_line(line):
    if line.startswith(b"##") and b",---," in line:   # a cutscene editor's label, never shown
        return True
    try:
        text = line.decode("cp932")
    except UnicodeDecodeError:
        return False
    return any("぀" <= character <= "ヿ" for character in text)


def gbk_line(line, english_lines):
    """A translated line as text, or the bytes unchanged: lines the English file has, Japanese lines (script
    commands such as カメラ揺れ, some in half-width katakana) and lines that are not GBK stay as they are."""
    if line in english_lines or all(b < 0x80 for b in line) or japanese_line(line):
        return line
    try:
        return line.decode("gbk")
    except UnicodeDecodeError:
        return line


def convert_gbk_text(itm_tool, pack, english_game):
    """Turns the pack's GBK scripts into Shift-JIS the game can read. Characters Shift-JIS lacks get spare codes,
    listed in text\\characters.tsv, which the mod draws with a Windows font."""
    scripts = {}
    for folder, _, names in os.walk(os.path.join(pack, "text")):
        for name in names:
            path = os.path.join(folder, name)
            if not name.lower().endswith(".itm"):
                continue
            plain, ok, kind = itm_tool.decode(open(path, "rb").read(), path)
            if not ok or kind != 1:
                continue
            english = os.path.join(english_game, os.path.relpath(path, os.path.join(pack, "text")))
            english_lines = set()
            if os.path.exists(english):
                english_lines = set(itm_tool.decode(open(english, "rb").read(), english)[0].split(b"\n"))
            scripts[path] = [gbk_line(line, english_lines) for line in plain.split(b"\n")]
    used, missing = set(), []
    for lines in scripts.values():
        for line in lines:
            if isinstance(line, bytes):
                used |= shift_jis_codes(line)
                continue
            for character in line:
                try:
                    used |= shift_jis_codes(character.encode("cp932"))
                except UnicodeEncodeError:
                    if character not in missing:
                        missing.append(character)
    codes = dict(zip(missing, spare_codes(used)))
    if len(codes) < len(missing):
        sys.exit("%d characters Shift-JIS lacks; only %d spare codes" % (len(missing), len(codes)))

    def shift_jis(character):
        try:
            return character.encode("cp932")
        except UnicodeEncodeError:
            return codes[character].to_bytes(2, "big")

    for path, lines in scripts.items():
        plain = b"\n".join(line if isinstance(line, bytes) else b"".join(map(shift_jis, line)) for line in lines)
        open(path, "wb").write(itm_tool.encode(plain, path))
    with open(os.path.join(pack, "text", "characters.tsv"), "w", encoding="utf-8", newline="\r\n") as table:
        table.write("# Characters Shift-JIS lacks, drawn by the mod (made by make_language_pack.py)\n")
        for character, code in codes.items():
            table.write("%04X\t%s\n" % (code, character))
    print("GBK: %d scripts converted, %d characters given spare codes" % (len(scripts), len(codes)))


GUIDE = """Gurumin Enhanced Rendering - language packs

Each folder here is a language you can pick in the launcher (More settings, Language) and with F9 in the game:

  languages\\<Language>\\text\\    replaces the game's text: scripts (.itm), fonts, title cards (.mmv), menus
  languages\\<Language>\\voices\\  replaces the voice files (wav\\*.itm)

Text and voices are picked separately, so Japanese voices work with English text. Voices change at once; the
text language changes the next time the game starts. A file a pack does not have comes from the game, so a pack
can be partial. Packs win over files in mod\\ of the same name.

Scripts can stay as text: text\\bin\\map.itm.txt (or map.txt) and text\\3ddata\\<scene>.itm.txt, UTF-8 as
gurumin-decomp's script editor saves them ("Save as a language pack") or Shift-JIS. The mod encodes them when
the game starts and draws the letters Shift-JIS lacks. Encoded .itm files work too; a script that fails the
game's check is skipped. The menus built into game.exe are translated by text\\menus.tsv: one
"<English><TAB><translation>" line each, UTF-8 (tools/menu_strings.py lists them).

tools/make_language_pack.py builds a pack from another language's install of the game, e.g. Japanese.
"""


def gurumin_language_name(name):
    """The names the mod accepts (validLanguageName in mod_file_rules.hpp)."""
    allowed = set("abcdefghijklmnopqrstuvwxyz0123456789 -_()")
    return 0 < len(name) <= 31 and name[0] != " " and all(c in allowed for c in name.lower())


def write_guide(languages_folder):
    path = os.path.join(languages_folder, "README.txt")
    if not os.path.exists(path):
        open(path, "w", newline="\r\n").write(GUIDE)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True, help="the English game folder (the pack goes in its languages\\)")
    parser.add_argument("--from", dest="other", help="the other language's game folder")
    parser.add_argument("--patch", action="append", default=[],
                        help="a ready-made language patch folder (text, voices or both); can be given more than once")
    parser.add_argument("--language", required=True, help="the pack's name, e.g. Japanese")
    parser.add_argument("--script-fixes", help="the English Script Fix map.txt or map.itm")
    parser.add_argument("--itm-tool", help="gurumin-decomp tools/itm_tool.py (needed with --script-fixes)")
    parser.add_argument("--english-map", help="the game's original English map.itm or map.txt, when the game folder "
                                              "has a changed one (for example the Script Fix itself)")
    parser.add_argument("--table", help="translations for the lines the fixes add (port_script_fixes.py)")
    parser.add_argument("--menus", help="translated menus (menus.tsv, see menu_strings.py); Japanese uses "
                                        "menus_japanese.tsv next to this tool")
    parser.add_argument("--encoding", choices=["shift-jis", "gbk"], default="shift-jis",
                        help="the text's encoding; gbk for Simplified Chinese patches")
    args = parser.parse_args()
    if (args.script_fixes or args.encoding == "gbk") and not args.itm_tool:
        parser.error("--script-fixes and --encoding gbk need --itm-tool")
    if not args.other and not args.patch:
        parser.error("name the other language's game folder (--from) or a patch folder (--patch)")
    if not gurumin_language_name(args.language):
        parser.error("a language name has letters, digits, spaces, '-', '_' and brackets only")

    pack = os.path.join(args.game, "languages", args.language)
    counts = {"text": 0, "voices": 0}
    sources = list(language_files(args.game, args.other)) if args.other else []
    for patch in args.patch:
        sources += patch_files(args.game, patch)
    for relative, path, part in sources:
        target = os.path.join(pack, part, relative)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        if args.script_fixes and relative == os.path.join("bin", "map.itm"):
            open(target, "wb").write(fixed_map(args, path))
        else:
            shutil.copyfile(path, target)
        counts[part] += 1
    menus = args.menus or (os.path.join(os.path.dirname(os.path.abspath(__file__)), "menus_japanese.tsv")
                            if args.language.lower() == "japanese" else None)
    if menus:
        os.makedirs(os.path.join(pack, "text"), exist_ok=True)
        shutil.copyfile(menus, os.path.join(pack, "text", "menus.tsv"))
        print("menus.tsv from " + menus)
    if args.encoding == "gbk":
        convert_gbk_text(load_itm_tool(args.itm_tool), pack, args.game)
    write_guide(os.path.dirname(pack))
    print("%s: %d text files, %d voice files" % (pack, counts["text"], counts["voices"]))


if __name__ == "__main__":
    main()
