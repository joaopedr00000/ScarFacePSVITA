#!/usr/bin/env python3
"""Validate the exact original Xbox XBE and generate local C++ using upstream."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]
EXPECTED_SHA1 = "9367786d1b3bc9b35208a29a7ddca29487af0f5d"

def inspect_xbe(path):
    data = path.read_bytes()
    if len(data) < 0x178 or data[:4] != b"XBEH":
        raise ValueError("Not a valid XBE header")
    base, header_size, image_size = struct.unpack_from("<III", data, 0x104)
    if not 0x178 <= header_size <= len(data) or not header_size <= image_size:
        raise ValueError("Invalid XBE sizes")
    cert_va, = struct.unpack_from("<I", data, 0x118)
    cert = cert_va - base
    if not 0 <= cert <= header_size - 12:
        raise ValueError("Invalid certificate address")
    title_id, = struct.unpack_from("<I", data, cert + 8)
    return {"sha1": hashlib.sha1(data).hexdigest(), "title_id": title_id,
            "image_base": base, "image_size": image_size}

def validate(info):
    if info["title_id"] != 0x5655003F:
        raise ValueError("Unexpected title ID")
    if info["sha1"] != EXPECTED_SHA1:
        raise ValueError("Unsupported XBE revision; do not apply fixed addresses")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", type=Path, help="Extracted Xbox game directory containing default.xbe")
    p.add_argument("--inspect-only", action="store_true")
    p.add_argument("--recompiler", type=Path, default=ROOT/"build/recompiler/xbe_recomp")
    args = p.parse_args()
    xbe = (args.game / "default.xbe").resolve()
    try:
        info = inspect_xbe(xbe)
        print(json.dumps(info, indent=2), flush=True)
        validate(info)
        if args.inspect_only:
            return
        upstream = ROOT/"external/scarface-recomp"
        config = upstream/"config/game.toml"
        sdk = upstream/"sdk"
        with config.open("rb") as f:
            symbols = tomllib.load(f).get("symbols", {})
        out = ROOT/"generated/game"
        out.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(args.recompiler.resolve()), str(config), str(xbe), str(out),
                        "--xdk", str(sdk/"xdk")], check=True)
        if not (out/"x86_func_mapping.cpp").is_file() or not list(out.glob("x86_recomp.*.cpp")):
            raise ValueError("Expected generated code not found")
        (out/"inventory.json").write_text(json.dumps({"xbe": info, "mapped_symbols":
            {k:v for k,v in symbols.items() if v}, "absent_or_unresolved_symbols":
            [k for k,v in symbols.items() if not v]}, indent=2))
        print("Local code generation complete; ARM compilation and runtime are separate milestones.")
    except (OSError, ValueError, subprocess.CalledProcessError) as e:
        p.exit(1, f"Preparation failed: {e}\n")

if __name__ == "__main__":
    main()
