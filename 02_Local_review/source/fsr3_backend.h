#pragma once
// FidelityFX SDK 1.1.4 or 2.4.0, Vulkan upscaler only. No swapchain interception or FG.
#include <array>
#include <string>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cwchar>
#include <vulkan/vulkan.h>
#include "dlss_backend.h"
#ifdef BOXPLORER_FSR3
#ifdef BOXPLORER_FSR3_LEGACY
#include <ffx_api/vk/ffx_api_vk.h>
#include <ffx_api/ffx_upscale.h>
#include "fsr314_luma_patch.h"
#include <atomic>
#include <cstring>
#else
#include <api/include/vk/ffx_api_vk.h>
#include <upscalers/include/ffx_upscale.h>
#endif
#endif
namespace FSR3 {
#ifdef BOXPLORER_FSR3_LEGACY
inline constexpr const char* providerVersion="3.1.4";
inline constexpr const char* probeName="FSR3.1.4";
#else
inline constexpr const char* providerVersion="3.1.6";
inline constexpr const char* probeName="FSR3.1.6 (PROBE)";
#endif
inline double scale(const std::string& mode) {
 if(mode=="native")return 1.; if(mode=="quality")return 2./3.;
 if(mode=="balanced")return 1./1.7; if(mode=="performance")return .5;
 if(mode=="ultraperformance")return 1./3.; throw std::runtime_error("Invalid FSR3 mode");
}
struct Backend {
 inline static std::atomic<unsigned> nearWarnings{0};
 inline static bool dedupNear=false;
 void limitNearWarning(){nearWarnings.store(0);dedupNear=true;}
 unsigned nearWarningCount() const {return nearWarnings.load();}
 bool ready=false;
 std::array<unsigned,2> frames{};
#ifdef BOXPLORER_FSR3
 struct EyeContext {
  ffxContext ctx=nullptr;
  int32_t jitterPhases=0;
  ffxCreateBackendVKDesc vk{};
  ffxCreateContextDescUpscale desc{};
#ifndef BOXPLORER_FSR3_LEGACY
  ffxCreateContextDescUpscaleVersion api{};
#endif
  ffxOverrideVersion version{};
 };
 std::array<EyeContext,2> eyes{};
#ifdef BOXPLORER_FSR3_LEGACY
 // Use the proc-address callback officially accepted by the Vulkan FFX backend.
 // Forward all calls unchanged except creation of the two audited modules.
 inline static std::atomic<unsigned> lumaModulesPatched{0};
 static VKAPI_ATTR VkResult VKAPI_CALL createShaderModulePatched(VkDevice device,
     const VkShaderModuleCreateInfo* info,const VkAllocationCallbacks* allocator,VkShaderModule* module) {
  auto real=reinterpret_cast<PFN_vkCreateShaderModule>(vkGetDeviceProcAddr(device,"vkCreateShaderModule"));
  if(!real)return VK_ERROR_INITIALIZATION_FAILED;
  if(!info||!info->pCode||info->codeSize%sizeof(uint32_t)!=0)return real(device,info,allocator,module);
  const size_t count=info->codeSize/sizeof(uint32_t);
  const size_t index=FSR314LumaPatch::locate(info->pCode,count);
  if(!index)return real(device,info,allocator,module);
  try {
   std::vector<uint32_t> code(info->pCode,info->pCode+count);
   code[index]=FSR314LumaPatch::rgba16f;
   VkShaderModuleCreateInfo corrected=*info;corrected.pCode=code.data();
   const VkResult result=real(device,&corrected,allocator,module);
   if(result==VK_SUCCESS){++lumaModulesPatched;std::cout<<"[FSR314 luma fix] patched audited shader: Rgba8 -> Rgba16f, words="<<count<<", operand="<<index<<std::endl;}
   return result;
  }catch(...){return VK_ERROR_OUT_OF_HOST_MEMORY;}
 }
 static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL getDeviceProcAddrPatched(VkDevice device,const char* name){
  auto real=vkGetDeviceProcAddr(device,name);
  if(real&&name&&std::strcmp(name,"vkCreateShaderModule")==0)return reinterpret_cast<PFN_vkVoidFunction>(&createShaderModulePatched);
  return real;
 }
#endif

