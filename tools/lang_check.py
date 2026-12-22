#!/usr/bin/env python3
"""Check a Silly Season translation file before you send it or play with it.

    python lang_check.py lang/hu.json
    python lang_check.py lang/hu.json --strict       warnings count as errors too

Errors (the addon would ignore the entry, or the file):
  - the placeholders do not match the English text (%1..%9 as a set of numbers; %s %d %f %.Nf the same ones in
    the same order, and no other % in those texts, or %%)
  - a key that is not one of the addon's English texts (a typo, or a text removed in a newer version)
  - the value is not a text (and not null), or the file is not a JSON object
Warnings (the addon accepts them):
  - English texts not translated yet (absent or null: English is shown)
  - spaces at the start or end that differ from the English (fragments are glued to other texts)
  - an empty translation (it shows nothing)
  - a headline longer than the news panel's headline limit
Notes:
  - letters outside the built-in font (outside Latin-1 and common punctuation) are drawn with the bundled Exo 2 font,
    which needs the core's overlay version 5; on an older core the game shows English instead.

Exit code 0 when there are no errors, 1 when there are, 2 when the file can't be read.
The English texts are the keys of data/lang/es.json. Python 3.9 or later, standard library only.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ADDON = os.path.dirname(HERE)
DEFAULT_LANG_DIR = os.path.join(ADDON, "data", "lang")
DEFAULT_SRC = os.path.join(ADDON, "native", "src")
TITLE_MAX = 44          # the same limit as the maintainer's tools (texts.py --title-max): longer headlines get cut
PLACEHOLDER_WIDTH = 8   # a %1 or %2 stands for a name: about this many letters when measuring a headline

_KEY_CONTEXT = re.compile(r"[A-Za-z0-9_.]+\|")
_NUMBERED = re.compile(r"%[1-9]")
_PLACEHOLDER = re.compile(r"%(?:[1-9]|\.[0-9]+f|[sdf])")
_PRINTF_UNIT = re.compile(r"%%|" + _PLACEHOLDER.pattern)    # printf reads "%%" as one unit, so "%%d" holds no %d


def text_of_key(key):
    """The English text of a key: what follows the context prefix 'ctx|' if there is one."""
    m = _KEY_CONTEXT.match(key)
    return key[m.end():] if m else key


def placeholders(text, printf_text):
    """Same rule as the addon's loader: %1..%9 by number (how many times does not matter), printf kinds in order.
    printf_text: the text goes through printf (its English has a %s, %d, %f or %.Nf)."""
    found = [p for p in (_PRINTF_UNIT if printf_text else _PLACEHOLDER).findall(text) if p != "%%"]
    numbered = sorted({p for p in found if _NUMBERED.match(p)})
    return numbered, [p for p in found if not _NUMBERED.match(p)]


def loose_percent(text):
    """A % that printf would take for something else (in a text that has printf placeholders)."""
    return "%" in _PRINTF_UNIT.sub("", text)


def describe(ph):
    numbered, printf = ph
    return " ".join(numbered + printf) or "none"


# the characters the built-in font draws: ASCII, Latin-1, general punctuation the addon uses, euro, trademark
_COVERED_EXTRA = set("\u2010\u2011\u2012\u2013\u2014\u2015\u2018\u2019\u201a\u201c\u201d\u201e\u2022\u2026\u20ac\u2122")


def outside_builtin_font(text):
    return sorted({c for c in text if ord(c) > 0xFF and c not in _COVERED_EXTRA})


# ---------------------------------------------------------------------------------------------------- headline keys
_STRING = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
_H_DEF = re.compile(r"\bstd::string\s+h_\w+\s*\(")
_ESCAPES = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"', "'": "'", "0": "\0"}


def _unescape(s):
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == "\\" and i + 1 < len(s):
            n = s[i + 1]
            if n == "x" and re.match(r"[0-9A-Fa-f]{2}", s[i + 2:i + 4]):
                out.append(bytes([int(s[i + 2:i + 4], 16)]).decode("latin-1"))
                i += 4
                continue
            out.append(_ESCAPES.get(n, n))
            i += 2
            continue
        out.append(c)
        i += 1
    return "".join(out)


def _body_end(src, i):
    """Index just after the {...} block that opens at src[i]; string and char literals and comments are skipped."""
    depth, n = 0, len(src)
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == "\\" else 1
            i = j + 1
            continue
        if src.startswith("//", i):
            i = src.find("\n", i)
            if i < 0:
                return n
            continue
        if src.startswith("/*", i):
            j = src.find("*/", i)
            i = n if j < 0 else j + 2
            continue
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return n


def _string_literals(code):
    """The "..." literals of a piece of C++, unescaped; comments and char literals are skipped."""
    out, i, n = [], 0, len(code)
    while i < n:
        if code.startswith("//", i):
            j = code.find("\n", i)
            i = n if j < 0 else j
        elif code.startswith("/*", i):
            j = code.find("*/", i)
            i = n if j < 0 else j + 2
        elif code[i] == "'":
            j = i + 1
            while j < n and code[j] != "'":
                j += 2 if code[j] == "\\" else 1
            i = j + 1
        elif code[i] == '"':
            m = _STRING.match(code, i)
            if not m:
                break
            out.append(_unescape(m.group(1)))
            i = m.end()
        else:
            i += 1
    return out


def headline_texts(src_dir):
    """The English texts written inside the headline functions (h_*) of native/src; None when there is no source."""
    if not os.path.isdir(src_dir):
        return None
    found, seen_any = set(), False
    for name in sorted(os.listdir(src_dir)):
        if not name.endswith((".cpp", ".inl")):
            continue
        with open(os.path.join(src_dir, name), encoding="utf-8", errors="replace") as f:
            src = f.read()
        for m in _H_DEF.finditer(src):
            # the parameters may hold parentheses: the body starts at the first { after the closing ) at depth 0
            depth, j = 1, m.end()
            while j < len(src) and depth:
                depth += (src[j] == "(") - (src[j] == ")")
                j += 1
            brace = src.find("{", j)
            semi = src.find(";", j)
            if brace < 0 or (0 <= semi < brace):
                continue  # a declaration
            seen_any = True
            for lit in _string_literals(src[brace:_body_end(src, brace)]):
                found.add(lit)
    return found if seen_any else None


def measured_length(text):
    """Characters of a headline once its names are in: each %N counts PLACEHOLDER_WIDTH."""
    return len(_PLACEHOLDER.sub("x" * PLACEHOLDER_WIDTH, text))


# --------------------------------------------------------------------------------------------------------- the check
class Report:
    def __init__(self):
        self.errors, self.warnings, self.notes = [], [], []
        self.total = self.translated = 0


def check(data, english, headline=None, title_max=TITLE_MAX):
    """data: the parsed file (a dict); english: the list of English keys; headline: a set of English texts or None."""
    rep = Report()
    known = set(english)
    rep.total = len(english)
    chars = set()
    for key, val in data.items():
        if key.startswith("_"):
            continue
        if key not in known:
            if val is None:  # the engine skips a null: a leftover of an older version, not a problem
                rep.notes.append(f"{key!r} is not one of the addon's English texts, but it is null: ignored")
                continue
            rep.errors.append(("extra", key, "not one of the addon's English texts (a typo, or removed in this version)"))
            continue
        if val is None:
            continue
        if not isinstance(val, str):
            rep.errors.append(("type", key, f"the value must be a text or null, not {type(val).__name__}"))
            continue
        rep.translated += 1
        en = text_of_key(key)
        printf_text = bool(placeholders(en, True)[1])
        pe, pv = placeholders(en, printf_text), placeholders(val, printf_text)
        if pe != pv:
            rep.errors.append(("placeholders", key, f"English has {describe(pe)}, the translation has {describe(pv)}"))
        elif pe[1] and loose_percent(val):
            rep.errors.append(("placeholders", key, "a loose % (write %% for a percent sign in this text)"))
        lead_e, lead_v = len(en) - len(en.lstrip()), len(val) - len(val.lstrip())
        trail_e, trail_v = len(en) - len(en.rstrip()), len(val) - len(val.rstrip())
        if val and (en[:lead_e] != val[:lead_v] or en[len(en) - trail_e:] != val[len(val) - trail_v:]):
            rep.warnings.append(("spaces", key, "the spaces/line breaks at the start or end differ from the English"))
        if val == "" and en.strip():
            rep.warnings.append(("empty", key, "an empty translation shows nothing (use null to show English)"))
        if headline is not None and key in headline and en.strip():
            n = measured_length(val)
            if n > title_max:
                rep.warnings.append(("length", key, f"headline of about {n} characters; the panel fits {title_max}"))
        chars.update(outside_builtin_font(val))
    for key in english:
        if data.get(key) is None:
            rep.warnings.append(("untranslated", key, "not translated yet (English is shown)"))
    if chars:
        shown = " ".join(sorted(chars)[:12]) + (" ..." if len(chars) > 12 else "")
        rep.notes.append(f"{len(chars)} letter(s) outside the built-in font ({shown}): the game draws them with the bundled "
                         "Exo 2 font, which needs the core's overlay version 5; on an older core it shows English instead")
    return rep


def main(argv=None):
    ap = argparse.ArgumentParser(description="Check a Silly Season translation file.")
    ap.add_argument("file", help="the translation, e.g. lang/hu.json")
    ap.add_argument("--lang-dir", default=DEFAULT_LANG_DIR, help="folder holding es.json (default: the addon's data/lang)")
    ap.add_argument("--src", default=DEFAULT_SRC, help="the addon's native/src, to find the headlines (default: next to tools)")
    ap.add_argument("--title-max", type=int, default=TITLE_MAX, help="longest headline the panel fits (default %(default)s)")
    ap.add_argument("--strict", action="store_true", help="warnings count as errors")
    ap.add_argument("--all", action="store_true", help="list every untranslated text (default: the first 10)")
    args = ap.parse_args(argv)
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    try:
        with open(os.path.join(args.lang_dir, "es.json"), encoding="utf-8-sig") as f:
            es = json.load(f)
        english = [k for k in es if not k.startswith("_")]
    except (OSError, ValueError) as e:
        print(f"can't read the English texts (es.json in {args.lang_dir}): {e}", file=sys.stderr)
        return 2
    try:
        with open(args.file, encoding="utf-8-sig") as f:
            data = json.load(f)
    except OSError as e:
        print(f"can't read {args.file}: {e}", file=sys.stderr)
        return 2
    except ValueError as e:
        print(f"{args.file} is not valid JSON, so the addon would leave it out: {e}")
        return 1
    if not isinstance(data, dict):
        print(f"{args.file} must be a JSON object { '{' }\"English text\": \"translation\"{ '}' }, so the addon would leave it out")
        return 1

    headline = headline_texts(args.src)
    rep = check(data, english, headline, args.title_max)

    def show(label, items, limit=None):
        for i, (kind, key, msg) in enumerate(items):
            if limit is not None and i >= limit:
                print(f"{label} ... and {len(items) - limit} more of this kind (--all lists them)")
                break
            print(f"{label} {key!r}: {msg}")

    show("ERROR", rep.errors)
    for kind in ("length", "spaces", "empty"):
        show("warning", [w for w in rep.warnings if w[0] == kind])
    show("warning", [w for w in rep.warnings if w[0] == "untranslated"], None if args.all else 10)
    for n in rep.notes:
        print("note:", n)
    if headline is None:
        print("note: native/src not found, the headline length check was skipped")
    bad = len(rep.errors) + (len(rep.warnings) if args.strict else 0)
    print(f"{rep.translated} of {rep.total} texts translated; {len(rep.errors)} error(s), {len(rep.warnings)} warning(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
