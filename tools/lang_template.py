#!/usr/bin/env python3
"""Start or update a Silly Season translation without touching any code.

    python lang_template.py                    writes lang/template.json: every English text with a null value
    python lang_template.py --lang custom      the same, named lang/custom.json (the file "Own file" loads)
    python lang_template.py --update lang/custom.json
                                               adds the texts that are new in this version (as null), drops the ones
                                               that no longer exist (and lists them), keeps the rest; copies the file
                                               to lang/custom.json.bak first (.bak2, .bak3... if that exists), and
                                               leaves it alone when nothing changes

The English texts are the keys of data/lang/es.json, which holds every text the addon can show. Texts you did not
translate yet stay null: the addon shows English for them. (An empty string "" is a real translation that shows
nothing, so the template never uses it.) Then check your file with lang_check.py.

Python 3.9 or later, standard library only.
"""
import argparse
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_LANG_DIR = os.path.join(os.path.dirname(HERE), "data", "lang")

COMMENT = (
    "Silly Season translation: { \"English text\": \"your translation\" }. Replace each null with your text; "
    "leave null what you do not translate (English is shown). Keep %1, %2, %s, %d, %.1f exactly as they are "
    "(you may move them or, for %1..%9, repeat them). Keep spaces at the start and end of a text. A key like "
    "\"news_tag|OUT\" is the text \"OUT\" in the context \"news_tag\": translate only the part after the first |, "
    "the value carries no context. Keys that start with _ are ignored. Check the file with lang_check.py."
)


def english_keys(lang_dir):
    """The English texts, in the order of es.json (skipping the _ keys)."""
    path = os.path.join(lang_dir, "es.json")
    with open(path, encoding="utf-8-sig") as f:
        data = json.load(f)
    if not isinstance(data, dict):
        raise ValueError(f"{path} is not a JSON object")
    return [k for k in data if not k.startswith("_")]


def render(entries):
    """One entry per line, UTF-8 letters as they are."""
    lines = [f"  {json.dumps(k, ensure_ascii=False)}: {json.dumps(v, ensure_ascii=False)}" for k, v in entries]
    return "{\n" + ",\n".join(lines) + "\n}\n"


def write_text(path, text):
    folder = os.path.dirname(os.path.abspath(path))
    os.makedirs(folder, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def make_template(keys):
    return [("_comment", COMMENT)] + [(k, None) for k in keys]


def free_backup(path):
    """path.bak, or path.bak2, path.bak3... : the first name not taken, so an older backup is never overwritten."""
    cand, n = path + ".bak", 1
    while os.path.exists(cand):
        n += 1
        cand = f"{path}.bak{n}"
    return cand


def update(path, keys):
    """Returns (added, dropped, kept, backup): dropped is a list of (key, value). When nothing is added or dropped the
    file is left alone (backup None); otherwise the old file is copied to a backup name that is free first."""
    with open(path, encoding="utf-8-sig") as f:
        old = json.load(f)
    if not isinstance(old, dict):
        raise ValueError(f"{path} is not a JSON object of texts")
    known = set(keys)
    added = [k for k in keys if k not in old]
    dropped = [(k, v) for k, v in old.items() if not k.startswith("_") and k not in known]
    if not added and not dropped:
        return added, dropped, len(keys), None
    entries = [("_comment", COMMENT)]
    # the file's own _ keys (other than _comment) stay, right after it
    entries += [(k, v) for k, v in old.items() if k.startswith("_") and k != "_comment"]
    for k in keys:
        entries.append((k, old.get(k)))
    backup = free_backup(path)
    shutil.copyfile(path, backup)
    write_text(path, render(entries))
    return added, dropped, len(keys) - len(added), backup


def main(argv=None):
    ap = argparse.ArgumentParser(description="Start or update a Silly Season translation file.")
    ap.add_argument("--lang", metavar="CODE", help="name the new file lang/<CODE>.json instead of lang/template.json")
    ap.add_argument("--update", metavar="FILE", help="bring a translator's file up to date with this version")
    ap.add_argument("--out", metavar="FILE", help="write the new file here instead of lang/<name>.json")
    ap.add_argument("--force", action="store_true", help="overwrite an existing new file (it would lose its translations)")
    ap.add_argument("--lang-dir", default=DEFAULT_LANG_DIR, help="folder holding es.json (default: the addon's data/lang)")
    args = ap.parse_args(argv)
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    try:
        keys = english_keys(args.lang_dir)
    except (OSError, ValueError) as e:
        print(f"can't read the English texts: {e}", file=sys.stderr)
        return 2

    if args.update:
        try:
            added, dropped, kept, backup = update(args.update, keys)
        except (OSError, ValueError) as e:
            print(f"can't update {args.update}: {e}", file=sys.stderr)
            return 2
        if backup is None:
            print(f"{args.update}: nothing to change ({kept} texts, no new ones, none removed)")
            return 0
        print(f"{args.update}: {kept} texts kept, {len(added)} new (null), {len(dropped)} dropped; "
              f"the old file is {backup}")
        for k, v in dropped:
            print(f"  dropped (no longer in the addon): {k!r}: {json.dumps(v, ensure_ascii=False)}")
        return 0

    name = args.lang or "template"
    out = args.out or os.path.join("lang", name + ".json")
    if os.path.exists(out) and not args.force:
        print(f"{out} already exists; use --update {out} to keep your translations, or --force to start over",
              file=sys.stderr)
        return 2
    write_text(out, render(make_template(keys)))
    print(f"{out}: {len(keys)} texts to translate")
    return 0


if __name__ == "__main__":
    sys.exit(main())
