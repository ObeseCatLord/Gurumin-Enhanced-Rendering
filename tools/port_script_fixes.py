r"""Port script fixes made to the English map.txt onto another language's map.txt.

    port_script_fixes.py <english_original.txt> <english_fixed.txt> <other_original.txt> <out.txt>
                         [--table translations.tsv] [--report r.txt]

All files are decoded scripts (gurumin-decomp tools/itm_tool.py decode). The other language's script has the same
code as the English one; only its text lines differ. Each change from english_original to english_fixed is applied
to the other script where the lines it changes are the same in both languages (code). Where they differ (text
translated for that language), the other language's lines are kept. Added lines are inserted at the matching place.
The report lists every change: applied, kept (text), and added lines that contain English words, which may need a
translation. A table (script_fix_japanese.tsv) then replaces or drops those lines: see the comment at its top.
"""
import difflib
import re
import sys

ENGLISH_WORD = re.compile(r'"[^"]*[A-Za-z]{3,}[^"]*"')


def read_lines(path):
    return open(path, "rb").read().decode("cp932").split("\r\n")


QUOTED = re.compile(r'"([^"]*)"')
FILE_NAME = re.compile(r"^[\w.-]+\.\w{2,4}$")


def is_text_line(line):
    """A line that shows text: a quoted string that is not a file name. Comment lines are not text."""
    code = line.split("//", 1)[0]
    return any(not FILE_NAME.match(q) for q in QUOTED.findall(code) if q.strip())


def signature(line):
    """The line with its strings blanked: Message(18,"","","","");"""
    return QUOTED.sub('""', line.split("//", 1)[0]).strip()


def shown_text(line):
    return " ".join(QUOTED.findall(line.split("//", 1)[0])).replace("\u3000", " ")


def reworded(english, fixed):
    """True when `fixed` is a new wording of the `english` line (the same call). Menu choices (SelText) must also read
    alike: a different choice is new content, not a rewording."""
    if signature(english) != signature(fixed):
        return False
    if signature(fixed).startswith("SelText"):
        return difflib.SequenceMatcher(None, shown_text(english).lower(), shown_text(fixed).lower()).ratio() > 0.5
    return True


ORIGINAL_TEXT = re.compile(r'Original text is "([^"]+)"')


def with_original_text(line):
    """Lines the fixes took from the PSP version note its Japanese text in a comment: use it."""
    original = ORIGINAL_TEXT.search(line)
    code = line.split("//", 1)[0]
    strings = QUOTED.findall(code)
    if not original or len(strings) != 1 or not strings[0]:
        return None
    return code.replace('"%s"' % strings[0], '"%s"' % original.group(1)).rstrip()


def counterparts(english, other):
    """For every English line: (index of the matching line in the other script, same text?).
    Lines in replaced blocks of equal length pair up by position (translated lines); others map to the block start."""
    pairs = [None] * len(english)
    opcodes = difflib.SequenceMatcher(None, english, other, autojunk=False).get_opcodes()
    for tag, e1, e2, o1, o2 in opcodes:
        for k in range(e2 - e1):
            if tag == "equal":
                pairs[e1 + k] = (o1 + k, True)
            elif tag == "replace" and e2 - e1 == o2 - o1:
                pairs[e1 + k] = (o1 + k, False)
            else:
                pairs[e1 + k] = (o1, None)          # no line of its own in the other script
    return pairs, len(other)


