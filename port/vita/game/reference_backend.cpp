#include "rect.h"
#include "nv2a_ilu.h"
#include "nv2a_combiner.h"
#include "gxm_chunks.h"
#ifdef SCARFACE_NATIVE_SOLID_PROFILE
#include "native_solid_private.h"
#endif
#ifdef SCARFACE_CAPTURE_SHADERS
#include "shader_capture.h"
#endif
#include "core/vita_profile.h"
// Initial correctness-oriented software backend for the title's screen-space draws.
// Unsupported states are counted and skipped, not represented as completed 3D rendering.
#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <arm_neon.h>
#include <vita2d.h>
#include <map>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <memory>
#include <vector>
#include <type_traits>
#include <cstdlib>
#include "core/log.h"
#include "kernel/kernel.h"
#include "gpu/backend.h"
#include "gpu/texture.h"
#include "gpu/vertex.h"
#include "../../android/vk_tex_neon.h"
extern "C" {
extern SceGxmFragmentProgram *_vita2d_colorFragmentProgram,*_vita2d_textureTintFragmentProgram;
extern const unsigned char color_f_gxp_start[],texture_tint_f_gxp_start[],color_v_gxp_start[],texture_v_gxp_start[];
}
namespace gpu { namespace {
using V4=std::array<float,4>;
constexpr unsigned W=960,H=544;
std::atomic<uint64_t> frames{0};
uint8_t* checked(uint32_t va,size_t n){return va&&n?scarface::guest::TrySpan(kernel::g_base,va,n):nullptr;}
struct Image { TextureDesc d;uint8_t* p=nullptr; };
bool image(const Surface& s,Image& i){
 if(!s.header || !checked(s.header,20)||!DescribeSurface(s,i.d))return false;
 auto& d=i.d;if(!d.linear||d.width>2048||d.height>2048||!d.width||!d.height||(d.format!=0x12&&d.format!=0x1e)||d.pitch<d.width*4)return false;
 i.p=checked(d.data,size_t(d.pitch)*d.height);return i.p!=nullptr;
}
uint32_t* row(Image& i,unsigned y){return reinterpret_cast<uint32_t*>(i.p+size_t(i.d.pitch)*y);}
void masked(V4& dst,const V4& src,unsigned mask){for(int j=0;j<4;j++)if(mask&(8>>j))dst[j]=src[j];}
// Interpret the original NV2A vertex program's common MAC and scalar ILU operations.
// Programs with unsupported instructions or destinations fail closed.
bool vertex_program(const State& s,const std::array<V4,16>& in,V4& pos,V4& uv,V4& color){
 if(!s.vs||s.vs->program.empty()||s.vs->program.size()>1024)return false;
 std::array<V4,13> r{};std::array<V4,16> out{};out[3]={0,0,0,1};out[9]={0,0,0,1};int ar=0;bool wrote=false;
 auto& p=s.vs->program;
 for(size_t i=0;i+3<p.size();i+=4){const uint32_t* t=&p[i];auto f=[&](int j,int b,int n){return(t[j]>>b)&((1u<<n)-1);};
 unsigned mac=f(1,21,4),ilu=f(1,25,3);if(mac>13)return false;
 auto src=[&](int n){unsigned neg=0,sw[4]{},reg=0,mux=0;
 if(n==0){neg=f(1,8,1);for(int k=0;k<4;k++)sw[k]=f(1,6-2*k,2);reg=f(2,28,4);mux=f(2,26,2);}
 if(n==1){neg=f(2,25,1);for(int k=0;k<4;k++)sw[k]=f(2,23-2*k,2);reg=f(2,13,4);mux=f(2,11,2);}
 if(n==2){neg=f(2,10,1);for(int k=0;k<4;k++)sw[k]=f(2,8-2*k,2);reg=(f(2,0,2)<<2)|f(3,30,2);mux=f(3,28,2);if(ilu>=2&&ilu<=6)sw[1]=sw[2]=sw[3]=sw[0];}
 V4 v{};if(mux==1&&reg<=12)v=reg==12?out[0]:r[reg];else if(mux==2)v=in[f(1,9,4)];else if(mux==3){int c=int(f(1,13,8))+(f(3,1,1)?ar:0);v=s.vsc[std::clamp(c,0,191)];}
 V4 a{};for(int k=0;k<4;k++)a[k]=v[sw[k]]*(neg?-1.f:1.f);return a;};
 V4 a=src(0),b=src(1),c=src(2),m{},z{};float dot=0;for(int j=0;j<(mac==7?4:3);j++)dot+=a[j]*b[j];if(mac==6)dot+=b[3];
 for(int j=0;j<4;j++){float mul=(a[j]==0||b[j]==0)?0:a[j]*b[j];switch(mac){case 1:case 13:m[j]=a[j];break;case 2:m[j]=mul;break;case 3:m[j]=a[j]+c[j];break;case 4:m[j]=mul+c[j];break;case 5:case 6:case 7:m[j]=dot;break;case 8:m={1,a[1]*b[1],a[2],b[3]};break;case 9:m[j]=std::min(a[j],b[j]);break;case 10:m[j]=std::max(a[j],b[j]);break;case 11:m[j]=a[j]<b[j];break;case 12:m[j]=a[j]>=b[j];break;}}
 if(ilu)z=scarface::nv2a::Ilu(ilu,c);
 unsigned dest=f(3,20,4),om=f(3,12,4);auto write=[&](unsigned d,const V4& v,unsigned mask){if(d==12){masked(out[0],v,mask);wrote|=(mask!=0);}else if(d<12)masked(r[d],v,mask);};
 if(mac==13){if(!std::isfinite(m[0])||std::abs(m[0])>100000.f)return false;ar=int(std::floor(m[0]+0.001f));}else if(mac&&!(ilu&&dest==1))write(dest,m,f(3,24,4));if(ilu)write(mac?1:dest,z,f(3,16,4));
 if(om&&f(3,11,1)){unsigned o=f(3,3,8)&15;bool ui=f(3,2,1);if((ui&&ilu)||(!ui&&mac&&mac!=13)){masked(out[o],ui?z:m,om);if(o==0)wrote=true;}}
 if(f(3,0,1))break;
 }
 pos=out[0];uv=out[9];color=out[3];return wrote;
}
struct Vertex{float x,y,u,v;V4 c;};
float edge(const Vertex& a,const Vertex& b,float x,float y){return(b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);}
unsigned byte(float x){return unsigned(std::clamp(x,0.f,1.f)*255.f+0.5f);}

// CPU reference subset for texture-free NV2A combiner passes. All values in RGBA order.
struct SolidCombiner {
 const State& s;
 V4 constants[18]{};
 explicit SolidCombiner(const State& st):s(st){for(unsigned j=0;j<8;++j){constants[j*2]=Color(s.simple[(kMPsConstant0+j*4)/4]);constants[j*2+1]=Color(s.simple[(kMPsConstant1+j*4)/4]);}constants[16]=Color(s.simple[kMPsFinalConstant0/4]);constants[17]=Color(s.simple[kMPsFinalConstant1/4]);}
 static V4 Color(uint32_t v){return {float((v>>16)&255)/255.f,float((v>>8)&255)/255.f,float(v&255)/255.f,float(v>>24)/255.f};}
 static float Sat(float v){return std::clamp(v,0.f,1.f);}
 static float InputMap(float x,unsigned m){switch(m){case 0:return std::max(x,0.f);case 0x20:return 1-Sat(x);case 0x40:return 2*std::max(x,0.f)-1;case 0x60:return 1-2*std::max(x,0.f);case 0x80:return std::max(x,0.f)-.5f;case 0xa0:return .5f-std::max(x,0.f);case 0xc0:return x;default:return -x;}}
 static float OutputMap(float x,unsigned m){switch(m){case 8:x-=.5f;break;case 16:x*=2;break;case 24:x=(x-.5f)*2;break;case 32:x*=4;break;case 48:x*=.5f;break;}return std::clamp(x,-1.f,1.f);}
 V4 Run(V4 color)const{for(auto& c:color)c=Sat(c);if(!s.ps)return color;const uint32_t* d=s.ps->def;scarface::nv2a::CombinerRegs r{};r[4]=color;r[5]={0,0,0,1};r[3]=Color(s.rs[kRsFogColor]);r[3][3]=s.rs[kRsFogEnable]?0.f:1.f;r[12][3]=1;for(int i=8;i<12;++i)r[i][3]=1;
 auto in=[&](unsigned token,int j,bool alpha){unsigned reg=token&15;int c=alpha?((token&16)?3:2):((token&16)?3:j);return InputMap(r[reg][c],token&0xe0);};
 for(unsigned j=0;j<std::min(d[53]&255u,8u);++j){r[1]=constants[(d[53]&0x1000)?j*2:0];r[2]=constants[(d[53]&0x10000)?j*2+1:1];scarface::nv2a::CombinerStagePair(r,d[34+j],d[45+j],d[j],d[26+j],(d[53]&0x100)!=0);}
 if(!d[8]&&!d[9])return r[12];r[1]=constants[16];r[2]=constants[17];unsigned fl=d[9]&255;for(int j=0;j<3;++j){r[14][j]=((fl&64)?1-r[5][j]:r[5][j])+((fl&32)?1-r[12][j]:r[12][j]);if(fl&128)r[14][j]=Sat(r[14][j]);r[15][j]=in(d[9]>>24,j,false)*in(d[9]>>16,j,false);}V4 out{};for(int j=0;j<3;++j){float a=in(d[8]>>24,j,false);out[j]=in(d[8],j,false)+a*in(d[8]>>16,j,false)+(1-a)*in(d[8]>>8,j,false);}out[3]=in(d[9]>>8,3,true);return out;
 }
};
struct DrawBlend {
 bool enabled,test; unsigned src,dst,op,func,ref,mask;V4 constant;
 explicit DrawBlend(const State& s):enabled(s.simple[kMBlendEnable/4]!=0),test(s.simple[kMAlphaTestEnable/4]!=0),src(s.simple[kMSrcBlend/4]),dst(s.simple[kMDestBlend/4]),op(s.simple[kMBlendOp/4]),func(s.simple[kMAlphaFunc/4]),ref(s.simple[kMAlphaRef/4]&255),mask(s.simple[kMColorWriteEnable/4]),constant(SolidCombiner::Color(s.simple[kMBlendColor/4])){}
 static float Factor(unsigned f,const V4& a,const V4& b,const V4& c,int j){switch(f){case 0:return 0;case 1:return 1;case 0x300:return a[j];case 0x301:return 1-a[j];case 0x302:return a[3];case 0x303:return 1-a[3];case 0x304:return b[3];case 0x305:return 1-b[3];case 0x306:return b[j];case 0x307:return 1-b[j];case 0x308:return j==3?1:std::min(a[3],1-b[3]);case 0x8001:case 0x8003:return c[j];case 0x8002:case 0x8004:return 1-c[j];default:return 1;}}
 bool Pass(unsigned a)const{if(!test)return true;switch(func){case 0x200:return false;case 0x201:return a<ref;case 0x202:return a==ref;case 0x203:return a<=ref;case 0x204:return a>ref;case 0x205:return a!=ref;case 0x206:return a>=ref;default:return true;}}
 uint32_t Apply(V4 a,uint32_t old)const{for(auto& v:a)v=SolidCombiner::Sat(v);if(!Pass(byte(a[3])))return old;V4 b=SolidCombiner::Color(old),o=a;if(enabled)for(int j=0;j<4;++j){float x=a[j]*Factor(src,a,b,constant,j),y=b[j]*Factor(dst,a,b,constant,j);o[j]=op==0x800a?x-y:op==0x800b?y-x:op==0x8007?std::min(a[j],b[j]):op==0x8008?std::max(a[j],b[j]):x+y;}uint32_t out=(byte(o[3])<<24)|(byte(o[0])<<16)|(byte(o[1])<<8)|byte(o[2]);uint32_t m=0;for(unsigned j=0;j<4;++j)if(mask&(1u<<(j*8)))m|=255u<<(j*8);return (out&m)|(old&~m);}
};

// GXM accelerated screen-space subset; precompiled libvita2d shaders.

class NativeRaster {
 vita2d_texture *target=nullptr,*base=nullptr;
 static constexpr unsigned kBatchMax=4;
 std::array<vita2d_texture*,kBatchMax> sources{};
 std::array<unsigned,kBatchMax> widths{},heights{};
 Image resident{}; scarface::Bounds dirty{}; unsigned pending=0,used_sources=0;
 uint64_t batches=0,batched_draws=0,barriers=0,upload_bytes=0,readback_bytes=0;
 SceGxmContext* ctx=nullptr; SceGxmShaderPatcher* patch=nullptr;
 SceGxmShaderPatcherId ids[2]{}; std::map<uint64_t,SceGxmFragmentProgram*> variants;
 bool ok=false; float ySign=1.f; uint64_t gpu=0,fallback=0,us=0,finish_us=0,finish_calls=0,gpu_chunks=0,gpu_indices=0;
 static uint32_t Swap(uint32_t x){return (x&0xff00ff00u)|((x&255)<<16)|((x>>16)&255);}
 static void Convert(uint32_t* d,const uint32_t* s,unsigned n){unsigned x=0;for(;x+8<=n;x+=8){auto v=vld4_u8(reinterpret_cast<const uint8_t*>(s+x));auto r=v.val[0];v.val[0]=v.val[2];v.val[2]=r;vst4_u8(reinterpret_cast<uint8_t*>(d+x),v);}for(;x<n;x++)d[x]=Swap(s[x]);}
 static unsigned Factor(unsigned f){switch(f){case 0:return SCE_GXM_BLEND_FACTOR_ZERO;case 1:return SCE_GXM_BLEND_FACTOR_ONE;case 0x300:return SCE_GXM_BLEND_FACTOR_SRC_COLOR;case 0x301:return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;case 0x302:return SCE_GXM_BLEND_FACTOR_SRC_ALPHA;case 0x303:return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;case 0x304:return SCE_GXM_BLEND_FACTOR_DST_ALPHA;case 0x305:return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;case 0x306:return SCE_GXM_BLEND_FACTOR_DST_COLOR;case 0x307:return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR;default:return 99;}}
 SceGxmFragmentProgram* Program(bool textured,const SceGxmBlendInfo& b){uint64_t key=uint64_t(textured);for(unsigned v:{unsigned(b.colorMask),unsigned(b.colorFunc),unsigned(b.alphaFunc),unsigned(b.colorSrc),unsigned(b.colorDst),unsigned(b.alphaSrc),unsigned(b.alphaDst)})key=(key<<8)|v;auto it=variants.find(key);if(it!=variants.end())return it->second;if(variants.size()>=64)return nullptr;SceGxmFragmentProgram* f=nullptr;int rc=sceGxmShaderPatcherCreateFragmentProgram(patch,ids[textured],SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,SCE_GXM_MULTISAMPLE_NONE,&b,reinterpret_cast<const SceGxmProgram*>(textured?texture_v_gxp_start:color_v_gxp_start),&f);if(rc<0||!f){LOG_FIRST(8,"[gxm] patch failed rc=%08x",unsigned(rc));return nullptr;}variants.emplace(key,f);return f;}
 static SceGxmBlendInfo Opaque(){SceGxmBlendInfo b{};b.colorMask=SCE_GXM_COLOR_MASK_ALL;b.colorFunc=b.alphaFunc=SCE_GXM_BLEND_FUNC_NONE;b.colorSrc=b.alphaSrc=SCE_GXM_BLEND_FACTOR_ONE;return b;}
 bool Begin(){vita2d_pool_reset();int rc=sceGxmBeginScene(ctx,0,target->gxm_rtgt,nullptr,nullptr,nullptr,&target->gxm_sfc,&target->gxm_sfd);if(rc<0){LOG_FIRST(8,"[gxm] begin failed %08x",unsigned(rc));return false;}sceGxmSetViewport(ctx,W*.5f,W*.5f,H*.5f,ySign*H*.5f,.5f,.5f);sceGxmSetCullMode(ctx,SCE_GXM_CULL_NONE);sceGxmSetFrontDepthFunc(ctx,SCE_GXM_DEPTH_FUNC_ALWAYS);sceGxmSetFrontDepthWriteEnable(ctx,SCE_GXM_DEPTH_WRITE_DISABLED);vita2d_disable_clipping();return true;}
 bool End(){int rc=sceGxmEndScene(ctx,nullptr,nullptr);if(rc<0){LOG_FIRST(8,"[gxm] end failed %08x",unsigned(rc));return false;}uint64_t t=sceKernelGetProcessTimeWide();sceGxmFinish(ctx);finish_us+=sceKernelGetProcessTimeWide()-t;++finish_calls;return true;}
 bool Blit(const vita2d_texture* t,unsigned w,unsigned h,float u,float v,SceGxmFragmentProgram* f){auto* vs=static_cast<vita2d_texture_vertex*>(vita2d_pool_memalign(6*sizeof(vita2d_texture_vertex),16));if(!vs)return false;const vita2d_texture_vertex q[6]={{0,0,0,0,0},{float(w),0,0,u,0},{0,float(h),0,0,v},{float(w),0,0,u,0},{float(w),float(h),0,u,v},{0,float(h),0,0,v}};memcpy(vs,q,sizeof q);auto* old=_vita2d_textureTintFragmentProgram;_vita2d_textureTintFragmentProgram=f;vita2d_draw_array_textured(t,SCE_GXM_PRIMITIVE_TRIANGLES,vs,6,0xffffffff);_vita2d_textureTintFragmentProgram=old;return true;}
public:
#ifdef SCARFACE_NATIVE_SOLID_PROFILE
#include "native_solid_profile.inc"
#endif
 bool Pending()const{return pending!=0;}
 void FlushPending(){
  if(!pending)return;
  if(!End()){LOGE("[gxm_batch] end failed with submitted draws; cannot safely replay");std::abort();}
  auto* ptr=checked(resident.d.data,size_t(resident.d.pitch)*resident.d.height);
  if(ptr!=resident.p){LOGE("[gxm_batch] target mapping changed before readback");std::abort();}
  auto* rp=static_cast<const uint32_t*>(vita2d_texture_get_datap(target));const unsigned rs=vita2d_texture_get_stride(target)/4;
  for(int y=dirty.t;y<dirty.b;y++)Convert(row(resident,y)+dirty.l,rp+y*rs+dirty.l,dirty.r-dirty.l);
  readback_bytes+=uint64_t(dirty.r-dirty.l)*(dirty.b-dirty.t)*4;
  ++batches;batched_draws+=pending;pending=used_sources=0;resident={};
 }
 void SyncRange(uint32_t data,size_t bytes){
  if(pending&&uint64_t(data)<uint64_t(resident.d.data)+uint64_t(resident.d.pitch)*resident.d.height&&uint64_t(resident.d.data)<uint64_t(data)+bytes){++barriers;FlushPending();}
 }
 void SelectTarget(const Image& dst){
  if(pending&&(dst.p!=resident.p||dst.d.data!=resident.d.data||dst.d.width!=resident.d.width||dst.d.height!=resident.d.height||dst.d.pitch!=resident.d.pitch||dst.d.format!=resident.d.format))FlushPending();
 }
 bool Init(){int init_rc=vita2d_init_advanced(scarface::gxm::kScenePoolBytes);LOGR("[gxm] vita2d_init rc=%d",init_rc);if(init_rc<0)return false;ctx=vita2d_get_context();patch=vita2d_get_shader_patcher();if(!ctx||!patch)return false;vita2d_texture_set_alloc_memblock_type(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW);target=vita2d_create_empty_texture_rendertarget(W,H,SCE_GXM_TEXTURE_FORMAT_A8B8G8R8);base=vita2d_create_empty_texture(W,H);if(!target||!base)return false;if(!vita2d_texture_get_datap(target)||!vita2d_texture_get_datap(base))return false;const unsigned target_stride=vita2d_texture_get_stride(target)/4,base_stride=vita2d_texture_get_stride(base)/4;if(target_stride<W||base_stride<W)return false;LOGR("[gxm] target_stride=%u base_stride=%u",target_stride,base_stride);vita2d_texture_set_filters(base,SCE_GXM_TEXTURE_FILTER_POINT,SCE_GXM_TEXTURE_FILTER_POINT);// Independent public libvita2d path: verify the target before installing custom blend variants.
  // Test only offscreen; never present these synthetic colors as a game frame.
  memset(vita2d_texture_get_datap(target),0,size_t(target_stride)*H*4);
  vita2d_pool_reset();vita2d_start_drawing_advanced(target,0);vita2d_disable_clipping();
  const unsigned saved_clear=vita2d_get_clear_color();vita2d_set_clear_color(0xff123456u);vita2d_clear_screen();vita2d_draw_rectangle(32,32,32,32,0xffabcdefu);vita2d_end_drawing();vita2d_wait_rendering_done();vita2d_set_clear_color(saved_clear);
  const auto* probe=static_cast<const uint32_t*>(vita2d_texture_get_datap(target));
  const uint32_t corner=probe[8*target_stride+8],rect=probe[48*target_stride+48],flipped=probe[(H-49)*target_stride+48];
  LOGR("[gxm_baseline] clear=%08x rect=%08x flipped=%08x clear_ok=%u rect_ok=%u",corner,rect,flipped,unsigned(corner==0xff123456u),unsigned(rect==0xffabcdefu||flipped==0xffabcdefu));
  int reg0=sceGxmShaderPatcherRegisterProgram(patch,reinterpret_cast<const SceGxmProgram*>(color_f_gxp_start),&ids[0]);int reg1=sceGxmShaderPatcherRegisterProgram(patch,reinterpret_cast<const SceGxmProgram*>(texture_tint_f_gxp_start),&ids[1]);LOGR("[gxm] register color=%08x texture=%08x",unsigned(reg0),unsigned(reg1));if(reg0<0||reg1<0)return false;
 auto* f=Program(false,Opaque());auto* texf=Program(true,Opaque());if(!f||!texf)return false;
 for(float sign:{1.f,-1.f}){ySign=sign;memset(vita2d_texture_get_datap(target),0,size_t(target_stride)*H*4);if(!Begin())continue;auto* v=static_cast<vita2d_color_vertex*>(vita2d_pool_memalign(6*sizeof(vita2d_color_vertex),16));if(!v){End();continue;}const vita2d_color_vertex q[6]={{0,0,0,0xff2468acu},{32,0,0,0xff2468acu},{0,32,0,0xff2468acu},{32,0,0,0xff2468acu},{32,32,0,0xff2468acu},{0,32,0,0xff2468acu}};memcpy(v,q,sizeof q);auto* old=_vita2d_colorFragmentProgram;_vita2d_colorFragmentProgram=f;vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES,v,6);_vita2d_colorFragmentProgram=old;if(!End())continue;auto* pixels=static_cast<const uint32_t*>(vita2d_texture_get_datap(target));uint32_t actual=pixels[16*target_stride+16];LOGR("[gxm] raster selftest y_sign=%d expected=ff2468ac actual=%08x",int(sign),actual);if(actual!=0xff2468acu)continue;
 auto* bp=static_cast<uint32_t*>(vita2d_texture_get_datap(base));for(unsigned y=0;y<H;y++)std::fill_n(bp+y*base_stride,W,y<H/2?0xff112233u:0xffaabbccu);if(!Begin())continue;if(!Blit(base,W,H,1,1,texf)){End();continue;}if(!End())continue;uint32_t top=pixels[16*target_stride+16],bottom=pixels[(H-17)*target_stride+16];LOGR("[gxm] texture selftest top=%08x bottom=%08x",top,bottom);if(top==0xff112233u&&bottom==0xffaabbccu){ok=true;break;}}
 LOGR("[gxm] selftest=%u",unsigned(ok));return ok;}