 static void message(uint32_t type,const wchar_t* msg) { if(msg&&dedupNear&&type==1&&std::wcscmp(msg,L"cameraNear value is very low which may result in depth separation artefacting")==0){if(nearWarnings.fetch_add(1)>0)return;} if(msg)std::wcerr<<L"[FSR3 "<<type<<L"] "<<msg<<L'\n'; }
 static void trace(const std::string& msg){std::cout<<"[FSR3 init] "<<msg<<std::endl;}
 static void check(ffxReturnCode_t r,const char* op) {if(r!=FFX_API_RETURN_OK)throw std::runtime_error(std::string(op)+" FFX return "+std::to_string(r));}
 void init(VkPhysicalDevice physical,VkDevice device,const std::array<DLSS::Size,2>& input,const std::array<DLSS::Size,2>& output) {
  // SDK 1.1.4 interprets query.device as ID3D12Device*. For Vulkan pass null.
  void* queryDevice=nullptr;
#ifdef BOXPLORER_FSR3_LEGACY
  lumaModulesPatched.store(0);
#endif
#ifndef BOXPLORER_FSR3_LEGACY
  VkDeviceContext dc{device,physical,vkGetDeviceProcAddr};
  queryDevice=&dc;
#endif
  uint64_t count=0;
  ffxQueryDescGetVersions q{};q.header.type=FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;q.createDescType=FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;q.device=queryDevice;q.outputCount=&count;
  trace("before query versions count");
  check(ffxQuery(nullptr,&q.header),"FSR3 query versions count");
  trace("after query versions count="+std::to_string(count));
  if(count==0||count>256)throw std::runtime_error("FSR3 no valid provider list");
  std::vector<uint64_t> ids(size_t(count),0);std::vector<const char*> names(size_t(count),nullptr);
  q.versionIds=ids.data();q.versionNames=names.data();trace("before query version list");check(ffxQuery(nullptr,&q.header),"FSR3 query versions");trace("after query version list count="+std::to_string(count));
  uint64_t selected=0;for(size_t i=0;i<std::min<size_t>(count,ids.size());++i){std::string name=names[i]?names[i]:"";std::cout<<"FFX provider "<<name<<" id="<<ids[i]<<std::endl;if(name==providerVersion)selected=ids[i];}
  if(!selected)throw std::runtime_error(std::string("FSR ")+providerVersion+" provider not available; no automatic fallback");
  for(int i=0;i<2;++i){auto& e=eyes[i];e.vk.header.type=FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
#ifdef BOXPLORER_FSR3_LEGACY
   e.vk.vkDevice=device;e.vk.vkPhysicalDevice=physical;e.vk.vkDeviceProcAddr=getDeviceProcAddrPatched;
#else
   e.vk.deviceContext=dc;
   e.api.header.type=FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;e.api.version=FFX_UPSCALER_VERSION;
#endif
   e.version.header.type=FFX_API_DESC_TYPE_OVERRIDE_VERSION;e.version.versionId=selected;
   e.desc.header.type=FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;e.desc.flags=FFX_UPSCALE_ENABLE_AUTO_EXPOSURE|FFX_UPSCALE_ENABLE_DEBUG_CHECKING;e.desc.fpMessage=message;
   e.desc.maxRenderSize={input[i].w,input[i].h};e.desc.maxUpscaleSize={output[i].w,output[i].h};
   e.desc.header.pNext=&e.vk.header;
#ifdef BOXPLORER_FSR3_LEGACY
   e.vk.header.pNext=&e.version.header;
#else
   e.vk.header.pNext=&e.api.header;e.api.header.pNext=&e.version.header;
#endif
   trace("eye "+std::to_string(i)+" before ffxCreateContext");
   check(ffxCreateContext(&e.ctx,&e.desc.header,nullptr),"FSR3 create context");
   trace("eye "+std::to_string(i)+" after ffxCreateContext");
   if(!e.ctx)throw std::runtime_error("FSR3 returned a null context");
   trace("eye "+std::to_string(i)+" before query actual provider");
   ffxQueryGetProviderVersion actual{};actual.header.type=FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;check(ffxQuery(&e.ctx,&actual.header),"FSR3 query actual provider");
   if(actual.versionId!=selected||!actual.versionName||std::string(actual.versionName)!=providerVersion)throw std::runtime_error("FSR3 wrong actual provider");
   trace("eye "+std::to_string(i)+" actual provider verified; before query jitter phases");
   ffxQueryDescUpscaleGetJitterPhaseCount phase{};phase.header.type=FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT;phase.renderWidth=input[i].w;phase.displayWidth=output[i].w;phase.pOutPhaseCount=&e.jitterPhases;
   check(ffxQuery(&e.ctx,&phase.header),"FSR3 jitter phase count");if(e.jitterPhases<=0)throw std::runtime_error("Invalid FSR3 jitter count");
   std::cout<<"FSR3 jitter phases="<<e.jitterPhases<<std::endl;
   std::cout<<"FSR3 eye "<<i<<": provider="<<actual.versionName<<" "<<input[i].w<<"x"<<input[i].h<<" -> "<<output[i].w<<"x"<<output[i].h<<std::endl;
  }
  if(eyes[0].ctx==eyes[1].ctx)throw std::runtime_error("FSR3 shared stereo history");
#ifdef BOXPLORER_FSR3_LEGACY
  const auto patched=lumaModulesPatched.load();
  std::cout<<"[FSR314 luma fix] modules patched="<<patched<<std::endl;
  if(!patched)throw std::runtime_error("FSR314 luma fix: no audited shader matched; refusing unverified render");
#endif
  ready=true;
 }
 std::array<float,2> jitter(int i,unsigned index) {
  auto& e=eyes[i];std::array<float,2> v{};ffxQueryDescUpscaleGetJitterOffset q{};q.header.type=FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET;q.index=int32_t(index%unsigned(e.jitterPhases));q.phaseCount=e.jitterPhases;q.pOutX=&v[0];q.pOutY=&v[1];check(ffxQuery(&e.ctx,&q.header),"FSR3 jitter offset");return v;
 }
 static FfxApiResource resource(const DLSS::Image& image,uint32_t state) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};ci.imageType=VK_IMAGE_TYPE_2D;ci.format=image.format;ci.extent={image.w,image.h,1};ci.arrayLayers=ci.mipLevels=1;ci.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  return ffxApiGetResourceVK(reinterpret_cast<void*>(image.image),ffxApiGetImageResourceDescriptionVK(image.image,ci,0),state);
 }
 void dispatch(int i,VkCommandBuffer cmd,const DLSS::Image& color,const DLSS::Image& depth,const DLSS::Image& motion,const DLSS::Image& output,float jx,float jy,bool reset,float dt,float fovy,float sharp) {
  auto& e=eyes[i];if(!ready||!e.ctx)throw std::runtime_error("FSR3 not initialized");
  ffxDispatchDescUpscale d{};d.header.type=FFX_API_DISPATCH_DESC_TYPE_UPSCALE;d.commandList=reinterpret_cast<void*>(cmd);
  d.color=resource(color,FFX_API_RESOURCE_STATE_COMPUTE_READ);d.depth=resource(depth,FFX_API_RESOURCE_STATE_COMPUTE_READ);d.motionVectors=resource(motion,FFX_API_RESOURCE_STATE_COMPUTE_READ);d.output=resource(output,FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
  d.jitterOffset={jx,jy};d.motionVectorScale={1.f,1.f};d.renderSize={color.w,color.h};d.upscaleSize={output.w,output.h};d.enableSharpening=sharp>0;d.sharpness=sharp;d.frameTimeDelta=dt;d.preExposure=1.f;d.reset=reset;
  // Match temporal.comp: finite normal Z, near/far expressed in view-space metres.
  d.cameraNear=.001f;d.cameraFar=10000.f;d.cameraFovAngleVertical=fovy;d.viewSpaceToMetersFactor=1.f;
  check(ffxDispatch(&e.ctx,&d.header),"FSR3 dispatch");++frames[i];
 }
 template<class Log> bool shutdown(Log log) noexcept {
  bool ok=true;for(int i=0;i<2;++i){auto& e=eyes[i];if(e.ctx){auto r=ffxDestroyContext(&e.ctx,nullptr);log("FSR3 DestroyContext eye "+std::to_string(i)+" result "+std::to_string(r));ok&=r==FFX_API_RETURN_OK;e.ctx=nullptr;}}ready=false;return ok;
 }
#else
 std::array<float,2> jitter(int,unsigned){throw std::runtime_error("Build lacks FSR3 SDK");}
 void init(VkPhysicalDevice,VkDevice,const std::array<DLSS::Size,2>&,const std::array<DLSS::Size,2>&){throw std::runtime_error("Build lacks FSR3 SDK");}
 void dispatch(int,VkCommandBuffer,const DLSS::Image&,const DLSS::Image&,const DLSS::Image&,const DLSS::Image&,float,float,bool,float,float,float){throw std::runtime_error("Build lacks FSR3 SDK");}
 template<class Log> bool shutdown(Log) noexcept{return true;}
#endif
};
}
