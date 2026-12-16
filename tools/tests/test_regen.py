"""regen.py: every generated file against its generator, on a copy of the addon in a temporary folder."""
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
ADDON = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)

import regen  # noqa: E402


def copy_addon():
    work = tempfile.mkdtemp()
    for rel in [t.path for t in regen.TARGETS]:
        src = os.path.join(ADDON, rel)
        if os.path.exists(src):
            os.makedirs(os.path.dirname(os.path.join(work, rel)), exist_ok=True)
            shutil.copy2(src, os.path.join(work, rel))
    return work


def status(results):
    return {path: st for path, st, _ in results}


class SameImageTest(unittest.TestCase):
    @unittest.skipUnless(regen.HAVE_PIL, "sin PIL")
    def test_same_image_ignores_png_encoding(self):
        from PIL import Image
        work = tempfile.mkdtemp()
        img = Image.new("RGBA", (16, 16), (200, 10, 10, 128))
        a, b = os.path.join(work, "a.png"), os.path.join(work, "b.png")
        img.save(a, compress_level=1)
        img.save(b, compress_level=9)
        with open(a, "rb") as fa, open(b, "rb") as fb:
            self.assertNotEqual(fa.read(), fb.read())
        self.assertTrue(regen.same_image(a, b))
        img.putpixel((3, 3), (0, 0, 0, 255))
        img.save(b)
        self.assertFalse(regen.same_image(a, b))
        shutil.rmtree(work, ignore_errors=True)


class CheckTest(unittest.TestCase):
    def setUp(self):
        self.work = copy_addon()

    def tearDown(self):
        shutil.rmtree(self.work, ignore_errors=True)

    def test_repository_matches_its_generators(self):
        got = status(regen.check(self.work))
        self.assertEqual(got["db/emails.json"], "same")
        if regen.HAVE_PIL:
            self.assertEqual(got["data/ui/shadow.png"], "same")

    def test_check_reports_changed_emails(self):
        with open(os.path.join(self.work, "db", "emails.json"), "a", encoding="utf-8") as f:
            f.write(" ")
        self.assertEqual(status(regen.check(self.work))["db/emails.json"], "different")

    def test_skips_baseline_without_bin(self):
        results = regen.check(self.work)
        st = {p: (s, why) for p, s, why in results}
        self.assertEqual(st["data/baseline.json"][0], "skipped")
        self.assertIn("--bin", st["data/baseline.json"][1])

    def test_failing_generator_is_not_green(self):
        real_generate = regen.generate

        def broken(gen, out, *a, **k):
            if gen == "emails":
                raise RuntimeError("make_emails.py broke")
            return real_generate(gen, out, *a, **k)
        regen.generate = broken
        try:
            got = status(regen.check(self.work))
        finally:
            regen.generate = real_generate
        self.assertEqual(got["db/emails.json"], "failed")

    def test_skips_images_without_pil(self):
        old = regen.HAVE_PIL
        regen.HAVE_PIL = False
        try:
            got = status(regen.check(self.work))
        finally:
            regen.HAVE_PIL = old
        self.assertEqual(got["data/ui/glow.png"], "skipped")
        self.assertEqual(got["db/emails.json"], "same")  # the rest is still checked


if __name__ == "__main__":
    unittest.main()