 bool Draw(Image& dst,const TextureDesc& td,const std::vector<uint8_t>& tex,const std::vector<Vertex>& verts,const Assembled& a,const DrawBlend& blend,const SolidCombiner& comb,bool solid){if(!ok||dst.d.width>W||dst.d.height>H||blend.test||!scarface::gxm::FitsScene(a.indices.size(),solid?sizeof(vita2d_color_vertex):sizeof(vita2d_texture_vertex))){++fallback;return false;}if(solid&&std::any_of(verts.begin(),verts.end(),[&](const Vertex& v){return v.c!=verts.front().c;})){++fallback;return false;}SceGxmBlendInfo b=Opaque();b.colorMask=0;if(blend.mask&1)b.colorMask|=SCE_GXM_COLOR_MASK_B;if(blend.mask&0x100)b.colorMask|=SCE_GXM_COLOR_MASK_G;if(blend.mask&0x10000)b.colorMask|=SCE_GXM_COLOR_MASK_R;if(blend.mask&0x1000000)b.colorMask|=SCE_GXM_COLOR_MASK_A;if(blend.enabled){unsigned src=Factor(blend.src),dstf=Factor(blend.dst);if(src>15||dstf>15){++fallback;return false;}b.colorSrc=b.alphaSrc=src;b.colorDst=b.alphaDst=dstf;b.colorFunc=b.alphaFunc=blend.op==0x800a?SCE_GXM_BLEND_FUNC_SUBTRACT:blend.op==0x800b?SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT:blend.op==0x8007?SCE_GXM_BLEND_FUNC_MIN:blend.op==0x8008?SCE_GXM_BLEND_FUNC_MAX:SCE_GXM_BLEND_FUNC_ADD;}
 auto* f=Program(!solid,b);auto* copy=Program(true,Opaque());if(!f||!copy){++fallback;return false;}scarface::Bounds box;
 if(!box.measure(verts,a.indices)){++fallback;return false;}
 box.clip(dst.d.width,dst.d.height,1);
 if(box.r<=box.l||box.b<=box.t)return true;
 uint64_t t=sceKernelGetProcessTimeWide();SelectTarget(dst);
 const size_t vb=a.indices.size()*(solid?sizeof(vita2d_color_vertex):sizeof(vita2d_texture_vertex));
 const bool large=!solid&&uint64_t(td.width)*td.height*4>2u*1024u*1024u;
 if(pending&&(pending>=kBatchMax||(!solid&&(used_sources>=kBatchMax||large))||vita2d_pool_free_space()<vb+256))FlushPending();
 vita2d_texture* source=nullptr;
 if(!solid){
  const unsigned at=used_sources;
  auto& slot=sources[at];
  if(!slot||widths[at]!=td.width||heights[at]!=td.height){if(slot)vita2d_free_texture(slot);slot=vita2d_create_empty_texture(td.width,td.height);widths[at]=td.width;heights[at]=td.height;if(slot)vita2d_texture_set_filters(slot,SCE_GXM_TEXTURE_FILTER_POINT,SCE_GXM_TEXTURE_FILTER_POINT);}
  source=slot;if(!source){++fallback;return false;}
  auto* d=static_cast<uint8_t*>(vita2d_texture_get_datap(source));unsigned stride=vita2d_texture_get_stride(source);
  if(!d||stride<td.width*4||tex.size()<size_t(td.width)*td.height*4){++fallback;return false;}
  for(unsigned y=0;y<td.height;y++)Convert(reinterpret_cast<uint32_t*>(d+y*stride),reinterpret_cast<const uint32_t*>(tex.data()+size_t(y)*td.width*4),td.width);
 }
 const bool opening=!pending;
 if(opening){
  auto* bp=static_cast<uint32_t*>(vita2d_texture_get_datap(base));const unsigned bs=vita2d_texture_get_stride(base)/4;
  for(unsigned y=0;y<dst.d.height;y++)Convert(bp+y*bs,row(dst,y),dst.d.width);
  upload_bytes+=uint64_t(dst.d.width)*dst.d.height*4;
  if(!Begin()){++fallback;return false;}
  if(!Blit(base,dst.d.width,dst.d.height,float(dst.d.width)/W,float(dst.d.height)/H,copy)){End();++fallback;return false;}
  resident=dst;dirty=box;
 }
 auto fail=[&](){if(opening){End();resident={};}else FlushPending();++fallback;return false;};
 if(solid){auto* v=static_cast<vita2d_color_vertex*>(vita2d_pool_memalign(a.indices.size()*sizeof(vita2d_color_vertex),16));if(!v)return fail();auto c=comb.Run(verts.front().c);uint32_t col=RGBA8(byte(c[0]),byte(c[1]),byte(c[2]),byte(c[3]));for(size_t j=0;j<a.indices.size();j++){auto& q=verts[a.indices[j]];v[j]={q.x,q.y,0,col};}auto* old=_vita2d_colorFragmentProgram;_vita2d_colorFragmentProgram=f;scarface::gxm::Chunks(a.indices.size(),[&](size_t at,size_t n){vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES,v+at,n);++gpu_chunks;});_vita2d_colorFragmentProgram=old;}
 else{auto* v=static_cast<vita2d_texture_vertex*>(vita2d_pool_memalign(a.indices.size()*sizeof(vita2d_texture_vertex),16));if(!v)return fail();for(size_t j=0;j<a.indices.size();j++){auto& q=verts[a.indices[j]];v[j]={q.x,q.y,0,td.linear?q.u/td.width:q.u,td.linear?q.v/td.height:q.v};}auto* old=_vita2d_textureTintFragmentProgram;_vita2d_textureTintFragmentProgram=f;scarface::gxm::Chunks(a.indices.size(),[&](size_t at,size_t n){vita2d_draw_array_textured(source,SCE_GXM_PRIMITIVE_TRIANGLES,v+at,n,0xffffffff);++gpu_chunks;});_vita2d_textureTintFragmentProgram=old;}
 if(!opening){dirty.l=std::min(dirty.l,box.l);dirty.t=std::min(dirty.t,box.t);dirty.r=std::max(dirty.r,box.r);dirty.b=std::max(dirty.b,box.b);}
 ++pending;if(!solid)++used_sources;++gpu;gpu_indices+=a.indices.size();
 if(large||pending>=kBatchMax)FlushPending();
 us+=sceKernelGetProcessTimeWide()-t;return true;}
 void Report(){LOGR("[gxm_batch] batches=%llu submitted_draws=%llu pending=%u barriers=%llu upload_bytes=%llu readback_bytes=%llu",(unsigned long long)batches,(unsigned long long)batched_draws,pending,(unsigned long long)barriers,(unsigned long long)upload_bytes,(unsigned long long)readback_bytes);LOGR("[gxm_mesh] chunks=%llu indices=%llu pool_bytes=%u",(unsigned long long)gpu_chunks,(unsigned long long)gpu_indices,unsigned(scarface::gxm::kScenePoolBytes));LOGR("[gxm] raster_gpu=%llu cpu_fallback=%llu total_submit_readback_us=%llu variants=%u selftest=%u",(unsigned long long)gpu,(unsigned long long)fallback,(unsigned long long)us,unsigned(variants.size()),unsigned(ok));LOGR("[gxm_sync] finish_calls=%llu finish_us=%llu",(unsigned long long)finish_calls,(unsigned long long)finish_us);}
};

