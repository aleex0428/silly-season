"""Keeps data/baseline.json in step with the game: compare, then rebuild.

Uso:
    python -I tools/baseline.py check --bin <gamedatabases.2025.bin> --swofty-tools <Swofty's repo>/tools
    python -I tools/baseline.py build --bin ... --swofty-tools ... [--apply]

check   builds a baseline from the game's database (from a copy: the game's own file is never opened in place)
        and real.json, and says what differs from data/baseline.json, career by career: drivers in or out of the
        grids and pools, seats, stat ids, teams, and ratings that moved more than --rating-delta.
build   the same; with --apply it writes data/baseline.json, keeping a dated copy of the old one in tools/backups/ first.
real    the 2026 grid against Progressive Career's real one (its data/real/years.json, --progressive), and birth years
        and contract ends against tools/data/real-2026.json (kept by hand, each driver with the date it was last
        checked): says what differs and what hasn't been checked for more than six months. No network.

Exit codes: 0 the same (or written), 1 different, 2 something could not be read.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ADDON = os.path.dirname(HERE)
sys.path.insert(0, HERE)

import make_baseline  # noqa: E402

BASELINE = os.path.join(ADDON, "data", "baseline.json")
BACKUPS = os.path.join(HERE, "backups")  # never under data/: the package takes data/ whole
RATINGS = ("pace", "racecraft", "awareness", "experience")


class Unreadable(Exception):
    """Something the command needs could not be read: exit code 2 with this message."""


def _members(career):
    out = set(career.get("pool", []))
    for pair in career.get("grid", {}).values():
        out.update(d for d in pair if d)
    return out


def diff(old, new, rating_delta=2.0):
    """What changed from one baseline to the other: a list of (career, kind, subject, before, after).
    kind: driver_added, driver_removed, seat (subject team#k), stat_id, team (subject team.field), rating
    (subject driver.stat). career is "*" for what isn't per career (drivers' rows, teams)."""
    out = []
    for group in sorted(set(old.get("careers", {})) | set(new.get("careers", {}))):
        a, b = old.get("careers", {}).get(group, {}), new.get("careers", {}).get(group, {})
        ma, mb = _members(a), _members(b)
        out += [(group, "driver_added", d, None, d) for d in sorted(mb - ma)]
        out += [(group, "driver_removed", d, d, None) for d in sorted(ma - mb)]
        ga, gb = a.get("grid", {}), b.get("grid", {})
        for team in sorted(set(ga) | set(gb)):
            pa, pb = ga.get(team, ["", ""]), gb.get(team, ["", ""])
            for k in range(max(len(pa), len(pb))):
                x = pa[k] if k < len(pa) else ""
                y = pb[k] if k < len(pb) else ""
                if x != y:
                    out.append((group, "seat", f"{team}#{k}", x, y))
    da, db = old.get("drivers", {}), new.get("drivers", {})
    for d in sorted(set(da) & set(db)):
        if da[d].get("stat") != db[d].get("stat"):
            out.append(("*", "stat_id", d, da[d].get("stat"), db[d].get("stat")))
        for r in RATINGS:
            for key in (r, r + "_peak"):
                x, y = da[d].get(key), db[d].get(key)
                if isinstance(x, (int, float)) and isinstance(y, (int, float)) and abs(x - y) > rating_delta:
                    out.append(("*", "rating", f"{d}.{key}", x, y))
    ta, tb = old.get("teams", {}), new.get("teams", {})
    for t in sorted(set(ta) | set(tb)):
        if t not in ta or t not in tb:
            out.append(("*", "team", t, ta.get(t, {}).get("name"), tb.get(t, {}).get("name")))
            continue
        for field in sorted(set(ta[t]) | set(tb[t])):
            if ta[t].get(field) != tb[t].get(field):
                out.append(("*", "team", f"{t}.{field}", ta[t].get(field), tb[t].get(field)))
    return out


def from_game(bin_path, swofty_tools, real_path):
    """A baseline built from a copy of the game's database and real.json."""
    if not os.path.isfile(bin_path):
        raise Unreadable(f"No encuentro la base de datos del juego: {bin_path}")
    gamedb = os.path.join(swofty_tools, "gamedb.py")
    if not os.path.isfile(gamedb):
        raise Unreadable(f"No encuentro gamedb.py de Swofty en {swofty_tools}")
    if not os.path.isfile(real_path):
        raise Unreadable(f"No encuentro los datos propios: {real_path}")
    try:
        real = make_baseline.load_real(real_path)  # first: a broken real.json is said before the slow extraction
    except (OSError, ValueError, TypeError, AttributeError) as e:
        raise Unreadable(f"No puedo leer los datos propios ({real_path}): {e}") from None
    work = tempfile.mkdtemp(prefix="ss-baseline-")
    try:
        copy = os.path.join(work, "gamedatabases.2025.bin")
        shutil.copyfile(bin_path, copy)
        extract = os.path.join(work, "gamedb.json")
        p = subprocess.run([sys.executable, "-I", os.path.join(HERE, "extract_gamedb.py"), swofty_tools, copy, extract],
                           capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=1800)
        if p.returncode != 0 or not os.path.isfile(extract):
            raise Unreadable("La extracción de la base de datos falló: " + (p.stderr or p.stdout).strip()[-400:])
        with open(extract, encoding="utf-8") as f:
            db = json.load(f)
        try:
            return make_baseline.build(db, real)
        except KeyError as e:
            raise Unreadable(f"real.json nombra algo que el juego no tiene: {e}") from None
    except (OSError, ValueError, TypeError, subprocess.TimeoutExpired) as e:
        raise Unreadable(f"No pude leer la base de datos del juego: {e}") from None
    finally:
        shutil.rmtree(work, ignore_errors=True)


