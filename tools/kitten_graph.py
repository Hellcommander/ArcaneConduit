"""The Robo-Kitten's own copy of the QuadrupedC land graph, with stance prefixes (2026-12-07).

RoboKitten_NonStrafing.agx = vanilla Creature_NonStrafing.agx (our file, the vanilla one is never replaced) plus:

* ReadyRelaxSneakSwitch gets the Sneak row it lacks on creatures: iSyncRelaxReadySneak = 2 (the engine's sneak
  value, as in the human and camera graphs) takes the Ready branch with tag prefix "Sneak".
* KittenSneakSwitch on iKittenSneak (set by MadScience.dll from the brain's stealth mode): 1 takes the Ready
  branch (melee stays possible) with prefix "Sneak", so clips play as Sneak_Idle, Sneak_WalkForward, ...
* KittenMoveSwitch on iKittenMove (set by the DLL while it moves the kitten itself): 1 swim, 2 climb (up a wall
  face), 3 leap (a hop over a jump / drop link) -> prefix "Swim" / "Climb" / "Leap" (e.g. Climb_Idle).
* KittenStance_Default assigns both variables 0 once, so the graph declares them and a missing DLL leaves the
  kitten in its normal stance.
* The rig switch's QuadrupedC entry is renamed to the kitten's folder, so it gets QuadrupedC's ragdoll get-up.

Clips without a prefixed file fall back to the plain tag (QuadrupedC itself relies on that for Ready_WalkForward).
Links in .agx are 1-based positions among the sibling <node> blocks.

    build() -> {"RoboKitten_NonStrafing.agx": bytes}
"""
from __future__ import annotations

import re
import sys
import uuid
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

ACTOR = "RoboKitten"
GRAPH = f"{ACTOR}_NonStrafing"
GRAPH_REL = f"AnimTextData\\Tables\\Graphs\\{GRAPH}.agx"
VANILLA = "meshes/animtextdata/tables/graphs/creature_nonstrafing.agx"
# Vanilla Integer variables (Tables\anim_variables.xtbl) no vanilla graph uses and Starfield.exe never names.
# Chosen 2026-12-07 on the theory that new names must be in that table; Starfield.exe never loads the table, so the
# theory is unproven, but declared names are the safe choice either way.
SNEAK_VAR = "iRootSwitch"
MOVE_VAR = "State02Index"
MOVES = [("Swim", 1), ("Climb", 2), ("Leap", 3)]    # iKittenMove value -> clip prefix


def _vanilla() -> str:
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
    import ba2
    arc = sfpaths.DATA / "Starfield - Animations.ba2"
    for _i, name, off, packed, unpacked in ba2.iter_names(arc, (VANILLA,)):
        if name == VANILLA:
            return ba2.extract_one(arc, off, packed, unpacked).decode("utf-8")
    raise SystemExit(f"{VANILLA} not in {arc}")


def _input(name: str, iid: int, idx: int, link: int) -> str:
    return (f"\t<input> <name>{name}</name> <id>{iid}</id> <idx>{idx}</idx>\n\n\t\t<link>\n"
            f"\t\t\t<node>{link}</node> <output>0</output> <hidden>False</hidden>\n\t\t</link>\n </input>")


def _head(ntype: str, name: str, x: int, y: int) -> str:
    return (f"<node>\n\t<node_type>{ntype}</node_type>\n\t<noninstanced>False</noninstanced>\n\t<name>{name}</name>\n"
            f"\t<pos_x>{x}</pos_x>\n\t<pos_y>{y}</pos_y>\n\t<expanded_pos_x>{x}</expanded_pos_x>\n"
            f"\t<expanded_pos_y>{y}</expanded_pos_y>\n\t<use_color_2>False</use_color_2>\n\t<user_id>0</user_id>\n"
            f"\t<collapsed>True</collapsed>\n\t<guid>{uuid.uuid5(uuid.NAMESPACE_URL, 'robokitten/' + name + str(x))}</guid>")


def _prop_row(key: str, value_xml: str) -> str:
    return f"\t\t<row>\n\t\t\t<prop> <type>2</type> <value>{key}</value> </prop>\n\t\t\t{value_xml}\n\t\t</row>"


