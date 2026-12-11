"""Text beyond Shift-JIS for Gurumin translations.

The game stores text as Shift-JIS. Characters Shift-JIS lacks (accented Latin
letters, for example) are written as unassigned Shift-JIS codes, and
text\\characters.tsv next to gurumin.exe tells Gurumin Enhanced Rendering which
character each code stands for. The mod draws them into the game's font.

  python tools/unicode_text.py encode translated.txt game.txt --map characters.tsv
      UTF-8 in, Shift-JIS out; new characters get the next free code and are
      added to the map (an existing map keeps its codes).
  python tools/unicode_text.py decode game.txt translated.txt --map characters.tsv
      Shift-JIS with placeholders back to UTF-8.

Up to 628 characters beyond Shift-JIS fit (alphabetic scripts; not Hangul).
"""
import argparse
import sys


def placeholder_codes():
    """The codes the mod accepts, in the order new characters get them."""
    def trails(first, last):
        return [t for t in range(first, last + 1) if t != 0x7F]
    rows = [(0x85, trails(0x40, 0xFC)), (0x86, trails(0x40, 0xFC)),
            (0x84, trails(0xBF, 0xFC)), (0x87, trails(0x9D, 0xFC)),
            (0x88, trails(0x40, 0x9E))]
    return [lead << 8 | trail for lead, trails_of_row in rows for trail in trails_of_row]


def read_map(path):
    characters = {}
    try:
        with open(path, encoding="utf-8-sig") as file:
            for number, line in enumerate(file, 1):
                line = line.rstrip("\r\n")
                if not line or line.startswith("#"):
                    continue
                code, _, character = line.partition("\t")
                if len(code) != 4 or len(character) != 1:
                    sys.exit(f"{path} line {number}: expected <code><TAB><character>")
                characters[character] = int(code, 16)
    except FileNotFoundError:
        pass
    return characters


def write_map(path, characters):
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write("# Characters beyond Shift-JIS: <placeholder code><TAB><character>\n")
        for character, code in sorted(characters.items(), key=lambda item: item[1]):
            file.write(f"{code:04x}\t{character}\n")


def encode(text, characters):
    free = [code for code in placeholder_codes() if code not in characters.values()]
    out = bytearray()
    for character in text:
        try:
            out += character.encode("cp932")
            continue
        except UnicodeEncodeError:
            pass
        if character not in characters:
            if ord(character) > 0xFFFF:
                sys.exit(f"U+{ord(character):X} is outside the BMP; the game cannot show it")
            if not free:
                sys.exit("more than 628 characters beyond Shift-JIS")
            characters[character] = free.pop(0)
        out += characters[character].to_bytes(2, "big")
    return bytes(out)


def decode(data, characters):
    by_code = {code: character for character, code in characters.items()}
    out, i = [], 0
    while i < len(data):
        byte = data[i]
        if (0x81 <= byte <= 0x9F or 0xE0 <= byte <= 0xFC) and i + 1 < len(data):
            pair = data[i:i + 2]
            code = int.from_bytes(pair, "big")
            out.append(by_code[code] if code in by_code else pair.decode("cp932", "replace"))
            i += 2
        else:
            out.append(bytes([byte]).decode("cp932", "replace"))
            i += 1
    return "".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("action", choices=["encode", "decode"])
    parser.add_argument("source")
    parser.add_argument("target")
    parser.add_argument("--map", default="characters.tsv")
    args = parser.parse_args()
    characters = read_map(args.map)
    if args.action == "encode":
        with open(args.source, encoding="utf-8-sig", newline="") as file:
            data = encode(file.read(), characters)
        with open(args.target, "wb") as file:
            file.write(data)
        write_map(args.map, characters)
        print(f"{len(characters)} characters beyond Shift-JIS in {args.map}")
    else:
        with open(args.source, "rb") as file:
            text = decode(file.read(), characters)
        with open(args.target, "w", encoding="utf-8", newline="") as file:
            file.write(text)


if __name__ == "__main__":
    main()