REAL_2026 = os.path.join(HERE, "data", "real-2026.json")
STALE_DAYS = 183


def real_report(base, progressive, real2026, career="f1_career_2026", today=None):
    """[(kind, subject, detail)] where the baseline and the real world differ. kind: grid (a team's two drivers, seat
    order aside), born, contract, stale (not checked for STALE_DAYS, or never), unknown (a driver real-2026.json names
    that the baseline hasn't)."""
    import datetime
    today = today or datetime.date.today()
    out = []
    grid = base.get("careers", {}).get(career, {}).get("grid", {})
    season = progressive.get("seasons", {}).get(str(base.get("careers", {}).get(career, {}).get("year", 2026)), {})
    for team in season.get("teams", []):
        label = team.get("stock_team")
        real = sorted(d.get("driver") for d in team.get("drivers", []) if d.get("driver"))
        ours = sorted(d for d in grid.get(label, []) if d)
        if label in grid and real != ours:
            out.append(("grid", label, f"baseline {' / '.join(ours) or '-'}; real {' / '.join(real) or '-'}"))
    contracts = base.get("careers", {}).get(career, {}).get("contracts", {})
    for d, r in real2026.get("drivers", {}).items():
        mine = base.get("drivers", {}).get(d)
        if mine is None:
            out.append(("unknown", d, "real-2026.json lo nombra y el baseline no"))
            continue
        if r.get("born") and r["born"] != mine.get("born"):
            out.append(("born", d, f"baseline {mine.get('born')}; real {r['born']}"))
        if r.get("contract_until") and r["contract_until"] != contracts.get(d):
            out.append(("contract", d, f"baseline {contracts.get(d)}; real {r['contract_until']}"))
        try:
            checked = datetime.date.fromisoformat(r.get("reviewed") or "")
        except ValueError:
            checked = None
        if checked is None or (today - checked).days > STALE_DAYS:
            out.append(("stale", d, f"revisado {r.get('reviewed') or 'nunca'}"))
    return out


def keep_copy(path):
    """A dated copy of path in tools/backups/ (git-ignored) before it is overwritten; the copy's path."""
    os.makedirs(BACKUPS, exist_ok=True)
    dest = os.path.join(BACKUPS, f"{os.path.basename(path)}.{time.strftime('%Y%m%d-%H%M%S')}.bak")
    shutil.copy2(path, dest)
    return dest


