"""Compare Chaos Anchorage's map bounds to the authored landing terrain.

Run with no arguments for the installed plugin, or pass a staged ESM path.
Terrain is read from Data and the installed ArcaneConduit main archive.
Procedurally streamed surface outside the authored overlay is not measured here.
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

sys.path.append(str(next(parent for parent in Path(__file__).resolve().parents if (parent / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from chaos_anchorage import SYSTEM_ID  # noqa: E402
from dump_overlay_terrain import btd_header  # noqa: E402
from pin_landing_worlds import planet_pins  # noqa: E402
from sfform import CELL_SIZE  # noqa: E402

sys.path.insert(0, str(sfpaths.GAME_ROOT / "PluginForge"))
from pforge.ba2 import Archive  # noqa: E402
from pforge.cells import PERSISTENT_FLAG, world_cells  # noqa: E402
from pforge.container import Plugin, PluginError  # noqa: E402
from pforge.terrain import CELL as TERRAIN_SAMPLES_PER_CELL  # noqa: E402


def audit(plugin_path: Path) -> bool:
    raw = plugin_path.read_bytes()
    plugin = Plugin.from_bytes(raw)
    header_end = 24 + struct.unpack_from("<I", raw, 4)[0]
    pins = {world: pin for world, pin in planet_pins(raw, header_end).items() if pin[1] == SYSTEM_ID}
    if not pins:
        raise ValueError(f"{plugin_path}: no Chaos Anchorage landing pins")
    archive = Archive(sfpaths.DATA / "ArcaneConduit - Main.ba2")
    matches = True

    for world_id, (body, _, _) in pins.items():
        world = plugin.by_formid(world_id)
        if world is None or world.sig != b"WRLD":
            raise ValueError(f"{body}: missing landing worldspace {world_id:08X}")
        block_id, = struct.unpack("<I", world.get(b"BNAM") or b"")
        block = plugin.by_formid(block_id)
        if block is None or block.sig != b"SFBK" or not block.get(b"ANAM"):
            raise ValueError(f"{body}: missing surface block or terrain path ({block_id:08X})")
        asset = block.get(b"ANAM").rstrip(b"\0").decode("ascii").replace("\\", "/").removeprefix("Data/")
        terrain = archive.read(asset)
        loose = sfpaths.DATA / asset
        if loose.is_file() and loose.read_bytes() != terrain:
            raise ValueError(f"{body}: loose terrain differs from packaged terrain ({asset})")

        sample_width, sample_height = btd_header(terrain)["res"]
        width, remainder_x = divmod(sample_width, TERRAIN_SAMPLES_PER_CELL)
        height, remainder_y = divmod(sample_height, TERRAIN_SAMPLES_PER_CELL)
        block_size = struct.unpack("<2I", block.get(b"DNAM") or b"")
        if remainder_x or remainder_y or (width, height) != block_size:
            raise ValueError(f"{body}: BTD sample size does not match SFBK dimensions")
        if width % 2 == 0 or height % 2 == 0:
            raise ValueError(f"{body}: expected an odd-sized landing overlay centered on CELL (0,0)")

        # These ArcaneConduit overlays are centered on the landing-pad cell.
        # The first cell starts one half-grid west/south of that cell's origin.
        x0, y0 = -(width // 2), -(height // 2)
        terrain_cells = {(x, y) for y in range(y0, y0 + height) for x in range(x0, x0 + width)}
        occupied_cells = {
            struct.unpack_from("<2i", cell.rec.get(b"XCLC"))
            for cell in world_cells(plugin, world)
            if not cell.rec.flags & PERSISTENT_FLAG
        }
        if not terrain_cells <= occupied_cells:
            raise ValueError(f"{body}: missing exterior cells for {sorted(terrain_cells - occupied_cells)}")
        terrain_bounds = (x0 * CELL_SIZE, y0 * CELL_SIZE, (x0 + width) * CELL_SIZE, (y0 + height) * CELL_SIZE)
        declared_bounds = struct.unpack("<4f", (world.get(b"NAM0") or b"") + (world.get(b"NAM9") or b""))
        aligned = declared_bounds == terrain_bounds
        matches &= aligned
        status = "matches terrain" if aligned else "differs from terrain"
        print(f"{body}: {width}x{height} BTD, {len(occupied_cells)} exterior cells, "
              f"terrain {terrain_bounds}, map {declared_bounds} ({status})")

    return matches


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plugin", nargs="?", type=Path, default=sfpaths.DATA / "ArcaneConduit.esm")
    args = parser.parse_args()
    try:
        return 0 if audit(args.plugin) else 1
    except (KeyError, OSError, PluginError, ValueError, struct.error) as exc:
        parser.exit(2, f"{exc}\n")


if __name__ == "__main__":
    sys.exit(main())
