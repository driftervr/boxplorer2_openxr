#pragma once
// Optional direct NVIDIA NGX Vulkan integration. The OpenXR runtime continues
// to own Vulkan instance/device creation; no replacement Vulkan loader.
#include <vulkan/vulkan.h>
#include <array>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
#include <functional>
#include <mutex>
#ifdef BOXPLORER_NGX
#include <nvsdk_ngx_helpers_vk.h>
#include <nvsdk_ngx_helpers.h>
#endif
namespace DLSS {
struct Size {uint32_t w=0,h=0;};
struct Image {VkImage image;VkImageView view;VkFormat format;uint32_t w,h;};
struct Error:std::runtime_error{using std::runtime_error::runtime_error;};
inline float halton(unsigned i,unsigned b){float f=1,r=0;while(i){f/=b;r+=f*(i%b);i/=b;}return r;}
struct Backend {
 bool requested=false,ready=false,verbose=false;
 std::string mode="quality",preset="auto";
 std::array<Size,2> sizes{},minSizes{};
#ifdef BOXPLORER_NGX
 bool initialized=false,capable=false;VkDevice device=VK_NULL_HANDLE;
 NVSDK_NGX_Parameter* caps=nullptr;
 std::array<NVSDK_NGX_Parameter*,2> params{};
 std::array<NVSDK_NGX_Handle*,2> handles{};
 std::wstring logPath;
 NVSDK_NGX_FeatureCommonInfo commonInfo{};
 static void NVSDK_CONV logCallback(const char* message,NVSDK_NGX_Logging_Level level,NVSDK_NGX_Feature feature){try{static std::mutex m;std::lock_guard<std::mutex> lock(m);std::cerr<<"[NGX "<<int(level)<<"/"<<int(feature)<<"] "<<(message?message:"")<<std::endl;}catch(...){}}

