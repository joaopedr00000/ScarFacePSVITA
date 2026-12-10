#!/usr/bin/env python3
"""Build a private Scarface-specific Xita discovery profile and lift original code."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from prepare_game import inspect_xbe, validate

ROOT = Path(__file__).resolve().parents[1]
XITA = ROOT / "external/xita"
ENTRY = 0x234AD5
TITLE = 0x5655003F

def profile_from_manifest(manifest, sha256):
    if manifest.get("certificate", {}).get("title_id") != TITLE:
        raise ValueError("Wrong title")
    base = manifest["base_address"]
    size = manifest["size_of_image"]
    entry = manifest["entry_point"]
    if entry != ENTRY or not base <= entry < base + size <= 0x100000000:
        raise ValueError("Unexpected Scarface entry or image range")
    if not any(s["virtual_address"] <= entry < s["virtual_address"] + s["virtual_size"]
               for s in manifest["sections"]):
        raise ValueError("Entry outside all sections")
    return {"schema_version":1, "id":"scarface_5849",
            "name":"Scarface: The World Is Yours (Xbox; discovery only)",
            "binary":{"sha256":sha256,"title_id":TITLE,"base_address":base,
                      "entry_point":entry,"size_of_image":size},
            "roots":[], "lift":[], "variables":{}, "function_overrides":{}}

def command(*args, **kwargs):
    return subprocess.run([sys.executable, *map(str,args)], cwd=XITA, check=True, **kwargs)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", type=Path, help="Extracted original Xbox directory")
    p.add_argument("--inspect-only", action="store_true", help="Validate profile without lifting code")
    args=p.parse_args()
    try:
        xbe=(args.game/"default.xbe").resolve()
        validate(inspect_xbe(xbe))
        if not (XITA/"recompiler/xita_recomp.py").is_file():
            raise ValueError("Run tools/bootstrap.py first")
        out=ROOT/"generated/xita/scarface_5849"
        out.mkdir(parents=True, exist_ok=True)
        manifest_path=out/"manifest.json"
        raw=command("recompiler/xbe_parse.py",xbe,"--json",capture_output=True).stdout
        manifest=json.loads(raw)
        profile=profile_from_manifest(manifest, hashlib.sha256(xbe.read_bytes()).hexdigest())
        manifest_path.write_bytes(raw)
        profile_path=out/"profile.json"
        profile_path.write_text(json.dumps(profile,indent=2)+"\n")
        command("-m","recompiler",xbe,"--manifest",manifest_path,"--profile",profile_path,"--check-profile")
        if args.inspect_only:
            print("Verified Scarface Xita discovery profile; no guest execution.")
            return
        command("-m","recompiler",xbe,"--manifest",manifest_path,"--profile",profile_path,
                "--files","64","--trace-calls","-o",out/"lift")
        command("recompiler/xbe_image.py",xbe,manifest_path,out/"scarface_image.bin")
        if not (out/"lift/recomp_report.json").is_file() or not list((out/"lift").glob("code_*.c")):
            raise ValueError("Missing generated C or coverage report")
        print("Discovery outputs generated. Not yet linked to a Scarface-specific Vita runtime.")
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as e:
        p.exit(1,f"Xita preparation failed: {e}\n")
if __name__=="__main__":
    main()