def _switch(name: str, var: str, prefix: bool, rows: list[tuple], x: int, y: int) -> str:
    """rows: (input name, param value, tag, link[, event list])."""
    ins = [_input(r[0], i + 1 if i < 2 else i + 2, i, r[3]) for i, r in enumerate(rows)]
    out_id = 3
    sheet1 = "\n".join([
        "\t<property_sheet>", "\t\t<num_columns>2</num_columns>",
        "\t\t<column> <header>Property</header> <types>5</types> </column>",
        "\t\t<column> <header>Value</header> <types>5</types> </column>",
        _prop_row("Name", f"<prop> <type>2</type> <value>{name}</value> </prop>"),
        _prop_row("Variable Name", f"<prop> <type>0</type> <value>{var}</value> </prop>"),
        _prop_row("Variable Type", "<prop> <type>2</type> <value>Variable</value> <listindex>1</listindex> </prop>"),
        _prop_row("Max Blend Time", "<prop> <type>1</type> <value>fBlendTime_Default</value> </prop>"),
        _prop_row("Randomize If Invalid", "<prop> <type>3</type> <value>False</value> </prop>"),
        _prop_row("Tag Alteration", "<prop> <type>2</type> <value>Prefix</value> <listindex>1</listindex> </prop>" if prefix
                  else "<prop> <type>2</type> <value>Do Nothing</value> <listindex>0</listindex> </prop>"),
        "\t</property_sheet>"])
    head_cols = ("\t\t<column> <header></header> <types>2</types> </column>\n"
                 "\t\t<column> <header>Def.</header> <types>3</types> </column>\n"
                 "\t\t<column> <header>SM Evt</header> <types>3</types> </column>\n"
                 "\t\t<column> <header>Param</header> <types>0</types> </column>\n"
                 "\t\t<column> <header>Tag</header> <types>2</types> </column>\n"
                 "\t\t<column> <header>Event List</header> <types>2</types> </column>")
    table_rows = "\n".join(_row(r[0], r[1], r[2], r[4] if len(r) > 4 else "") for r in rows)
    sheet2 = f"\t<property_sheet>\n\t\t<num_columns>6</num_columns>\n{head_cols}\n{table_rows}\n\t</property_sheet>"
    return "\n".join([_head("NT_SWITCH_NODE", "Switch", x, y), *ins,
                      f"\t<output> <name>Out</name> <id>{out_id}</id> <idx>0</idx>\n </output>", sheet1, sheet2, "</node>"])


def _row(label: str, param: int, tag: str, events: str) -> str:
    """One row of a switch's table: input label, Def., SM Evt, Param (variable value), Tag (prefix), Event List."""
    return ("\t\t<row>\n"
            f"\t\t\t<prop> <type>2</type> <value>{label}</value> </prop>\n"
            "\t\t\t<prop> <type>3</type> <value>False</value> </prop>\n"
            "\t\t\t<prop> <type>3</type> <value>False</value> </prop>\n"
            f"\t\t\t<prop> <type>0</type> <value>{param}</value> </prop>\n"
            f"\t\t\t<prop> <type>2</type> <value>{tag}</value> </prop>\n"
            f"\t\t\t<prop> <type>2</type> <value>{events}</value> </prop>\n"
            "\t\t</row>")


def _assign(name: str, values: list[tuple[str, int]], link: int, x: int, y: int) -> str:
    rows = "\n".join(
        "\t\t<row>\n\t\t\t<prop> <type>2</type> <value></value> </prop>\n"
        f"\t\t\t<prop> <type>0</type> <value>{v}</value> </prop>\n"
        f"\t\t\t<prop> <type>0</type> <value>{n}</value> </prop>\n\t\t</row>" for v, n in values)
    return "\n".join([
        _head("NT_ASSIGN_VARIABLE", "Assign Variable", x, y), _input("input1", 2, 0, link),
        "\t<output> <name>Out</name> <id>1</id> <idx>0</idx>\n </output>",
        "\t<property_sheet>", "\t\t<num_columns>2</num_columns>",
        "\t\t<column> <header>Property</header> <types>5</types> </column>",
        "\t\t<column> <header>Value</header> <types>5</types> </column>",
        _prop_row("Name", f"<prop> <type>2</type> <value>{name}</value> </prop>"),
        _prop_row("Operation", "<prop> <type>2</type> <value>Assign</value> <listindex>0</listindex> </prop>"),
        _prop_row("Only Assign Once", "<prop> <type>3</type> <value>True</value> </prop>"),
        "\t</property_sheet>",
        "\t<property_sheet>", "\t\t<num_columns>3</num_columns>",
        "\t\t<column> <header></header> <types>2</types> </column>",
        "\t\t<column> <header>Variable Name</header> <types>5</types> </column>",
        "\t\t<column> <header>Assigned Value</header> <types>5</types> </column>",
        rows, "\t</property_sheet>", "</node>"])


def _node_spans(lines: list[str]) -> list[tuple[int, int]]:
    starts = [i for i, l in enumerate(lines) if l == "<node>"]
    ends = [i for i, l in enumerate(lines) if l == "</node>"]
    if len(starts) != len(ends):
        raise SystemExit("unbalanced top-level nodes")
    return list(zip(starts, ends))


def _named(lines, spans, name) -> int:
    hits = [k for k, (a, b) in enumerate(spans) if f"<value>{name}</value>" in "\n".join(lines[a:b + 1])]
    if len(hits) != 1:
        raise SystemExit(f"{name}: {len(hits)} nodes")
    return hits[0]


