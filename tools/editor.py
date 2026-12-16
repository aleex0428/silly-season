"""Edits tools/data/real.json in the browser: contracts, birth years, academies and teams.

Uso:
    python -I tools/editor.py [--bin <gamedatabases.2025.bin> --swofty-tools <Swofty's repo>/tools] [--port N] [--no-browser]

A small server on 127.0.0.1 only. Save checks every value on the server, keeps a dated copy of real.json in
tools/backups/ and writes it; if real.json changed since the page loaded it (another tab, a hand edit), nothing is
written. With --bin and --swofty-tools, Regenerate shows what tools/baseline.py build would change in
data/baseline.json, and Apply writes it.
"""
import argparse
import hashlib
import http.server
import json
import os
import shutil
import subprocess
import sys
import threading
import time
import urllib.parse
import webbrowser

HERE = os.path.dirname(os.path.abspath(__file__))
ADDON = os.path.dirname(HERE)
REAL = os.path.join(HERE, "data", "real.json")
BASELINE = os.path.join(ADDON, "data", "baseline.json")
BACKUPS = os.path.join(HERE, "backups")
PAGE = os.path.join(HERE, "editor.html")
YEARS = (1950, 2040)


def _year(v):
    return isinstance(v, int) and not isinstance(v, bool) and YEARS[0] <= v <= YEARS[1]


def validate(real, drivers, teams):
    """Every problem in real (as read from real.json) as a sentence naming the section, the entry and the field;
    an empty list when it can be saved."""
    errors = []

    def body(name):
        sec = real.get(name)
        if not isinstance(sec, dict):
            errors.append(f"{name}: falta la sección")
            return {}
        return {k: v for k, v in sec.items() if k != "_note"}

    families = set()
    for label, t in body("teams").items():
        if label not in teams:
            errors.append(f"teams.{label}: el juego no tiene ese equipo")
        if not isinstance(t, dict):
            errors.append(f"teams.{label}: no es un equipo")
            continue
        if not str(t.get("name", "")).strip():
            errors.append(f"teams.{label}.name: vacío")
        for field in ("prestige", "performance"):
            v = t.get(field)
            if not isinstance(v, (int, float)) or isinstance(v, bool) or not 0 <= v <= 100:
                errors.append(f"teams.{label}.{field}: tiene que ser un número de 0 a 100 ({v!r})")
        p = t.get("patience")
        if not isinstance(p, (int, float)) or isinstance(p, bool) or not 0 <= p <= 1:
            errors.append(f"teams.{label}.patience: tiene que ir de 0 a 1 ({p!r})")
        if not str(t.get("family", "")).strip():
            errors.append(f"teams.{label}.family: vacío")
        else:
            families.add(t["family"])
    for d, v in body("born").items():
        if d not in drivers:
            errors.append(f"born.{d}: piloto desconocido")
        if not _year(v):
            errors.append(f"born.{d}: año fuera de {YEARS[0]}-{YEARS[1]} ({v!r})")
    for d, fam in body("academy").items():
        if d not in drivers:
            errors.append(f"academy.{d}: piloto desconocido")
        if fam not in families:
            errors.append(f"academy.{d}: la familia {fam!r} no es de ningún equipo")
    for year, deals in body("contracts").items():
        if not str(year).isdigit() or not _year(int(year)):
            errors.append(f"contracts.{year}: no es un año")
        if not isinstance(deals, dict):
            errors.append(f"contracts.{year}: no es una lista de contratos")
            continue
        for d, until in deals.items():
            if d not in drivers:
                errors.append(f"contracts.{year}.{d}: piloto desconocido")
            if not _year(until):
                errors.append(f"contracts.{year}.{d}: año fuera de {YEARS[0]}-{YEARS[1]} ({until!r})")
            elif str(year).isdigit() and until < int(year):
                errors.append(f"contracts.{year}.{d}: acaba ({until}) antes de que empiece la carrera ({year})")
    for d, name in body("name_fix").items():
        if not str(name).strip():
            errors.append(f"name_fix.{d}: nombre vacío")
    for name, key in (("skip", "drivers"), ("legends", "drivers"), ("junior_teams", "teams")):
        vals = real.get(name, {}).get(key)
        if not isinstance(vals, list) or not all(isinstance(x, str) for x in vals):
            errors.append(f"{name}.{key}: tiene que ser una lista de nombres")
    for t in real.get("junior_teams", {}).get("teams", []) or []:
        if t not in teams:
            errors.append(f"junior_teams: el juego no tiene el equipo {t}")
    return errors


def in_order_of(new, old):
    """new with its keys in old's order (new keys after them), at every level: a browser lists keys that look like
    numbers ("2025") first, and the file shouldn't change order for that."""
    if not isinstance(new, dict) or not isinstance(old, dict):
        return new
    keys = [k for k in old if k in new] + [k for k in new if k not in old]
    return {k: in_order_of(new[k], old.get(k)) for k in keys}


def sha1_of(path):
    with open(path, "rb") as f:
        return hashlib.sha1(f.read()).hexdigest()


def known_from_baseline(baseline_path, real_path):
    """(drivers, teams) the editor accepts: the baseline's, plus legends and teams real.json already names."""
    with open(baseline_path, encoding="utf-8") as f:
        base = json.load(f)
    with open(real_path, encoding="utf-8") as f:
        real = json.load(f)
    drivers = set(base.get("drivers", {})) | set(real.get("legends", {}).get("drivers", []))
    teams = set(base.get("teams", {})) | {t for t in real.get("teams", {}) if t != "_note"}
    return drivers, teams


