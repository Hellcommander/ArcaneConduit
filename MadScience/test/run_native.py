"""Compile and run the gameplay tests from an x64 MSVC developer shell."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT.parents[1]
CONDUIT = ROOT / "plugins/ArcaneConduit"
JSON_HEADERS = GAME / "SFMAG/tools/vendor/deps/json/single_include"


def run(db):
    if not shutil.which("cl"):
        raise SystemExit("Use a Visual Studio x64 developer shell with cl.exe on PATH.")
    with (db / "spells.acdb").open("rb") as stream:
        header = stream.read(32)
    if len(header) != 32 or header[:4] != b"ACDB":
        raise SystemExit("Expected a valid spells.acdb header")
    tests = sorted((ROOT / "test").glob("*.cpp"))
    tests += sorted((CONDUIT / "tests").glob("*.cpp"))
    tests += sorted((ROOT / "plugins/CombatShields").glob("test_*.cpp"))
    with tempfile.TemporaryDirectory(prefix="MadScience-") as temp:
        for test in tests:
            exe = Path(temp) / (test.stem + ".exe")
            compile_args = ["cl", "/nologo", "/EHsc", "/std:c++latest", "/utf-8",
                            "/I" + str(JSON_HEADERS), "/I" + str(CONDUIT / "src"),
                            "/Fe:" + str(exe), test]
            if test.stem == "SpellCraftDecodeTest":
                compile_args.append(CONDUIT / "src/SpellCraft.cpp")
            subprocess.run(compile_args, cwd=temp, check=True)
            args = [exe]
            if test.stem == "SpellComponentsTest":
                args.extend([db / "spells.db.json", db / "spell_parts.json", header[16:].hex()])
            subprocess.run(args, cwd=temp, check=True)
            if test.stem == "SpellCraftDecodeTest" and shutil.which("node"):
                catalog, recipes = Path(temp) / "rows.json", Path(temp) / "recipes.json"
                subprocess.run([exe, db / "spells.db.json", "export", catalog], cwd=temp, check=True)
                subprocess.run(["node", ROOT.parent / "tools/test_spell_patterns.cjs", catalog, recipes],
                               cwd=temp, check=True)
                subprocess.run([exe, db / "spells.db.json", "check", recipes], cwd=temp, check=True)
    print(f"Passed {len(tests)} native test programs.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, default=GAME / "Data/SFSE/Plugins/ArcaneConduit/SpellDB",
                        help="SpellDB folder to verify. Defaults to the installed catalog.")
    run(parser.parse_args().db.resolve())
