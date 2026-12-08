"""Shared plugin / path names for MadScience biometal hull content.

Avoids "Transcendence" in load-order plugin names (Kronosaur Productions IP).
Internal art still lives under ArcaneConduit/Assets/Transcendence/ (pipeline codename).

MadScience_Biometal.esm is a Small master. It must not list ArcaneConduit.esm
(or any other small master) in TES4 MAST — small masters cannot be masters of
files. Bind to Conduit keywords at runtime by EditorID.
"""
from __future__ import annotations

from pathlib import Path

BIOMETAL_ESM = "MadScience_Biometal.esm"

# Retired — do not ship; remove from Plugins.txt when migrating.
HULLS_ESP = "MadScience_BiometalHulls.esp"
SHIPS_ESP = "MadScience_BiometalShips.esp"
LEGACY_HULLS_ESP = "TranscendenceHulls.esp"
LEGACY_SHIPS_ESP = "TranscendenceShips.esp"
LEGACY_ESPS = (HULLS_ESP, SHIPS_ESP, LEGACY_HULLS_ESP, LEGACY_SHIPS_ESP)

# Runtime registry folder under Data/SFSE/Plugins/MadScience/
REGISTRY_DIR = "Biometal"
LEGACY_REGISTRY_DIR = "Transcendence"


def migrate_plugins_txt(plugins: Path, *, enable: str) -> None:
    """Enable `enable` and drop retired Transcendence / split Hulls/Ships lines."""
    if not plugins.is_file():
        return
    retire = {n.lower() for n in LEGACY_ESPS}
    lines: list[str] = []
    found_enable = False
    for line in plugins.read_text(encoding="utf-8").splitlines():
        bare = line.strip().lstrip("*").strip()
        if bare.lower() in retire:
            continue
        if bare.lower() == enable.lower():
            if not line.strip().startswith("*"):
                line = "*" + bare
            found_enable = True
        lines.append(line)
    if not found_enable:
        lines.append("*" + enable)
    plugins.write_text("\n".join(lines) + "\n", encoding="utf-8")
