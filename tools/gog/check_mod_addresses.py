"""Run every game address constant in the mod's sources through the Steam-to-GOG alignment.

Run with: python -I tools/gog/check_mod_addresses.py
Writes build/gog/gog_addresses.tsv (one row per address use) and prints the ones that need a hand check.
"""
import bisect
import collections
import os
import re
import struct
import sys

import pefile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from steam_to_gog import Alignment, GOG_EXE, OUT, REPOSITORY, STEAM_EXE  # noqa: E402

SOURCES = os.path.join(REPOSITORY, "src")
# Files whose large hex constants are data formats or character codes, never game addresses.
NOT_ADDRESS_FILES = {"edge_aa_bytecode.hpp", "sharp_text_layout.hpp", "mod_file_rules.hpp", "music_rules.hpp",
                     "unicode_text_map.hpp", "vr_protocol.hpp", "menu_text_rules.hpp", "crash_trace.hpp",
                     "gog_addresses.hpp", "game_build.hpp"}
NOT_ADDRESSES = {0xffffff, 0x100000, 0x108840, 0x553e3cc7}
SMALL_ADDRESSES = {("launcher.hpp", 0x17ed)}  # the only game address below 0x100000
FILE_OFFSET_LINES = {("display.cpp", "const unsigned offsets[]"), ("display.cpp", "bytes.data() + 0x567559")}


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"), text, flags=re.S)
    return [re.sub(r"//.*", "", line) for line in text.split("\n")]


def address_uses(size_of_image):
    """(file, line, value, kind) with kind 'rva' or 'file offset'."""
    for name in sorted(os.listdir(SOURCES)):
        if not name.endswith((".hpp", ".cpp", ".h")) or name in NOT_ADDRESS_FILES:
            continue
        with open(os.path.join(SOURCES, name), encoding="utf-8", errors="replace") as f:
            for number, line in enumerate(strip_comments(f.read()), 1):
                file_offsets = any(name == n and marker in line for n, marker in FILE_OFFSET_LINES)
                for match in re.finditer(r"\b0x([0-9a-fA-F]+)[uUlL]*\b", line):
                    value = int(match.group(1), 16)
                    if value in NOT_ADDRESSES:
                        continue
                    if (name, value) in SMALL_ADDRESSES or 0x100000 <= value < size_of_image:
                        yield name, number, value, "file offset" if file_offsets else "rva"


def imports_by_name(path):
    pe = pefile.PE(path)
    return {(d.dll.lower(), i.name or i.ordinal): i.address - pe.OPTIONAL_HEADER.ImageBase
            for d in pe.DIRECTORY_ENTRY_IMPORT for i in d.imports}


