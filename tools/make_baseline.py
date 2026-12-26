"""Build data/baseline.json for Silly Season from the extract of the game database.

Uso:
    python -I tools/make_baseline.py <gamedb.json de extract_gamedb.py> data/baseline.json [--real tools/data/real.json]

The game supplies the grids, the career driver pools, stat ids and ratings. tools/data/real.json adds what the
database does not hold: team names and attractiveness, junior academies, real birth years and the contract end
years (estimates). Edit real.json (or use tools/editor.py), not this script. tools/baseline.py runs the whole
chain (copy of the database, extract, build, compare) and is the usual way in.
"""
import argparse
import hashlib
import json
import os
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
REAL = os.path.join(HERE, "data", "real.json")


def normalise(raw):
    """real.json as read -> the shapes build() uses: notes dropped, contract years as ints, lists as sets."""
    def body(name):
        return {k: v for k, v in raw.get(name, {}).items() if k != "_note"}

    return {
        "careers": body("careers"),
        "teams": body("teams"),
        "optional_teams": body("optional_teams"),
        "team_stat": body("team_stat"),
        "team_code": body("team_code"),
        "academy": body("academy"),
        "junior_teams": set(raw.get("junior_teams", {}).get("teams", [])),
        "born": body("born"),
        "seasons": body("seasons"),
        "contracts": {int(y): d for y, d in body("contracts").items()},
        "name_fix": body("name_fix"),
        "entrant_fix": body("entrant_fix"),
        "skip": set(raw.get("skip", {}).get("drivers", [])),
        "legends": set(raw.get("legends", {}).get("drivers", [])),
    }


def load_real(path=REAL):
    with open(path, encoding="utf-8") as f:
        return normalise(json.load(f))


def curve(c):
    """'@v2@minx:0,maxx:10,miny:0,maxy:100,0:0.66,0:0.66,0.9:0.8,1:0.8' -> (now, peak) out of 100"""
    if not c:
        return None
    parts = c.split("@")[-1].split(",")
    maxy = 100.0
    pts = []
    for p in parts:
        k, _, v = p.partition(":")
        if k == "maxy":
            maxy = float(v)
        elif k.replace(".", "", 1).isdigit():
            pts.append((float(k), float(v)))
    if not pts:
        return None
    return round(pts[0][1] * maxy, 1), round(pts[-1][1] * maxy, 1)


def jitter(label, lo, hi):
    h = int(hashlib.sha1(label.encode()).hexdigest()[:8], 16)
    return round(lo + (h % 1000) / 1000.0 * (hi - lo), 1)


def colour(v):
    """the database's signed ARGB int -> 0xRRGGBB"""
    try:
        return int(v) & 0xFFFFFF
    except (TypeError, ValueError):
        return 0x808080


