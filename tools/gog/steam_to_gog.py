"""Align the Steam game.exe with the GOG gurumin.exe (both 1.4) and write an address range table.

Run with: python -I tools/gog/steam_to_gog.py (see STEAM_EXE / GOG_EXE below)
Outputs, in build/gog/:
  steam_to_gog_ranges.tsv  section, steam_start, steam_end (exclusive), delta (all RVAs)
  steam_to_gog_report.txt  coverage per section and the Steam stretches that do not map
The other script (check_mod_addresses.py) imports Alignment from here.
"""
import bisect
import collections
import difflib
import os
import struct

import capstone
import pefile

# The two executables (not part of this repository): set GURUMIN_STEAM_EXE to an
# unpatched Steam game.exe and GURUMIN_GOG_EXE to the GOG gurumin.exe.
STEAM_EXE = os.environ.get("GURUMIN_STEAM_EXE", "game.exe")
GOG_EXE = os.environ.get("GURUMIN_GOG_EXE", "gurumin.exe")
REPOSITORY = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(REPOSITORY, "build", "gog")
SECTIONS = (".text", ".rdata", ".data")


class Image:
    def __init__(self, path):
        pe = pefile.PE(path)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        self.size = pe.OPTIONAL_HEADER.SizeOfImage
        self.memory = pe.get_memory_mapped_image().ljust(self.size, b"\0")
        self.sections = {s.Name.rstrip(b"\0").decode(): (s.VirtualAddress, s.VirtualAddress + s.Misc_VirtualSize,
                                                         s.VirtualAddress + min(s.SizeOfRawData, s.Misc_VirtualSize))
                         for s in pe.sections}
        self.relocations = set()
        for block in pe.DIRECTORY_ENTRY_BASERELOC:
            self.relocations.update(e.rva for e in block.entries if e.type == 3)
        self.sorted_relocations = sorted(self.relocations)

    def relocations_in(self, start, end):
        i = bisect.bisect_left(self.sorted_relocations, start)
        while i < len(self.sorted_relocations) and self.sorted_relocations[i] < end:
            yield self.sorted_relocations[i]
            i += 1

    def pointer_target(self, rva):
        return struct.unpack_from("<I", self.memory, rva)[0] - self.base

    def section_of(self, rva):
        for name, (start, end, _) in self.sections.items():
            if start <= rva < end:
                return name
        return None


class Code:
    """Linear disassembly of .text into (rva, size, token); tokens ignore anything that moves."""

    def __init__(self, image):
        start, end, _ = image.sections[".text"]
        self.starts, self.sizes, self.tokens = [], [], []
        disassembler = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        at = start
        while at < end:
            if at in image.relocations:  # jump table entry
                self.add(at, 4, b"PTR")
                at += 4
                continue
            decoded = next(disassembler.disasm_lite(image.memory[at:at + 15], at, 1), None)
            if decoded is None:
                self.add(at, 1, image.memory[at:at + 1])
                at += 1
                continue
            _, size, mnemonic, _ = decoded
            code = bytearray(image.memory[at:at + size])
            for site in image.relocations_in(at, at + size):
                code[site - at:site - at + 4] = b"\0\0\0\0"
            if size >= 5 and (mnemonic == "call" or mnemonic[0] == "j") and code[0] in (0xE8, 0xE9, 0x0F):
                code[-4:] = b"\0\0\0\0"
            self.add(at, size, bytes(code))
            at += size

    def add(self, rva, size, token):
        self.starts.append(rva)
        self.sizes.append(size)
        self.tokens.append(token)

    def index_at(self, rva):
        return bisect.bisect_right(self.starts, rva) - 1


def increasing_anchors(pairs):
    """Longest run of (i, j) pairs, sorted by i, whose j values also increase."""
    tails, tail_index, previous = [], [], [None] * len(pairs)
    for n, (_, j) in enumerate(pairs):
        k = bisect.bisect_left(tails, j)
        if k == len(tails):
            tails.append(j)
            tail_index.append(n)
        else:
            tails[k] = j
            tail_index[k] = n
        previous[n] = tail_index[k - 1] if k else None
    chain = []
    n = tail_index[-1] if tail_index else None
    while n is not None:
        chain.append(pairs[n])
        n = previous[n]
    return chain[::-1]


def unique_grams(sequence, lo, hi, k):
    seen = {}
    for i in range(lo, hi - k + 1):
        gram = tuple(sequence[i:i + k])
        seen[gram] = None if gram in seen else i
    return {gram: i for gram, i in seen.items() if i is not None}