class Checker:
    def __init__(self):
        self.alignment = Alignment()
        self.steam, self.gog = self.alignment.steam, self.alignment.gog
        steam_iat, gog_iat = imports_by_name(STEAM_EXE), imports_by_name(GOG_EXE)
        for key, slot in steam_iat.items():
            if key in gog_iat:
                self.alignment.references[slot] = collections.Counter({gog_iat[key]: 1000})
        self.data = {s: self.alignment.data_points(s) for s in (".rdata", ".data")}

    def function_around(self, rva):
        """Instruction indexes of the padding-delimited stretch of Steam code holding rva."""
        code = self.alignment.steam_code
        first = last = code.index_at(rva)
        while first > 0 and code.tokens[first - 1] != b"\xcc":
            first -= 1
        while last + 1 < len(code.tokens) and code.tokens[last + 1] != b"\xcc":
            last += 1
        return range(first, last + 1)

    def check_code(self, rva):
        gog = self.alignment.code_address(rva)
        if gog is None:
            return None, "HAND", "this instruction has no GOG counterpart"
        code = self.alignment.steam_code
        span = self.function_around(rva)
        unmatched = [code.starts[i] for i in span if i not in self.alignment.instruction]
        deltas = {self.alignment.gog_code.starts[self.alignment.instruction[i]] - code.starts[i]
                  for i in span if i in self.alignment.instruction}
        where = f"function {code.starts[span.start]:#x}, {len(span)} instructions"
        if unmatched:
            nearest = min(abs(rva - u) for u in unmatched)
            return gog, "CHANGED", (f"{where}: {len(unmatched)} unmatched (first {unmatched[0]:#x}, "
                                    f"nearest {nearest} bytes away)")
        if len(deltas) != 1:
            return gog, "CHANGED", f"{where}: GOG copy is not contiguous"
        return gog, "ok", where + " identical"

    def check_data(self, section, rva):
        references = self.alignment.references.get(rva)
        points = self.data[section]
        i = bisect.bisect_right(points, (rva, float("inf")))
        below = points[i - 1] if i else None
        above = points[i] if i < len(points) else None
        if references:
            gog, votes = references.most_common(1)[0]
            total = sum(references.values())
            if votes / total < 0.9:
                return gog, "HAND", "references disagree: " + ", ".join(
                    f"{g:#x}x{n}" for g, n in references.most_common(3))
            note = f"{votes} of {total} code/pointer references agree"
            return gog, "ok" if votes > 1 or self.neighbour_agrees(points, rva, gog - rva) else "weak", note
        if below and above and below[1] == above[1]:
            return rva + below[1], "weak", (f"not referenced directly; neighbours {below[0]:#x} and "
                                            f"{above[0]:#x} have the same delta")
        neighbours = ", ".join(f"{a:#x}{'+' if d >= 0 else '-'}{abs(d):#x}" for a, d in filter(None, (below, above)))
        guess = rva + below[1] if below else None
        return guess, "HAND", f"not referenced directly and neighbours differ ({neighbours})"

    @staticmethod
    def neighbour_agrees(points, rva, delta):
        i = bisect.bisect_left(points, (rva,))
        return any(0 <= j < len(points) and points[j][0] != rva and points[j][1] == delta
                   for j in (i - 1, i + 1))

    def check(self, rva):
        section = self.steam.section_of(rva)
        if section == ".text":
            return (section,) + self.check_code(rva)
        if section in self.data:
            return (section,) + self.check_data(section, rva)
        return section, None, "HAND", "outside .text/.rdata/.data"

    def check_file_offset(self, offset):
        steam, gog = pefile.PE(STEAM_EXE), pefile.PE(GOG_EXE)
        rva = steam.get_rva_from_offset(offset)
        section = self.steam.section_of(rva)
        if section == ".text":
            _, gog_rva, status, note = self.check(rva)
        elif section == ".rsrc":
            gog_rva = rva - self.steam.sections[section][0] + self.gog.sections[section][0]
            same = self.steam.memory[rva:rva + 16] == self.gog.memory[gog_rva:gog_rva + 16]
            status, note = ("ok", "same bytes at the same .rsrc offset") if same else ("HAND", "bytes differ")
        else:
            return section, None, "HAND", "unexpected section for a file offset"
        if gog_rva is not None:
            note = f"GOG file offset {gog.get_offset_from_rva(gog_rva):#x}; " + note
        return section, gog_rva, status, note

    def call_targets_agree(self, rva, gog_rva):
        if self.steam.memory[rva] != 0xE8:
            return True
        target = rva + 5 + struct.unpack_from("<i", self.steam.memory, rva + 1)[0]
        gog_target = gog_rva + 5 + struct.unpack_from("<i", self.gog.memory, gog_rva + 1)[0]
        return self.alignment.code_address(target) == gog_target


def check_all():
    """Every address use in src/ with its GOG counterpart:
    (file, line, value, kind, section, gog, status, note)."""
    checker = Checker()
    rows = []
    for name, line, value, kind in address_uses(checker.steam.size):
        section, gog, status, note = (checker.check_file_offset if kind == "file offset" else checker.check)(value)
        if status == "ok" and section == ".text" and kind == "rva" and not checker.call_targets_agree(value, gog):
            status, note = "HAND", "call target differs; " + note
        rows.append((name, line, value, kind, section, gog, status, note))
    return rows


def main():
    os.makedirs(OUT, exist_ok=True)
    rows = check_all()
    with open(os.path.join(OUT, "gog_addresses.tsv"), "w", newline="\n") as f:
        f.write("file\tline\tsteam\tkind\tsection\tgog\tdelta\tstatus\tnote\n")
        for name, line, value, kind, section, gog, status, note in rows:
            shown = "" if gog is None else f"{gog:#x}"
            delta = "" if gog is None or kind != "rva" else f"{gog - value:+#x}"
            f.write(f"{name}\t{line}\t{value:#x}\t{kind}\t{section}\t{shown}\t{delta}\t{status}\t{note}\n")

    unique = {(value, kind): (section, status) for _, _, value, kind, section, _, status, _ in rows}
    print(f"{len(rows)} uses, {len(unique)} distinct addresses")
    for key, count in sorted(collections.Counter(unique.values()).items()):
        print(f"  {key}: {count}")
    print()
    seen = set()
    for name, line, value, kind, section, gog, status, note in rows:
        if status == "ok" or (value, status) in seen:
            continue
        seen.add((value, status))
        print(f"{status}\t{name}:{line}\t{value:#x} {section} -> {'?' if gog is None else hex(gog)}\t{note}")


if __name__ == "__main__":
    main()
