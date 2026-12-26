#!/usr/bin/env python3
"""Dump Union-Find connected components from a Robin CharPack as JSON.

Prefers the compiled C inspector (tools/inspect_pack_components) for exact
pack parsing. Falls back to compiling it on the fly.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def ensure_binary() -> Path:
    out = ROOT / "tools" / "inspect_pack_components"
    src = ROOT / "tools" / "inspect_pack_components.c"
    body = ROOT / "engine" / "robin_core" / "body.c"
    if out.is_file() and out.stat().st_mtime >= src.stat().st_mtime:
        return out
    cmd = [
        os.environ.get("CC", "gcc"),
        "-std=c11", "-O2",
        f"-I{ROOT / 'engine' / 'robin_core'}",
        str(body), str(src), "-lm", "-o", str(out),
    ]
    subprocess.check_call(cmd)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("pack", nargs="?", default="/tmp/robin_assets/robin.pack")
    ap.add_argument("-o", "--output", default="")
    args = ap.parse_args()
    binary = ensure_binary()
    proc = subprocess.run([str(binary), args.pack], check=True, capture_output=True, text=True)
    if args.output:
        Path(args.output).write_text(proc.stdout)
    else:
        sys.stdout.write(proc.stdout)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
