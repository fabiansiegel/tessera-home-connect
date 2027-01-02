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
        self.assertEqual(self.manifest["version"], "0.1.3")
        tiles = {t["id"]: t for t in self.manifest["tiles"]}
        self.assertEqual(set(tiles), {"washer", "dishwasher", "hob"})
        self.assertEqual([c["id"] for c in self.manifest["cards"]], ["detail"])
        cpp = (ROOT / "components/home_connect/home_connect.cpp").read_text()
        self.assertEqual(set(re.findall(r'add_tile\("([a-z]+)"', cpp)), set(tiles))
        fields = {}
        for name, tile in tiles.items():
            self.check_tile(tile)
            fields[name] = {o["id"] for o in tile["options"]}
            self.assertNotIn("appliance_type", fields[name])
            self.assertLessEqual(len(tile["options"]), 24)
            self.assertEqual(len(tile["options"]), len(fields[name]))
        self.assertEqual(fields["washer"] - fields["dishwasher"],
                         {"detergent1", "detergent2", "spin_speed", "temperature"})
        self.assertEqual(fields["dishwasher"] - fields["washer"], {"salt", "rinse_aid"})
        for n in range(1, 5):
            for field in ("p", "s", "l", "t", "m"):
                self.assertIn(f"{field}{n}", fields["hob"])

    def check_tile(self, tile):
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

    def test_hob_payload(self):
        hob = next(t for t in self.manifest["tiles"] if t["id"] == "hob")
        payload = {}
        for opt in hob["options"]:
            if opt["kind"] == "entity":
                payload[opt["id"]] = opt["domains"][0] + ".demo_kitchen_hob_" + opt["matches"][0]
            else:
                payload[opt["id"]] = "rl"
        self.assertLessEqual(len(json.dumps(payload, separators=(",", ":")).encode()), 1280)

    def test_read_only(self):
        self.assertFalse(self.manifest.get("permissions"))
        self.assertNotIn("fetches", self.manifest)
        cpp = (ROOT / "components/home_connect/home_connect.cpp").read_text()
        self.assertNotRegex(cpp, r"tessera::(?:action|wish|send)\(")
        self.assertIn("tessera::open_card(", cpp)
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
        configs = {t["id"]: {o["id"]: o for o in t["options"]} for t in self.manifest["tiles"]}
        self.assertEqual(set(configs), {t["tile"] for t in sample["tiles"]})
        for tile in sample["tiles"]:
            for key, value in tile["options"].items():
                if configs[tile["tile"]][key]["kind"] == "entity":
                    self.assertIn(value, sample["states"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