def make_server(real_path, drivers, teams, port=0, backups=BACKUPS, regen_args=None):
    """A ThreadingHTTPServer on 127.0.0.1 (port 0: any free one). regen_args: [--bin, x, --swofty-tools, y] for
    Regenerate, or None."""
    lock = threading.Lock()

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):  # quiet
            pass

        def send(self, code, obj=None, body=None, kind="application/json; charset=utf-8"):
            data = body if body is not None else json.dumps(obj, ensure_ascii=False).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def ours(self, post=False):
            """Only this page: the Host it was opened at (not a name another site points here) and, for a write, a
            header a page of another site can't send without the editor's permission."""
            host = self.headers.get("Host", "")
            if host not in (f"127.0.0.1:{self.server.server_address[1]}", f"localhost:{self.server.server_address[1]}"):
                return False
            return not post or self.headers.get("X-SS-Editor") == "1"

        def do_GET(self):
            if not self.ours():
                return self.send(403, {"error": "solo desde la página del editor"})
            path = urllib.parse.urlparse(self.path).path
            if path == "/":
                with open(PAGE, "rb") as f:
                    return self.send(200, body=f.read(), kind="text/html; charset=utf-8")
            if path == "/api/real":
                with lock, open(real_path, encoding="utf-8") as f:
                    return self.send(200, {"base": sha1_of(real_path), "real": json.load(f)})
            if path == "/api/known":
                families = set()
                with open(real_path, encoding="utf-8") as f:
                    for k, t in json.load(f).get("teams", {}).items():
                        if k != "_note" and isinstance(t, dict) and t.get("family"):
                            families.add(t["family"])
                return self.send(200, {"drivers": sorted(drivers), "teams": sorted(teams), "families": sorted(families),
                                       "regen": regen_args is not None})
            return self.send(404, {"error": "no existe"})

        def do_POST(self):
            # the body first, whatever the answer: replying before reading it makes Windows abort the client's side
            length = int(self.headers.get("Content-Length") or 0)
            self.body = self.rfile.read(length) if length > 0 else b""
            if not self.ours(post=True):
                return self.send(403, {"errors": ["solo desde la página del editor"]})
            try:
                return self.post()
            except Exception as e:  # noqa: BLE001 (the page must get an answer whatever broke)
                return self.send(500, {"errors": [f"no se pudo guardar: {e}"]})

        def post(self):
            parsed = urllib.parse.urlparse(self.path)
            try:
                payload = json.loads(self.body or b"{}")
            except ValueError:
                return self.send(400, {"errors": ["la petición no es JSON"]})
            if parsed.path == "/api/real":
                real = payload.get("real")
                if not isinstance(real, dict):
                    return self.send(400, {"errors": ["falta real"]})
                with lock:
                    if payload.get("base") != sha1_of(real_path):
                        return self.send(409, {"errors": ["real.json ha cambiado desde que se cargó (¿otra pestaña?): "
                                                          "recarga la página; no se ha guardado nada"]})
                    errors = validate(real, drivers, teams)
                    if errors:
                        return self.send(400, {"errors": errors})
                    with open(real_path, encoding="utf-8") as f:
                        real = in_order_of(real, json.load(f))
                    os.makedirs(backups, exist_ok=True)
                    shutil.copy2(real_path, os.path.join(backups, f"real.json.{time.strftime('%Y%m%d-%H%M%S')}.bak"))
                    tmp = real_path + ".tmp"
                    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
                        json.dump(real, f, indent=1, ensure_ascii=False)
                        f.write("\n")
                    os.replace(tmp, real_path)
                    return self.send(200, {"base": sha1_of(real_path)})
            if parsed.path == "/api/regen":
                if regen_args is None:
                    return self.send(400, {"errors": ["abre el editor con --bin y --swofty-tools para regenerar"]})
                apply = urllib.parse.parse_qs(parsed.query).get("apply") == ["1"]
                cmd = [sys.executable, "-I", os.path.join(HERE, "baseline.py"), "build", *regen_args, "--real", real_path]
                p = subprocess.run(cmd + (["--apply"] if apply else []), capture_output=True, text=True,
                                   encoding="utf-8", errors="replace", timeout=1800)
                return self.send(200, {"code": p.returncode, "output": (p.stdout + p.stderr).strip()})
            return self.send(404, {"error": "no existe"})

    return http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Editor de tools/data/real.json en el navegador.")
    ap.add_argument("--bin", help="gamedatabases.2025.bin del juego, para Regenerar")
    ap.add_argument("--swofty-tools", help="la carpeta tools del repositorio de Swofty, para Regenerar")
    ap.add_argument("--port", type=int, default=0, help="puerto (por defecto, uno libre)")
    ap.add_argument("--no-browser", action="store_true", help="no abrir el navegador")
    args = ap.parse_args(argv)
    if bool(args.bin) != bool(args.swofty_tools):
        ap.error("--bin y --swofty-tools van juntos")
    drivers, teams = known_from_baseline(BASELINE, REAL)
    regen = ["--bin", args.bin, "--swofty-tools", args.swofty_tools] if args.bin else None
    server = make_server(REAL, drivers, teams, args.port, BACKUPS, regen)
    url = f"http://127.0.0.1:{server.server_address[1]}/"
    print(f"editor: {url}  (Ctrl+C para cerrar)", flush=True)
    if not args.no_browser:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
