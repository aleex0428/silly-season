"""editor.py: validation and the local server's save (on a copy of real.json in a temporary folder)."""
import hashlib
import json
import os
import shutil
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, TOOLS)

import editor  # noqa: E402

REAL = os.path.join(TOOLS, "data", "real.json")


def repo_real():
    with open(REAL, encoding="utf-8") as f:
        return json.load(f)


def known():
    data = repo_real()
    drivers = set(data["born"]) | set(data["academy"]) | {d for y in data["contracts"].values() if isinstance(y, dict) for d in y}
    drivers.discard("_note")
    teams = {t for t in data["teams"] if t != "_note"}
    return drivers, teams


class ValidateTest(unittest.TestCase):
    def test_validate_accepts_repo_real_json(self):
        drivers, teams = known()
        self.assertEqual(editor.validate(repo_real(), drivers, teams), [])

    def test_validate_rejects_year_out_of_range(self):
        drivers, teams = known()
        data = repo_real()
        data["born"]["lando_norris"] = 2041
        errors = editor.validate(data, drivers, teams)
        self.assertTrue(any("lando_norris" in e and "born" in e for e in errors), errors)

    def test_validate_rejects_unknown_driver(self):
        drivers, teams = known()
        data = repo_real()
        data["academy"]["nobody_at_all"] = "mclaren"
        errors = editor.validate(data, drivers, teams)
        self.assertTrue(any("nobody_at_all" in e for e in errors), errors)

    def test_validate_rejects_bad_patience(self):
        drivers, teams = known()
        data = repo_real()
        data["teams"]["mclaren_26"]["patience"] = 3
        self.assertTrue(editor.validate(data, drivers, teams))


class ServerTest(unittest.TestCase):
    def setUp(self):
        self.work = tempfile.mkdtemp()
        self.real = os.path.join(self.work, "real.json")
        shutil.copyfile(REAL, self.real)
        drivers, teams = known()
        self.server = editor.make_server(self.real, drivers, teams, port=0, backups=os.path.join(self.work, "backups"))
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_address[1]}"

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        shutil.rmtree(self.work, ignore_errors=True)

    def post(self, body, headers=None):
        h = {"Content-Type": "application/json", "X-SS-Editor": "1"}
        h.update(headers or {})
        req = urllib.request.Request(self.url + "/api/real", data=json.dumps(body).encode(), method="POST", headers=h)
        try:
            with urllib.request.urlopen(req, timeout=10) as r:
                return r.status, json.loads(r.read())
        except urllib.error.HTTPError as e:
            with e:
                return e.code, json.loads(e.read())

    def sha(self):
        with open(self.real, "rb") as f:
            return hashlib.sha1(f.read()).hexdigest()

    def test_get_real_gives_base(self):
        with urllib.request.urlopen(self.url + "/api/real", timeout=10) as r:
            got = json.loads(r.read())
        self.assertEqual(got["base"], self.sha())
        self.assertIn("born", got["real"])

    def test_post_saves_and_keeps_copy(self):
        data = repo_real()
        data["born"]["lando_norris"] = 1998
        status, got = self.post({"base": self.sha(), "real": data})
        self.assertEqual(status, 200, got)
        with open(self.real, encoding="utf-8") as f:
            self.assertEqual(json.load(f)["born"]["lando_norris"], 1998)
        self.assertEqual(len(os.listdir(os.path.join(self.work, "backups"))), 1)

    def test_post_keeps_file_key_order(self):
        # a browser lists keys that look like numbers ("2025", "2026") first: the file keeps its own order
        with open(self.real, encoding="utf-8") as f:
            before = f.read()
        data = repo_real()
        contracts = data["contracts"]
        data["contracts"] = {k: contracts[k] for k in sorted(contracts, key=lambda k: (k == "_note", k))}
        status, got = self.post({"base": self.sha(), "real": data})
        self.assertEqual(status, 200, got)
        with open(self.real, encoding="utf-8") as f:
            self.assertEqual(f.read(), before)

    def test_foreign_host_is_refused(self):
        # DNS rebinding: a page of another site reaching the editor by a name of its own
        before = self.sha()
        data = repo_real()
        data["born"]["lando_norris"] = 1998
        status, got = self.post({"base": before, "real": data}, {"Host": "evil.example:80"})
        self.assertEqual(status, 403, got)
        self.assertEqual(self.sha(), before)

    def test_post_without_editor_header_is_refused(self):
        # a form or text/plain POST from another page can't set the header
        before = self.sha()
        data = repo_real()
        data["born"]["lando_norris"] = 1998
        status, got = self.post({"base": before, "real": data}, {"X-SS-Editor": ""})
        self.assertEqual(status, 403, got)
        self.assertEqual(self.sha(), before)

    def test_refusal_reads_the_body_first(self):
        # answering before reading a big body makes Windows abort the connection on the client's side
        for _ in range(5):
            status, got = self.post({"base": "x", "real": {"pad": "x" * 2_000_000}}, {"Host": "evil.example:80"})
            self.assertEqual(status, 403, got)

    def test_failed_write_answers_500(self):
        real_replace = editor.os.replace

        def locked(*a, **k):
            raise PermissionError("real.json is open in another program")
        editor.os.replace = locked
        try:
            data = repo_real()
            data["born"]["lando_norris"] = 1998
            status, got = self.post({"base": self.sha(), "real": data})
        finally:
            editor.os.replace = real_replace
        self.assertEqual(status, 500, got)
        self.assertTrue(any("another program" in e for e in got["errors"]), got)

    def test_post_with_stale_base_is_409(self):
        before = self.sha()
        data = repo_real()
        status, got = self.post({"base": "0" * 40, "real": data})
        self.assertEqual(status, 409, got)
        self.assertEqual(self.sha(), before)

    def test_post_invalid_writes_nothing(self):
        before = self.sha()
        data = repo_real()
        data["born"]["lando_norris"] = 1800
        status, got = self.post({"base": before, "real": data})
        self.assertEqual(status, 400, got)
        self.assertTrue(any("lando_norris" in e for e in got["errors"]))
        self.assertEqual(self.sha(), before)


if __name__ == "__main__":
    unittest.main()
