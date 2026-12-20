#!/usr/bin/env python3
"""zloc_extract.py - keeps src/core/zloc_table.inc in step with the loader's own text.

Every user-visible string of ZGirlsLoader / ZGirlsMobile that the game's own core/localization files do not hold is written in the code as an
English / Spanish pair:

    zloc::tr("Back", "Atrás")          a call
    ZP("Back", "Atrás")                a table row  (zloc.h)

This script reads every such pair out of src/ and writes them to src/core/zloc_table.inc, the built-in table that mods/LangZLoader/Z_en_loc.json and
Z_es_loc.json are first written from.  The English text is the key (the same convention as core's es_loc.json); two pairs with the same English
text must carry the same Spanish.

    python3 tools/zloc_extract.py            rewrite src/core/zloc_table.inc
    python3 tools/zloc_extract.py --check    exit 1 when the table is out of date or a pair conflicts (the ctest `zloc_table`)
    python3 tools/zloc_extract.py --list     print the pairs
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
OUT = os.path.join(SRC, "core", "zloc_table.inc")


def lex(src):
    """[(kind, text)] without whitespace and comments; kind in string / ident / punct / other."""
    toks = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if c in " \t\r\n":
            i += 1
        elif src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif c == '"':
            j = i + 1
            while j < n and src[j] != '"':
                j += 2 if src[j] == "\\" else 1
            j = min(n, j + 1)
            toks.append(("string", src[i:j]))
            i = j
        elif c == "'":
            j = i + 1
            while j < n and src[j] != "'":
                j += 2 if src[j] == "\\" else 1
            toks.append(("other", src[i:j + 1]))
            i = j + 1
        elif c.isalpha() or c == "_":
            j = i
            while j < n and (src[j].isalnum() or src[j] == "_"):
                j += 1
            toks.append(("ident", src[i:j]))
            i = j
        elif src.startswith("::", i):
            toks.append(("punct", "::"))
            i += 2
        else:
            toks.append(("punct", c))
            i += 1
    return toks


_SIMPLE = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"', "'": "'", "a": "\a", "b": "\b", "f": "\f", "v": "\v", "?": "?"}


def unescape(lit):
    body, out, i = lit[1:-1], [], 0
    while i < len(body):
        ch = body[i]
        if ch != "\\":
            out.append(ch)
            i += 1
            continue
        i += 1
        e = body[i]
        if e == "x":
            j = i + 1
            while j < len(body) and body[j] in "0123456789abcdefABCDEF":
                j += 1
            out.append(chr(int(body[i + 1:j], 16)))
            i = j
        elif e in "01234567":
            j = i
            while j < len(body) and j < i + 3 and body[j] in "01234567":
                j += 1
            out.append(chr(int(body[i:j], 8)))
            i = j
        elif e == "u":
            out.append(chr(int(body[i + 1:i + 5], 16)))
            i += 5
        elif e == "U":
            out.append(chr(int(body[i + 1:i + 9], 16)))
            i += 9
        else:
            out.append(_SIMPLE[e])
            i += 1
    return "".join(out)


def pairs_in(path):
    """[(en_value, es_value, en_source, es_source)] of one file, in file order."""
    toks = lex(open(path, encoding="utf-8").read())
    found, odd = [], []
    k, n = 0, len(toks)
    while k < n:
        kind, text = toks[k]
        start = None
        if kind == "ident" and text == "ZP" and k + 1 < n and toks[k + 1][1] == "(":
            start = k + 2
        elif kind == "ident" and text == "tr" and k >= 2 and toks[k - 1][1] == "::" and toks[k - 2][1] == "zloc" and k + 1 < n and toks[k + 1][1] == "(":
            start = k + 2
        if start is None:
            k += 1
            continue
        p, groups = start, []
        for _ in range(2):
            g = []
            while p < n and toks[p][0] == "string":
                g.append(toks[p][1])
                p += 1
            groups.append(g)
            if _ == 0:
                if p >= n or toks[p][1] != "," or not g:
                    break
                p += 1
        if len(groups) == 2 and groups[0] and groups[1] and p < n and toks[p][1] == ")":
            en, es = groups
            found.append(("".join(unescape(x) for x in en), "".join(unescape(x) for x in es), " ".join(en), " ".join(es)))
            k = p
        else:
            # zloc::tr(a, b) with a non-literal argument, or the one-argument form tr(P): not a pair
            depth, q, commas = 1, start, 0
            while q < n and depth:
                if toks[q][1] == "(":
                    depth += 1
                elif toks[q][1] == ")":
                    depth -= 1
                elif toks[q][1] == "," and depth == 1:
                    commas += 1
                q += 1
            if commas == 1:
                odd.append(path)
            k += 1
    return found, odd


def collect():
    table, conflicts, odd, files = {}, [], [], []
    paths = []
    for base, _, names in os.walk(SRC):
        for name in names:
            if name.endswith((".cpp", ".h", ".mm")) and not name.startswith("zloc"):
                paths.append(os.path.join(base, name))
    # the walk order depends on the file system; a duplicate English text belongs to the first file in THIS order
    for path in sorted(paths, key=lambda p: os.path.relpath(p, SRC).replace(os.sep, "/")):
        if True:
            found, o = pairs_in(path)
            odd += o
            rel = os.path.relpath(path, SRC).replace(os.sep, "/")
            for en, es, ens, ess in found:
                if en in table:
                    if table[en][3] != es:
                        conflicts.append((en, table[en][3], table[en][2], es, rel))
                    continue
                table[en] = (ens, ess, rel, es)
    # a stable order: by file, then first appearance
    order = []
    seen_files = []
    by_file = {}
    for en, (ens, ess, rel, _) in table.items():
        by_file.setdefault(rel, []).append((ens, ess))
    return by_file, table, conflicts, odd


def render(by_file):
    out = ["// zloc_table.inc - written by tools/zloc_extract.py from the zloc::tr / ZP pairs in src/; do not edit.\n",
           "// {English, built-in Spanish}: the key is the English text, as in core's *_loc.json.\n"]
    for rel in sorted(by_file):
        out.append(f"// {rel}\n")
        for ens, ess in by_file[rel]:
            out.append(f"{{{ens}, {ess}}},\n")
    return "".join(out)


def main():
    by_file, table, conflicts, odd = collect()
    text = render(by_file)
    if "--list" in sys.argv:
        for en, (_, _, rel, es) in table.items():
            print(f"{rel}: {en!r} -> {es!r}")
        return 0
    bad = False
    for en, es1, rel1, es2, rel2 in conflicts:
        print(f"conflict: {en!r} is {es1!r} in {rel1} and {es2!r} in {rel2}: one English text, one translation", file=sys.stderr)
        bad = True
    if "--check" in sys.argv:
        have = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if have != text:
            print("src/core/zloc_table.inc is out of date: run  python3 tools/zloc_extract.py", file=sys.stderr)
            bad = True
        else:
            print(f"zloc table ok: {len(table)} strings")
        return 1 if bad else 0
    if bad:
        return 1
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"{len(table)} strings -> {os.path.relpath(OUT, ROOT)}" + (f" ({len(odd)} call(s) with non-literal arguments are not in it)" if odd else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
