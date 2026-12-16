"""make_baseline.build() with a tiny made-up extract (no game data in the repository)."""
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, TOOLS)

import make_baseline  # noqa: E402


def extract():
    def driver(label, stat, first, last):
        return {"_metadata_": label, "stat_id": str(stat), "first_name": first, "last_name": last, "initials": "",
                "nationality": "britain", "f1_seasons_completed": "1", "date_of_birth.year": "2000", "head": "male_a"}

    def entrant(team, pos, label):
        return {"team": team, "team_position": str(pos), "driver": label}

    return {
        "drivers": [driver("ann_one", 1, "lng_a1", "lng_b1"), driver("bob_two", 2, "lng_a2", "lng_b2"),
                    driver("cat_three", 3, "lng_a3", "lng_b3"), driver("dan_four", 4, "lng_a4", "lng_b4"),
                    driver("skip_me", 5, "lng_a5", "lng_b5")],
        "teams": [{"_metadata_": "red_26", "display_name_code": "RED", "stat_id": "10", "ui_team_colour": "-65536"},
                  {"_metadata_": "blue_26", "display_name_code": "BLU", "stat_id": "11", "ui_team_colour": "-16776961"}],
        "lists": [{"label": "grid_x", "entrants": [entrant("red_26", 0, "ann_one"), entrant("red_26", 1, "bob_two"),
                                                   entrant("blue_26", 0, "cat_three"), entrant("blue_26", 1, "dan_four")]},
                  {"label": "pool_x_driver_pool", "entrants": [entrant("", 0, "skip_me"), entrant("", 0, "ann_one")]}],
        "stats": {},
    }


def real():
    return {
        "careers": {"_note": "x", "f1_career_x": {"year": 2026, "grid": "grid_x", "pools": ["pool_x_driver_pool"]}},
        "teams": {"_note": "x", "red_26": {"name": "Red", "prestige": 90, "performance": 88, "family": "red", "patience": 0.5},
                  "blue_26": {"name": "Blue", "prestige": 70, "performance": 72, "family": "blue", "patience": 0.6}},
        "optional_teams": {"_note": "x"}, "team_stat": {"_note": "x"}, "team_code": {"_note": "x"},
        "academy": {"_note": "x", "cat_three": "red"}, "junior_teams": {"_note": "x", "teams": ["blue_26"]},
        "born": {"_note": "x", "ann_one": 2001}, "contracts": {"_note": "x", "2026": {"ann_one": 2029, "bob_two": 2026}},
        "name_fix": {"_note": "x", "bob_two": "Bobby Two"}, "entrant_fix": {"_note": "x"},
        "skip": {"_note": "x", "drivers": ["skip_me"]}, "legends": {"_note": "x", "drivers": []},
    }


class BuildTest(unittest.TestCase):
    def test_build_uses_real_contracts(self):
        out = make_baseline.build(extract(), make_baseline.normalise(real()))
        self.assertEqual(out["careers"]["f1_career_x"]["contracts"], {"ann_one": 2029, "bob_two": 2026})
        self.assertEqual(out["drivers"]["ann_one"]["born"], 2001)
        self.assertEqual(out["drivers"]["bob_two"]["name"], "Bobby Two")
        self.assertEqual(out["drivers"]["cat_three"]["academy"], "red")
        self.assertTrue(out["teams"]["blue_26"]["junior"])

    def test_build_skips_listed_drivers(self):
        out = make_baseline.build(extract(), make_baseline.normalise(real()))
        self.assertNotIn("skip_me", out["drivers"])
        self.assertNotIn("skip_me", out["careers"]["f1_career_x"]["pool"])

    def test_real_sections_have_notes(self):
        with open(os.path.join(TOOLS, "data", "real.json"), encoding="utf-8") as f:
            data = json.load(f)
        for name, section in data.items():
            if name.startswith("_"):
                continue
            self.assertIn("_note", section, name)
            self.assertTrue(section["_note"].strip(), name)


if __name__ == "__main__":
    unittest.main()
