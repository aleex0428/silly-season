"""baseline.py: the diff between two baselines and the command line."""
import copy
import os
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, TOOLS)

import baseline  # noqa: E402


def sample():
    def drv(stat, pace):
        return {"kind": "f1", "name": "X", "stat": stat, "born": 2000, "pace": pace, "pace_peak": pace + 5,
                "racecraft": 70.0, "racecraft_peak": 75.0, "awareness": 70.0, "awareness_peak": 75.0,
                "experience": 50.0, "experience_peak": 75.0}

    return {"schema": 1,
            "careers": {"c26": {"year": 2026, "grid": {"red": ["ann", "bob"]}, "pool": ["cat"], "contracts": {}, "reserves": {}}},
            "teams": {"red": {"name": "Red", "code": "RED", "stat": 10, "prestige": 90, "performance": 88,
                              "family": "red", "patience": 0.5, "junior": False, "colour": 1}},
            "drivers": {"ann": drv(1, 80.0), "bob": drv(2, 78.0), "cat": drv(3, 70.0)}}


def kinds(changes):
    return sorted((c[0], c[1], c[2]) for c in changes)


class DiffTest(unittest.TestCase):
    def test_diff_identical_is_empty(self):
        self.assertEqual(baseline.diff(sample(), sample()), [])

    def test_diff_detects_added_driver(self):
        new = sample()
        new["careers"]["c26"]["pool"].append("dan")
        new["drivers"]["dan"] = copy.deepcopy(new["drivers"]["cat"])
        self.assertIn(("c26", "driver_added", "dan"), kinds(baseline.diff(sample(), new)))

    def test_diff_detects_removed_driver_and_seat(self):
        new = sample()
        new["careers"]["c26"]["grid"]["red"] = ["ann", "cat"]
        new["careers"]["c26"]["pool"] = []
        got = kinds(baseline.diff(sample(), new))
        self.assertIn(("c26", "driver_removed", "bob"), got)
        self.assertIn(("c26", "seat", "red#1"), got)

    def test_diff_detects_stat_id_change(self):
        new = sample()
        new["drivers"]["bob"]["stat"] = 99
        self.assertIn(("*", "stat_id", "bob"), kinds(baseline.diff(sample(), new)))

    def test_diff_ignores_small_rating_change(self):
        new = sample()
        new["drivers"]["ann"]["pace"] = 81.5
        self.assertEqual(baseline.diff(sample(), new, rating_delta=2.0), [])
        new["drivers"]["ann"]["pace"] = 83.0
        self.assertIn(("*", "rating", "ann.pace"), kinds(baseline.diff(sample(), new, rating_delta=2.0)))

    def test_diff_detects_team_change(self):
        new = sample()
        new["teams"]["red"]["code"] = "RDD"
        self.assertIn(("*", "team", "red.code"), kinds(baseline.diff(sample(), new)))


class RealTest(unittest.TestCase):
    def progressive(self, red=("ann", "bob")):
        return {"seasons": {"2026": {"teams": [{"stock_team": "red", "drivers": [{"driver": d} for d in red]}]}}}

    def real2026(self, reviewed="2026-12-01", born=2000, until=2027):
        return {"_note": "x", "drivers": {"ann": {"born": born, "contract_until": until, "reviewed": reviewed}}}

    def base(self):
        b = sample()
        b["careers"]["c26"]["contracts"] = {"ann": 2027}
        return b

    def test_real_all_good(self):
        import datetime
        got = baseline.real_report(self.base(), self.progressive(), self.real2026(), "c26", datetime.date(2026, 12, 16))
        self.assertEqual(got, [])

    def test_real_flags_seat_mismatch(self):
        import datetime
        got = baseline.real_report(self.base(), self.progressive(("ann", "cat")), self.real2026(), "c26", datetime.date(2026, 12, 16))
        self.assertIn("grid", [k for k, _, _ in got])
        self.assertTrue(any(s == "red" for k, s, _ in got if k == "grid"))

    def test_real_flags_born_and_contract(self):
        import datetime
        got = baseline.real_report(self.base(), self.progressive(), self.real2026(born=1999, until=2028), "c26", datetime.date(2026, 12, 16))
        kinds = sorted(k for k, _, _ in got)
        self.assertEqual(kinds, ["born", "contract"])

    def test_real_flags_stale_review(self):
        import datetime
        got = baseline.real_report(self.base(), self.progressive(), self.real2026(reviewed="2026-05-30"), "c26", datetime.date(2026, 12, 16))
        self.assertEqual([k for k, _, _ in got], ["stale"])
        got = baseline.real_report(self.base(), self.progressive(), self.real2026(reviewed=""), "c26", datetime.date(2026, 12, 16))
        self.assertEqual([k for k, _, _ in got], ["stale"])

    def test_real_without_progressive_exits_2(self):
        import subprocess
        p = subprocess.run([sys.executable, "-I", os.path.join(TOOLS, "baseline.py"), "real", "--progressive",
                            os.path.join(HERE, "no-such-years.json")], capture_output=True, text=True, encoding="utf-8",
                           errors="replace", timeout=60)
        self.assertEqual(p.returncode, 2, p.stdout + p.stderr)
        self.assertIn("no-such-years.json", p.stdout + p.stderr)
        self.assertNotIn("Traceback", p.stdout + p.stderr)


class CopyTest(unittest.TestCase):
    def test_keep_copy_goes_outside_data(self):
        # data/ goes into the published package whole: a copy there would ship
        import tempfile
        work = tempfile.mkdtemp()
        src = os.path.join(work, "baseline.json")
        with open(src, "w", encoding="utf-8") as f:
            f.write("{}")
        dest = baseline.keep_copy(src)
        self.assertTrue(os.path.isfile(dest))
        self.assertEqual(os.path.dirname(dest), baseline.BACKUPS)
        self.assertNotIn(os.sep + "data" + os.sep, dest)
        os.remove(dest)


class CommandLineTest(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run([sys.executable, "-I", os.path.join(TOOLS, "baseline.py"), *args],
                              capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120)

    def test_missing_bin_exits_2(self):
        p = self.run_tool("check", "--bin", os.path.join(HERE, "no-such.bin"), "--swofty-tools", HERE)
        self.assertEqual(p.returncode, 2, p.stdout + p.stderr)
        self.assertIn("no-such.bin", p.stdout + p.stderr)
        self.assertNotIn("Traceback", p.stdout + p.stderr)

    def test_malformed_real_exits_2(self):
        import tempfile
        work = tempfile.mkdtemp()
        fake_bin = os.path.join(work, "gamedatabases.2025.bin")
        open(fake_bin, "wb").close()
        open(os.path.join(work, "gamedb.py"), "w").close()
        bad = os.path.join(work, "real.json")
        with open(bad, "w", encoding="utf-8") as f:
            f.write("{ not json")
        p = self.run_tool("check", "--bin", fake_bin, "--swofty-tools", work, "--real", bad)
        self.assertEqual(p.returncode, 2, p.stdout + p.stderr)
        self.assertIn("real.json", p.stdout + p.stderr)
        self.assertNotIn("Traceback", p.stdout + p.stderr)

    def test_help(self):
        p = self.run_tool("--help")
        self.assertEqual(p.returncode, 0)
        self.assertIn("check", p.stdout)


if __name__ == "__main__":
    unittest.main()
