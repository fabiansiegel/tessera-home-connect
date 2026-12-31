"""Check the package's complete translations, manifest, and privacy boundary."""
import json
import re
import unittest
from pathlib import Path
import yaml

ROOT = Path(__file__).resolve().parents[1]
LANGS = ("en", "de", "fr", "es")


class ProjectTest(unittest.TestCase):
    def setUp(self):
        self.manifest = yaml.safe_load((ROOT / "tessera-plugin.yaml").read_text())
        self.translations = {lang: json.loads((ROOT / "translations" / f"{lang}.json").read_text()) for lang in LANGS}

    def test_translation_keys_and_placeholders(self):
        for lang in LANGS:
            for part in ("app", "screen"):
                en = self.translations["en"][part]
                translated = self.translations[lang][part]
                self.assertEqual(set(en), set(translated), (lang, part))
                for key, text in en.items():
                    self.assertTrue(translated[key].strip(), (lang, key))
                    self.assertEqual(set(re.findall(r"\{\w+\}", text)),
                                     set(re.findall(r"\{\w+\}", translated[key])), (lang, key))

    def test_manifest(self):
        self.assertEqual(self.manifest["id"], "home_connect")
        self.assertEqual(self.manifest["version"], "0.1.1")
        self.assertEqual(len(self.manifest["tiles"]), 1)
        tile = self.manifest["tiles"][0]
        self.assertTrue(tile["from_device"])
        self.assertEqual(tile["sizes"], {"min": "1x1", "max": "2x2"})
        keys = self.translations["en"]["app"]
        for key in ("name", "example"):
            self.assertIn(tile[key], keys)
        for option in tile["options"]:
            self.assertIn(option["label"], keys)
            if "group" in option:
                self.assertIn(option["group"], keys)
            for choice in option.get("choices", []):
                self.assertIn(choice["label"], keys)
            if option["kind"] == "entity":
                self.assertNotIn("default", option)

    def test_read_only(self):
        self.assertFalse(self.manifest.get("permissions"))
        self.assertNotIn("fetches", self.manifest)
        cpp = (ROOT / "components/home_connect/home_connect.cpp").read_text()
        self.assertNotRegex(cpp, r"tessera::(?:action|wish|send)\(")
        self.assertNotIn("on_tap", cpp)
        self.assertEqual(yaml.safe_load((ROOT / "plugin.yaml").read_text()), {"home_connect": None})

    def test_static_translation_keys(self):
        cpp = (ROOT / "components/home_connect/home_connect.cpp").read_text()
        model = (ROOT / "components/home_connect/model.h").read_text()
        for key in re.findall(r'\btr\("([^"]+)"\)', cpp):
            self.assertIn(key, self.translations["en"]["screen"])
        for key in re.findall(r'"((?:p_|f_|warn_)[a-z0-9_]+)"', model + cpp):
            self.assertIn(key, self.translations["en"]["screen"])

    def test_preview_has_only_synthetic_entities(self):
        sample = yaml.safe_load((ROOT / "preview.yaml").read_text())
        for entity in sample["states"]:
            self.assertRegex(entity, r"^(?:binary_sensor|sensor)\.demo_")
        for tile in sample["tiles"]:
            for key, value in tile["options"].items():
                if key in {o["id"] for o in self.manifest["tiles"][0]["options"] if o["kind"] == "entity"}:
                    self.assertIn(value, sample["states"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