def describe(changes, limit=60):
    lines = []
    for career, kind, subject, before, after in changes[:limit]:
        where = "" if career == "*" else f"[{career}] "
        if kind == "driver_added":
            lines.append(f"  {where}entra {subject}")
        elif kind == "driver_removed":
            lines.append(f"  {where}sale {subject}")
        else:
            lines.append(f"  {where}{kind} {subject}: {before!r} -> {after!r}")
    if len(changes) > limit:
        lines.append(f"  ... y {len(changes) - limit} más")
    return "\n".join(lines)


def real_main(args):
    try:
        with open(args.progressive, encoding="utf-8") as f:
            progressive = json.load(f)
    except (OSError, ValueError) as e:
        print(f"baseline: no puedo leer los datos reales de Progressive ({args.progressive}): {e}", file=sys.stderr)
        return 2
    try:
        with open(args.baseline, encoding="utf-8") as f:
            base = json.load(f)
        with open(args.real2026, encoding="utf-8") as f:
            real2026 = json.load(f)
    except (OSError, ValueError) as e:
        print(f"baseline: {e}", file=sys.stderr)
        return 2
    got = real_report(base, progressive, real2026, args.career)
    labels = {"grid": "parrilla", "born": "nacimiento", "contract": "contrato", "stale": "sin revisar",
              "unknown": "desconocido"}
    for kind, subject, detail in got:
        print(f"  {labels[kind]:<12} {subject}: {detail}")
    print("baseline: igual que la F1 real" if not got else f"baseline: {len(got)} diferencia(s) o dato(s) sin revisar frente a la F1 real")
    return 1 if got else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="Compara data/baseline.json con el juego y lo regenera.")
    ap.add_argument("command", choices=["check", "build", "real"],
                    help="check: comparar con el juego; build: además, con --apply, escribir; real: comparar con la F1 real")
    ap.add_argument("--bin", help="gamedatabases.2025.bin del juego (se lee de una copia)")
    ap.add_argument("--swofty-tools", help="la carpeta tools del repositorio de Swofty (gamedb.py)")
    ap.add_argument("--progressive", help="real: data/real/years.json de Progressive Career (instalado)")
    ap.add_argument("--real2026", default=REAL_2026, help="real: los datos reales propios (tools/data/real-2026.json)")
    ap.add_argument("--career", default="f1_career_2026", help="real: la carrera del baseline a comparar")
    ap.add_argument("--baseline", default=BASELINE, help="el baseline a comparar (por defecto data/baseline.json)")
    ap.add_argument("--real", default=make_baseline.REAL, help="los datos propios (por defecto tools/data/real.json)")
    ap.add_argument("--rating-delta", type=float, default=2.0, help="cambio de rating que cuenta (por defecto 2.0)")
    ap.add_argument("--apply", action="store_true", help="build: escribir el baseline nuevo")
    args = ap.parse_args(argv)
    if args.command == "real":
        if not args.progressive:
            ap.error("real necesita --progressive")
        return real_main(args)
    if not (args.bin and args.swofty_tools):
        ap.error(f"{args.command} necesita --bin y --swofty-tools")
    try:
        new = from_game(args.bin, args.swofty_tools, args.real)
        try:
            with open(args.baseline, encoding="utf-8") as f:
                old = json.load(f)
        except (OSError, ValueError) as e:
            raise Unreadable(f"No puedo leer {args.baseline}: {e}") from None
    except Unreadable as e:
        print(f"baseline: {e}", file=sys.stderr)
        return 2
    changes = diff(old, new, args.rating_delta)
    if not changes:
        print("baseline: igual que el juego")
        return 0
    print(f"baseline: {len(changes)} cambio(s) frente al juego")
    print(describe(changes))
    if args.command == "build" and args.apply:
        copy = keep_copy(args.baseline) if os.path.isfile(args.baseline) else ""
        make_baseline.write(new, args.baseline)
        print(f"baseline: escrito {args.baseline}" + (f" (copia del anterior en {copy})" if copy else ""))
        return 0
    if args.command == "build":
        print("baseline: simulación; añade --apply para escribirlo")
    return 1


if __name__ == "__main__":
    sys.exit(main())
