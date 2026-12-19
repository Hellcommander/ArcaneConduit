"""Offline regression checks for the brewing catalog (no game launch)."""
import json
import unittest
from itertools import combinations

from build_brewing_plugin import ARCANE_TRAIT_IDS, CATALOG


class BrewingCatalogTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = json.loads(CATALOG.read_text(encoding="utf-8"))

    def test_preexisting_display_formids(self):
        # Released 2026-12-07 plugin IDs were allocated in sorted order.
        released = ("BurnOxygen", "FortifyEssence", "HeatSurge", "Overcast",
                    "QuickenEssence", "RegenEssence", "RestoreEssence",
                    "StallEssence", "VentHeat")
        self.assertEqual({tid: ARCANE_TRAIT_IDS[tid] for tid in released},
                         {tid: 0x801 + i for i, tid in enumerate(released)})
        self.assertEqual(ARCANE_TRAIT_IDS["StabilizeCorruption"], 0x80A)
        self.assertEqual(len(set(ARCANE_TRAIT_IDS.values())), len(ARCANE_TRAIT_IDS))
        self.assertEqual(set(ARCANE_TRAIT_IDS),
                         {tid for tid, trait in self.catalog["traits"].items()
                          if trait.get("arcane")})

    def test_stabiliser_recipes_without_optional_mods(self):
        traits = self.catalog["traits"]
        tid = "StabilizeCorruption"
        trait = traits[tid]
        self.assertEqual(trait["kind"], "potion")
        self.assertTrue(trait["arcane"] and trait["over_time"])
        self.assertEqual((trait["mag"], trait["dur"]), (100, 20))
        carriers = [r for r in self.catalog["reagents"] if tid in r["traits"]]
        self.assertEqual(len(carriers), 3)
        for r in carriers:
            self.assertNotIn("requires", r)
            self.assertEqual(r["traits"][0], tid)
            self.assertLessEqual(len(r["traits"]), 4)
        for a, b in combinations(carriers, 2):
            shared = set(a["traits"]) & set(b["traits"])
            self.assertIn(tid, shared)
            self.assertTrue(all(traits[t]["kind"] == "potion" for t in shared))


if __name__ == "__main__":
    unittest.main()
