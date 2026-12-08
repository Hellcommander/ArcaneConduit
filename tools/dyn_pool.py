"""Dummy REFR pool — Skyrim holding-cell pattern for ArcaneConduit.esm.

Pre-placed persistent, initially disabled REFRs that ChangeFormSidecar
borrows instead of PlaceAtMe (created 0xFF leftovers). Editor IDs match
MadScience.ini [ChangeFormSidecar] PoolPrefix / PoolCount:

    Arc_REFR_DynPool_00 .. Arc_REFR_DynPool_63

Base is Arc_ACTI_Construct so DEST borrow keeps the construct mesh.
Packed as a third interior via sfplugin.pack_interiors. Emitted after
merge_into so earlier FormIDs stay put.
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    CELL_CANT_TRAVEL,
    CELL_HIDDEN_FROM_LIST,
    CELL_INTERIOR,
    CELL_TYPE_INTERIOR,
    cell,
    refr,
)
from sfplugin import Record

CELL_EDID = "Arc_CELL_DynPool"
PREFIX = "Arc_REFR_DynPool_"
POOL_COUNT = 64
GRID = 8
SPACING = 64.0


def emit(next_id: Callable[[], int], *, base: int) -> tuple[Record, list[Record]]:
    if not base:
        raise ValueError("dyn pool needs Arc_ACTI_Construct FormID")

    room = cell(
        CELL_EDID,
        next_id(),
        full="Conduit Dummy Pool",
        flags=CELL_INTERIOR | CELL_CANT_TRAVEL | CELL_HIDDEN_FROM_LIST,
        interior_type=CELL_TYPE_INTERIOR,
        gravity_scale=1.0,
    )

    persist: list[Record] = []
    origin = -0.5 * (GRID - 1) * SPACING
    for i in range(POOL_COUNT):
        gx = i % GRID
        gy = i // GRID
        persist.append(
            refr(
                f"{PREFIX}{i:02d}",
                next_id(),
                base=base,
                pos=(origin + gx * SPACING, origin + gy * SPACING, 0.0),
                persistent=True,
                disabled=True,
            )
        )
    return room, persist
