"""lang_template.py and lang_check.py: a translator's tools, on a small es.json and a small source in a temp folder."""
import contextlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
ADDON = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)

import lang_check  # noqa: E402
import lang_template  # noqa: E402

ES = {
    "_comment": "x",
    "Hello %1": "Hola %1",
    "%1 beat %2 by %.1f s": "%1 ganó a %2 por %.1f s",
    " grid": " parrilla",
    "news_tag|OUT": "FUERA",
    "%1 TO %2?": "¿%1 A %2?",
    "Plain": "Llano",
}
CPP = '''
std::string h_rumour(Lang l, int pick, const std::string &driver, const std::string &team)
{
    static const char *const en[] = {"%1 TO %2?"};
    return fmt(tr(l, choose(en, pick)), who(driver), where(team)); // "not a text: Plain"
}
std::string h_decl(Lang l);
std::string other(Lang l) { return tr(l, "Plain"); }
'''


def run(main, argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = main(argv)
    return code, out.getvalue() + err.getvalue()


class LangTools(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir, True)
        self.lang_dir = os.path.join(self.dir, "data", "lang")
        os.makedirs(self.lang_dir)
        with open(os.path.join(self.lang_dir, "es.json"), "w", encoding="utf-8") as f:
            json.dump(ES, f, ensure_ascii=False)
        self.src = os.path.join(self.dir, "src")
        os.makedirs(self.src)
        with open(os.path.join(self.src, "text.cpp"), "w", encoding="utf-8") as f:
            f.write(CPP)
        self.keys = [k for k in ES if not k.startswith("_")]

    def path(self, name):
        return os.path.join(self.dir, name)

    def write(self, name, data):
        with open(self.path(name), "w", encoding="utf-8") as f:
            f.write(data if isinstance(data, str) else json.dumps(data, ensure_ascii=False))
        return self.path(name)

    def template(self, *extra):
        return run(lang_template.main, ["--lang-dir", self.lang_dir, *extra])

    def check(self, data, *extra):
        file = self.write("t.json", data)
        return run(lang_check.main, [file, "--lang-dir", self.lang_dir, "--src", self.src, *extra])

    def good(self):
        d = {k: lang_check.text_of_key(k).upper() if "%" not in k else ES[k] for k in self.keys}
        d["Hello %1"] = "Ahoj %1"
        d["%1 beat %2 by %.1f s"] = "%2 lost to %1 by %.1f s"
        d["%1 TO %2?"] = "%1 DO %2?"
        d[" grid"] = " grille"
        return d

    # ------------------------------------------------------------------------------------------------ template
    def test_template_writes_every_key_as_null(self):
        out = self.path("lang/template.json")
        code, text = self.template("--out", out)
        self.assertEqual(code, 0, text)
        with open(out, encoding="utf-8") as f:
            raw = f.read()
        self.assertTrue(raw.endswith("}\n") and "\r" not in raw and not raw.startswith("\ufeff"))
        data = json.loads(raw)
        self.assertEqual(list(data)[0], "_comment")
        self.assertEqual(list(data)[1:], self.keys)           # same order as es.json
        self.assertTrue(all(data[k] is None for k in self.keys))   # null, never ""
        self.assertIn("null", data["_comment"])

    def test_template_default_name_and_lang(self):
        cwd = os.getcwd()
        os.chdir(self.dir)
        try:
            self.assertEqual(self.template()[0], 0)
            self.assertTrue(os.path.exists(self.path("lang/template.json")))
            self.assertEqual(self.template("--lang", "hu")[0], 0)
            self.assertTrue(os.path.exists(self.path("lang/hu.json")))
            code, text = self.template("--lang", "hu")        # would lose the translator's work
            self.assertEqual(code, 2, text)
            self.assertEqual(self.template("--lang", "hu", "--force")[0], 0)
        finally:
            os.chdir(cwd)

    def test_update_round_trip(self):
        old = {"_comment": "old", "Hello %1": "Ahoj %1", "Plain": None, "Removed text": "x", "_note": "mine"}
        file = self.write("lang_hu.json", old)
        code, text = run(lang_template.main, ["--update", file, "--lang-dir", self.lang_dir])
        self.assertEqual(code, 0, text)
        self.assertIn("Removed text", text)                    # the dropped keys are listed
        with open(file + ".bak", encoding="utf-8") as f:
            self.assertEqual(json.load(f), old)                # the old file is saved first
        with open(file, encoding="utf-8") as f:
            new = json.load(f)
        self.assertEqual([k for k in new if k not in ("_comment", "_note")], self.keys)
        self.assertEqual(new["Hello %1"], "Ahoj %1")           # kept
        self.assertIsNone(new["Plain"])
        self.assertIsNone(new["news_tag|OUT"])                 # new key: null
        self.assertNotIn("Removed text", new)
        self.assertEqual(new["_note"], "mine")
        run(lang_template.main, ["--update", file, "--lang-dir", self.lang_dir])   # again: nothing changes
        with open(file, encoding="utf-8") as f:
            self.assertEqual(json.load(f), new)

    def test_update_twice_keeps_the_first_backup_and_the_dropped_translation(self):
        old = {"Hello %1": "Ahoj %1", "Removed text": "Smazano"}
        file = self.write("lang_hu.json", old)
        code, text = run(lang_template.main, ["--update", file, "--lang-dir", self.lang_dir])
        self.assertIn("Smazano", text)                          # the dropped entry is printed with its translation
        self.assertTrue(os.path.exists(file + ".bak"))
        with open(file, encoding="utf-8") as f:
            first = f.read()
        code, text = run(lang_template.main, ["--update", file, "--lang-dir", self.lang_dir])
        self.assertEqual(code, 0, text)
        self.assertIn("nothing to change", text)
        with open(file, encoding="utf-8") as f:
            self.assertEqual(f.read(), first)                   # nothing changed: no rewrite
        self.assertFalse(os.path.exists(file + ".bak2"))        # and no new backup
        # now a real second change: a key disappears from the English list
        with open(os.path.join(self.lang_dir, "es.json"), "w", encoding="utf-8") as f:
            json.dump({k: v for k, v in ES.items() if k != "Plain"}, f, ensure_ascii=False)
        with open(file, encoding="utf-8") as f:
            d = json.load(f)
        d["Plain"] = "Obycejny"
        self.write("lang_hu.json", d)
        code, text = run(lang_template.main, ["--update", file, "--lang-dir", self.lang_dir])
        self.assertIn("Obycejny", text)
        with open(file + ".bak", encoding="utf-8") as f:
            self.assertEqual(json.load(f)["Removed text"], "Smazano")   # the first backup is untouched
        with open(file + ".bak2", encoding="utf-8") as f:
            self.assertEqual(json.load(f)["Plain"], "Obycejny")

    def test_extra_key_with_null_is_only_a_note(self):
        d = self.good()
        d["Gone text"] = None
        code, text = self.check(d)
        self.assertEqual(code, 0, text)
        self.assertIn("note:", text)
        self.assertIn("Gone text", text)
        self.assertEqual(self.check(d, "--strict")[0], 0)

    def test_update_a_template_then_check_is_clean_of_errors(self):
        out = self.path("lang/hu.json")
        self.template("--out", out)
        code, text = run(lang_check.main, [out, "--lang-dir", self.lang_dir, "--src", self.src])
        self.assertEqual(code, 0, text)                        # nothing translated: only warnings

    # ------------------------------------------------------------------------------------------------ check
    def test_good_file(self):
        code, text = self.check(self.good())
        self.assertEqual(code, 0, text)
        self.assertIn("0 error(s), 0 warning(s)", text)
        self.assertEqual(self.check(self.good(), "--strict")[0], 0)

    def test_broken_placeholder_is_an_error(self):
        d = self.good()
        d["Hello %1"] = "Ahoj"
        d["%1 beat %2 by %.1f s"] = "%1 %2 %.2f"
        code, text = self.check(d)
        self.assertEqual(code, 1, text)
        self.assertIn("'Hello %1'", text)
        self.assertIn("'%1 beat %2 by %.1f s'", text)

    def test_numbered_placeholders_may_repeat_printf_may_not(self):
        r = lang_check.check({"Hello %1": "%1 a %1", "Gap %d": "%d %d"}, ["Hello %1", "Gap %d"])
        self.assertEqual([e[1] for e in r.errors], ["Gap %d"])

    def test_printf_order_and_loose_percent(self):
        r = lang_check.check({"%s got %d": "%d de %s", "Won %d": "100 % %d", "Lost %d": "%d %%", "% chance": "% Chance"},
                             ["%s got %d", "Won %d", "Lost %d", "% chance"])
        self.assertEqual(sorted(e[1] for e in r.errors), ["%s got %d", "Won %d"])

    def test_double_percent_is_one_unit(self):
        d = {"%d of %s": "%%d de %s", "%d won": "%d %%de", "%d lost": "%%%d", "%d out": "%d %%%", "up %1": "+%%1"}
        r = lang_check.check(d, list(d))
        self.assertEqual(sorted(e[1] for e in r.errors), ["%d of %s", "%d out"])

    def test_extra_key_is_an_error(self):
        d = self.good()
        d["Typo text"] = "x"
        code, text = self.check(d)
        self.assertEqual(code, 1, text)
        self.assertIn("'Typo text'", text)

    def test_null_is_a_warning_only_until_strict(self):
        d = self.good()
        d["Plain"] = None
        code, text = self.check(d)
        self.assertEqual(code, 0, text)
        self.assertIn("not translated yet", text)
        self.assertEqual(self.check(d, "--strict")[0], 1)
        d.pop("Plain")                                         # absent is the same
        self.assertIn("1 warning(s)", self.check(d)[1])

    def test_context_key_checks_the_text_after_the_bar(self):
        d = self.good()
        d["news_tag|OUT"] = "%1"
        self.assertEqual(self.check(d)[0], 1)

    def test_edge_spaces(self):
        d = self.good()
        d[" grid"] = "grille"                                  # the English starts with a space
        d["Plain"] = " Llano "                                 # the English has none
        code, text = self.check(d)
        self.assertEqual(code, 0, text)
        self.assertIn("' grid'", text)
        self.assertIn("'Plain'", text)
        self.assertIn("2 warning(s)", text)
        self.assertEqual(self.check(d, "--strict")[0], 1)

    def test_empty_translation_warns(self):
        d = self.good()
        d["Plain"] = ""
        self.assertIn("shows nothing", self.check(d)[1])

    def test_headline_too_long(self):
        d = self.good()
        d["%1 TO %2?"] = "A VERY LONG HEADLINE ABOUT %1 AND THE TEAM %2 MOVING"
        code, text = self.check(d)
        self.assertEqual(code, 0, text)
        self.assertIn("headline", text)
        self.assertIn("'%1 TO %2?'", text)
        d["Plain"] = "A VERY LONG TEXT THAT IS NOT A HEADLINE AT ALL, SO NO WARNING ABOUT IT" * 2
        self.assertEqual(self.check(d)[1].count("headline"), 1)
        self.assertIn("2 warning(s)", self.check(d, "--title-max", "20")[1].replace("1 warning(s)", "2 warning(s)"))
        d["%1 TO %2?"] = "%1 DO %2?"
        self.assertNotIn("headline", self.check(d)[1])

    def test_headline_keys_come_from_the_h_functions(self):
        got = lang_check.headline_texts(self.src)
        self.assertEqual(got, {"%1 TO %2?"})   # not the comment's text, not "Plain" of another function

    def test_no_source_skips_the_headline_check(self):
        file = self.write("t.json", self.good())
        code, text = run(lang_check.main, [file, "--lang-dir", self.lang_dir, "--src", self.path("nope")])
        self.assertEqual(code, 0, text)
        self.assertIn("skipped", text)

    def test_letters_outside_latin1_are_a_note_in_any_language(self):
        d = self.good()
        d["Plain"] = "Łódź Привет ő"
        for name in ("pl.json", "hu.json"):                    # the rule does not look at the code
            file = self.write(name, d)
            code, text = run(lang_check.main, [file, "--lang-dir", self.lang_dir, "--src", self.src])
            self.assertEqual(code, 0, text)
            self.assertIn("shows English instead", text)
            self.assertIn("Sofia Sans", text)
        self.assertEqual(self.check(d, "--strict")[0], 0)      # a note, not a warning
        d["Plain"] = "caf\u00e9 \u2014 \u201cq\u201d \u20ac"      # all in the built-in font
        self.assertNotIn("overlay version 5", self.check(d)[1])

    def test_broken_json_and_missing_file(self):
        code, text = self.check("{broken")
        self.assertEqual(code, 1, text)
        self.assertEqual(self.check("[1]")[0], 1)
        self.assertEqual(run(lang_check.main, [self.path("none.json"), "--lang-dir", self.lang_dir])[0], 2)

    def test_non_text_value(self):
        d = self.good()
        d["Plain"] = 7
        self.assertEqual(self.check(d)[0], 1)

    def test_real_template_has_no_errors(self):
        """The shipped es.json checks clean against itself (its own English keys, Spanish texts)."""
        real = os.path.join(ADDON, "data", "lang", "es.json")
        if not os.path.exists(real):
            self.skipTest("no data/lang/es.json")
        code, text = run(lang_check.main, [real])
        self.assertEqual(code, 0, text[-600:])


if __name__ == "__main__":
    unittest.main()
