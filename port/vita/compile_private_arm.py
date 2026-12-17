#!/usr/bin/env python3
"""Private local ARM32 object/relocatable-link validation. Not a VPK builder.
Run prepare_private.py first. Do not commit generated game code or objects."""
import argparse, concurrent.futures, pathlib, subprocess, sys
p=argparse.ArgumentParser()
p.add_argument("--generated",type=pathlib.Path,default=pathlib.Path("generated/game"))
p.add_argument("--out",type=pathlib.Path,default=pathlib.Path("build/private-arm"))
p.add_argument("--jobs",type=int,default=3)
p.add_argument("--clang",default="clang++")
p.add_argument("--linker",default="ld.lld")
a=p.parse_args()
root=pathlib.Path(__file__).resolve().parents[2]
sdk=root/"sdk/runtime"
src=[a.generated/f"x86_recomp.{i}.cpp" for i in range(64)]+[a.generated/"x86_func_mapping.cpp"]
if not all(s.is_file() for s in src):sys.exit("Missing private generated game sources")
a.out.mkdir(parents=True,exist_ok=True)
args=[a.clang,"--target=armv7a-none-eabi","-mcpu=cortex-a9","-mfpu=neon","-mfloat-abi=hard","-std=c++17","-O0","-fexceptions","-fno-strict-aliasing","-ffreestanding","-DSCARFACE_SEGMENTED_GUEST","-DX86_GAME_CODE","-nostdinc++","-I"+str(sdk/"cpu/freestanding"),"-I"+str(sdk)]
def compile_one(s):
    obj=a.out/(s.stem+".o")
    with (a.out/(s.stem+".log")).open("w") as log:
        r=subprocess.run(args+(["-O1"] if s.stem in ["x86_recomp.6","x86_recomp.7","x86_recomp.61"] else [])+["-c",str(s),"-o",str(obj)],stdout=log,stderr=subprocess.STDOUT)
    print(("PASS " if not r.returncode else "FAIL ")+s.stem,flush=True)
    return obj if not r.returncode else None
with concurrent.futures.ThreadPoolExecutor(max_workers=max(1,min(a.jobs,4))) as ex:
    objs=list(ex.map(compile_one,src))
if any(x is None for x in objs):sys.exit("At least one compilation failed")
combined=a.out/"scarface-guest-arm32.o"
subprocess.run([a.linker,"-r","-m","armelf","-o",str(combined),*map(str,objs)],check=True)
with (a.out/"unresolved.txt").open("w") as f:
    subprocess.run(["nm","-u",str(combined)],stdout=f,check=True)
print("ARM32_OBJECTS=65/65 RELOCATABLE_LINK=PASS; not a complete executable")
