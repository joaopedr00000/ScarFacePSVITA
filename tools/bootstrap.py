#!/usr/bin/env python3
"""Fetch pinned upstream checkouts; never overwrite local work."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def git(*args, cwd=None):
    return subprocess.check_output(["git", *args], cwd=cwd, text=True).strip()

def checkout(dep):
    dest = ROOT / "external" / dep["directory"]
    dest.parent.mkdir(parents=True, exist_ok=True)
    if not dest.exists():
        dest.mkdir()
        git("init", cwd=dest)
        git("remote", "add", "origin", dep["url"], cwd=dest)
    if not (dest / ".git").is_dir():
        raise RuntimeError(f"Not a managed checkout: {dest}")
    if git("remote", "get-url", "origin", cwd=dest) != dep["url"]:
        raise RuntimeError(f"Wrong origin: {dest}")
    if git("status", "--porcelain", cwd=dest):
        raise RuntimeError(f"Uncommitted changes in {dest}; refusing to overwrite")
    git("fetch", "--depth=1", "origin", dep["commit"], cwd=dest)
    git("checkout", "--detach", dep["commit"], cwd=dest)
    if git("rev-parse", "HEAD", cwd=dest) != dep["commit"]:
        raise RuntimeError(f"Commit mismatch: {dest}")
    print(f"{dep['directory']}: {dep['commit']}", flush=True)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--reference", action="store_true")
    p.add_argument("--vita-gl", action="store_true")
    args = p.parse_args()
    groups = {"core"}
    if args.reference:
        groups.add("reference")
    if args.vita_gl:
        groups.add("vita-gl")
    for dep in json.loads((ROOT / "dependencies.json").read_text()).values():
        if dep["group"] in groups:
            checkout(dep)

if __name__ == "__main__":
    main()
