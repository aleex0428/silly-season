"""Every file Silly Season generates, against its generator: says which no longer matches, and can rewrite them.

Uso:
    python -I tools/regen.py [check] [--bin <gamedatabases.2025.bin> --swofty-tools <Swofty's repo>/tools]
    python -I tools/regen.py --apply [...]

The generators run into a temporary folder and their output is compared with the repository:
  db/emails.json                 tools/make_emails.py
  data/ui/shadow.png, glow.png   tools/make_ui_textures.py
  icon.png, data/ui/mark.png,    tools/make_logo.py build B
  docs/logo-header*.png
  data/baseline.json             tools/baseline.py (only with --bin and --swofty-tools: it needs the game)
Pictures are compared by their pixels, not their bytes. What can't be generated here (no game, no PIL) is skipped
and named, and the rest is still checked. --apply copies the different ones into place, keeping a copy of each in
tools/backups/ first.

Exit codes: 0 everything checked matches (or was written), 1 something differs or a generator fails.
"""
import argparse
import filecmp
import os
import shutil
import subprocess
import sys
import tempfile
import time
from collections import namedtuple

HERE = os.path.dirname(os.path.abspath(__file__))
ADDON = os.path.dirname(HERE)
BACKUPS = os.path.join(HERE, "backups")
sys.path.insert(0, HERE)

try:
    from PIL import Image, ImageChops
    HAVE_PIL = True
except ImportError:  # the generators of pictures need PIL
    HAVE_PIL = False

Target = namedtuple("Target", "path generator produced")  # produced: the file's name in the generator's output
TARGETS = [
    Target("db/emails.json", "emails", "emails.json"),
    Target("data/ui/shadow.png", "textures", "shadow.png"),
    Target("data/ui/glow.png", "textures", "glow.png"),
    Target("icon.png", "logo", "icon.png"),
    Target("data/ui/mark.png", "logo", "mark.png"),
    Target("docs/logo-header.png", "logo", "header.png"),
    Target("docs/logo-header-mono.png", "logo", "header_mono.png"),
    Target("data/baseline.json", "baseline", "baseline.json"),
]


def same_image(a, b):
    """The same picture (size, mode and every pixel), however the PNG was compressed."""
    with Image.open(a) as x, Image.open(b) as y:
        if x.size != y.size:
            return False
        x, y = x.convert("RGBA"), y.convert("RGBA")
        return ImageChops.difference(x, y).getbbox() is None


def _py(*args):
    p = subprocess.run([sys.executable, "-I", *args], capture_output=True, text=True, encoding="utf-8",
                       errors="replace", timeout=1800)
    if p.returncode != 0:
        raise RuntimeError((p.stderr or p.stdout).strip()[-300:])


def generate(generator, out, bin_path=None, swofty_tools=None):
    """Runs one generator into out; None when done, else why it was skipped."""
    if generator == "emails":
        _py(os.path.join(HERE, "make_emails.py"), os.path.join(out, "emails.json"))
    elif generator == "textures":
        if not HAVE_PIL:
            return "sin PIL (pip install pillow)"
        _py(os.path.join(HERE, "make_ui_textures.py"), "--out", out)
    elif generator == "logo":
        if not HAVE_PIL:
            return "sin PIL (pip install pillow)"
        _py(os.path.join(HERE, "make_logo.py"), "build", "B", out)
    elif generator == "baseline":
        if not (bin_path and swofty_tools):
            return "hace falta el juego: pasa --bin y --swofty-tools"
        import baseline
        import make_baseline
        try:
            make_baseline.write(baseline.from_game(bin_path, swofty_tools, make_baseline.REAL), os.path.join(out, "baseline.json"))
        except baseline.Unreadable as e:
            return str(e)
    return None


def check(addon=ADDON, bin_path=None, swofty_tools=None, keep=None):
    """[(path, status, why)] with status same, different, missing or skipped. keep: a dict that receives
    {path: generated file} (the temporary folder stays for the caller then)."""
    work = tempfile.mkdtemp(prefix="ss-regen-")
    results = []
    try:
        skipped, failed = {}, {}
        for gen in dict.fromkeys(t.generator for t in TARGETS):
            out = os.path.join(work, gen)
            os.makedirs(out)
            try:
                skipped[gen] = generate(gen, out, bin_path, swofty_tools)
            except Exception as e:  # noqa: BLE001 (a broken generator is a finding, whatever it raised)
                failed[gen] = f"el generador falló: {e}"
        for t in TARGETS:
            if t.generator in failed:
                results.append((t.path, "failed", failed[t.generator]))
                continue
            if skipped[t.generator]:
                results.append((t.path, "skipped", skipped[t.generator]))
                continue
            made, have = os.path.join(work, t.generator, t.produced), os.path.join(addon, t.path)
            if not os.path.exists(have):
                results.append((t.path, "missing", "no está en el repositorio"))
            elif t.path.endswith(".png"):
                results.append((t.path, "same" if same_image(made, have) else "different", ""))
            else:
                results.append((t.path, "same" if filecmp.cmp(made, have, shallow=False) else "different", ""))
            if keep is not None:
                keep[t.path] = made
    finally:
        if keep is None:
            shutil.rmtree(work, ignore_errors=True)
    return results


def apply(results, made, addon=ADDON):
    """Copies the different or missing files into place, a copy of each old one in tools/backups/ first."""
    os.makedirs(BACKUPS, exist_ok=True)
    stamp = time.strftime("%Y%m%d-%H%M%S")
    written = []
    for path, st, _ in results:
        if st not in ("different", "missing"):
            continue
        dest = os.path.join(addon, path)
        if os.path.exists(dest):
            shutil.copy2(dest, os.path.join(BACKUPS, f"{path.replace('/', '_')}.{stamp}.bak"))
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        shutil.copy2(made[path], dest)
        written.append(path)
    return written


def main(argv=None):
    ap = argparse.ArgumentParser(description="Lo generado de Silly Season frente a sus generadores.")
    ap.add_argument("command", nargs="?", default="check", choices=["check"])
    ap.add_argument("--apply", action="store_true", help="escribir los que no coinciden (con copia antes)")
    ap.add_argument("--bin", help="gamedatabases.2025.bin del juego (para data/baseline.json)")
    ap.add_argument("--swofty-tools", help="la carpeta tools del repositorio de Swofty (para data/baseline.json)")
    args = ap.parse_args(argv)
    made = {}
    results = check(ADDON, args.bin, args.swofty_tools, keep=made)
    labels = {"same": "igual", "different": "DISTINTO", "missing": "FALTA", "skipped": "sin revisar", "failed": "FALLA"}
    for path, st, why in results:
        print(f"  {labels[st]:<11} {path}" + (f"  ({why})" if why else ""))
    bad = [r for r in results if r[1] in ("different", "missing")]
    broken = [r for r in results if r[1] == "failed"]
    unchecked = [r for r in results if r[1] == "skipped"]
    try:
        if bad and args.apply:
            for path in apply(results, made):
                print(f"  escrito     {path}")
            return 0
    finally:
        for f in set(os.path.dirname(os.path.dirname(p)) for p in made.values()):
            shutil.rmtree(f, ignore_errors=True)
    if broken:
        print(f"regen: {len(broken)} archivo(s) sin poder generar: su generador falla")
    if bad:
        print(f"regen: {len(bad)} archivo(s) no coinciden (--apply para escribirlos)")
    if not bad and not broken:
        print("regen: todo lo revisado coincide con sus generadores" + (f" ({len(unchecked)} sin revisar)" if unchecked else ""))
    return 1 if bad or broken else 0


if __name__ == "__main__":
    sys.exit(main())
