r"""List the menu, help and message strings built into the English game.exe, as a menus.tsv to translate.

    python tools/menu_strings.py <game folder, game.exe or gurumin.exe> [menus.tsv]

Writes one "<English><TAB>" line per string that the game's code uses (found through the executable's relocation
table) and that looks like text shown to the player. Fill in the translation after the tab, save as UTF-8 and
put the file in languages\<Language>\text\menus.tsv. Lines left without a translation stay English. Keep the
game's codes as they are: sNNN moves the next letter to column NNN, [NN sets a colour, _ is a 1-pixel gap.
An existing menus.tsv keeps its translations; new strings are added at the end.
"""
import os
import re
import struct
import sys

# Strings the code uses that are not shown to the player: script function signatures, file names, formats,
# internal names, library messages.
NOT_SHOWN = re.compile(r"^(int|float|string) \w+\(|\.(it3|iti|itm|efx|dll|sav|de2|wav|mmv|avi)$|%|\\|^@|^[A-Z0-9_!]+$|"
                       r"not found$|^Xiph|JPEG|^Gurumin Ver|failed|error|Exception|Trident|^Bip|steam|Steam must|"
                       r"^(Register|Regserver|Unregister|Unregserver|Embedding|Automation|Button|Static|System|"
                       r"Kernel Class|Recent File List|Settings|Edit|Other|Bone|Mergevm|Rote|Mode|Anime|Scale|Flag|"
                       r"Unknown|Interface|Hardware|Mime|Software|Val|Delete|Control|Version)$")


def looks_shown(text):
    """Text shown to the player has words with spaces, or is one capitalised word or a sentence."""
    if NOT_SHOWN.search(text) or re.search(r"\.(bmp|lwo|dat)$|^#|_[a-z0-9]|[a-z]_|\(\);", text):
        return False
    return bool(re.search(r"[A-Za-z]{2,} [A-Za-z]", text) or re.fullmatch(r"[A-Z][a-z]+[.!?]?", text)
                or re.fullmatch(r"<?[A-Z][a-z]+ [A-Za-z]+>?", text))


def pe_sections(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    count = struct.unpack_from("<H", data, pe + 6)[0]
    optional_size = struct.unpack_from("<H", data, pe + 20)[0]
    optional = pe + 24
    image_base = struct.unpack_from("<I", data, optional + 28)[0]
    relocation_rva, relocation_size = struct.unpack_from("<II", data, optional + 96 + 5 * 8)
    sections = []
    for i in range(count):
        at = optional + optional_size + 40 * i
        name = data[at:at + 8].rstrip(b"\0").decode()
        virtual_size, rva, raw_size, raw = struct.unpack_from("<IIII", data, at + 8)
        sections.append((name, rva, virtual_size, raw, raw_size))
    return image_base, relocation_rva, relocation_size, sections


def read_rva(data, sections, rva, size):
    for _, start, virtual_size, raw, raw_size in sections:
        if start <= rva < start + max(virtual_size, raw_size):
            return data[raw + rva - start: raw + rva - start + size]
    return b""


def used_string_addresses(data):
    """Addresses the code (.text) refers to through relocated 32-bit operands, as RVAs."""
    image_base, relocation_rva, relocation_size, sections = pe_sections(data)
    relocations = read_rva(data, sections, relocation_rva, relocation_size)
    _, text_start, text_size, _, _ = next(s for s in sections if s[0] == ".text")
    text_end = text_start + text_size
    addresses, at = set(), 0
    while at + 8 <= len(relocations):
        page, size = struct.unpack_from("<II", relocations, at)
        if size < 8:
            break
        for (entry,) in struct.iter_unpack("<H", relocations[at + 8: at + size]):
            site = page + (entry & 0xFFF)
            if entry >> 12 == 3 and text_start <= site < text_end:
                value = struct.unpack("<I", read_rva(data, sections, site, 4))[0]
                addresses.add(value - image_base)
        at += size
    return sections, addresses


def menu_strings(game_exe):
    data = open(game_exe, "rb").read()
    sections, addresses = used_string_addresses(data)
    name, rva, virtual_size, raw, raw_size = next(s for s in sections if s[0] == ".rdata")
    rdata = data[raw: raw + raw_size]
    # The libraries linked after the game's own code (the JPEG decoder, MFC, the C++ runtime) keep their strings
    # after the game's; the JPEG library's copyright line starts them.
    libraries = rdata.find(b"Copyright (C) 1998, Thomas G. Lane")
    strings = []
    for match in re.finditer(rb"(?<=\x00)[\x20-\x7e]{2,}(?=\x00)", rdata):
        if 0 <= libraries <= match.start():
            break
        text = match.group().decode("ascii")
        if rva + match.start() in addresses and looks_shown(text):
            if text not in strings:
                strings.append(text)
    return strings


def game_executable(path):
    """The executable with the game's code: game.exe (Steam) or, without one, gurumin.exe (GOG)."""
    if os.path.isfile(path):
        folder, name = os.path.split(path)
        steam = os.path.join(folder, "game.exe")
        # Steam's gurumin.exe beside game.exe is the same program.
        return steam if name.lower() == "gurumin.exe" and os.path.isfile(steam) else path
    for name in ("game.exe", "gurumin.exe"):
        executable = os.path.join(path, name)
        if os.path.isfile(executable):
            return executable
    sys.exit("%s has no game.exe or gurumin.exe; give the Gurumin game folder" % path)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    game = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else "menus.tsv"
    existing = []
    if os.path.exists(out):
        existing = open(out, encoding="utf-8-sig").read().splitlines()
    known = {line.split("\t")[0] for line in existing if "\t" in line}
    new = [s for s in menu_strings(game_executable(game)) if s not in known]
    with open(out, "w", encoding="utf-8", newline="\r\n") as table:
        if not existing:
            table.write("# Gurumin menus: <English><TAB><translation>, UTF-8. Untranslated lines stay English.\n")
        for line in existing:
            table.write(line + "\n")
        for text in new:
            table.write(text + "\t\n")
    print("%s: %d strings (%d new)" % (out, len(known) + len(new), len(new)))


if __name__ == "__main__":
    main()
