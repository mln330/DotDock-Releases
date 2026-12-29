#!/usr/bin/env python3
"""Verify a full physical DotDock overlay build's compile graph, not runtime."""
import argparse
import json
import shlex
from pathlib import Path

def verify(entries):
    by_name = {}
    for entry in entries:
        src = Path(entry["file"])
        if src.name in {"dotdock_home.cpp", "dotdock_scene.cpp", "dotdock_calc.cpp", "home.cpp", "shell.cpp"} and (
            "wisp_shell" in src.parts or "current-renderer" in src.parts
        ):
            by_name.setdefault(src.name, []).append(entry)
    expected = {"dotdock_home.cpp", "dotdock_scene.cpp", "dotdock_calc.cpp", "home.cpp", "shell.cpp"}
    if set(by_name) != expected or any(len(v) != 1 for v in by_name.values()):
        raise ValueError("missing or duplicate renderer/ABI-dependent source")
    for name, group in by_name.items():
        entry = group[0]
        src = Path(entry["file"])
        if name.startswith("dotdock_") and "current-renderer" not in src.parts:
            raise ValueError(f"{name}: stale source")
        args = entry.get("arguments") or shlex.split(entry["command"])
        includes = []
        for i, arg in enumerate(args):
            if arg == "-I":
                includes.append(args[i + 1])
            elif arg.startswith("-I"):
                includes.append(arg[2:])
        overlay = [i for i, p in enumerate(includes) if p.endswith("/dotdock/current-renderer/include")]
        normal = [i for i, p in enumerate(includes) if p.endswith("/components/wisp_shell/include")]
        if not overlay or not normal or min(overlay) >= min(normal):
            raise ValueError(f"{name}: renderer overlay header does not precede old ABI header")
    return {"overlay_sources": 3, "abi_dependents": 2, "duplicate_sources": 0, "physical_boot": False}

if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("compile_commands", type=Path)
    a=p.parse_args()
    try:
        print(json.dumps(verify(json.loads(a.compile_commands.read_text())),indent=2))
    except (KeyError,ValueError,OSError) as e:
        p.exit(1,f"RENDERER GRAPH REJECTED: {e}\n")