def align_sequences(a, b):
    """Patience diff: list of matched (index_a, index_b)."""
    matches = []
    work = [(0, len(a), 0, len(b))]
    while work:
        a_lo, a_hi, b_lo, b_hi = work.pop()
        while a_lo < a_hi and b_lo < b_hi and a[a_lo] == b[b_lo]:
            matches.append((a_lo, b_lo))
            a_lo, b_lo = a_lo + 1, b_lo + 1
        while a_lo < a_hi and b_lo < b_hi and a[a_hi - 1] == b[b_hi - 1]:
            a_hi, b_hi = a_hi - 1, b_hi - 1
            matches.append((a_hi, b_hi))
        if a_lo == a_hi or b_lo == b_hi:
            continue
        chain = []
        for k in (12, 6, 3, 1):
            in_b = unique_grams(b, b_lo, b_hi, k)
            pairs = sorted((i, in_b[gram]) for gram, i in unique_grams(a, a_lo, a_hi, k).items() if gram in in_b)
            chain = increasing_anchors(pairs)
            if chain:
                break
        if not chain:
            if (a_hi - a_lo) * (b_hi - b_lo) <= 4_000_000:
                matcher = difflib.SequenceMatcher(None, a[a_lo:a_hi], b[b_lo:b_hi], autojunk=False)
                for block in matcher.get_matching_blocks():
                    matches.extend((a_lo + block.a + n, b_lo + block.b + n) for n in range(block.size))
            continue
        next_a, next_b = a_lo, b_lo
        for i, j in chain:
            if i < next_a or j < next_b:
                continue
            work.append((next_a, i, next_b, j))
            matches.append((i, j))
            next_a, next_b = i + 1, j + 1
        work.append((next_a, a_hi, next_b, b_hi))
    return sorted(matches)


class Alignment:
    def __init__(self):
        self.steam, self.gog = Image(STEAM_EXE), Image(GOG_EXE)
        self.steam_code, self.gog_code = Code(self.steam), Code(self.gog)
        self.instruction = dict(align_sequences(self.steam_code.tokens, self.gog_code.tokens))
        # steam rva of a referenced address -> how often each GOG rva was seen for it
        self.references = collections.defaultdict(collections.Counter)
        self.collect_code_references()
        self.follow_data_pointers()

    def collect_code_references(self):
        a, b = self.steam_code, self.gog_code
        for i, j in self.instruction.items():
            s, g, size = a.starts[i], b.starts[j], a.sizes[i]
            for site in self.steam.relocations_in(s, s + size):
                if g + site - s in self.gog.relocations:
                    self.add_reference(self.steam.pointer_target(site), self.gog.pointer_target(g + site - s))
            code = self.steam.memory[s:s + size]
            if size >= 5 and code[0] in (0xE8, 0xE9, 0x0F) and a.tokens[i][-4:] == b"\0\0\0\0":
                steam_target = s + size + struct.unpack("<i", code[-4:])[0]
                gog_target = g + size + struct.unpack("<i", self.gog.memory[g + size - 4:g + size])[0]
                self.add_reference(steam_target, gog_target)

    def add_reference(self, steam_rva, gog_rva):
        if 0 <= steam_rva < self.steam.size and 0 <= gog_rva < self.gog.size:
            self.references[steam_rva][gog_rva] += 1

    def follow_data_pointers(self):
        """Pointers stored in referenced data (vtables, name tables) map further addresses."""
        pending = [s for s in self.references if self.steam.section_of(s) in (".rdata", ".data")]
        visited = set()
        while pending:
            start = pending.pop()
            gog_start = self.best(start)
            for offset in range(0, 0x400, 4):
                s, g = start + offset, gog_start + offset
                if s in visited or (offset and s in self.references):
                    break
                if s not in self.steam.relocations or g not in self.gog.relocations:
                    break
                visited.add(s)
                self.references[s][g] += 1
                target, gog_target = self.steam.pointer_target(s), self.gog.pointer_target(g)
                if target not in self.references and self.steam.section_of(target) in (".rdata", ".data"):
                    pending.append(target)
                self.add_reference(target, gog_target)

    def best(self, steam_rva):
        return self.references[steam_rva].most_common(1)[0][0]

    def code_address(self, rva):
        """GOG rva for a Steam .text rva inside a matched instruction, else None."""
        i = self.steam_code.index_at(rva)
        j = self.instruction.get(i)
        return None if j is None else self.gog_code.starts[j] + rva - self.steam_code.starts[i]

    def code_points(self):
        for i, j in sorted(self.instruction.items()):
            yield self.steam_code.starts[i], self.steam_code.sizes[i], self.gog_code.starts[j] - self.steam_code.starts[i]

    def data_points(self, section):
        """Sorted (rva, delta) of the referenced addresses of a data section, majority vote per address."""
        start, end, _ = self.steam.sections[section]
        return sorted((s, self.best(s) - s) for s in self.references if start <= s < end)

    def ranges(self, section):
        """(steam_start, steam_end, delta); a range never bridges two different deltas."""
        points = ((s, size, d) for s, size, d in self.code_points()) if section == ".text" \
            else ((s, 1, d) for s, d in self.data_points(section))
        result = []
        for s, size, delta in points:
            if result and result[-1][2] == delta:
                result[-1][1] = s + size
            else:
                result.append([s, s + size, delta])
        return result

    def bytes_agreeing(self, section, ranges):
        """Initialised bytes of a data section that are equal in both files under the table."""
        _, _, raw_end = self.steam.sections[section]
        checked = equal = 0
        for start, end, delta in ranges:
            for s in range(start, min(end, raw_end) - 3, 4):
                checked += 4
                if s in self.steam.relocations:
                    equal += 4 * (s + delta in self.gog.relocations)
                else:
                    equal += 4 * (self.steam.memory[s:s + 4] == self.gog.memory[s + delta:s + delta + 4])
        return equal, checked