def port(original, fixed, other):
    pairs, other_length = counterparts(original, other)

    def position_before(index):
        return pairs[index][0] if index < len(pairs) else other_length

    edits = []   # (other_start, other_end, new_lines)
    report = []
    for tag, a1, a2, b1, b2 in difflib.SequenceMatcher(None, original, fixed, autojunk=False).get_opcodes():
        if tag == "equal":
            continue
        if a1 == a2:                                   # lines added by the fix
            at = position_before(a1)
            edits.append((at, at, fixed[b1:b2]))
            report.append(("added", a1 + 1, fixed[b1:b2]))
            continue
        changed = [pairs[i] for i in range(a1, a2)]
        if all(same for _, same in changed) and \
                [o for o, _ in changed] == list(range(changed[0][0], changed[0][0] + len(changed))):
            edits.append((changed[0][0], changed[-1][0] + 1, fixed[b1:b2]))   # code: same in both
            report.append(("applied", a1 + 1, fixed[b1:b2]))
            continue
        # The English lines here differ in the other script (translated text). Text lines the fix only reworded keep
        # the other script's line; new text stays English (reported); code lines are taken over in the fix's order.
        texts = [(i, pairs[i][0]) for i in range(a1, a2) if pairs[i][1] is False and is_text_line(original[i])]
        merged, used, new_text = [], set(), []
        for line in fixed[b1:b2]:
            if not is_text_line(line):
                merged.append(line)
                continue
            match = next(((i, o) for i, o in texts if (i, o) not in used and reworded(original[i], line)), None)
            if match:
                used.add(match)
                merged.append(other[match[1]])
            elif with_original_text(line):
                merged.append(with_original_text(line))
            else:
                merged.append(line)
                new_text.append(line)
        own = [o for o, same in (pairs[i] for i in range(a1, a2)) if same is not None]
        if own:
            edits.append((min(own), max(own) + 1, merged))
        else:
            at = position_before(a1)
            edits.append((at, at, merged))
        report.append(("kept", a1 + 1, fixed[b1:b2]))
        if new_text:
            report.append(("new English text", a1 + 1, new_text))
    edits.sort(key=lambda e: (e[0], e[1]))
    out, position = [], 0
    for start, end, new_lines in edits:
        if start < position:
            report.append(("overlap skipped", start + 1, new_lines))
            continue
        out += other[position:start] + new_lines
        position = end
    out += other[position:]
    return out, report


def table_key(line):
    return re.sub(r"\s", "", line.split("//", 1)[0]).replace("\uff0c", ",")


def read_table(path):
    """Line rows: english<TAB>replacement. Rows "script N<TAB>keep" keep the other language's script N unchanged."""
    table, kept_scripts = {}, []
    for row in open(path, encoding="utf-8").read().splitlines():
        if not row.strip() or row.startswith("#"):
            continue
        english, _, replacement = row.partition("\t")
        if english.startswith("script ") and replacement == "keep":
            kept_scripts.append(int(english.split()[1]))
        else:
            table[table_key(english)] = replacement
    return table, kept_scripts


def script_range(lines, number):
    start = lines.index("#Script:%05d" % number)
    return start, lines.index("#EndScript", start)


def keep_scripts(out, other, numbers):
    for number in numbers:
        start, end = script_range(out, number)
        other_start, other_end = script_range(other, number)
        out[start:end] = other[other_start:other_end]
    return out


def apply_table(lines, table):
    """Replace or drop every line the table names; returns the new lines and the table rows never used."""
    out, used = [], set()
    for line in lines:
        key = table_key(line)
        if key and key in table:
            used.add(key)
            if table[key]:
                indent = line[:len(line) - len(line.lstrip())]
                out.append(indent + table[key])
            continue
        out.append(line)
    return out, [key for key in table if key not in used]


def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    original, fixed, other = (read_lines(p) for p in sys.argv[1:4])
    out, report = port(original, fixed, other)
    if "--table" in sys.argv:
        table, kept_scripts = read_table(sys.argv[sys.argv.index("--table") + 1])
        out, unused = apply_table(keep_scripts(out, other, kept_scripts), table)
        for key in unused:
            print("table row not used: " + key)
    open(sys.argv[4], "wb").write("\r\n".join(out).encode("cp932"))
    counts = {}
    for kind, _, _ in report:
        counts[kind] = counts.get(kind, 0) + 1
    print("%s: %s" % (sys.argv[4], ", ".join("%d %s" % (n, k) for k, n in sorted(counts.items()))))
    if "--report" in sys.argv:
        with open(sys.argv[sys.argv.index("--report") + 1], "w", encoding="utf-8") as f:
            for kind, line, lines in report:
                english = [l for l in lines if ENGLISH_WORD.search(l)]
                if kind == "new English text" or (kind in ("added", "applied") and english):
                    f.write("%s at English line %d%s\n" % (kind, line, " (English text)" if english else ""))
                    for l in lines:
                        f.write("    " + l + "\n")


if __name__ == "__main__":
    main()
