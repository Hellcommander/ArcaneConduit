"""Exercise the real catalog without writing to staging or player saves."""
import unittest

import spell_db as spells


class PartsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.db = spells.build_db(spells.legacy_ini_path())

    def test_remix(self):
        doc = spells.authored_parts(self.db, {
            "version": 1,
            "payloads": {"spark": [["arc", 12, 0, 2], ["contact", 7, 0, 0]]},
            "patterns": {"pullChain": ["chain", "pull"]},
            "presets": {"form:Emberlance": {"payload": "spark", "pattern": "pullChain"},
                        "form:Anchorchain": {"payload": "spark"}}})
        a = doc["presets"]["form:Emberlance"]
        b = doc["presets"]["form:Anchorchain"]
        self.assertEqual(a["payload"], b["payload"])
        self.assertEqual(a["material"], "ember")
        self.assertEqual(b["material"], "iron")
        self.assertEqual(b["pattern"], "chain")
        self.assertEqual(len(doc["payloads"][a["payload"]]), 2)
        self.assertEqual(len(doc["presets"]), len(self.db["forms"]))

    def test_invalid(self):
        for group, values in [
            ("presets", {"form:Emberlance": {"material": "missing"}}),
            ("presets", {"form:Emberlance": {"payload": "unknown"}}),
            ("presets", {"form:Missing": {"pattern": "direct"}}),
            ("patterns", {"bad": ["chain", "chain"]}),
            ("payloads", {"bad": [["arc", 7, 0, 61]]}),
            ("payloads", {"bad": [["arc", True, 0, 1]]})]:
            with self.subTest(group=group, values=values), self.assertRaises(ValueError):
                spells.authored_parts(self.db, {"version": 1, group: values})


if __name__ == "__main__":
    unittest.main()
