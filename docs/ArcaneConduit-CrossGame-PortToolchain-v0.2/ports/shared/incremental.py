"""Verified content-addressed reuse. Never mutate the previous build."""
import hashlib
import json
from pathlib import Path
import shutil

def digest(p):
    with p.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()

def inventory(root, skip=()):
    return {p.relative_to(root).as_posix():digest(p) for p in sorted(root.rglob("*"))
            if p.is_file() and not p.is_symlink() and "__pycache__" not in p.parts
            and p.name not in skip}

def key(value):
    return hashlib.sha256(json.dumps(value,sort_keys=True,separators=(",",":")).encode()).hexdigest()

def reuse(previous,out,expected):
    if not previous or not previous.is_dir(): return False
    try:
        actual=inventory(previous,("port-manifest.json",))
        if actual!=expected: return False
        for name in expected:
            p=previous/name
            if not p.resolve().is_relative_to(previous.resolve()): return False
        for name in expected:
            dest=out/name
            dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(previous/name,dest)
        return True
    except (OSError,ValueError):
        return False