 std::vector<std::string> instNames,devNames;
 static constexpr const char* project="57c9a0e9-86f0-4fb9-8be8-8ba53d40f51f";
 NVSDK_NGX_FeatureDiscoveryInfo discovery() const {NVSDK_NGX_FeatureDiscoveryInfo d{};d.SDKVersion=NVSDK_NGX_Version_API;d.FeatureID=NVSDK_NGX_Feature_SuperSampling;d.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;d.Identifier.v.ProjectDesc={project,NVSDK_NGX_ENGINE_TYPE_CUSTOM,"Boxplorer2-12"};d.ApplicationDataPath=logPath.c_str();return d;}
 static bool check(NVSDK_NGX_Result r,const char* name){if(NVSDK_NGX_FAILED(r)){std::cerr<<"DLSS "<<name<<" failed: 0x"<<std::hex<<uint32_t(r)<<std::dec<<std::endl;return false;}return true;}
 NVSDK_NGX_PerfQuality_Value quality() const {if(mode=="dlaa")return NVSDK_NGX_PerfQuality_Value_DLAA;if(mode=="balanced")return NVSDK_NGX_PerfQuality_Value_Balanced;if(mode=="performance")return NVSDK_NGX_PerfQuality_Value_MaxPerf;if(mode=="ultraperformance")return NVSDK_NGX_PerfQuality_Value_UltraPerformance;return NVSDK_NGX_PerfQuality_Value_MaxQuality;}
 unsigned hint() const {if(preset=="j")return NVSDK_NGX_DLSS_Hint_Render_Preset_J;if(preset=="k")return NVSDK_NGX_DLSS_Hint_Render_Preset_K;if(preset=="l")return NVSDK_NGX_DLSS_Hint_Render_Preset_L;if(preset=="m")return NVSDK_NGX_DLSS_Hint_Render_Preset_M;return NVSDK_NGX_DLSS_Hint_Render_Preset_Default;}
 static bool collect(uint32_t n,const VkExtensionProperties* need,const std::vector<VkExtensionProperties>& available,std::vector<std::string>& names,std::vector<const char*>& out){names.clear();out.clear();for(uint32_t i=0;i<n;++i){const char* x=need[i].extensionName;if(std::none_of(available.begin(),available.end(),[&](const auto& a){return std::strcmp(a.extensionName,x)==0;})){std::cerr<<"DLSS missing Vulkan extension: "<<x<<std::endl;return false;}if(std::find(names.begin(),names.end(),x)==names.end())names.emplace_back(x);}for(auto& x:names)out.push_back(x.c_str());return true;}
 bool instanceExtensions(const std::filesystem::path& assets,std::vector<const char*>& out){if(!requested)return false;std::error_code ec;auto dir=assets/"ngx_logs";std::filesystem::create_directories(dir,ec);if(ec)return false;logPath=dir.wstring();auto d=discovery();uint32_t n=0;VkExtensionProperties* ext=nullptr;if(!check(NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&d,&n,&ext),"instance requirements"))return false;uint32_t a=0;if(vkEnumerateInstanceExtensionProperties(nullptr,&a,nullptr)!=VK_SUCCESS)return false;std::vector<VkExtensionProperties> available(a);if(vkEnumerateInstanceExtensionProperties(nullptr,&a,available.data())!=VK_SUCCESS)return false;return collect(n,ext,available,instNames,out);}
 bool deviceExtensions(VkInstance instance,VkPhysicalDevice physical,std::vector<const char*>& out){if(!requested)return false;auto d=discovery();uint32_t n=0;VkExtensionProperties* ext=nullptr;if(!check(NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(instance,physical,&d,&n,&ext),"device requirements"))return false;uint32_t a=0;if(vkEnumerateDeviceExtensionProperties(physical,nullptr,&a,nullptr)!=VK_SUCCESS)return false;std::vector<VkExtensionProperties> available(a);if(vkEnumerateDeviceExtensionProperties(physical,nullptr,&a,available.data())!=VK_SUCCESS)return false;return collect(n,ext,available,devNames,out);}
 bool init(VkInstance i,VkPhysicalDevice p,VkDevice d){if(!requested)return false;if(initialized)return capable;device=d;commonInfo.LoggingInfo.LoggingCallback=verbose?logCallback:nullptr;commonInfo.LoggingInfo.MinimumLoggingLevel=verbose?NVSDK_NGX_LOGGING_LEVEL_VERBOSE:NVSDK_NGX_LOGGING_LEVEL_ON;if(!check(NVSDK_NGX_VULKAN_Init_with_ProjectID(project,NVSDK_NGX_ENGINE_TYPE_CUSTOM,"Boxplorer2-12",logPath.c_str(),i,p,d,vkGetInstanceProcAddr,vkGetDeviceProcAddr,&commonInfo),"init"))return false;initialized=true;if(!check(NVSDK_NGX_VULKAN_GetCapabilityParameters(&caps),"capability parameters"))return false;int supported=0;if(!check(NVSDK_NGX_Parameter_GetI(caps,NVSDK_NGX_Parameter_SuperSampling_Available,&supported),"availability")||!supported)return false;capable=true;return true;}
 bool size(int eye,uint32_t w,uint32_t h){uint32_t rw=0,rh=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;if(!check(NGX_DLSS_GET_OPTIMAL_SETTINGS(caps,w,h,quality(),&rw,&rh,&maxw,&maxh,&minw,&minh,&sharp),"optimal settings"))return false;if(!rw||!rh||rw>w||rh>h||(mode=="dlaa"&&(rw!=w||rh!=h)))return false;sizes[eye]={rw,rh};minSizes[eye]={(minw&&minw<=rw)?minw:rw,(minh&&minh<=rh)?minh:rh};return true;}
 bool create(int eye,VkCommandBuffer cmd,uint32_t w,uint32_t h){if(!check(NVSDK_NGX_VULKAN_AllocateParameters(&params[eye]),"allocate parameters"))return false;auto* p=params[eye];for(auto k:{NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance})NVSDK_NGX_Parameter_SetUI(p,k,hint());NVSDK_NGX_DLSS_Create_Params c{};c.Feature={sizes[eye].w,sizes[eye].h,w,h,quality()};c.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;return check(NGX_VULKAN_CREATE_DLSS_EXT1(device,cmd,1,1,&handles[eye],p,&c),"create feature");}
 static NVSDK_NGX_Resource_VK resource(const Image& im,bool write){return NVSDK_NGX_Create_ImageView_Resource_VK(im.view,im.image,{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1},im.format,im.w,im.h,write);}
 bool evaluate(int eye,VkCommandBuffer cmd,const Image& color,const Image& depth,const Image& motion,const Image& output,float jx,float jy,bool reset,float ms,uint32_t renderW,uint32_t renderH){auto c=resource(color,false),d=resource(depth,false),m=resource(motion,false),o=resource(output,true);NVSDK_NGX_VK_DLSS_Eval_Params e{};e.Feature.pInColor=&c;e.Feature.pInOutput=&o;e.pInDepth=&d;e.pInMotionVectors=&m;e.InJitterOffsetX=jx;e.InJitterOffsetY=jy;e.InRenderSubrectDimensions={renderW,renderH};e.InReset=reset?1:0;e.InMVScaleX=e.InMVScaleY=1.;e.InPreExposure=e.InExposureScale=1.;e.InFrameTimeDeltaInMsec=ms;return check(NGX_VULKAN_EVALUATE_DLSS_EXT(cmd,handles[eye],params[eye],&e),"evaluate");}
 bool modeSupported(const std::string& candidate,const std::array<Size,2>& output){if(!capable)return false;auto prev=mode;auto oldSizes=sizes,oldMin=minSizes;mode=candidate;bool ok=true;for(int i=0;i<2;++i)if(!size(i,output[i].w,output[i].h))ok=false;mode=prev;sizes=oldSizes;minSizes=oldMin;return ok;}
 void releaseFeatures(const std::function<void(const std::string&)>& log={}){ready=false;
     auto emit=[&](const std::string& text){if(log)log(text);};
     for(size_t i=0;i<handles.size();++i)if(handles[i]){emit("NGX ReleaseFeature eye "+std::to_string(i)+" begin");auto r=NVSDK_NGX_VULKAN_ReleaseFeature(handles[i]);check(r,"ReleaseFeature");emit("NGX ReleaseFeature result "+std::to_string(uint32_t(r)));handles[i]=nullptr;}
     for(size_t i=0;i<params.size();++i)if(params[i]){emit("NGX DestroyParameters eye "+std::to_string(i)+" begin");auto r=NVSDK_NGX_VULKAN_DestroyParameters(params[i]);check(r,"DestroyParameters");emit("NGX DestroyParameters result "+std::to_string(uint32_t(r)));params[i]=nullptr;}
 }
 void shutdown(const std::function<void(const std::string&)>& log={}){releaseFeatures(log);capable=false;
     auto emit=[&](const std::string& text){if(log)log(text);};
     if(caps){emit("NGX DestroyParameters caps begin");auto r=NVSDK_NGX_VULKAN_DestroyParameters(caps);check(r,"DestroyParameters caps");emit("NGX DestroyParameters caps result "+std::to_string(uint32_t(r)));caps=nullptr;}
     if(initialized){emit("NGX Shutdown1 begin");auto r=NVSDK_NGX_VULKAN_Shutdown1(device);check(r,"Shutdown1");emit("NGX Shutdown1 result "+std::to_string(uint32_t(r)));initialized=false;}}

#else
 bool instanceExtensions(const std::filesystem::path&,std::vector<const char*>&){if(requested)std::cerr<<"DLSS not compiled: configure BOXPLORER_NGX_ROOT.\n";return false;}
 bool deviceExtensions(VkInstance,VkPhysicalDevice,std::vector<const char*>&){return false;}
 bool init(VkInstance,VkPhysicalDevice,VkDevice){return false;}
 bool modeSupported(const std::string&,const std::array<Size,2>&){return false;}
 void releaseFeatures(const std::function<void(const std::string&)>& log={}){(void)log;ready=false;}
 bool size(int,uint32_t,uint32_t){return false;}
 bool create(int,VkCommandBuffer,uint32_t,uint32_t){return false;}
 bool evaluate(int,VkCommandBuffer,const Image&,const Image&,const Image&,const Image&,float,float,bool,float,uint32_t,uint32_t){return false;}
 void shutdown(const std::function<void(const std::string&)>& log={}){(void)log;ready=false;}
#endif
};
}
