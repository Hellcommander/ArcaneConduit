"""The Robo-Kitten's own copy of the QuadrupedC land graph, with stance prefixes (2026-12-07).

RoboKitten_NonStrafing.agx = vanilla Creature_NonStrafing.agx (our file, the vanilla one is never replaced) plus:

* ReadyRelaxSneakSwitch gets the Sneak row it lacks on creatures: iSyncRelaxReadySneak = 2 (the engine's sneak
  value, as in the human and camera graphs) takes the Ready branch with tag prefix "Sneak".
* KittenSneakSwitch on iKittenSneak (set by MadScience.dll from the brain's stealth mode): 1 takes the Ready
  branch (melee stays possible) with prefix "Sneak", so clips play as Sneak_Idle, Sneak_WalkForward, ...
* KittenMoveSwitch uses State02Index to select the measured ground gait or a scripted motion.
  Each motion has a direct animation node and matching clip-generator and offsets records.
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
# Tail aim inputs that only the kitten brain writes (RoboKitten.cpp UpdateTailDirection), picked 2026-12-10 the
# same way: declared in anim_variables.xtbl (Vector / Integer), used by no vanilla graph, never named by
# Starfield.exe. With the engine's own AimAtLocation / bNoAim the layer only ran while the engine chose to aim.
TAIL_AIM_VAR = "LookAtDir"          # Vector: world point the tail tip points at
TAIL_OFF_VAR = "bNoAdditivePose"    # Integer: 1 = tail aim layer off (the default), 0 = aim
# State02Index values are shared with RoboKitten.cpp. Direct samples also work
# when the character controller supplies zero Speed to the locomotion blend.
MOTION_TAGS = ("Paddle", "WallClimb", "KittenLeap", "WalkForward", "RunForward",
               "Stalk", "ShoulderRide", "CreatureGrip", "RobotDive", "ShoulderMount",
               "ShoulderDismount", "LedgeMantle", "KittenDrop", "KittenNap")
# The whiskers' tell (2026-12-10): an additive layer over the whole body, picked by an integer the brain writes
# while its whisker sense reads something (RoboKitten.cpp WhiskerTell: 0 rest, 1 twitch, 2 flare). The variable
# was ChatGPT's tail pose index, free since that route was dropped (the Handoff Repair session chose it: Integer in
# anim_variables.xtbl, used by no vanilla graph). The clips turn only Whisker_L / Whisker_R
# (_robo_kitten_anim._whisker_layer) and carry the Additive flag.
WHISKER_VAR = "iSyncStateAB"
WHISKER_TAGS = ("WhiskerRest", "WhiskerTwitch", "WhiskerFlare")   # in the order of the variable's values
# The voice (2026-12-11; user: "the other voices still need wired into actions"): a second additive layer, laid over
# the whisker layer the same way, picked by an integer the brain writes for as long as a vocal sound plays
# (RoboKitten.cpp Voice: 0 silent, 1..9 = VOICE_TAGS[1..9]). The clips move only Jaw, Head, Neck, the ears and
# the eyelids (robokitten_candidate_assets.py stages them as deltas from the rest pose, Additive flag).
# The variable was picked like the others on 2026-12-11: Integer in anim_variables.xtbl, named by none of the
# 8,102 graph / table text files in Starfield - Animations.ba2 and not by Starfield.exe (ASCII or UTF-16).
# Other free ones found by the same check: iSyncInjured, iSyncMoveDirection, iSyncOnGround.
VOICE_VAR = "iSyncTransitions"
VOICE_TAGS = ("VoiceRest", "VoiceTalk", "VoiceMeow", "VoiceChirp", "VoiceTrill", "VoicePurr", "VoiceHiss",
              "VoiceGrowl", "VoiceYowl", "VoiceYelp")                 # in the order of the variable's values
# Every tag this graph plays through its own animation nodes: each needs an offsets record and a generator entry
# (anim_textdata.py).
# Tail ready (2026-12-11): the clips now carry the tail behind the body for balance; the brain's tail aim is an
# additive layer measured from the rest arch (the scorpion arch over the back). While the brain is about to aim or
# fire the tail weapon it sets TAIL_READY_VAR to 1: an additive layer on Tail_01..04, under the aim layer, that
# turns the idle clip's carriage back into the rest arch (TailReady = rest x inverse(idle carriage) x rest, built by
# robokitten_candidate_assets.py), blended in and out by its switch (TAIL_READY_BLEND seconds each way; a switch
# has one blend time, so in and out are the same). Variable picked by the same check as VOICE_VAR.
TAIL_READY_VAR = "iSyncMoveDirection"
TAIL_READY_TAGS = ("TailReadyRest", "TailReady")                      # in the order of the variable's values
TAIL_READY_BLEND = "0.3"
ALL_TAGS = MOTION_TAGS + WHISKER_TAGS + VOICE_TAGS + TAIL_READY_TAGS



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


def _switch(name: str, var: str, prefix: bool, rows: list[tuple], x: int, y: int, blend: str = "fBlendTime_Default") -> str:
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
        _prop_row("Max Blend Time", f"<prop> <type>1</type> <value>{blend}</value> </prop>"),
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


def fit_ground_ik(graph):
    """Map the donor foot solver onto the three exported bones of each kitten leg."""
    node = next(n for n in graph.findall("node") if n.findtext("node_type") == "NT_MULTI_FOOT_IK"
                and any(r.findtext("prop[2]/value") == "QuadrupedC MultiLeg Foot IK"
                        for r in n.findall("property_sheet/row")))
    limbs = {"R_Thigh": "FR", "L_Thigh": "FL", "R_BackFemur": "BR", "L_BackFemur": "BL"}
    rows = node.findall("property_sheet")[1].findall("row")
    if len(rows) != len(limbs):
        raise ValueError("Unexpected kitten foot IK layout")
    for row in rows:
        hip, knee, ankle = row.findall("prop/value")[2:5]
        leg = limbs.get(hip.text)
        if leg is None:
            leg = next(code for code in limbs.values() if hip.text == f"Leg_{code}_01")
        hip.text, knee.text, ankle.text = [f"Leg_{leg}_0{i}" for i in (1, 2, 3)]


def _tail_aim_nodes(donor, body_link, first_new: int) -> list:
    """The kitten's tail aim: a two-axis NT_DIRECT_AT layer over the whole body graph (user, 2026-12-10:
    aiming 'should be dynamic like moving a arm', 'do it on animation graph').

    Vanilla Creature_NonStrafing has DirectAt_Tail, but it only turns left / right (pitch clamped to 0, a
    two-pose blend) and needs a C_Tail10 bone. This is a copy of that node with:
      * the location bone set to Sensor_TailTip (the tail's ring camera) and pitch opened up;
      * its pose source pointed at the vanilla two-axis DirectAt subgraph (eight LookDirections poses
        blended by DirectAtHeadingVar / DirectAtPitchVar) through a one-branch switch that prefixes
        clip tags with "Tail", so the subgraph plays Tail_LookDirections (authored on the tail bones by
        _robo_kitten_anim.tail_aim) and not the head's LookDirections.
    It reads its own TAIL_AIM_VAR / TAIL_OFF_VAR variables, not the vanilla aim node's AimAtLocation /
    bNoAim: only the kitten brain writes them, so the tail aims whenever the brain says so (in or out of
    combat) and the solve still runs on the animation job. TAIL_OFF_VAR starts at 1 (KittenMotionDefaults).
    The node needs a DirectAt bone in the rig
    (_robo_kitten.add_look_bones). Untested in game: tag prefixes reaching into a graph ref, and
    NT_DIRECT_AT working in the root graph, are assumptions.

    Returns [graph ref, prefix switch, direct-at node]; ody_link (the rig switch's link to the
    kitten body) is re-pointed at the direct-at node, which passes the old target through."""
    import copy
    import xml.etree.ElementTree as ET

    d_nodes = donor.findall("node")

    def rows(n):
        return {r.findall("prop/value")[0].text: r.findall("prop/value")[1] for r in n.findall("property_sheet/row")
                if len(r.findall("prop/value")) > 1}

    template = next(n for n in d_nodes if n.findtext("node_type") == "NT_DIRECT_AT"
                    and rows(n)["Name"].text == "DirectAt_Tail")
    mod_link = next(i for i in template.findall("input") if i.findtext("name") == "modification").find("link/node")
    ref = copy.deepcopy(d_nodes[int(mod_link.text) - 1])
    rows(ref)["Graph Ref"].text = "DirectAt"
    ref.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/tailaim/ref"))
    ref_id, switch_id, aim_id = first_new, first_new + 1, first_new + 2
    switch = ET.fromstring(_switch("KittenTailAimPoses", SNEAK_VAR, True,
                                   [("Tail", 0, "Tail", ref_id), ("TailSneak", 1, "Tail", ref_id)], 2700, 520))
    aim = copy.deepcopy(template)
    aim.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/tailaim/node"))
    r = rows(aim)
    r["Name"].text = "KittenTailAim"
    r["Source Location Bone"].text = "Sensor_TailTip"   # the ring camera on the tail (_robo_kitten.add_tail_sensor)
    r["DirectAtVector Variable"].text = TAIL_AIM_VAR
    r["Disable Variable"].text = TAIL_OFF_VAR
    r["Clamp Pitch Min"].text = "-0.7"
    r["Clamp Pitch Max"].text = "1.4"
    # The tail is also what the kitten looks with (user, 2026-12-10: 'it would be looking with its sensors
    # on its tail anyway'): a second layer under the aim one, a copy of the vanilla LookAt node (head
    # tracking target LookAtLocation) on the same tail poses. It switches itself off while the aim layer
    # is active (Disable Variable = bAimActive), so the two never add up.
    look_tpl = next(n for n in d_nodes if n.findtext("node_type") == "NT_DIRECT_AT" and rows(n)["Name"].text == "LookAt")
    look_mod = next(i for i in look_tpl.findall("input") if i.findtext("name") == "modification").find("link/node")
    look_ref = copy.deepcopy(d_nodes[int(look_mod.text) - 1])
    look_ref.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/taillook/ref"))
    look_ref_id, look_switch_id, look_id = first_new + 3, first_new + 4, first_new + 5
    look_switch = ET.fromstring(_switch("KittenTailLookPoses", SNEAK_VAR, True,
                                        [("Tail", 0, "Tail", look_ref_id), ("TailSneak", 1, "Tail", look_ref_id)], 2700, 640))
    look = copy.deepcopy(look_tpl)
    look.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/taillook/node"))
    lr = rows(look)
    lr["Name"].text = "KittenTailLook"
    lr["Source Location Bone"].text = "Sensor_TailTip"
    lr["Disable Variable"].text = "bAimActive"
    lr["Disable Heading Min"].text = "-180"
    lr["Disable Heading Max"].text = "180"
    for inp in look.findall("input"):
        node = inp.find("link/node")
        if inp.findtext("name") == "passthrough":
            node.text = body_link.text
        elif inp.findtext("name") == "modification":
            node.text = str(look_switch_id)
    for inp in aim.findall("input"):
        node = inp.find("link/node")
        if inp.findtext("name") == "passthrough":
            node.text = str(look_id)
        elif inp.findtext("name") == "modification":
            node.text = str(switch_id)
    body_link.text = str(aim_id)
    return [ref, switch, aim, look_ref, look_switch, look]


def _always_on(blend) -> None:
    """A copy of the donor's FlinchBlend lays its "Hit" input over "Idle" only between the events in the row's
    Enable Events / Disable Events cells (FlinchStart / FlinchEnd; columns Param, SM Evt, Enable Events, Disable
    Events, read from vanilla graphs 2026-12-11). Our layers are driven by a variable through a switch whose value 0
    is a rest clip, so the layered input must be enabled all the time, like "Idle", whose cells are empty."""
    for row in blend.findall("property_sheet/row"):
        props = row.findall("prop")
        if len(props) == 5 and props[0].findtext("value") == "Hit":
            # The second cell is the input's weight (the donor gives "Hit" 0 and raises it only between its events;
            # with the events blanked it stayed 0 and the layer added nothing: rotation probe 2026-12-11 19:01, jaw
            # 0.0 deg through all nine voices). Weight 1 lays the additive clip on fully.
            props[1].find("value").text = "1"
            props[3].find("value").text = ""
            props[4].find("value").text = ""


# How a layer is laid over the body (2026-12-11, layers had no effect in game). "blend": a copy of the donor's
# FlinchBlend with the layered input at weight 1 (additive clips add their change). "merge": a vanilla
# NT_MERGE_NODE ("Merge Look" in 1stperson_gun.agx: base on Input1, layer on Input2); what a merge does with an
# additive clip (adds, or replaces the layer's bones) is not known yet. One layer is built each way so a single
# rotation probe tells which works; pick one for all once that is known.
# "blend" tried 19:24: jaw still 0.0 deg (the FlinchBlend copy is a full-body switch between Idle and its Hit
# input, not an additive layer). "directat": a copy of the donor's DirectAt_Tail node, the one node type proven to
# lay an additive pose on the body in this graph (the tail aim works in game): passthrough = the body, modification
# = the layer's clip switch, never disabled, its heading / pitch / active outputs cleared so it cannot disturb the
# real tail aim and look layers, which write DirectAtHeadingVar / DirectAtPitchVar / bAimActive.
# 2026-12-11 19:4x: every earlier try failed for another reason: none of the tags of nodes in RoboKitten_Root.agx
# resolved (anim_textdata wrote the tag table only for (rig, Creature_NonStrafing)). With the (rig, root graph)
# table the nap plays; the merge is the vanilla way ("Merge Look"), so all layers use it again.
LAYER_MODE = {"KittenVoice": "merge", "KittenTailReady": "merge"}   # the whisker layer (built inline below) is still the blend


def _merge_node(name: str, base: str, layer: str) -> "ET.Element":
    import xml.etree.ElementTree as ET
    return ET.fromstring(
        "<node>\n\t<node_type>NT_MERGE_NODE</node_type>\n\t<noninstanced>False</noninstanced>\n\t<name>Merge</name>\n"
        "\t<pos_x>3000</pos_x>\n\t<pos_y>300</pos_y>\n\t<expanded_pos_x>3000</expanded_pos_x>\n\t<expanded_pos_y>300</expanded_pos_y>\n"
        "\t<use_color_2>False</use_color_2>\n\t<user_id>0</user_id>\n\t<collapsed>True</collapsed>\n"
        f"\t<guid>{uuid.uuid5(uuid.NAMESPACE_URL, 'robokitten/' + name + '/merge')}</guid>\n"
        f"\t<input> <name>Input1</name> <id>1</id> <idx>0</idx>\n\t\t<link>\n\t\t\t<node>{base}</node> <output>0</output> <hidden>False</hidden>\n\t\t</link>\n </input>\n"
        f"\t<input> <name>Input2</name> <id>2</id> <idx>1</idx>\n\t\t<link>\n\t\t\t<node>{layer}</node> <output>0</output> <hidden>False</hidden>\n\t\t</link>\n </input>\n"
        "\t<output> <name>Out</name> <id>3</id> <idx>0</idx>\n </output>\n"
        "\t<property_sheet>\n\t\t<num_columns>2</num_columns>\n"
        "\t\t<column> <header>Property</header> <types>5</types> </column>\n\t\t<column> <header>Value</header> <types>5</types> </column>\n"
        f"\t\t<row>\n\t\t\t<prop> <type>2</type> <value>Name</value> </prop>\n\t\t\t<prop> <type>2</type> <value>{name}Merge</value> </prop>\n\t\t</row>\n"
        "\t</property_sheet>\n</node>")


def _additive_layer(entries: list, switch_id: int, link, donor, template, name: str, var: str, tags: tuple, x: int,
                    blend: str = "fBlendTime_Default") -> None:
    """Lay additive clips over everything `link` points at: one animation node per tag, a switch on `var` (value i
    plays tags[i]; tags[0] is the rest clip) and an always-on copy of the donor's FlinchBlend. `link` is re-pointed
    at the blend. Node ids are positions: entries[0] is node switch_id."""
    import copy
    import xml.etree.ElementTree as ET

    first = switch_id + len(entries)
    clip_ids = [first + i for i in range(len(tags))]
    pick_id, blend_id = first + len(tags), first + len(tags) + 1
    for tag in tags:
        node = copy.deepcopy(template)
        node.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, f"robokitten/{name}/" + tag))
        for row in node.findall("property_sheet/row"):
            key, value = row.findall("prop/value")
            if key.text == "TagName": value.text = tag
            if key.text == "Process Inactive Events": value.text = "False"
        entries.append(node)
    entries.append(ET.fromstring(_switch(name, var, False, [(tag, i, "", clip_ids[i]) for i, tag in enumerate(tags)], x, 300, blend)))
    if LAYER_MODE.get(name) == "directat":
        d_nodes = donor.findall("node")
        tpl = next(n for n in d_nodes if n.findtext("node_type") == "NT_DIRECT_AT" and any(
            r.findall("prop/value")[0].text == "Name" and r.findall("prop/value")[1].text == "DirectAt_Tail"
            for r in n.findall("property_sheet/row") if len(r.findall("prop/value")) > 1))
        node = copy.deepcopy(tpl)
        node.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, f"robokitten/{name}/directat"))
        for row in node.findall("property_sheet/row"):
            vals = row.findall("prop/value")
            if len(vals) < 2:
                continue
            key = vals[0].text
            if key == "Name":
                vals[1].text = name + "Layer"
            elif key in ("Disable Variable", "Heading Offset Output", "Pitch Offset Output", "Is Active Var", "Heading Delta Variable"):
                vals[1].text = ""
            elif key == "Disable Heading Min":
                vals[1].text = "-180"
            elif key == "Disable Heading Max":
                vals[1].text = "180"
            elif key == "Blend Rate":
                vals[1].text = "0.2"
        for inp in node.findall("input"):
            n = inp.find("link/node")
            if inp.findtext("name") == "passthrough":
                n.text = link.text
            elif inp.findtext("name") == "modification":
                n.text = str(pick_id)
        entries.append(node)
        link.text = str(blend_id)
        return
    if LAYER_MODE.get(name) == "merge":
        entries.append(_merge_node(name, link.text, str(pick_id)))
        link.text = str(blend_id)
        return
    flinch = next(n for n in donor.findall("node") if n.findtext("node_type") == "NT_BLEND_NODE" and any(
        r.findall("prop/value")[1].text == "FlinchBlend" for r in n.findall("property_sheet/row")
        if len(r.findall("prop/value")) > 1 and r.findall("prop/value")[0].text == "Name"))
    layer = copy.deepcopy(flinch)
    layer.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, f"robokitten/{name}/blend"))
    for row in layer.findall("property_sheet/row"):
        vals = row.findall("prop/value")
        if len(vals) > 1 and vals[0].text == "Name":
            vals[1].text = name + "Blend"
    _always_on(layer)
    for inp in layer.findall("input"):
        inp.find("link/node").text = link.text if inp.findtext("name") == "Idle" else str(pick_id)
    entries.append(layer)
    link.text = str(blend_id)


def build(tail_aim: bool = True, whiskers: bool = True, voice: bool = True, tail_ready: bool = True) -> dict[str, bytes]:
    """Keep the engine's race subgraph in the swap node. Select explicit poses in the kitten root."""
    from robokitten_assets import vanilla_root_graph, DONOR_FOLDER, GRAPH_NAME
    import xml.etree.ElementTree as ET
    # Single backslashes, as in the vanilla graph: these three literals had been doubled (a graph built that way
    # named the folder "Actors\\RoboKitten\\Animations", which no race folder matches; found 2026-12-10 when
    # anim_textdata.py could not find the donor in a freshly built graph. The installed archive has the single form).
    root_text = vanilla_root_graph().decode().replace("\r\n", "\n")
    root_text = root_text.replace(DONOR_FOLDER, r"Actors\RoboKitten\Animations").replace("Creature_Root", "RoboKitten_Root")
    doc = ET.fromstring(root_text)
    fit_ground_ik(doc)
    nodes = doc.findall("node")  # embedded state machines have their own numbering
    rig_switch = next(n for n in nodes if n.findtext("node_type") == "NT_RIG_SWITCH")
    kitten_input = next(i for i in rig_switch.findall("input") if i.findtext("name") == r"Actors\RoboKitten\Animations")
    link = kitten_input.find("link/node")
    ground = int(link.text)
    switch_id = len(nodes) + 1
    link.text = str(switch_id + len(MOTION_TAGS) + 1)
    rows = [("Ground", 0, "", ground)] + [(tag, i, "", switch_id + i) for i, tag in enumerate(MOTION_TAGS, 1)]
    entries = [ET.fromstring(_switch("KittenMoveSwitch", MOVE_VAR, False, rows, 2400, 300))]
    donor = ET.fromstring(_vanilla())
    template = next(n for n in donor.findall("node") if n.findtext("node_type") == "NT_ANIMATION_NODE" and
                    "Tail_BoneWeights" in [v.text for v in n.iter("value")])
    import copy
    for tag in MOTION_TAGS:
        node = copy.deepcopy(template)
        node.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/" + tag))
        for row in node.findall("property_sheet/row"):
            key, value = row.findall("prop/value")
            if key.text == "TagName": value.text = tag
            if key.text == "Process Inactive Events": value.text = "False"
        entries.append(node)
    entries.append(ET.fromstring(_assign("KittenMotionDefaults", [(SNEAK_VAR, 0), (MOVE_VAR, 0)] + ([(TAIL_OFF_VAR, 1)] if tail_aim else [])
                                         + ([(WHISKER_VAR, 0)] if whiskers else []) + ([(VOICE_VAR, 0)] if voice else [])
                                         + ([(TAIL_READY_VAR, 0)] if tail_ready else []),
                                      switch_id, 2300, 300)))
    if tail_ready:
        # Under the tail aim and look layers: they are measured from the rest arch this layer restores.
        _additive_layer(entries, switch_id, link, donor, template, "KittenTailReady", TAIL_READY_VAR, TAIL_READY_TAGS, 2600,
                        TAIL_READY_BLEND)
    if tail_aim:
        entries += _tail_aim_nodes(donor, link, first_new=switch_id + len(entries))
    if whiskers:
        # Laid over everything else the kitten does, the way the donor lays its flinches over the body: a copy of
        # its FlinchBlend node (base on "Idle", the additive clips on "Hit"), fed by a switch on WHISKER_VAR.
        first = switch_id + len(entries)           # entries[0] is node switch_id
        clip_ids = [first + i for i in range(len(WHISKER_TAGS))]
        tell_id, blend_id = first + len(WHISKER_TAGS), first + len(WHISKER_TAGS) + 1
        for tag in WHISKER_TAGS:
            node = copy.deepcopy(template)
            node.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/whisker/" + tag))
            for row in node.findall("property_sheet/row"):
                key, value = row.findall("prop/value")
                if key.text == "TagName": value.text = tag
                if key.text == "Process Inactive Events": value.text = "False"
            entries.append(node)
        entries.append(ET.fromstring(_switch("KittenWhiskerTell", WHISKER_VAR, False,
                                             [(tag, i, "", clip_ids[i]) for i, tag in enumerate(WHISKER_TAGS)], 2800, 300)))
        flinch = next(n for n in donor.findall("node") if n.findtext("node_type") == "NT_BLEND_NODE" and any(
            r.findall("prop/value")[1].text == "FlinchBlend" for r in n.findall("property_sheet/row")
            if len(r.findall("prop/value")) > 1 and r.findall("prop/value")[0].text == "Name"))
        blend = copy.deepcopy(flinch)
        blend.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/whisker/blend"))
        for row in blend.findall("property_sheet/row"):
            vals = row.findall("prop/value")
            if len(vals) > 1 and vals[0].text == "Name":
                vals[1].text = "KittenWhiskerBlend"
        _always_on(blend)      # 2026-12-11: as copied it was only laid on between FlinchStart and FlinchEnd
        for inp in blend.findall("input"):
            inp.find("link/node").text = link.text if inp.findtext("name") == "Idle" else str(tell_id)
        entries.append(blend)
        link.text = str(blend_id)
    if voice:
        # The voice layer, over the whisker layer (or the body when there is none).
        _additive_layer(entries, switch_id, link, donor, template, "KittenVoice", VOICE_VAR, VOICE_TAGS, 2900)
    at = list(doc).index(nodes[-1]) + 1
    for i, node in enumerate(entries):
        doc.insert(at+i, node)
    return {GRAPH_NAME: ET.tostring(doc, encoding="utf-8", short_empty_elements=False)}


if __name__ == "__main__":
    dest = Path(sys.argv[1]) if len(sys.argv) > 1 else sfpaths.STAGE / "Meshes" / "AnimTextData" / "Tables" / "Graphs"
    for name, blob in build().items():
        (dest / name).write_bytes(blob)
        print(dest / name)
