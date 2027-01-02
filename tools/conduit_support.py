"""Graft the authored Conduit Studio support assembly onto a variant NIF."""

import re
import struct
from pathlib import Path

from nif_collision import NifFile, Node


FRAME = "ArcStock_frame"
SUPPORT = ("Conduit_Damper", "Inlay_ArcStock_frame", "Inlay_ArcStock_frame_light")
GEOMETRY_KEY = re.compile(rb"[0-9a-f]{20}\\[0-9a-f]{20}")


def block_name(nif, index):
    return nif.strings[struct.unpack_from("<I", nif.blocks[index][1])[0]]


def frame_index(nif):
    (index,) = [i for i, (kind, _) in enumerate(nif.blocks)
                if kind == "NiNode" and block_name(nif, i) == FRAME]
    return index


def graft_support(target: NifFile, donor: NifFile) -> set[Path]:
    """Keep the receiver and variant blocks intact, appending only the support."""
    target_index = frame_index(target)
    frame = Node.parse(target.blocks[target_index][1])
    source = Node.parse(donor.blocks[frame_index(donor)][1])
    if target.bs_version != donor.bs_version or frame.middle != source.middle:
        raise ValueError("Support donor and receiver use different frame transforms or versions")
    if any(block_name(target, i) in SUPPORT for i in frame.children if i >= 0):
        raise ValueError("Receiver already has part of the support assembly")
    roots = {block_name(donor, i): i for i in source.children if i >= 0 and block_name(donor, i) in SUPPORT}
    if roots.keys() != set(SUPPORT):
        raise ValueError("Incomplete authored support assembly")

    mesh_paths = set()
    appended = []
    remapped = {}

    def rewrite_string(body, offset):
        index = struct.unpack_from("<i", body, offset)[0]
        if index >= 0:
            struct.pack_into("<I", body, offset, target.string(donor.strings[index]))

    def copy_block(index):
        if index == -1:
            return -1
        if index in remapped:
            return remapped[index]
        output = len(target.blocks) + len(appended)
        remapped[index] = output
        kind, original = donor.blocks[index]
        raw = bytearray(original)
        appended.append((kind, raw))
        rewrite_string(raw, 0)
        if kind == "NiNode":
            node = Node.parse(raw)
            if node.collision != -1 or struct.unpack_from("<i", node.middle)[0] != -1:
                raise ValueError("Unexpected support controller or collision")
            node.extra = [copy_block(i) for i in node.extra]
            node.children = [copy_block(i) for i in node.children]
            appended[output - len(target.blocks)] = (kind, node.encode())
        elif kind == "BSGeometry":
            if (len(raw) != 189 or struct.unpack_from("<I", raw, 4)[0] != 1
                    or struct.unpack_from("<i", raw, 12)[0] != -1
                    or any(struct.unpack_from("<i", raw, o)[0] != -1 for o in (72, 116, 124))
                    or not GEOMETRY_KEY.fullmatch(raw[145:186])):
                raise ValueError("Unexpected support geometry layout")
            for offset in (8, 120):
                struct.pack_into("<i", raw, offset, copy_block(struct.unpack_from("<i", raw, offset)[0]))
            path = raw[145:186].decode().replace("\\", "/")
            mesh_paths.add(Path("geometries") / (path + ".mesh"))
        elif kind == "NiStringExtraData" and len(raw) == 8:
            rewrite_string(raw, 4)
        elif kind == "NiIntegerExtraData" and len(raw) == 8:
            pass
        elif kind == "BSLightingShaderProperty" and raw[4:] == b"\0\0\0\0\xff\xff\xff\xff":
            pass
        else:
            raise ValueError(f"Unsupported support block {kind}")
        return output

    for key in SUPPORT:
        frame.children.append(copy_block(roots[key]))
    if len(mesh_paths) != 4:
        raise ValueError("Support assembly must reference four distinct meshes")
    target.blocks[target_index] = ("NiNode", frame.encode())
    target.blocks.extend(appended)
    return mesh_paths
