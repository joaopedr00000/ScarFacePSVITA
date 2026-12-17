// Optional private GXP profile. Included inside NativeRaster; no game data is committed.
 SceGxmVertexProgram* solid_vs=nullptr; SceGxmFragmentProgram* solid_fs=nullptr;
 bool solid_attempted=false; uint64_t solid_draws=0;
 bool InitSolid(){
  if(solid_attempted)return solid_vs&&solid_fs;
  solid_attempted=true;
  using namespace scarface::native_solid_data;
  auto* vp=reinterpret_cast<const SceGxmProgram*>(vs_bytes);
  auto* fp=reinterpret_cast<const SceGxmProgram*>(fs_bytes);
  SceGxmShaderPatcherId vi{},fi{};
  if(sceGxmProgramCheck(vp)<0||sceGxmProgramCheck(fp)<0||
     sceGxmShaderPatcherRegisterProgram(patch,vp,&vi)<0||sceGxmShaderPatcherRegisterProgram(patch,fp,&fi)<0)return false;
  SceGxmVertexAttribute attrs[2]{};
  for(unsigned i=0;i<2;i++){
   auto* p=sceGxmProgramFindParameterByName(vp,i?"v3":"v0");if(!p)return false;
   attrs[i].streamIndex=0;attrs[i].offset=i*16;attrs[i].format=SCE_GXM_ATTRIBUTE_FORMAT_F32;
   attrs[i].componentCount=4;attrs[i].regIndex=sceGxmProgramParameterGetResourceIndex(p);
  }
  SceGxmVertexStream stream{32,SCE_GXM_INDEX_SOURCE_INDEX_16BIT};
  if(sceGxmShaderPatcherCreateVertexProgram(patch,vi,attrs,2,&stream,1,&solid_vs)<0)return false;
  auto blend=Opaque();blend.colorFunc=blend.alphaFunc=SCE_GXM_BLEND_FUNC_ADD;
  blend.colorSrc=blend.alphaSrc=SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
  blend.colorDst=blend.alphaDst=SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  if(sceGxmShaderPatcherCreateFragmentProgram(patch,fi,SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,SCE_GXM_MULTISAMPLE_NONE,&blend,vp,&solid_fs)<0)return false;
  LOGR("[native_solid] GXP pair linked");return true;
 }
 bool DrawSolidProfile(Image& dst,const State& s,const Assembled& a){
  using namespace scarface::native_solid_data;
  if(!ok||!s.vs||!s.ps||s.vs->program.size()!=sizeof(vs_tokens)/4||
     std::memcmp(s.vs->program.data(),vs_tokens,sizeof(vs_tokens))||std::memcmp(s.ps->def,ps_tokens,sizeof(ps_tokens)))return false;
#ifdef SCARFACE_NATIVE_SOLID_TEST_LIMIT
  if(solid_draws>=SCARFACE_NATIVE_SOLID_TEST_LIMIT)return false;
#endif
  // Restricted equivalence: no fog, full viewport, clip W=1 and standard viewport constants.
  if(a.regs!=9||a.pretransformed||a.vertex_count!=6||a.indices.size()!=6||a.vertices.size()!=48||
     s.viewport.x||s.viewport.y||s.viewport.w!=dst.d.width||s.viewport.h!=dst.d.height||
     dst.d.width>W||dst.d.height>H||s.rs[kRsFogEnable]||s.rs[kRsStencilEnable]||s.rs[kRsCullMode]||
     s.rs[kRsFillMode]!=0x1b02||s.rs[kRsLogicOp]||s.scissor_count||
     s.simple[kMCountEnable/4]||s.simple[kMAlphaTestEnable/4]||s.simple[kMZWriteEnable/4]||
     s.simple[kMZFunc/4]!=0x207||s.simple[kMColorWriteEnable/4]!=0x01010101||
     !s.simple[kMBlendEnable/4]||s.simple[kMSrcBlend/4]!=0x302||s.simple[kMDestBlend/4]!=0x303||
     s.simple[kMBlendOp/4]!=0x8006||
     std::any_of(s.textures.begin(),s.textures.end(),[](uint32_t t){return t!=0;})){
      LOG_FIRST(4,"[native_solid] matched code; unsupported state scissor=%u dims=%ux%u",s.scissor_count,dst.d.width,dst.d.height);return false;
  }
  const auto& scale=s.vsc[58];const auto& offset=s.vsc[59];
  if(scale!=V4{dst.d.width*.5f,-(dst.d.height*.5f),s.zscale,0}||
     offset!=V4{dst.d.width*.5f,dst.d.height*.5f,0,0}||
     s.vsc[113]!=V4{0,0,0,1}||s.vsc[151]!=V4{1,1,1,1}){LOG_FIRST(4,"[native_solid] viewport/constant guard declined");return false;}
  for(unsigned r=110;r<=113;r++)for(float f:s.vsc[r])if(!std::isfinite(f))return false;
  for(unsigned i=0;i<6;i++){
   if(a.indices[i]>=6)return false;
   const float* v=a.vertices.data()+i*8;
   for(unsigned j=0;j<8;j++)if(!std::isfinite(v[j])||(j>=4&&(v[j]<0||v[j]>1)))return false;
   if(v[3]!=1)return false;
   float z=0;for(unsigned j=0;j<4;j++)z+=v[j]*s.vsc[112][j];
   if(z<0||z>1)return false;
  }
  if(!InitSolid()){LOG_FIRST(4,"[native_solid] GXP init failed");return false;}
  FlushPending();
  auto* copy=Program(true,Opaque());if(!copy)return false;
  auto* bp=static_cast<uint32_t*>(vita2d_texture_get_datap(base));const unsigned bs=vita2d_texture_get_stride(base)/4;
  for(unsigned y=0;y<dst.d.height;y++)Convert(bp+y*bs,row(dst,y),dst.d.width);
  if(!Begin())return false;
  if(!Blit(base,dst.d.width,dst.d.height,float(dst.d.width)/W,float(dst.d.height)/H,copy)){End();return false;}
  sceGxmSetViewport(ctx,dst.d.width*.5f,dst.d.width*.5f,dst.d.height*.5f,ySign*dst.d.height*.5f,.5f,.5f);
  sceGxmSetVertexProgram(ctx,solid_vs);sceGxmSetFragmentProgram(ctx,solid_fs);
  void* ub=nullptr;
  bool success=sceGxmReserveVertexDefaultUniformBuffer(ctx,&ub)>=0;
  auto* vp=reinterpret_cast<const SceGxmProgram*>(vs_bytes);
  const char* names[]={"c110","c111","c112","c113"};
  for(unsigned i=0;success&&i<4;i++){auto* p=sceGxmProgramFindParameterByName(vp,names[i]);success=p&&sceGxmSetUniformDataF(ub,p,0,4,s.vsc[i+110].data())>=0;}
  auto* v=static_cast<float*>(vita2d_pool_memalign(a.vertices.size()*4,16));
  auto* ix=static_cast<uint16_t*>(vita2d_pool_memalign(a.indices.size()*2,16));
  if(!v||!ix)success=false;
  if(success){
   std::memcpy(v,a.vertices.data(),a.vertices.size()*4);for(unsigned i=0;i<6;i++)ix[i]=uint16_t(a.indices[i]);
   success=sceGxmSetVertexStream(ctx,0,v)>=0&&sceGxmDraw(ctx,SCE_GXM_PRIMITIVE_TRIANGLES,SCE_GXM_INDEX_FORMAT_U16,ix,6)>=0;
  }
  if(!End()||!success)return false;
  auto* rp=static_cast<const uint32_t*>(vita2d_texture_get_datap(target));const unsigned rs=vita2d_texture_get_stride(target)/4;
  for(unsigned y=0;y<dst.d.height;y++)Convert(row(dst,y),rp+y*rs,dst.d.width);
  ++solid_draws;++gpu;gpu_indices+=6;++gpu_chunks;
  LOG_FIRST(12,"[native_solid] GXP draw=%llu vertices=6 CPU_vertex_interpreter=0",(unsigned long long)solid_draws);
  return true;
 }
