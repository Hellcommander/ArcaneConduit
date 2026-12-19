"""Build a separate Starfield MTSA2 sound bank from authored D2RMM mods.
Usage: python import_arendeth_audio.py <mods> <LocalAppData> [--install]
Requires soundfile and the shared AAMT audio_seal module. No loose audio export.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import wave

import soundfile as sf

AC = Path(__file__).resolve().parents[1]
OUT = AC / "audio/ArendethD2"
LIVE = AC.parent / "Data/SealedAudio"
PREFIX = "/Sound/ArcaneConduit/"
BANK = "ArendethD2.mtsa"

def digest(data):
    return hashlib.sha256(data).hexdigest()

def decode(data):
    with sf.SoundFile(io.BytesIO(data)) as stream:
        if (stream.format,stream.subtype,stream.samplerate) != ("FLAC","PCM_16",44100):
            raise ValueError("Unexpected input format")
        samples = stream.read(dtype="int16")
        if len(samples) != stream.frames or not samples.any():
            raise ValueError("Empty or truncated sound")
        out = io.BytesIO()
        with wave.open(out,"wb") as wav:
            wav.setparams((stream.channels,2,stream.samplerate,stream.frames,"NONE","NONE"))
            wav.writeframes(samples.astype("<i2",copy=False).tobytes())
        return out.getvalue(),stream.channels,stream.frames

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mods",type=Path)
    parser.add_argument("local",type=Path)
    parser.add_argument("--install",action="store_true")
    parser.add_argument("--loader",action="store_true",help="Build the additional D2RLoader-only banks")
    args = parser.parse_args()
    out = OUT.with_name("ArendethD2Loader") if args.loader else OUT
    bank = out.name+".mtsa"
    sys.path.insert(0,str(AC.parent))
    import sfpaths
    sys.path.insert(0,str(sfpaths.location("aamt_shared")))
    import audio_seal as seal

    os.environ["LOCALAPPDATA"] = str(args.local.resolve(strict=True))
    def game(name):
        return seal.load_key(str(Path(seal.game_key_path(name)).resolve(strict=True)))
    src,dst = game("d2r"),game("starfield")
    signer = seal.load_signing_key("aamt",create=False)
    identity = seal.signer_id(seal.public_raw(signer))
    def verify(path):
        if seal.archive_signature(path) != (identity,True):
            raise ValueError(f"Untrusted bank {path}")
    original = LIVE/"ArcaneConduit.mtsa"
    verify(original)
    occupied = {Path(e[0]).stem.casefold() for e in seal.read_index(original,dst)}
    occupied.update(p.stem.casefold() for p in (AC.parent/"Data/Sound/ArcaneConduit").glob("*") if p.suffix != ".json")
    mods = json.loads((AC/"assets/ArendethD2/manifest.json").read_bytes())["versions"]
    items,events,credits = {},{},{}
    loader_mods = ("WarlockArchetypes","SorceressSecondPages")
    for mod in (loader_mods if args.loader else sorted(mods)):
        base = args.mods/mod
        if json.loads((base/"mod.json").read_bytes()).get("author") != "Arendeth":
            raise ValueError(mod)
        if args.loader:
            base = args.mods.parent/"d2rloader"/("sealedaudio-"+mod.lower())
            if not list(base.rglob(mod.lower()+".mtsa")):
                raise FileNotFoundError(base)
        for folder in (("source/d2rloader/plugins/SealedAudio",) if args.loader else ("dev/sealed","sealed","d2rloader/SealedAudio")):
            for p in sorted((base/folder).glob("*.mtsa")):
                verify(p)
                credit = base/"dev/audio/credits.json"
                if credit.exists():
                    credits[mod] = json.loads(credit.read_bytes())
                for entry in seal.read_index(p,src):
                    name = Path(entry[0]).stem
                    if not re.fullmatch("[a-zA-Z0-9_]+",name):
                        raise ValueError(name)
                    hd = name.endswith("_hd")
                    event = "d2_"+name.removesuffix("_hd")+("" if hd else "_mono")
                    if event in events or event.casefold() in occupied:
                        raise ValueError(f"Duplicate {event}")
                    meta = base/"dev/audio"/(name.removesuffix("_hd")+".meta.json")
                    info = json.loads(meta.read_bytes()) if meta.exists() else {}
                    if info.get("shippable") is False:
                        raise ValueError(f"Marked non-shippable {name}")
                    wav,ch,frames = decode(seal.unseal_entry(p,src,entry))
                    if ch != (2 if hd else 1):
                        raise ValueError(entry[0])
                    items[PREFIX+event+".wav"] = wav
                    events[event] = dict(mod=mod,archive=p.relative_to(base).as_posix(),
                        source=entry[0],channels=ch,frames=frames,sha256=digest(wav),
                        prompt=info.get("prompt"),credit=info.get("attribution"))
    for event in events:
        if not event.endswith("_mono") and event+"_mono" not in events:
            raise ValueError(event)
    if args.loader and {e["mod"] for e in events.values()} != set(loader_mods):
        raise ValueError("Missing loader sound bank")
    if not args.loader and "robokitten_laser" not in occupied:
        items[PREFIX+"robokitten_laser.wav"] = items[PREFIX+"d2_ab_arc_beam.wav"]
        events["robokitten_laser"] = dict(events["d2_ab_arc_beam"],aliasOf="d2_ab_arc_beam")
    out.mkdir(exist_ok=True,parents=True)
    def check(path):
        verify(path)
        rows = seal.read_index(path,dst)
        if len(rows)!=len(items) or {r[0] for r in rows} != items.keys():
            raise ValueError("Index mismatch")
        for row in rows:
            if seal.unseal_entry(path,dst,row)!=items[row[0]]:
                raise ValueError(row[0])
    archive = out/bank
    if not archive.exists():
        with tempfile.TemporaryDirectory(dir=out) as temp:
            stage = Path(temp)/bank
            seal.seal2(items.items(),dst,str(stage),signer)
            check(stage)
            stage.rename(archive)
    check(archive)
    doc = dict(sampleRate=44100,format="PCM16",events=events,credits=credits,
               attribution="Sound effects created with NOISE ALCHEMY - NOISEALCHEMY.COM")
    (out/"events.json").write_text(json.dumps(doc,indent=2,ensure_ascii=False)+"\n",encoding="utf8")
    if args.install:
        target = LIVE/bank
        if not target.exists():
            with target.open("xb") as f:
                f.write(archive.read_bytes())
        check(target)
    print(len(events),"events",len({e["mod"] for e in events.values()}),"mods",archive.stat().st_size,"bytes")

if __name__=="__main__":
    main()