// Dynamic row workload: disjoint target rows, immutable source, ordered draw barriers.
class RowPool {
 struct Worker { RowPool* owner=nullptr; SceUID tid=-1, wake=-1; std::atomic<unsigned> jobs{0}, cpu{0xffffffffu}, seen_cpus{0}, rows{0}; std::atomic<uint64_t> work_us{0}; };
 std::array<Worker,3> workers{}; SceUID done=-1; unsigned n=0;
 std::atomic<int> next{0}; std::atomic<bool> stop{false};
 int end=0; void* context=nullptr; void (*task)(void*,int,int)=nullptr;
 std::atomic<unsigned> main_jobs{0},main_rows{0}; uint64_t join_us=0; unsigned last_jobs[4]{},last_rows[4]{};
 void Consume(Worker* w){ for(;;){int lo=next.fetch_add(8,std::memory_order_acq_rel);if(lo>=end)break; const int hi=std::min(end,lo+8);task(context,lo,hi);if(w){w->jobs.fetch_add(1,std::memory_order_relaxed);w->rows.fetch_add(hi-lo,std::memory_order_relaxed);}else{main_jobs.fetch_add(1,std::memory_order_relaxed);main_rows.fetch_add(hi-lo,std::memory_order_relaxed);}} }
 static int Entry(SceSize size,void* arg){if(size!=sizeof(Worker*))return -1;Worker* w=*static_cast<Worker**>(arg);auto* p=w->owner;w->cpu.store(unsigned(sceKernelGetCpuId()));for(;;){if(sceKernelWaitSema(w->wake,1,nullptr)<0)return -2;if(p->stop.load(std::memory_order_acquire))return 0;const unsigned cpu=unsigned(sceKernelGetCpuId());w->cpu.store(cpu);if(cpu<4)w->seen_cpus.fetch_or(1u<<cpu);const auto t=sceKernelGetProcessTimeWide();p->Consume(w);w->work_us.fetch_add(sceKernelGetProcessTimeWide()-t,std::memory_order_relaxed);sceKernelSignalSema(p->done,1);} }
public:
 void Init(){done=sceKernelCreateSema("scarface_rows_done",0,0,3,nullptr);if(done<0)return;const int masks[]={SCE_KERNEL_CPU_MASK_USER_1,SCE_KERNEL_CPU_MASK_USER_2,SCE_KERNEL_CPU_MASK_SYSTEM};for(int mask:masks){auto& w=workers[n];w.owner=this;w.wake=sceKernelCreateSema("scarface_rows_wake",0,0,1,nullptr);if(w.wake<0)continue;w.tid=sceKernelCreateThread("scarface_raster",Entry,0x10000100,64*1024,0,mask,nullptr);if(w.tid<0){LOGR("[workload] worker mask=%08X rejected rc=%08X",unsigned(mask),unsigned(w.tid));sceKernelDeleteSema(w.wake);w.wake=-1;continue;}Worker* ptr=&w;int rc=sceKernelStartThread(w.tid,sizeof ptr,&ptr);if(rc<0){sceKernelDeleteThread(w.tid);sceKernelDeleteSema(w.wake);w.tid=w.wake=-1;continue;}LOGR("[workload] raster worker=%u requested_mask=%08X actual_mask=%08X tid=%08X",n,unsigned(mask),unsigned(sceKernelGetThreadCpuAffinityMask(w.tid)),unsigned(w.tid));++n;}LOGR("[workload] active raster lanes=%u (fourth core optional; verify actual CPU IDs)",n+1);}
 ~RowPool(){stop.store(true,std::memory_order_release);for(unsigned i=0;i<n;i++){sceKernelSignalSema(workers[i].wake,1);sceKernelWaitThreadEnd(workers[i].tid,nullptr,nullptr);sceKernelDeleteThread(workers[i].tid);sceKernelDeleteSema(workers[i].wake);}if(done>=0)sceKernelDeleteSema(done);}
 template<class F> void Run(int lo,int hi,F&& f){if(lo>=hi)return;if(n==0||hi-lo<32){f(lo,hi);main_jobs.fetch_add(1,std::memory_order_relaxed);main_rows.fetch_add(hi-lo,std::memory_order_relaxed);return;}context=&f;task=[](void* p,int a,int b){(*static_cast<std::remove_reference_t<F>*>(p))(a,b);};end=hi;next.store(lo,std::memory_order_release);unsigned dispatched=0;for(unsigned i=0;i<n;i++)if(sceKernelSignalSema(workers[i].wake,1)>=0)++dispatched;Consume(nullptr);const auto join_start=sceKernelGetProcessTimeWide();if(dispatched&&sceKernelWaitSema(done,int(dispatched),nullptr)<0){LOGE("[workload] join failed; abort rather than race target");std::abort();}join_us+=sceKernelGetProcessTimeWide()-join_start;}
 void Report(){
  const unsigned mj=main_jobs.load(),mr=main_rows.load();
  LOGR("[workload] lane=0 chunks_delta=%u rows_delta=%u chunks_total=%u lanes=%u join_window_us=%llu",mj-last_jobs[0],mr-last_rows[0],mj,n+1,(unsigned long long)join_us);
  last_jobs[0]=mj;last_rows[0]=mr;join_us=0;
  for(unsigned i=0;i<n;i++){auto& w=workers[i];const unsigned j=w.jobs.load(),r=w.rows.load();
   LOGR("[workload] lane=%u actual_cpu=%u seen_cpu_mask=%x affinity=%08x chunks_delta=%u rows_delta=%u chunks_total=%u work_wall_us_total=%llu",i+1,w.cpu.load(),w.seen_cpus.load(),unsigned(sceKernelGetThreadCpuAffinityMask(w.tid)),j-last_jobs[i+1],r-last_rows[i+1],j,(unsigned long long)w.work_us.load());
   last_jobs[i+1]=j;last_rows[i+1]=r;
  }
 }
};
class RefBackend final:public Backend{
 SceUID fbmem=-1;uint32_t* fb=nullptr;unsigned slot=0;uint64_t draws=0,skips=0,clears=0,shown=0;unsigned bestBright=0;
 uint64_t visible_samples=0,visibility_reports=0; bool count_visibility=false;
 uint64_t rects=0,lastReport=0,lastShownTime=0,lastDraws=0,lastSkips=0,lastClears=0,lastReadOps=0,lastReadBytes=0,lastSmallReads=0,lastReadUs=0,lastLockUs=0; scarface::profile::FrameWindow frameWindow;
 // Render-thread-only interval counters: every draw has exactly one terminal outcome.
 enum Reject { CountLimit, Target, TextureInput, Assembly, TopologyLimit, VertexProgram, VertexLayout, VertexRange, RejectCount };
 uint64_t rejected[RejectCount]{}, formats[256]{}, linear_tex=0, swizzled_tex=0;
 uint64_t window_draws=0, window_gpu=0, window_flat=0, window_tri=0, texture_us=0, assembly_us=0, vertex_us=0, flat_us=0, native_us=0, triangle_us=0, present_copy_us=0, present_wait_us=0;
 void RejectDraw(Reject why){++skips;++rejected[why];}
 void ReportPaths(uint64_t frame){
   uint64_t drop=0;for(auto v:rejected)drop+=v;
   LOGR("[paths] frame=%llu draws=%llu gpu_handled=%llu cpu_flat=%llu cpu_tri=%llu skipped=%llu partition_ok=%u",(unsigned long long)frame,(unsigned long long)window_draws,(unsigned long long)window_gpu,(unsigned long long)window_flat,(unsigned long long)window_tri,(unsigned long long)drop,unsigned(window_draws==window_gpu+window_flat+window_tri+drop));
   LOGR("[reject] count=%llu target=%llu texture=%llu assemble=%llu topology_or_vertices=%llu vertex_program=%llu vertex_layout=%llu vertex_range=%llu",(unsigned long long)rejected[0],(unsigned long long)rejected[1],(unsigned long long)rejected[2],(unsigned long long)rejected[3],(unsigned long long)rejected[4],(unsigned long long)rejected[5],(unsigned long long)rejected[6],(unsigned long long)rejected[7]);
   LOGR("[path_us] texture=%llu assemble=%llu vertices=%llu cpu_flat=%llu gxm_attempt=%llu cpu_tri=%llu present_copy=%llu present_wait=%llu",(unsigned long long)texture_us,(unsigned long long)assembly_us,(unsigned long long)vertex_us,(unsigned long long)flat_us,(unsigned long long)native_us,(unsigned long long)triangle_us,(unsigned long long)present_copy_us,(unsigned long long)present_wait_us);
   LOGR("[tex_cache] hits_total=%llu misses_total=%llu compare_bytes_total=%llu snapshot_bytes=%u",(unsigned long long)tex_hits,(unsigned long long)tex_misses,(unsigned long long)tex_compare_bytes,unsigned(tex_snapshot.size()));LOGR("[tex_layout] linear=%llu swizzled=%llu",(unsigned long long)linear_tex,(unsigned long long)swizzled_tex);for(unsigned i=0;i<256;++i)if(formats[i])LOGR("[tex_format] fmt=%02x requests=%llu",i,(unsigned long long)formats[i]);
   std::fill_n(rejected,RejectCount,0);std::fill_n(formats,256,0);linear_tex=swizzled_tex=0;window_draws=window_gpu=window_flat=window_tri=0;texture_us=assembly_us=vertex_us=flat_us=native_us=triangle_us=present_copy_us=present_wait_us=0;
 }
 struct PathTimer {uint64_t& out;uint64_t begin; explicit PathTimer(uint64_t& v):out(v),begin(sceKernelGetProcessTimeWide()){} ~PathTimer(){out+=sceKernelGetProcessTimeWide()-begin;}};
 NativeRaster native; RowPool pool; Assembled a;std::vector<Vertex> verts;std::vector<uint8_t> tex,tex_snapshot; TextureDesc tex_key{}; bool tex_valid=false; uint64_t tex_hits=0,tex_misses=0,tex_compare_bytes=0;std::array<uint32_t, W> xs{};
 bool Texture(const State& s,TextureDesc& d){if(!s.textures[0]){tex_valid=false;d.width=d.height=1;d.linear=false;tex.assign(4,255);return true;}if(!checked(s.textures[0],20)||!Describe(s.textures[0],d)||d.cube||d.depth!=1||d.width>2048||d.height>2048||!d.width||!d.height)return false;
  if(d.format<256)++formats[d.format];if(d.linear)++linear_tex;else ++swizzled_tex;
  const auto h=Format(d.format).host;if(h!=Host::BGRA8&&h!=Host::BC1&&h!=Host::BC2&&h!=Host::BC3){LOG_FIRST(16,"[reference_texture] unsupported format=%02x %ux%u",d.format,d.width,d.height);return false;}
  native.SyncRange(d.data,LevelSize(d,0));auto* src=checked(d.data,LevelSize(d,0));if(!src){LOG_FIRST(16,"[reference_texture] unmapped data=%08x bytes=%u",d.data,LevelSize(d,0));return false;}
  const size_t raw_size=LevelSize(d,0),decoded_size=size_t(d.width)*d.height*4;
  // A one-entry, byte-verified cache: no guest address alone can prove texture contents immutable.
  constexpr size_t snapshot_limit=1024*1024;
  const bool eligible=raw_size<=snapshot_limit&&decoded_size<=4*snapshot_limit;
  if(eligible&&tex_valid&&tex_key.data==d.data&&tex_key.width==d.width&&tex_key.height==d.height&&tex_key.pitch==d.pitch&&tex_key.format==d.format&&tex_key.linear==d.linear&&tex_snapshot.size()==raw_size&&tex.size()>=decoded_size){
    tex_compare_bytes+=raw_size;
    if(!memcmp(tex_snapshot.data(),src,raw_size)){++tex_hits;return true;}
  }
  ++tex_misses;tex_valid=false;
  if(h==Host::BC1||h==Host::BC2||h==Host::BC3){tex.resize(size_t(d.width)*d.height*4);if(h==Host::BC1)vk_tex::DecodeBC1ToRGBA8(src,tex.data(),d.width,d.height);else if(h==Host::BC2)vk_tex::DecodeBC2ToRGBA8(src,tex.data(),d.width,d.height);else vk_tex::DecodeBC3ToRGBA8(src,tex.data(),d.width,d.height);size_t j=0;for(;j+32<=tex.size();j+=32){auto px=vld4_u8(tex.data()+j);std::swap(px.val[0],px.val[2]);vst4_u8(tex.data()+j,px);}for(;j<tex.size();j+=4)std::swap(tex[j],tex[j+2]);}
  else{uint32_t pitch=0;const uint32_t* palette=nullptr;if(d.format==0x0b)return false;DecodeLevel(d,0,0,src,palette,tex,pitch);}if(tex.size()<decoded_size)return false;if(eligible){tex_snapshot.assign(src,src+raw_size);tex_key=d;tex_valid=true;}return true;}
 bool Flat(Image& dst,const DrawBlend& blend,const SolidCombiner& comb){
    if(count_visibility||blend.test||blend.mask!=0x01010101||a.indices.size()!=6||verts.empty())return false;
    if(blend.enabled&&(blend.src!=0x302||blend.dst!=0x303||blend.op!=0x8006))return false;
    scarface::Bounds box;
    if(!box.measure(verts,a.indices)||!box.rectangle(verts,a.indices))return false;
    const auto& first=verts[a.indices[0]].c;
    for(auto i:a.indices)if(verts[i].c!=first)return false;
    box.clip(dst.d.width,dst.d.height,0);
    if(box.l>=box.r||box.t>=box.b)return true;
    auto c=comb.Run(first);
    uint32_t color=(byte(c[3])<<24)|(byte(c[0])<<16)|(byte(c[1])<<8)|byte(c[2]);
    unsigned alpha=blend.enabled?color>>24:255;
    ++rects;
    if(!alpha)return true;
    pool.Run(box.t,box.b,[&](int lo,int hi){
        for(int y=lo;y<hi;y++){
            auto* line=row(dst,y);
            if(alpha==255){std::fill(line+box.l,line+box.r,color);continue;}
            int x=box.l;
            const auto weight=vdup_n_u8(255-alpha);
            for(;x+8<=box.r;x+=8){
                auto* bytes=reinterpret_cast<uint8_t*>(line+x);
                auto pixels=vld4_u8(bytes);
                for(unsigned k=0;k<4;k++){
                    auto src=vdupq_n_u16(((color>>(8*k))&255)*alpha+128);
                    auto sum=vmlal_u8(src,pixels.val[k],weight);
                    pixels.val[k]=vshrn_n_u16(vaddq_u16(sum,vshrq_n_u16(sum,8)),8);
                }
                vst4_u8(bytes,pixels);
            }
            for(;x<box.r;x++){
                unsigned out=0;
                for(unsigned k=0;k<32;k+=8)
                    out|=((((color>>k)&255)*alpha+((line[x]>>k)&255)*(255-alpha)+127)/255)<<k;
                line[x]=out;
            }
        }
    });
    return true;
 }
 void Triangle(Image& dst,const TextureDesc& td,const Vertex& A,const Vertex& B,const Vertex& C,const DrawBlend& blend,const SolidCombiner& comb,bool solid){float area=edge(A,B,C.x,C.y);if(!std::isfinite(area)||std::abs(area)<1e-6f)return;
  int x0=std::max(0,int(std::floor(std::min({A.x,B.x,C.x})))),y0=std::max(0,int(std::floor(std::min({A.y,B.y,C.y}))));int x1=std::min(int(dst.d.width)-1,int(std::ceil(std::max({A.x,B.x,C.x})))),y1=std::min(int(dst.d.height)-1,int(std::ceil(std::max({A.y,B.y,C.y}))));
  const bool flat=solid&&A.c==B.c&&A.c==C.c;const V4 flatColor=flat?comb.Run(A.c):V4{};float inv=1.f/area;std::atomic<uint64_t> samples{0};pool.Run(y0,y1+1,[&](int lo,int hi){uint64_t local=0;for(int y=lo;y<hi;y++){auto* out=row(dst,y);for(int x=x0;x<=x1;x++){float u=edge(B,C,x+.5f,y+.5f)*inv,v=edge(C,A,x+.5f,y+.5f)*inv,w=1-u-v;if(u<0||v<0||w<0)continue;float tx=A.u*u+B.u*v+C.u*w,ty=A.v*u+B.v*v+C.v*w;if(td.linear){tx/=td.width;ty/=td.height;}if(!std::isfinite(tx)||!std::isfinite(ty))continue;unsigned ix=unsigned(std::clamp(tx,0.f,0.999999f)*td.width),iy=unsigned(std::clamp(ty,0.f,0.999999f)*td.height);const uint8_t* px=&tex[(size_t(iy)*td.width+ix)*4];
  V4 color;if(solid){if(flat)color=flatColor;else{V4 vc;for(int j=0;j<4;++j)vc[j]=A.c[j]*u+B.c[j]*v+C.c[j]*w;color=comb.Run(vc);}}else{color={px[2]/255.f,px[1]/255.f,px[0]/255.f,px[3]/255.f};}if(count_visibility&&blend.Pass(byte(color[3])))++local;out[x]=blend.Apply(color,out[x]);}}if(local)samples.fetch_add(local,std::memory_order_relaxed);});if(count_visibility)visible_samples+=samples.load(std::memory_order_relaxed);
 }
public:
 ~RefBackend()override{native.FlushPending();if(fbmem>=0)sceKernelFreeMemBlock(fbmem);}
 bool Init(uint32_t w,uint32_t h)override{fbmem=sceKernelAllocMemBlock("scarface-display",SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,4u<<20,nullptr);void* p=nullptr;if(fbmem<0||sceKernelGetMemBlockBase(fbmem,&p)<0||!p){LOGE("[display] CDRAM allocation failed %08X",unsigned(fbmem));return false;}fb=static_cast<uint32_t*>(p);pool.Init();bool gxm=native.Init();LOGR("[renderer] native_gxm=%u fallback=reference_cpu",unsigned(gxm));std::fill_n(fb,W*H*2,0xff000000u);LOGR("[renderer=hybrid_gxm][GPU=conditional] guest=%ux%u display=960x544 CDRAM=4MiB screen-space solid combiner and blend state reference",w,h);return true;}
 void Clear(const State& s,uint32_t n,const uint8_t* rect,uint32_t flags,uint32_t color,float,uint32_t)override{++clears;if(!(flags&kClearTarget))return;native.FlushPending();Image i;if(!image(s.rt,i))return;uint32_t mask=0;if(flags&0x10)mask|=0xff;if(flags&0x20)mask|=0xff00;if(flags&0x40)mask|=0xff0000;if(flags&0x80)mask|=0xff000000;auto fill=[&](int l,int t,int r,int b){l=std::clamp(l,0,int(i.d.width));r=std::clamp(r,0,int(i.d.width));t=std::clamp(t,0,int(i.d.height));b=std::clamp(b,0,int(i.d.height));for(int y=t;y<b;y++){auto* p=row(i,y);if(mask==0xffffffffu)std::fill(p+l,p+std::max(l,r),color);else for(int x=l;x<r;x++)p[x]=(p[x]&~mask)|(color&mask);}};if(!rect||!n)fill(0,0,i.d.width,i.d.height);else for(unsigned j=0;j<std::min(n,128u);j++){int32_t q[4];memcpy(q,rect+j*16,16);fill(q[0],q[1],q[2],q[3]);}}
 void Draw(const State& s,uint32_t prim,uint32_t start,uint32_t count,const uint8_t* ip)override{++draws;++window_draws;Image dst;TextureDesc td;
  // Intentionally restrict to small screen-space passes; full 3D, depth and complex combiner states remain unsupported.
  // Keep a bounded reference path, but accept normal mesh-sized draws.
  if(count>65535){RejectDraw(CountLimit);return;}
  if(!image(s.rt,dst)){native.FlushPending();RejectDraw(Target);return;}native.SelectTarget(dst);
  {PathTimer t(texture_us);if(!Texture(s,td)){RejectDraw(TextureInput);return;}}
  {PathTimer t(assembly_us);if(!Assemble(s,prim,start,count,ip,a)){RejectDraw(Assembly);return;}}
  if(a.topology!=Topology::Triangles||a.vertices.empty()||a.vertex_count>65535){RejectDraw(TopologyLimit);return;}
#ifdef SCARFACE_CAPTURE_SHADERS
  scarface::capture::Draw(s,a,frames.load(),draws);
#endif
#ifdef SCARFACE_NATIVE_SOLID_PROFILE
  {PathTimer t(native_us);if(native.DrawSolidProfile(dst,s,a)){++window_gpu;return;}}
#endif
  {PathTimer timer(vertex_us);verts.resize(a.vertex_count);unsigned nr=__builtin_popcount(unsigned(a.regs));if(!nr||a.vertices.size()!=size_t(a.vertex_count)*nr*4){RejectDraw(VertexLayout);return;}for(unsigned k=0;k<a.vertex_count;k++){std::array<V4,16> in{};for(auto& v:in)v={0,0,0,1};in[3]={1,1,1,1};unsigned j=0;for(unsigned r=0;r<16;r++)if(a.regs&(1u<<r)){memcpy(in[r].data(),&a.vertices[(size_t(k)*nr+j++)*4],16);}V4 p,t,c;if(a.pretransformed){p=in[0];t=in[9];c=in[3];}else if(s.vs_handle&1){if(!vertex_program(s,in,p,t,c)){RejectDraw(VertexProgram);return;}}else{RejectDraw(VertexLayout);return;}if(!std::isfinite(p[0])||!std::isfinite(p[1])||std::abs(p[0])>8192||std::abs(p[1])>8192){RejectDraw(VertexRange);return;}verts[k]={p[0],p[1],t[0],t[1],c};}}
  count_visibility=s.simple[kMCountEnable/4]!=0;
  bool solid=!s.textures[0]&&!s.textures[1]&&!s.textures[2]&&!s.textures[3];SolidCombiner comb(s);DrawBlend blend(s);
  if(solid)LOG_FIRST(12,"[solid_combiner] ps=%08x count=%08x final=%08x/%08x blend=%u src=%x dst=%x mask=%08x",s.ps?s.ps->handle:0,s.ps?s.ps->def[53]:0,s.ps?s.ps->def[8]:0,s.ps?s.ps->def[9]:0,unsigned(blend.enabled),blend.src,blend.dst,blend.mask);
  bool handled=false;
  if(solid&&!native.Pending()){PathTimer t(flat_us);handled=Flat(dst,blend,comb);}
  if(handled)++window_flat;
  else{
    #ifndef SCARFACE_VIRTUAL_CPU_RASTER
    if(!count_visibility){PathTimer t(native_us);handled=native.Draw(dst,td,tex,verts,a,blend,comb,solid);}
#endif
    if(handled)++window_gpu;
    else{native.FlushPending();++window_tri;PathTimer t(triangle_us);for(size_t j=0;j+2<a.indices.size();j+=3){unsigned x=a.indices[j],y=a.indices[j+1],z=a.indices[j+2];if(x<verts.size()&&y<verts.size()&&z<verts.size())Triangle(dst,td,verts[x],verts[y],verts[z],blend,comb,solid);}}
  }
  LOG_FIRST(24,"[reference_draw] draw=%llu prim=%u vertices=%u tex=%ux%u fmt=%02x vs=%08x ps_approx=%u target=%ux%u",(unsigned long long)draws,prim,count,td.width,td.height,td.format,s.vs_handle,unsigned(s.ps!=nullptr),dst.d.width,dst.d.height);
 }
 void Copy(const Surface& a,const Surface& b,uint32_t n,uint32_t r,uint32_t p,float,float)override{native.FlushPending();CopySurfaceMemory(a,b,n,r,p);}
 void Present(const Surface& front)override{native.FlushPending();uint64_t f=++frames;Image i;if(!image(front,i))return;uint64_t copy_begin=sceKernelGetProcessTimeWide();uint32_t* p=fb+slot*W*H;for(unsigned x=0;x<W;x++)xs[x]=x*i.d.width/W;std::atomic<unsigned> total_nonblack{0},total_bright{0};pool.Run(0,H,[&](int lo,int hi){unsigned nonblack=0,bright=0;for(int y=lo;y<hi;y++){const uint32_t* src=row(i,y*i.d.height/H);for(unsigned x=0;x<W;x++){uint32_t c=src[xs[x]];nonblack+=((c&0xffffff)!=0);bright+=((c&255)>24||((c>>8)&255)>24||((c>>16)&255)>24);p[y*W+x]=0xff000000u|((c&255)<<16)|(c&0xff00)|((c>>16)&255);}}total_nonblack.fetch_add(nonblack,std::memory_order_relaxed);total_bright.fetch_add(bright,std::memory_order_relaxed);});unsigned nonblack=total_nonblack.load(),bright=total_bright.load();present_copy_us+=sceKernelGetProcessTimeWide()-copy_begin;
 SceDisplayFrameBuf b{};b.size=sizeof b;b.base=p;b.pitch=W;b.pixelformat=SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;b.width=W;b.height=H;int rc=sceDisplaySetFrameBuf(&b,SCE_DISPLAY_SETBUF_NEXTFRAME);if(rc>=0){++shown;{PathTimer t(present_wait_us);sceDisplayWaitVblankStart();}slot^=1;
 const uint64_t now=sceKernelGetProcessTimeWide();
 if(lastShownTime&&now>lastShownTime)frameWindow.Add(now-lastShownTime);
 lastShownTime=now;
 }
 if(f==1||f%30==0){auto now=sceKernelGetProcessTimeWide();
 const auto stat=frameWindow.Stats();auto& io=scarface::profile::io;
 const auto reads=io.reads.load(),bytes=io.bytes.load(),small=io.small.load(),rdus=io.read_us.load(),lkus=io.lock_us.load();
 const uint64_t elapsed=lastReport&&now>lastReport?now-lastReport:0;
 LOGR("[profile] frame=%llu shown=%llu time_us=%llu samples=%u mean_us=%llu p95_us=%llu p99_us=%llu max_us=%llu window_us=%llu draws_delta=%llu clears_delta=%llu skipped_draws_delta=%llu read_ops_delta=%llu read_bytes_delta=%llu small_reads_delta=%llu io_read_wall_us_delta=%llu io_lock_wall_us_delta=%llu",
 (unsigned long long)f,(unsigned long long)shown,(unsigned long long)now,unsigned(stat.samples),(unsigned long long)stat.mean,(unsigned long long)stat.p95,(unsigned long long)stat.p99,(unsigned long long)stat.max,(unsigned long long)elapsed,(unsigned long long)(draws-lastDraws),(unsigned long long)(clears-lastClears),(unsigned long long)(skips-lastSkips),(unsigned long long)(reads-lastReadOps),(unsigned long long)(bytes-lastReadBytes),(unsigned long long)(small-lastSmallReads),(unsigned long long)(rdus-lastReadUs),(unsigned long long)(lkus-lastLockUs));
 lastDraws=draws;lastClears=clears;lastSkips=skips;lastReadOps=reads;lastReadBytes=bytes;lastSmallReads=small;lastReadUs=rdus;lastLockUs=lkus;
 if(lastReport&&now>lastReport)LOGR("[perf] frame=%llu fps_x100=%u flat_rects=%llu",(unsigned long long)f,unsigned((f==30?29ull:30ull)*100000000ull/(now-lastReport)),(unsigned long long)rects);
 lastReport=now;pool.Report();native.Report();ReportPaths(f);}if(f==1||f%30==0)LOGR("[display] frame=%llu rc=%08X nonblack=%u draws=%llu skipped=%llu clears=%llu shown=%llu",(unsigned long long)f,unsigned(rc),nonblack,(unsigned long long)draws,(unsigned long long)skips,(unsigned long long)clears,(unsigned long long)shown);
 if(rc>=0&&bright>bestBright+500){bestBright=bright;FILE* fp=fopen("ux0:data/ScarfaceVita/logs/b020-frame.rgba","wb");if(fp){fwrite(p,4,W*H,fp);fclose(fp);LOGR("[display] captured actual framebuffer with %u bright pixels",bright);}}
 }
 // Approximate coverage until depth/stencil are implemented; never leave the report pending.
 void ClearReport()override{visible_samples=0;}
 void GetReport(uint32_t report)override{
  native.FlushPending();
  if(!checked(report,16)){LOG_FIRST(16,"[visibility] invalid report=%08x",report);return;}
  kernel::W32(report,uint32_t(shown));kernel::W32(report+4,0);
  kernel::W32(report+8,uint32_t(std::min<uint64_t>(visible_samples,0xffffffffull)));
  std::atomic_thread_fence(std::memory_order_release);kernel::W32(report+12,0);
  LOG_FIRST(24,"[visibility] report=%08x covered_samples=%llu depth_approx=1",report,(unsigned long long)visible_samples);
  ++visibility_reports;visible_samples=0;
 }
 void Sync(uint32_t,uint32_t)override{native.FlushPending();}
 void SyncLate(uint32_t)override{native.FlushPending();}
 void Flush()override{native.FlushPending();}
 uint32_t Fence()override{native.FlushPending();return Backend::Fence();}
 void WaitFence(uint32_t)override{native.FlushPending();}
 bool Busy(uint32_t)override{native.FlushPending();return false;}
 void WaitResource(uint32_t)override{native.FlushPending();}
 void SetGamma(const uint8_t*)override{}
};
} // namespace
std::unique_ptr<Backend> CreateBackend(){return std::make_unique<RefBackend>();}
uint64_t HeadlessFrames(){return frames.load();}
} // namespace gpu
