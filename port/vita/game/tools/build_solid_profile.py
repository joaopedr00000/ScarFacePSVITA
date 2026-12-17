#!/usr/bin/env python3
"""Build a private, narrowly specialized shader profile from the validated fade pass.
Requires a local B029 capture and a local openshacccg_compile tool.
Outputs are local inputs, not repository or release assets.
"""
import argparse
import hashlib
import struct
import subprocess
from pathlib import Path
from nv2a_cg import read_capture

VS = """uniform float4 c110,c111,c112,c113;
void main(float4 v0:POSITION,float4 v3:COLOR0,out float4 p:POSITION,out float4 d0:COLOR0) {
 p=float4(dot(v0,c110),dot(v0,c111),dot(v0,c112),dot(v0,c113));
 d0=v3;
}
"""
FS = "float4 main(float4 d0:COLOR0):COLOR0{return d0;}\n"
VS_SHA = "82301bfb60926729f8cf63ebc300544817b4ee8b0c70ca2b8dfe79a29cd84e9a"
PS_SHA = "69729e176e37bfd67afd527178cc531dada0b99dcb31f7f6ede58b421fb9502f"

def bytes_of(words):
    return struct.pack("<"+"I"*len(words),*words)
def sha(words):
    return hashlib.sha256(bytes_of(words)).hexdigest()
def array(name,data):
    return "alignas(16) static const unsigned char "+name+"[]={"+",".join(map(str,data))+"};\n"
def words(name,data):
    return "static constexpr uint32_t "+name+"[]={"+",".join("0x%08xu"%w for w in data)+"};\n"

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture",type=Path)
    p.add_argument("--compiler",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    cap=read_capture(a.capture)
    if sha(cap["vs"])!=VS_SHA or sha(cap["ps"])!=PS_SHA or cap["h"][6]!=9:
        p.error("not the validated fade program/layout")
    if cap["rs"][92] or cap["rs"][144] or cap["simple"][0x300//4]:
        p.error("capture requires a different specialization")
    a.output.mkdir(parents=True,exist_ok=True)
    blobs={}
    for stage,src in [("vertex",VS),("fragment",FS)]:
        cg=a.output/(stage+".cg");gxp=a.output/(stage+".gxp")
        cg.write_text(src)
        subprocess.run([str(a.compiler.resolve()),"--stage",stage,str(cg),str(gxp)],check=True)
        blob=gxp.read_bytes()
        if len(blob)<32 or blob[:3]!=b"GXP":
            raise SystemExit("invalid GXP output")
        blobs[stage]=blob
    h="#pragma once\n#include <cstdint>\nnamespace scarface::native_solid_data {\n"
    h+=array("vs_bytes",blobs["vertex"])+array("fs_bytes",blobs["fragment"])
    h+=words("vs_tokens",cap["vs"])+words("ps_tokens",cap["ps"])+"}\n"
    (a.output/"native_solid_private.h").write_text(h)
    print("private profile compiled: VS",len(blobs["vertex"]),"FS",len(blobs["fragment"]))
if __name__=="__main__":main()