def main():
    os.makedirs(OUT, exist_ok=True)
    alignment = Alignment()
    steam_code = alignment.steam_code
    table, report = ["section\tsteam_start\tsteam_end\tdelta"], []

    def signed(delta):
        return ("-" if delta < 0 else "+") + hex(abs(delta))

    for section in SECTIONS:
        ranges = alignment.ranges(section)
        table += [f"{section}\t{s:#x}\t{e:#x}\t{signed(d)}" for s, e, d in ranges]
        start, end, _ = alignment.steam.sections[section]
        report.append(f"== {section}: Steam {start:#x}-{end:#x}, {len(ranges)} ranges")
        covered = sum(e - s for s, e, _ in ranges)
        report.append(f"   inside a range: {covered:#x} of {end - start:#x} bytes ({100 * covered / (end - start):.2f}%)")
        if section == ".text":
            total = sum(size for size, token in zip(steam_code.sizes, steam_code.tokens) if token != b"\xcc")
            matched = sum(steam_code.sizes[i] for i in alignment.instruction if steam_code.tokens[i] != b"\xcc")
            report.append(f"   instructions matched (padding excluded): {matched:#x} of {total:#x} bytes "
                          f"({100 * matched / total:.3f}%)")
        else:
            points = alignment.data_points(section)
            conflicting = sum(1 for s, _ in points if len(alignment.references[s]) > 1)
            equal, checked = alignment.bytes_agreeing(section, ranges)
            report.append(f"   referenced addresses mapped: {len(points)}, with conflicting evidence: {conflicting}")
            if checked:
                report.append(f"   initialised bytes equal under the table: {equal:#x} of {checked:#x} "
                              f"({100 * equal / checked:.2f}%)")
        deltas = collections.Counter()
        for s, e, d in ranges:
            deltas[d] += e - s
        report.append("   largest deltas by bytes: " + ", ".join(f"{signed(d)}={n:#x}" for d, n in deltas.most_common(8)))

    report.append("== Steam code with no GOG counterpart (runs of 16 bytes or more, padding excluded)")
    runs, current = [], None
    for i, (rva, size, token) in enumerate(zip(steam_code.starts, steam_code.sizes, steam_code.tokens)):
        if i in alignment.instruction or token == b"\xcc":
            current = None
        elif current:
            current[1] = rva + size
        else:
            current = [rva, rva + size]
            runs.append(current)
    large = [(s, e) for s, e in runs if e - s >= 16]
    report.append(f"   {len(runs)} unmatched runs, {len(large)} of 16 bytes or more, "
                  f"{sum(e - s for s, e in runs):#x} bytes in all")
    report += [f"   {s:#x}-{e:#x} ({e - s} bytes)" for s, e in large]

    with open(os.path.join(OUT, "steam_to_gog_ranges.tsv"), "w", newline="\n") as f:
        f.write("\n".join(table) + "\n")
    with open(os.path.join(OUT, "steam_to_gog_report.txt"), "w", newline="\n") as f:
        f.write("\n".join(report) + "\n")
    print("\n".join(report[:90]))


if __name__ == "__main__":
    main()
