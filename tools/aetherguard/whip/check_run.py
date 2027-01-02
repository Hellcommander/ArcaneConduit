"""Check the fresh-world combo scenario against its own MadScience log."""
import json
from pathlib import Path
import re
import sys


def verify(folder):
    result = json.loads((folder / "result.json").read_text(encoding="utf8"))
    log = (folder / "MadScience.log").read_text(encoding="utf8", errors="replace")
    expected = ["cut", "slash", "crack", "wave", "hook", "reap", "slash", "reap"]
    moves = re.findall(r"\[AdaptiveWhip\] weap_magitech_whip ag_whip:(\w+) sequence (\d+)", log)
    solved = re.findall(r"\[WhipSolve\] view=(\w+) sequence=(\d+) shoulder=R_Clavicle parent=C_Chest solved=true mounted=true", log)
    meters = [(float(o),float(c)) for o,c in re.findall(r"\[WhipMeters\].*?O2=([\d.-]+) CO2=([\d.-]+)", log)]
    checks = {
        "scenario": result["id"] == folder.name and not result["aborted"] and
                    result["passed"] == 44 and not result["failed"] and not result["skipped"],
        "both move sequences": moves == [(m,str(i)) for i,m in enumerate(expected * 2,1)],
        "arm and grip": set(solved) == {(v,str(i)) for v,n in [("true",8),("false",16)] for i in range(1,n+1)},
        "no rejected stroke": "mesh-only stroke" not in log and "solved=false" not in log,
        "selection": re.findall(r"\[WhipCombo\] confirm ag_whip:(\w+)", log) == ["cut","slash","hook","slash"]*2,
        "mid-Reap confirmation": log.count("during=ag_whip:reap") == 2,
        "oxygen": len(meters)>=16 and min(o for o,c in meters)>0 and max(c for o,c in meters)==0,
        "captures": all((folder / f"QAWhip_{view}_{name}.jpg").is_file()
                        for view in ("First","Third") for name in ("cut_selection","cut_out","rise","reap_follow")),
    }
    print("Moves", [m for m,_ in moves])
    if meters:
        print("Minimum O2",min(o for o,c in meters),"maximum CO2",max(c for o,c in meters))
    for label,passed in checks.items():
        print("PASS" if passed else "FAIL", label)
    return all(checks.values())


if __name__ == "__main__":
    sys.exit(0 if verify(Path(sys.argv[1])) else 1)
