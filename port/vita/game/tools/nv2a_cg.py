#!/usr/bin/env python3
"""Offline NV2A capture -> Cg. Diagnostic subset, not a renderer.
Do not publish game-specific captures or generated shader source/binaries."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

class Unsupported(ValueError):
    pass

def read_capture(path):
    data = path.read_bytes()
    offset = 0
    def read(n):
        nonlocal offset
        if n < 0 or offset + n*4 > len(data):
            raise Unsupported("truncated capture")
        values = struct.unpack_from("<" + "I"*n, data, offset)
        offset += n*4
        return values
    h = read(20)
    if h[:2] != (0x53435631,1) or not 0 < h[9] <= 544 or h[9]%4 or h[10]>1024 or h[11]>1:
        raise Unsupported("invalid capture header")
    vs, decl, ps = read(h[9]), read(h[10]), read(60) if h[11] else ()
    vsc,psc,simple,rs,tss = read(768),read(64),read(2048),read(166),read(128)
    textures,palettes,depth = read(4),read(4),read(3)
    n = read(1)[0]
    if n>512: raise Unsupported("vertex sample too large")
    samples=read(n)
    if offset != len(data): raise Unsupported("trailing capture data")
    return dict(h=h,vs=vs,decl=decl,ps=ps,vsc=vsc,psc=psc,simple=simple,rs=rs,tss=tss,textures=textures,palettes=palettes,depth=depth,samples=samples)

MASK = ["".join(c for i,c in enumerate("xyzw") if m & (8>>i)) for m in range(16)]
OUT = {0:"p",3:"d0",4:"d1",5:"fog",6:"pts",7:"b0",8:"b1",9:"tc0",10:"tc1",11:"tc2",12:"tc3"}
VARYINGS = {"d0":"COLOR0","d1":"COLOR1","tc0":"TEXCOORD0","tc1":"TEXCOORD1","tc2":"TEXCOORD2","tc3":"TEXCOORD3","fog":"TEXCOORD7"}
INPUTS = ["POSITION","BLENDWEIGHT","NORMAL","COLOR0","COLOR1","TEXCOORD4","TEXCOORD5","TEXCOORD6","TEXCOORD7","TEXCOORD0","TEXCOORD1","TEXCOORD2","TEXCOORD3","TEXCOORD8","TEXCOORD9","BLENDINDICES"]
HELPERS = """float4 splat(float x){return float4(x,x,x,x);}
float4 mul0(float4 a,float4 b){
 return float4(a.x==0||b.x==0?0:a.x*b.x,a.y==0||b.y==0?0:a.y*b.y,a.z==0||b.z==0?0:a.z*b.z,a.w==0||b.w==0?0:a.w*b.w);
}
float rcc(float x){float v=1.0/x;return v<0?-clamp(abs(v),5.4210108624e-20,1.8446744074e19):clamp(abs(v),5.4210108624e-20,1.8446744074e19);}
float4 ex4(float x){float w=floor(x);return float4(exp2(w),x-w,exp2(x),1);}
float4 lg4(float x){float a=abs(x),l=log2(a),e=floor(l);return float4(e,a==0?1:a/exp2(e),l,1);}
float4 lit4(float4 x){float d=max(x.x,0),b=max(x.y,0),p=clamp(x.w,-127.99609375,127.99609375);return float4(1,d,d>0?(b>0?exp2(p*log2(b)):(p==0?1:0)):0,1);}
float fogfactor(float d, float4 f){if(f.w==3)return (f.y-d)/(f.y-f.x);if(f.w==1)return exp(-d*f.z);if(f.w==2)return exp(-d*d*f.z*f.z);return 1;}
"""
def varying_struct(varyings, position=False):
    return "struct VOut {\n"+(" float4 pos : POSITION;\n" if position else "")+"".join(
        " "+("float" if name=="fog" else "float4")+" "+name+" : "+VARYINGS[name]+";\n" for name in varyings)+"};\n"

def vertex(cap, varyings):
    h,prog=cap["h"],cap["vs"]
    if h[7] or h[8]!=0x2078 or not h[6]: raise Unsupported("not a programmable vertex draw")
    regs=h[6]
    constants=set()
    relative=False
    body=[]
    written=False
    ended=False
    for offset in range(0,len(prog),4):
        t=prog[offset:offset+4]
        def f(i,b,n=1):return (t[i]>>b)&((1<<n)-1)
        mac,ilu=f(1,21,4),f(1,25,3)
        if mac>13:raise Unsupported("reserved MAC opcode")
        def operand(which):
            nonlocal relative
            if which==0:neg,sw,r,m=f(1,8),[f(1,b,2) for b in (6,4,2,0)],f(2,28,4),f(2,26,2)
            elif which==1:neg,sw,r,m=f(2,25),[f(2,b,2) for b in (23,21,19,17)],f(2,13,4),f(2,11,2)
            else:
                neg,sw,r,m=f(2,10),[f(2,b,2) for b in (8,6,4,2)],(f(2,0,2)<<2)|f(3,30,2),f(3,28,2)
                if 2<=ilu<=6:sw=[sw[0]]*4
            if m==1:
                if r>12:raise Unsupported("reserved temporary")
                base="p" if r==12 else "r%d"%r
            elif m==2:
                v=f(1,9,4)
                base="i.v%d"%v if regs&(1<<v) else ("float4(1,1,1,1)" if v==3 else "float4(0,0,0,1)")
            elif m==3:
                idx=f(1,13,8)
                if f(3,1):
                    relative=True
                    base="c[clamp(a0+%d,0,191)]"%idx
                else:
                    if idx>=192:raise Unsupported("constant outside bank")
                    constants.add(idx)
                    base="c[%d]"%idx
            else:raise Unsupported("reserved source mux")
            return ("-" if neg else "")+"("+base+")."+"".join("xyzw"[x] for x in sw)
        # Decode only live operands: unused mux fields are not instructions.
        if mac or ilu:
            body.append(" {")
            a=operand(0) if mac else ""
            b=operand(1) if mac in (2,4,5,6,7,8,9,10,11,12) else ""
            c=operand(2) if ilu or mac in (3,4) else ""
            if mac:
                expr={1:a,2:f"mul0({a},{b})",3:f"({a}+{c})",4:f"(mul0({a},{b})+{c})",
                      5:f"splat(dot(({a}).xyz,({b}).xyz))",6:f"splat(dot(float4(({a}).xyz,1),{b}))",
                      7:f"splat(dot({a},{b}))",8:f"float4(1,({a}).y*({b}).y,({a}).z,({b}).w)",
                      9:f"min({a},{b})",10:f"max({a},{b})",11:f"(float4)({a}<{b})",12:f"(float4)({a}>={b})",13:a}[mac]
                body.append(" float4 m="+expr+";")
            if ilu:
                expr={1:c,2:f"splat(1.0/({c}).x)",3:f"splat(rcc(({c}).x))",4:f"splat(rsqrt(abs(({c}).x)))",5:f"ex4(({c}).x)",6:f"lg4(({c}).x)",7:f"lit4({c})"}[ilu]
                body.append(" float4 n="+expr+";")
            dest=f(3,20,4)
            def assign(r,m,src):
                nonlocal written
                if not m:return
                if r>12:raise Unsupported("reserved destination")
                dest="p" if r==12 else "r%d"%r
                written|=r==12
                body.append(f" {dest}.{MASK[m]}={src}.{MASK[m]};")
            if mac==13:body.append(" a0=(int)floor(m.x+0.001);")
            elif mac and not (ilu and dest==1):assign(dest,f(3,24,4),"m")
            if ilu:assign(1 if mac else dest,f(3,16,4),"n")
            om=f(3,12,4)
            if om:
                if not f(3,11):raise Unsupported("constant register output")
                o=f(3,3,8)&15
                if o not in OUT:raise Unsupported("reserved output")
                use_ilu=f(3,2)
                if (use_ilu and not ilu) or (not use_ilu and mac in (0,13)):
                    raise Unsupported("output from inactive ALU")
                mask="xyzw"[:om.bit_count()] if o==5 else MASK[om]
                body.append(f" {OUT[o]}.{mask}={'n' if use_ilu else 'm'}.{mask};")
                written|=o==0
            body.append(" }")
        if f(3,0):ended=True;break
    if not ended or not written:raise Unsupported("missing end or position")
    # Static uniforms expose exact D3D indices to the GXM binding code.
    source="\n".join(body)
    if relative: uniforms="uniform float4 c[192];\n"
    else:
        uniforms="".join(f"uniform float4 c{k};\n" for k in sorted(constants))
        for k in constants:source=source.replace("c[%d]"%k,"c%d"%k)
    inp="struct VIn {\n"+"".join(f" float4 v{i} : {INPUTS[i]};\n" for i in range(16) if regs&(1<<i))+"};\n"
    init="int a0=0;\n"+"".join(f"float4 r{i}=float4(0,0,0,0);\n" for i in range(12))
    init+="float4 p=float4(0,0,0,0),d0=float4(0,0,0,1),d1=float4(0,0,0,0),fog=float4(0,0,0,0),pts=float4(1,1,1,1),b0=float4(0,0,0,1),b1=float4(0,0,0,0);\n"
    init+="".join(f"float4 tc{i}=float4(0,0,0,1);\n" for i in range(4))
    # surface=(width,height,1/depthScale,ySign). Xbox oPos is screen-space;
    # this conversion still needs differential validation on the real GXM draw.
    ep="VOut o; float w=p.w; o.pos=float4((p.x*2/surface.x-1)*w,(1-p.y*2/surface.y)*w*surface.w,p.z*surface.z*w,w);\n"
    for name in varyings:ep+=f"o.{name}="+("fogfactor(fog.x,fogp)" if name=="fog" else f"saturate({name})" if name in ("d0","d1") else name)+";\n"
    return HELPERS+inp+varying_struct(varyings,True)+uniforms+"uniform float4 surface;\nuniform float4 fogp;\nVOut main(VIn i){\n"+init+source+"\n"+ep+"return o;\n}\n"

def fragment(cap):
    """Exact combiner arithmetic for NONE / PROJECT2D stages. Reject other modes."""
    d=cap["ps"]
    if not d:raise Unsupported("fixed-function pixel shader not in this subset")
    modes=cap["rs"][136];count=d[53]&255
    if count>8:raise Unsupported("combiner count")
    alpha_test=bool(cap["simple"][0x300//4])
    alpha_func=cap["simple"][0x33c//4]
    if alpha_test and not 0x200<=alpha_func<=0x207:raise Unsupported("invalid alpha compare")
    if cap["rs"][141]:raise Unsupported("two-sided varying selection")
    body=["float4 r0=float4(0,0,0,0),r1=float4(0,0,0,0),r2=float4(0,0,0,0);",
          "float4 r3=float4(fogcolor.rgb,saturate(i.fog)),r4=i.d0,r5=(psstate.x!=0?i.d1:float4(0,0,0,1));",
          "float4 r6=float4(0,0,0,0),r7=float4(0,0,0,0);",
          "float4 r12=float4(0,0,0,1),r13=float4(0,0,0,0),r14=float4(0,0,0,0),r15=float4(0,0,0,0);"]
    varyings=["d0","d1","fog"]
    samplers=[]
    for i in range(4):
        mode=(modes>>(5*i))&31
        if mode==0:body.append(f"float4 r{i+8}=float4(0,0,0,1);")
        elif mode==1 and cap["textures"][i]:
            varyings.append(f"tc{i}")
            samplers.append(f"uniform sampler2D tex{i};\nuniform float4 texscale{i};\n")
            body.append(f"float4 r{i+8}=tex2D(tex{i},i.tc{i}.xy/i.tc{i}.w*texscale{i}.xy);")
            if cap["tss"][i*32+11]:body.append(f"if(r{i+8}.a==0)discard;")
        else:raise Unsupported("texture mode %d stage %d"%(mode,i))
    if modes&31:body.append("r12.a=r8.a;")
    def mapped(token,alpha):
        reg=token&15
        lane=("a" if token&16 else "b") if alpha else ("aaa" if token&16 else "rgb")
        x=f"r{reg}.{lane}"
        return [f"max({x},0)",f"(1-saturate({x}))",f"(2*max({x},0)-1)",f"(1-2*max({x},0))",f"(max({x},0)-0.5)",f"(0.5-max({x},0))",x,f"(-{x})"][(token>>5)&7]
    def scale(x,fl):
        k=fl&0x38
        if k not in (0,8,16,24,32,48):raise Unsupported("combiner output scale")
        return "clamp("+{0:x,8:f"({x}-0.5)",16:f"(2*{x})",24:f"(2*({x}-0.5))",32:f"(4*{x})",48:f"(0.5*{x})"}[k]+",-1,1)"
    for stage in range(count):
        body.append("{")
        body.append(f"r1=pc[{2*stage if d[53]&0x1000 else 0}];r2=pc[{2*stage+1 if d[53]&0x10000 else 1}];")
        writes=[]
        for alpha,inp,out,pre in [(False,d[34+stage],d[45+stage],"rgb"),(True,d[stage],d[26+stage],"a")]:
            fl=out>>12
            ty="float" if alpha else "float3"
            a,b,c,e=[mapped(inp>>sh,alpha) for sh in (24,16,8,0)]
            ab=f"dot({a},{b})" if not alpha and fl&2 else f"({a})*({b})"
            cd=f"dot({c},{e})" if not alpha and fl&1 else f"({c})*({e})"
            body.append(f"{ty} {pre}AB={ab},{pre}CD={cd};")
            choose="r12.a>=0.5" if d[53]&0x100 else "fmod(floor(saturate(r12.a)*255+0.5),2)>=1"
            total=f"({choose}?{pre}CD:{pre}AB)" if fl&4 else f"({pre}AB+{pre}CD)"
            body.append(f"{ty} {pre}SUM={scale(total,fl)};{pre}AB={scale(pre+'AB',fl)};{pre}CD={scale(pre+'CD',fl)};")
            for dest,val,blue in [((out>>4)&15,pre+"AB",fl&0x80),(out&15,pre+"CD",fl&0x40),((out>>8)&15,pre+"SUM",0)]:
                if dest in (4,5,8,9,10,11,12,13):
                    writes.append(f"r{dest}.{pre}={val};")
                    if not alpha and blue:writes.append(f"r{dest}.a={val}.b;")
        body.extend(writes);body.append("}")
    if not(d[8] or d[9]):body.append("float4 outc=float4(lerp(r3.rgb,r12.rgb,r3.a),r12.a);")
    else:
        fl=d[9]&255
        body.append("r1=pc[16];r2=pc[17];")
        total=("1-r5.rgb" if fl&64 else "r5.rgb")+"+"+("1-r12.rgb" if fl&32 else "r12.rgb")
        body.append("r14.rgb="+("saturate("+total+")" if fl&128 else total)+";")
        body.append("r15.rgb="+mapped(d[9]>>24,False)+"*"+mapped(d[9]>>16,False)+";")
        a,b,c,e=[mapped(d[8]>>sh,False) for sh in (24,16,8,0)]
        body.append(f"float4 outc=float4({a}*{b}+(1-{a})*{c}+{e},{mapped(d[9]>>8,True)});")
    if alpha_test:
        body.append("float av=floor(saturate(outc.a)*255+0.5);")
        compare=["false","av<psstate.y","av==psstate.y","av<=psstate.y","av>psstate.y","av!=psstate.y","av>=psstate.y","true"][alpha_func-0x200]
        if compare!="true":body.append(f"if(!({compare}))discard;")
    body.append("return saturate(outc);")
    return varying_struct(varyings)+"uniform float4 pc[18];\nuniform float4 fogcolor;\nuniform float4 psstate;\n"+"".join(samplers)+"float4 main(VOut i):COLOR0{\n"+"\n".join(body)+"\n}\n",varyings

def generate(path, directory):
    cap=read_capture(path)
    frag,varyings=fragment(cap)
    vert=vertex(cap,varyings)
    # A source digest covers both stages and the complete varying contract.
    key=hashlib.sha256((vert+"\n"+frag).encode()).hexdigest()
    directory.mkdir(parents=True,exist_ok=True)
    (directory/(key+".vert.cg")).write_text(vert)
    (directory/(key+".frag.cg")).write_text(frag)
    return dict(file=path.name,frame=cap["h"][2],key=key,vs=hex(cap["h"][4]),ps=hex(cap["h"][5]),regs=hex(cap["h"][6]),varyings=varyings)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures",type=Path)
    parser.add_argument("out",type=Path)
    args=parser.parse_args()
    result=[]
    for path in sorted(args.captures.glob("b029-shader-*.bin")):
        try:result.append(generate(path,args.out))
        except Unsupported as e:result.append(dict(file=path.name,unsupported=str(e)))
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/"manifest.json").write_text(json.dumps(result,indent=2))
    print(json.dumps(result,indent=2))
    return 0 if any("key" in v for v in result) else 1
if __name__=="__main__":raise SystemExit(main())
