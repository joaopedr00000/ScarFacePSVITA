#!/usr/bin/env python3
"""Verify a private retail XBE and invoke the original recompiler locally.
Never uploads assets or generated sources. Different hashes require explicit opt-in.
"""
import argparse, hashlib, pathlib, struct, subprocess
p=argparse.ArgumentParser()
p.add_argument("xbe",type=pathlib.Path)
p.add_argument("--recompiler",type=pathlib.Path)
p.add_argument("--out",type=pathlib.Path,default=pathlib.Path("generated/game"))
p.add_argument("--allow-variant",action="store_true")
a=p.parse_args()
data=a.xbe.read_bytes()
def u(o):
    if not 0<=o<=len(data)-4:raise ValueError("truncated XBE field")
    return struct.unpack_from("<I",data,o)[0]
if data[:4]!=b"XBEH" or len(data)<0x180:raise SystemExit("Invalid XBE")
base=u(0x104); n=u(0x11c); sec=u(0x120)-base
title=u(u(0x118)-base+8);entry=u(0x128)^0xa8fc57ab
thunk=u(0x158)^0x5b6d40b6
if (title,entry,thunk,n)!=(0x5655003f,0x234ad5,0x39d240,28):
    raise SystemExit("Unexpected title, entry, thunk or section count")
if sec<0 or sec+n*56>len(data):raise SystemExit("Invalid section table")
for i in range(n):
    o=sec+i*56; raw=u(o+12);size=u(o+16)
    if raw+size>len(data):raise SystemExit("Truncated section")
    digest=hashlib.sha1(struct.pack("<I",size)+data[raw:raw+size]).digest()
    if digest!=data[o+36:o+56]:raise SystemExit("Section digest mismatch: "+str(i))
digest=hashlib.sha1(data).hexdigest()
print("XBE_SHA1="+digest+" SECTIONS=28/28",flush=True)
if digest!="9367786d1b3bc9b35208a29a7ddca29487af0f5d" and not a.allow_variant:
    raise SystemExit("Different XBE hash: audit hooks first, use --allow-variant only for experiments")
if not a.recompiler:raise SystemExit(0)
root=pathlib.Path(__file__).resolve().parents[2]
out=a.out.resolve()
if out==root or out==root/"assets":raise SystemExit("Unsafe output path")
subprocess.run([str(a.recompiler.resolve()),str(root/"config/game.toml"),str(a.xbe.resolve()),str(out),"--xdk",str(root/"sdk/xdk")],cwd=root,check=True)
parts=list(out.glob("x86_recomp.*.cpp"))
if len(parts)!=64 or not (out/"x86_func_mapping.cpp").is_file():raise SystemExit("Incomplete generated output")
print("RECOMP_PARTITIONS=64")