def build(db, real):
    """The baseline (a dict) from an extract of the game database and normalise()d real data."""
    drivers_db = {d["_metadata_"]: d for d in db["drivers"]}
    teams_db = {t["_metadata_"]: t for t in db["teams"]}
    lists = {lst["label"]: lst for lst in db["lists"]}

    def name_of(label):
        if label in real["name_fix"]:
            return real["name_fix"][label]
        return " ".join(p.capitalize() for p in label.replace("-", " ").replace("_", " ").split())

    def ratings(label, kind):
        sets = db["stats"].get(label) or {}
        pick = sets.get("2026") or sets.get("default") or next(iter(sets.values()), None)
        out = {}
        for stat in ("pace", "racecraft", "awareness", "experience"):
            v = curve((pick or {}).get(stat))
            if v:
                out[stat], out[stat + "_peak"] = v
        if len(out) < 8:  # fictional reserves and drivers without statistics
            base = {"reserve": (60, 70), "f2": (58, 68), "pool": (60, 72)}.get(kind, (60, 70))
            for stat in ("pace", "racecraft", "awareness"):
                out.setdefault(stat, jitter(label + stat, *base))
                out.setdefault(stat + "_peak", min(95.0, out[stat] + jitter(label + stat + "p", 4, 14)))
            out.setdefault("experience", jitter(label + "exp", 25, 45))
            out.setdefault("experience_peak", 75.0)
        return out

    def ref_label(e):
        lab = e.get("driver") or (e.get("entrant_reference") or "").split("-", 1)[-1]
        if e.get("entrant_reference") and "-" in e["entrant_reference"] and e["entrant_reference"].split("-", 1)[0].startswith(("f1_", "f2_")):
            lab = e["entrant_reference"].split("-", 1)[1]
        return real["entrant_fix"].get(lab, lab)

    out = {"schema": 1, "careers": {}, "teams": {}, "drivers": {}}
    for group, c in real["careers"].items():
        grid = lists[c["grid"]]
        seats = {}
        for e in grid["entrants"]:
            team, pos = e["team"], int(e["team_position"])
            seats.setdefault(team, ["", ""])[0 if pos <= 0 else 1] = ref_label(e)
        pool = []
        reserves = {}
        for lname in c["pools"]:
            kind = "pool" if "driver_pool" in lname else "reserve" if "reserve" in lname else "f2"
            for e in lists[lname]["entrants"]:
                lab = ref_label(e)
                if not lab or lab in real["skip"] or not drivers_db.get(lab):
                    continue
                pool.append(lab)
                out["drivers"].setdefault(lab, {"kind": "legend" if lab in real["legends"] else kind})
                if kind == "reserve" and e.get("team"):
                    reserves[lab] = e["team"]  # the team whose reserve driver he is in this career
        for team, pair in real["optional_teams"].get(group, {}).items():
            seats[team] = list(pair)
            for lab in pair:
                out["drivers"].setdefault(lab, {})["home"] = team  # races only while his team is in the career
        for team, pair in seats.items():
            for lab in pair:
                out["drivers"].setdefault(lab, {})["kind"] = "f1"
        out["careers"][group] = {"year": c["year"], "grid": seats, "pool": sorted(set(pool)),
                                 "contracts": real["contracts"][c["year"]], "reserves": reserves}

    for label, t in real["teams"].items():
        row = teams_db[label]
        out["teams"][label] = {"name": t["name"], "code": row["display_name_code"] or real["team_code"].get(label, ""),
                               "stat": real["team_stat"].get(label, int(row["stat_id"])),
                               "prestige": t["prestige"], "performance": t["performance"], "family": t["family"],
                               "patience": t["patience"], "junior": label in real["junior_teams"],
                               "colour": colour(row.get("ui_team_colour") or row.get("primary_colour"))}
        if any(label in teams for teams in real["optional_teams"].values()):
            out["teams"][label]["optional"] = True

    # name keys used by exactly one driver: Silly Season can rename those drivers (new talents) without
    # renaming anyone else
    uses = Counter()
    for row in db["drivers"]:
        for k in ("first_name", "last_name"):
            uses[row.get(k)] += 1
    for label, d in out["drivers"].items():
        row = drivers_db[label]
        born = real["born"].get(label) or int(row.get("date_of_birth.year") or 1900)
        if born <= 1900:
            born = int(jitter(label + "born", 1999, 2006))
        d.update({"name": name_of(label), "nat": row.get("nationality") or "", "stat": int(row["stat_id"]),
                  "born": born, "seasons": real["seasons"].get(label) or int(row.get("f1_seasons_completed") or 0),
                  "academy": real["academy"].get(label, ""), "initials": row.get("initials") or "",
                  "female": (row.get("head") or "").startswith("female")})
        first, last = row.get("first_name"), row.get("last_name")
        if d["kind"] == "reserve" and first and last and uses[first] == 1 and uses[last] == 1:
            d["name_keys"] = [first, last]  # a fictional driver Silly Season may turn into a new talent
        d.update(ratings(label, d["kind"]))
    return out


def write(baseline, dst):
    """The baseline as the plugin reads it (the same bytes the script has always written)."""
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(baseline, f, indent=1, ensure_ascii=False)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Build data/baseline.json from an extract of the game database.")
    ap.add_argument("extract", help="the JSON written by tools/extract_gamedb.py")
    ap.add_argument("out", help="where to write the baseline (data/baseline.json)")
    ap.add_argument("--real", default=REAL, help="Silly Season's own data (default: tools/data/real.json)")
    args = ap.parse_args(argv)
    with open(args.extract, encoding="utf-8") as f:
        db = json.load(f)
    out = build(db, load_real(args.real))
    write(out, args.out)
    print(f'{len(out["drivers"])} drivers, {len(out["teams"])} teams, careers: {", ".join(out["careers"])} -> {args.out}')


if __name__ == "__main__":
    main()