def build() -> dict[str, bytes]:
    text = _vanilla()
    crlf = "\r\n" in text
    text = text.replace("\r\n", "\n")
    text = text.replace("<Name>Data\\Meshes\\AnimTextData\\Tables\\Graphs\\Creature_NonStrafing.agx</Name>",
                        f"<Name>Data\\Meshes\\{GRAPH_REL}</Name>", 1)
    text = text.replace("<value>Blend Tree Name</value> </prop>\n\t\t\t<prop> <type>2</type> <value>Creature_NonStrafing</value>",
                        f"<value>Blend Tree Name</value> </prop>\n\t\t\t<prop> <type>2</type> <value>{GRAPH}</value>", 1)
    n_rig = text.count("Actors\\QuadrupedC\\Animations")
    text = text.replace("Actors\\QuadrupedC\\Animations", f"Actors\\{ACTOR}\\Animations")
    lines = text.split("\n")
    spans = _node_spans(lines)
    n = len(spans)
    rr = _named(lines, spans, "ReadyRelaxSneakSwitch")
    hide = _named(lines, spans, "Hide Switch")
    # The Ready branch (DirectAt -> MeleeAttackSwitch -> locomotion) as the vanilla switch links it.
    a, b = spans[rr]
    block = "\n".join(lines[a:b + 1])
    links = re.findall(r"<input> <name>(\w+)</name>.*?<node>(\d+)</node>", block, re.S)
    ready = int(dict(links)["Ready"])

    # New nodes (1-based numbers after the vanilla ones).
    stance = [("Relaxed", 0), ("Ready", 1), ("Sneak", 2)]
    n_sneak, n_sneak_pfx, n_move = n + 1, n + 2, n + 3
    n_pfx = {m: n + 4 + i for i, (m, _v) in enumerate(MOVES)}
    n_assign = n + 4 + len(MOVES)
    new = [
        _switch("KittenSneakSwitch", SNEAK_VAR, False, [("Normal", 0, "", rr + 1), ("Sneak", 1, "", n_sneak_pfx)], 2500, 300),
        _switch("KittenSneakPrefix", "iSyncRelaxReadySneak", True,
                [(s, v, "Sneak", ready, "ReadyStart") for s, v in stance], 2500, 420),
        _switch("KittenMoveSwitch", MOVE_VAR, False,
                [("Ground", 0, "", n_sneak)] + [(m, v, "", n_pfx[m]) for m, v in MOVES], 2400, 300),
        *[_switch(f"Kitten{m}Prefix", "iSyncRelaxReadySneak", True,
                  [(s, v, m, ready, "ReadyStart") for s, v in stance], 2400, 420 + 120 * i) for i, (m, _v) in enumerate(MOVES)],
        _assign("KittenStance_Default", [(SNEAK_VAR, 0), (MOVE_VAR, 0)], n_move, 2300, 300),
    ]

    # The vanilla switch: add the Sneak row (engine sneak -> Ready branch, prefix Sneak).
    sneak_in = _input("Sneak", 4, 2, ready)
    block2 = block.replace("\t<output> <name>Out</name> <id>3</id> <idx>0</idx>", sneak_in + "\n\t<output> <name>Out</name> <id>3</id> <idx>0</idx>", 1)
    ready_row = re.search(r"\t\t<row>\n\t\t\t<prop> <type>2</type> <value>Ready</value> </prop>.*?\t\t</row>", block2, re.S)
    if ready_row is None or "<value>ReadyStart</value>" not in ready_row.group(0):
        raise SystemExit("ReadyRelaxSneakSwitch: row layout not as expected")
    block2 = block2[:ready_row.end()] + "\n" + _row("Sneak", 2, "Sneak", "ReadyStart") + block2[ready_row.end():]
    lines[a:b + 1] = block2.split("\n")
    spans = _node_spans(lines)

    # Hide Switch's Idle input (the vanilla switch) -> our stance defaults -> swim -> sneak -> vanilla switch.
    a, b = spans[hide]
    hblock = "\n".join(lines[a:b + 1])
    hblock2 = re.sub(r"(<input> <name>Idle</name>.*?<node>)(\d+)(</node>)",
                     lambda m: m.group(1) + str(n_assign) + m.group(3) if int(m.group(2)) == rr + 1 else m.group(0),
                     hblock, count=1, flags=re.S)
    if hblock2 == hblock:
        raise SystemExit("Hide Switch: Idle input does not link the ReadyRelaxSneakSwitch")
    lines[a:b + 1] = hblock2.split("\n")
    spans = _node_spans(lines)
    last_end = spans[-1][1]
    lines[last_end + 1:last_end + 1] = "\n".join(new).split("\n")
    out = "\n".join(lines)
    if n_rig != 2:
        print(f"kitten_graph: rig switch named QuadrupedC {n_rig} times (expected 2)", file=sys.stderr)
    return {f"{GRAPH}.agx": (out.replace("\n", "\r\n") if crlf else out).encode("utf-8")}


if __name__ == "__main__":
    dest = Path(sys.argv[1]) if len(sys.argv) > 1 else sfpaths.STAGE / "Meshes" / "AnimTextData" / "Tables" / "Graphs"
    for name, blob in build().items():
        (dest / name).write_bytes(blob)
        print(dest / name)
