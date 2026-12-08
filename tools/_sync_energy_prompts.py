"""One-shot: rewrite first_twelve + fx_catalog prompts to energy-formed spells."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import re
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
FT = ROOT / "ArcaneConduit" / "tools" / "first_twelve.py"
FX = ROOT / "ArcaneConduit" / "tools" / "fx_catalog.json"

PROMPTS = {
    "neutrino": (
        "single coalesced arcane-science energy projectile, Neutrino Burst pale mist-energy lance with soft crystalline core, formed of condensed magic not metal, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no bullet, no casing, no screws, no trail, no hand",
        "coalesced Neutrino impact energy shell, thin cracked pale mist-energy sphere, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background, no glow bloom, no particles",
    ),
    "chromatic": (
        "single coalesced arcane-science energy projectile, Chromatic Pulse faceted rainbow light-crystal formed of condensed photonic magic, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal, no bullet, no trail, no hand",
        "coalesced Chromatic impact energy shell, cracked prismatic light-crystal dome, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background",
    ),
    "psi": (
        "single coalesced arcane-science energy projectile, Psi-Wave Bolt slender violet psychic energy needle formed of condensed neural magic, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal, no bullet, no trail, no hand",
        "coalesced Psi-Wave impact energy shell, cracked violet psychic energy lens, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background",
    ),
    "singularity": (
        "single coalesced arcane-science energy projectile, Micro-Singularity dense black graviton orb of condensed gravity magic with warped energy rind, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal ball bearing, no bullet, no trail, no hand",
        "coalesced Micro-Singularity impact energy shell, dark gravity-collapse energy bowl, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background",
    ),
    "spore": (
        "single coalesced arcane-science energy projectile, Bio-Luminal Spore organic life-energy seed of condensed vitalic magic, soft bioluminescent crystal-gel body, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal, no bullet, no plant leaves, no trail, no hand",
        "coalesced Bio-Spore impact energy shell, cracked vitalic seed-energy husk, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background",
    ),
    "entropy_crystal": (
        "single coalesced arcane-science energy projectile, Entropy Crystal Dart sharp frost-energy spear of condensed cryomagic, hexagonal ice-light crystal body, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal fins, no bomb, no bullet, no trail, no hand",
        "coalesced Entropy Crystal impact energy shell, cracked frost-energy sphere, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background",
    ),
    "fusion": (
        "single coalesced arcane-science energy projectile, Fusion Ember Shot compact ember of condensed fusion fire-magic, molten plasma core in a thin energy rind, Starfield artifact-power / Skyrim fireball quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no brass casing, no vents, no bullet, no trail, no hand",
        "coalesced Fusion Ember impact energy shell, cracked pyrolytic fire-energy dome, formed of magic not ceramic ammo, studio product photo, orthographic view, centered, plain grey background",
    ),
    "phase_mist": (
        "single coalesced arcane-science energy projectile, Phase Mist Capsule flickering decoherence mist condensed into a soft energy lozenge, translucent phase magic body, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no glass vial, no metal caps, no bullet, no trail, no hand",
        "coalesced Phase Mist impact energy shell, cracked frosted phase-energy dome, formed of magic not glassware, studio product photo, orthographic view, centered, plain grey background",
    ),
    "ion_lance": (
        "single coalesced arcane-science energy projectile, Ion Lance elongated blue-white voltaic energy lance of condensed lightning magic, solid plasma body, Starfield artifact-power / Skyrim lightning quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no copper coil, no metal fins, no bullet, no trail, no hand",
        "coalesced Ion Lance impact energy shell, cracked voltaic plasma-energy dome, formed of magic not copper lattice, studio product photo, orthographic view, centered, plain grey background",
    ),
    "ferro": (
        "single coalesced arcane-science energy projectile, Ferro-Shard Bolt sharp lodestone-energy shard of condensed magnetic magic, dark ferrous crystal-energy body, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no machined spearhead, no bullet, no trail, no hand",
        "coalesced Ferro-Shard impact energy shell, cracked magnetic ore-energy dome, formed of magic not forged iron, studio product photo, orthographic view, centered, plain grey background",
    ),
    "exotic_capsule": (
        "single coalesced arcane-science energy projectile, Exotic Matter Capsule sealed droplet of swirling exotic void-energy, dark prismatic magic slurry condensed into a flying form, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal vial, no window frame, no bullet, no trail, no hand",
        "coalesced Exotic Capsule impact energy shell, cracked void-energy containment dome, formed of magic not metal, studio product photo, orthographic view, centered, plain grey background",
    ),
    "temporal_echo": (
        "single coalesced arcane-science energy projectile, Temporal Echo Shot helical layered chronomagic bolt of stacked time-echo energy, translucent prismatic time-crystal body, Starfield artifact-power quality, solid reconstructable volume, studio product photo, orthographic side view, centered, plain grey background, no metal rings, no screw threads, no bullet, no trail, no hand",
        "coalesced Temporal Echo impact energy shell, cracked layered time-energy dome, formed of magic not glassware, studio product photo, orthographic view, centered, plain grey background",
    ),
}


def main() -> None:
    text = FT.read_text(encoding="utf-8")
    needle = "# Mutations stay grid modifiers / OnImpact triggers — Mini Meteorite pattern.\n"
    art = (
        needle
        + "# Art direction: the Conduit is an arcane-science projector. Stills/meshes are\n"
        + "# condensed spell-energy bodies (Skyrim/Starfield power quality), never brass\n"
        + "# ammo, screws, vents, or machined bullet parts. Solid reconstructable volume\n"
        + "# for TRELLIS; trails/emissive are Stage 3, not geometry.\n"
    )
    if "arcane-science projector" not in text:
        text = text.replace(needle, art, 1)

    for stem, (pp, fp) in PROMPTS.items():
        pat = (
            rf'("stem": "{re.escape(stem)}",\n(?:.*\n){{0,20}}?)'
            rf'"proj_prompt": ".*?",\n(\s*)"fx_prompt": ".*?",'
        )
        m = re.search(pat, text, re.DOTALL)
        if not m:
            print("MISS", stem)
            continue
        repl = (
            m.group(1)
            + f'"proj_prompt": "{pp}",\n'
            + m.group(2)
            + f'"fx_prompt": "{fp}",'
        )
        text = text[: m.start()] + repl + text[m.end() :]
        print("OK", stem)

    FT.write_text(text, encoding="utf-8")

    fx = json.loads(FX.read_text(encoding="utf-8"))
    n = 0
    for job in fx["jobs"]:
        jid = job.get("id", "")
        for stem, (pp, fp) in PROMPTS.items():
            if jid == f"proj_{stem}":
                job["prompt"] = pp
                n += 1
            elif jid == f"fx_{stem}":
                job["prompt"] = fp
                n += 1
    FX.write_text(json.dumps(fx, indent=2) + "\n", encoding="utf-8")
    print("fx_catalog prompts updated", n)


if __name__ == "__main__":
    main()
