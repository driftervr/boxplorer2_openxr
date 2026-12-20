// Boxplorer2 OpenXR V1.06 — Vulkan/OpenXR, optional NGX and HD previews.
// This backend is deliberately separate from the validated OpenGL renderer.
#define XR_USE_GRAPHICS_API_VULKAN
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#ifdef _WIN32
#include <windows.h>
#include <vulkan/vulkan_win32.h>
#include <Xinput.h>
#endif
#include "scene.h"
#include "distance.h"
#include "hud.h"
#include "desktop_layout.h"
#include "start_state.h"
#include "tga_texture.h"
#include "preview_codec.h"
#include "catalog.h"
#include "performance.h"
#include "dlss_backend.h"
#include "fsr3_backend.h"
#include "settings.h"
#include "graphics_profile.h"
#include "warp_schedule.h"
#include "vendor/NIS/NIS_Config.h"
#include <array>
#include <map>
#include <vector>
#include <filesystem>
#include <iostream>
#include <chrono>
#include <thread>
#include <limits>
#include <utility>
#include <cmath>
#include <cctype>
#include <cstring>
#include <mutex>
#include <atomic>
#include <cstdlib>
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
static constexpr XrViewConfigurationType Stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
static void xrCheck(XrResult r,const char* where){if(XR_FAILED(r))throw std::runtime_error(std::string(where)+": XrResult "+std::to_string(int(r)));}
static void vkCheck(VkResult r,const char* where){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(where)+": VkResult "+std::to_string(int(r)));}
// Callback provenance is thread-local: async runtime callbacks remain unclassified.
static thread_local const char* validationContext="unclassified/async";
struct ValidationScope { const char* previous; explicit ValidationScope(const char* label):previous(validationContext){validationContext=label;} ~ValidationScope(){validationContext=previous;} };
#define XR_CALL(expr) ([&](){ValidationScope scope(#expr);return (expr);}())
#define XR(expr) xrCheck(XR_CALL(expr),#expr)
#define VK(expr) vkCheck((expr),#expr)
template<class T> T xrProc(XrInstance i,const char* name){PFN_xrVoidFunction p=nullptr;XR(xrGetInstanceProcAddr(i,name,&p));if(!p)throw std::runtime_error(std::string("Missing OpenXR function ")+name);return reinterpret_cast<T>(p);}
static XrQuaternionf normalized(XrQuaternionf q){float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);return n>0?XrQuaternionf{q.x/n,q.y/n,q.z/n,q.w/n}:XrQuaternionf{0,0,0,1};}
static XrQuaternionf mul(XrQuaternionf a,XrQuaternionf b){return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};}
static XrVector3f rotate(XrQuaternionf q,XrVector3f p){auto t=mul(mul(q,{p.x,p.y,p.z,0}),{-q.x,-q.y,-q.z,q.w});return {t.x,t.y,t.z};}
static XrPosef centre(const XrView* views){auto a=views[0].pose,b=views[1].pose;float dot=a.orientation.x*b.orientation.x+a.orientation.y*b.orientation.y+a.orientation.z*b.orientation.z+a.orientation.w*b.orientation.w;float s=dot<0?-1.f:1.f;return {normalized({a.orientation.x+s*b.orientation.x,a.orientation.y+s*b.orientation.y,a.orientation.z+s*b.orientation.z,a.orientation.w+s*b.orientation.w}),{(a.position.x+b.position.x)*.5f,(a.position.y+b.position.y)*.5f,(a.position.z+b.position.z)*.5f}};}
struct Tracking {
    XrQuaternionf invYaw{0,0,0,1}; XrVector3f origin{}; bool pending=true;
    void reset(XrPosef head){origin=head.position;auto f=rotate(head.orientation,{0,0,-1});float yaw=std::atan2(-f.x,-f.z);invYaw={0,-std::sin(yaw*.5f),0,std::cos(yaw*.5f)};pending=false;}
    XrPosef local(XrPosef p)const{return {normalized(mul(invYaw,p.orientation)),rotate(invYaw,{p.position.x-origin.x,p.position.y-origin.y,p.position.z-origin.z})};}
    void compose(const double* base,XrPosef raw,double scale,double* out)const{auto p=local(raw);const float q[4]={p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w};const float t[3]={p.position.x,p.position.y,p.position.z};VRMath::compose(base,q,t,scale,out);}
};
struct Options {
    bool aerPixelStats=false, aerLegacyRepair=false, aerNoCache=false, aerUseCache=false; bool warpProbe=false, warpDepth=true, warpLegacyThresholds=false, warpFixedTranslation=false; int warpRepair=0; Warp::Mode warpMode=Warp::Off;
    std::string scene="rrrola",preset,dlssMode="quality",dlssPreset="k",fsr3Mode="quality";bool fsr3InitOnly=false,experimentalFsrVr=false,fsrVrBenchmark=false,fsrInteractive=false,dlssInteractive=false;float fsr3Sharpness=.25f;double scale=.65,worldScale=.02,targetHz=72.;int iters=0,steps=0;bool adaptive=true,adaptiveScale=true,foveated=true,fxaa=false,dof=false,dynamic=true;double radius=.55,peripheral=.45,ceiling=1.;int upscaler=0; bool desktop=false,visualCapture=false,thumbnailCapture=false,unified=false; int ngxJitterSign=-1; bool autoHz=true; bool config=true,debug=false,debugGpu=false,taa=false,centerTaa=false,runtimeProbe=false,offscreenProbe=false,offscreenDLSS=false,offscreenInitOnly=false,steamvrObserve=false,experimentalNgxVr=false,experimentalNgxHybrid=false,experimentalNgxEndurance=false,interactiveTest=false; float sharpness=.5f,taaSharpness=0.f,dlssSharpness=0.f; double dynamicResponse=.65,dynamicLow=.70,dynamicHigh=.92;
};
static int observationSeconds(const Options& o) {return o.experimentalFsrVr ? 15 : o.experimentalNgxEndurance ? 300 : (o.experimentalNgxVr&&!o.experimentalNgxHybrid&&o.scene!="reflectoids" ? 10 : 30);}
struct Target { VkImage image=VK_NULL_HANDLE; VkDeviceMemory memory=VK_NULL_HANDLE; VkImageView view=VK_NULL_HANDLE; VkFramebuffer fb=VK_NULL_HANDLE; uint32_t w=0,h=0; };
struct Eye {
    Scene::FrameUBO warpSource{}; std::array<double,3> warpOrigin{}; XrTime warpTime=0; double warpScale=0,warpDepthEstimate=0; bool warpFoveated=false; double warpRadius=0,warpPeripheral=0,warpRenderScale=0;
    XrSwapchain swap=XR_NULL_HANDLE; int32_t width=0,height=0;
    std::vector<XrSwapchainImageVulkan2KHR> images;
    std::vector<VkImageView> views;std::vector<VkFramebuffer> framebuffers;
    VkBuffer buffer=VK_NULL_HANDLE;VkDeviceMemory memory=VK_NULL_HANDLE;void* mapped=nullptr;
    VkBuffer statsBuffer=VK_NULL_HANDLE; VkDeviceMemory statsMemory=VK_NULL_HANDLE; uint32_t* statsMapped=nullptr;
    Target source,dlssSource,recon,center,depth,motion,dlssOutput,fsr3Color,history[2],centerHistory[2]; VkDescriptorSet taaSet=VK_NULL_HANDLE,centerTaaSet=VK_NULL_HANDLE; int historyIndex=0,centerHistoryIndex=0; Scene::FrameUBO centerPrevious{}; bool centerPreviousValid=false; std::array<double,3> centerPreviousOrigin{}; uint32_t actualW=0,actualH=0; Scene::FrameUBO previous{}; bool previousValid=false; unsigned jitterIndex=0; std::array<double,3> previousOrigin{}; VkDescriptorSet centerSet=VK_NULL_HANDLE; VkDescriptorSet set=VK_NULL_HANDLE, postSource=VK_NULL_HANDLE,postRecon=VK_NULL_HANDLE;VkCommandBuffer cmd=VK_NULL_HANDLE; uint32_t generation=0,boundGeneration=UINT32_MAX; int boundMode=-1,actualMode=0;
};
class App {
    Options opt;fs::path assets;Settings::Ini ini;DLSS::Backend ngx; FSR3::Backend fsr3; VkPipeline temporalPipeline=VK_NULL_HANDLE,fsrPreparePipeline=VK_NULL_HANDLE; VkPipeline taaPipeline=VK_NULL_HANDLE; VkDebugUtilsMessengerEXT debugMessenger=VK_NULL_HANDLE; std::mutex debugMutex; std::atomic<unsigned> validationErrors{0}, observedRuntimeErrors{0}; bool observeRuntimeConfirmed=false; unsigned* finalValidationErrors=nullptr; std::array<Target,2> offscreenOutputs{}; VkBuffer captureBuffer=VK_NULL_HANDLE; VkDeviceMemory captureMemory=VK_NULL_HANDLE; void* captureMapped=nullptr; bool captureThisFrame=false; double frameDt=.014, ngxFrameDt=.014; Perf::Cadence cadence; XrTime lastSubmittedDisplay=0; bool ngxDiscontinuity=true; int nextUpscaler=0; std::string nextMode="quality",nextPreset="k"; bool temporalAA=false,centerAA=true; float sharpness=.5f,taaSharpness=0.f,dlssSharpness=0.f; double dlssMin=.5,dlssMax=.5;Scene::Preset preset,initialPreset;int selected=0,paramIndex=0,paramComponent=0,menu=0,menuRow=0,menuTab=0;
    Distance::Scale world; bool collision=false; double turnSpeed=120.,moveSpeed=1.,globalMoveSpeed=1.,rollSpeed=120.; bool moveSpeedDirty=false;
    bool invertY=false; bool confirmHide=false,confirmQuit=false,desktopPadActive=false; int confirmStart=0; int loadTab=0; int loadRows[Catalog::categoryCount]={}, savedRows[2]={}; Catalog::List catalog; std::vector<Catalog::SceneInfo> scenes; Clock::time_point toastAt{},desktopWelcomeAt{}; bool desktopWelcomeDismissed=false; bool iterationToast=false, blockParamUntilRelease=false; bool boost=false,boostToggle=false; bool previousLT=false,previousRT=false,blockEditUntilRelease=false; double fps=0.,physicalIPD=0.;
    Perf::Dynamic dynamic; bool foveated=false,fxaa=false,dof=false;double radius=.55,peripheral=.45,manualScale=.70,dofFocus=1.,virtualIPD=1.,fovHorizontal=1.,fovVertical=1.; std::vector<std::string> dlssModes;
    std::array<std::array<double,4>,2> eyePhase{}, eyePhaseSum{}; unsigned long long eyePhaseCount[2]={},pixelSamples[2]={};
    VkQueryPool queries=VK_NULL_HANDLE; uint32_t timestampBits=0; double timestampPeriod=0,gpuMs=0,rayMs=0,upMs=0,postMs=0,prepMs=0,ngxMs=0;
    VkDeviceSize uboStride=0; static constexpr uint32_t PreviewW=640,PreviewH=360; VkBuffer previewBuffer=VK_NULL_HANDLE; VkDeviceMemory previewMemory=VK_NULL_HANDLE; uint32_t* previewMapped=nullptr; std::string previewKey; bool previewValid=false;
    std::array<double,8> cpuSum{},cpuMax{}; unsigned cpuSamples=0;
    unsigned fpsFrames=0; Clock::time_point fpsAt=Clock::now();
    Perf::HudTiming hudTiming;
    Clock::time_point menuAt=Clock::now(),repeatAt=menuAt,dpadSince=menuAt; uint16_t lastDpad=0;
    std::vector<std::string> hudLines;
    XrInstance instance=XR_NULL_HANDLE;XrSystemId system=XR_NULL_SYSTEM_ID;XrSession session=XR_NULL_HANDLE;XrSpace space=XR_NULL_HANDLE;
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;bool running=false,quit=false,exitRequested=false;
    XrEnvironmentBlendMode blend=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    VkInstance vkInstance=VK_NULL_HANDLE;VkPhysicalDevice physical=VK_NULL_HANDLE;VkDevice device=VK_NULL_HANDLE;VkQueue queue=VK_NULL_HANDLE;uint32_t family=0;
    uint32_t maxTargetW=8192,maxTargetH=8192; VkFormat format=VK_FORMAT_UNDEFINED;bool srgb=false;VkRenderPass renderPass=VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout=VK_NULL_HANDLE;VkDescriptorPool descriptorPool=VK_NULL_HANDLE;VkPipelineLayout pipelineLayout=VK_NULL_HANDLE;
    VkRenderPass offPass=VK_NULL_HANDLE,scenePass=VK_NULL_HANDLE; VkSampler sampler=VK_NULL_HANDLE,textureSampler=VK_NULL_HANDLE;std::map<std::string,Target> sceneTextures; VkPipeline finalPipeline=VK_NULL_HANDLE,easuPipeline=VK_NULL_HANDLE,nisPipeline=VK_NULL_HANDLE;
    std::vector<VkPipeline> pipelines, dePipelines; VkBuffer probeBuffer=VK_NULL_HANDLE; VkDeviceMemory probeMemory=VK_NULL_HANDLE; float* probeMapped=nullptr; double probeDistance=Distance::invalid(); bool probeSubmitted=false;VkCommandPool commandPool=VK_NULL_HANDLE;VkFence fence=VK_NULL_HANDLE;
    std::array<Eye,2> eyes{};Tracking tracking;
    Clock::time_point start=Clock::now(),last=start,logAt=start;
    unsigned renderedFrames=0, experimentalStereoFrames=0;
    VkPipeline warpPipeline=VK_NULL_HANDLE; std::map<std::string,VkPipeline> aerPipelines; int aerMode=0; bool capAer=false,capAerTemporal=false; bool aerWasActive=false; struct AerStats {unsigned long long frames=0, fresh=0, reused=0, samples=0; double gpu=0;}; std::map<std::string,AerStats> aerStats; Warp::Limits profileAerLimits{}; std::map<std::string,Warp::RejectionStats> warpRejectStats; std::map<std::string,Warp::Limits> warpLoggedLimits; bool loggedFovealWarp=false; unsigned long long ngxProbeFresh[2]={},ngxProbeRepaired[2]={},ngxProbeResets[2]={},fsrProbeFresh[2]={},fsrProbeRepaired[2]={},fsrProbeResets[2]={}; unsigned long long warpSpatialFresh[3]={},warpSpatialReused[3]={},warpScaleChanges=0; double lastRenderedScale=0,warpDepthEstimate=0; unsigned long long warpFrames=0, warpFresh[2]={}, warpReused[2]={}, warpFallback=0; double warpGpuSum[3]={}; unsigned warpGpuSamples[3]={}; bool gpuTimingValid=false; bool observeFirstFrame=true; Clock::time_point stoppedAt{};
    uint16_t buttons=0;
#ifdef _WIN32
    HWND desktopWindow=nullptr;
    Desktop::MouseMode mouseMode=Desktop::MouseMode::Free;
    Desktop::Cursor vrCursor;
    bool rawMouseRegistered=false,cursorLocked=false,absoluteMouseValid=false;
    HANDLE absoluteMouseDevice=nullptr;
    POINT mouseAnchor{},mouseRestore{},absoluteMouseLast{};
    RECT mouseClip{};
    double mouseDX=0.,mouseDY=0.;
    POINT menuMouseLast{}; bool menuMouseValid=false;
    Desktop::Rect desktopHudRect{}; int desktopHudRows=0,desktopHudMenu=-1,desktopHudTab=-1;
    std::vector<std::string> desktopHudLines; std::vector<int> desktopHudActions;
    int desktopWheel=0,desktopWheelRemainder=0; POINT desktopClick{}; bool desktopClickPending=false;
    bool desktopEsc=false,desktopF1=false,desktopF2=false,desktopDoubleClick=false,controlClose=false;
    bool desktopHudModal=false,desktopHudPreview=false;
    Desktop::Cursor vrClickCursor; bool vrCursorMoved=false;
    VkSurfaceKHR desktopSurface=VK_NULL_HANDLE; VkSwapchainKHR desktopSwap=VK_NULL_HANDLE;
    VkSemaphore desktopAcquire=VK_NULL_HANDLE; std::vector<VkSemaphore> desktopPresent;
    bool desktopFullscreen=false,desktopF11=false; RECT desktopSaved{};
#endif
    bool temporalWarpProbe() const {return opt.warpProbe&&(opt.experimentalNgxVr||opt.experimentalFsrVr);}
    bool temporalWarpPath() const {return temporalWarpProbe()||(((opt.dlssInteractive&&dlssActive())||(opt.fsrInteractive&&fsrActive()))&&aerActive());}
    bool dlssSelected() const {return opt.upscaler==3&&ngx.ready;}
    bool dlssActive() const {return dlssSelected()&&(selected<2||(!scenes[selected].library&&Graphics::aerSupported(scenes[selected].key)))&&(!profileEnabled()||capDlss);}
    bool fsrActive() const {return opt.upscaler==4&&fsr3.ready;}
    bool fsrSceneCompatible() const {return !scenes[selected].library&&taaCompatible(scenes[selected].key)&&(!profileEnabled()||capFsr);}
    bool fsrInteractiveReady=false,spatialFoveated=false,spatialDynamic=false;
    std::string fsrLoadedMode;
    bool profileReady=false,capFsr=true,capDlss=true,capTaa=true,capFoveated=true,capDynamic=true;
    bool profileEnabled() const {return opt.fsrInteractive||opt.dlssInteractive;}
    bool aerAvailable() const {return !opt.desktop&&profileEnabled()&&capAer&&Graphics::aerSupported(scenes[selected].key);}
    bool aerCompatible() const {return aerAvailable()&&(Graphics::aerCompatible(opt.upscaler,foveated,dynamic.enabled,temporalAA&&supportsTAA(),fxaa,dof)||(capAerTemporal&&(Graphics::aerDlssCompatible(scenes[selected].key,opt.dlssInteractive&&dlssActive(),foveated,dynamic.enabled,false,false)||Graphics::aerFsrCompatible(scenes[selected].key,opt.fsrInteractive&&fsrActive(),foveated,dynamic.enabled,false,false))));}
    bool aerActive() const {return aerMode>0&&aerCompatible();}
    std::string repairShaderName(bool temporal) const {return scenes[selected].key+(temporal?"_dlss_warp_repair":"_warp_repair")+(opt.aerPixelStats?"_stats":opt.aerLegacyRepair?"_legacy":opt.aerUseCache?"_cached":opt.aerNoCache?"_nocache":"");}
    VkPipeline activeAerPipeline(){const auto key=repairShaderName(temporalWarpPath());auto& p=aerPipelines[key];if(!p)p=makePipeline(key.c_str(),scenePass);return p;}
    std::string aerLabel() const {
        if(!aerAvailable())return HUD::graphicsOption("AER+","N/A ON SHADER");
        if(!aerCompatible()){
            std::string why=((opt.upscaler==3&&dlssActive())||fsrActive())?(dynamic.enabled?"DYNAMIC OFF":foveated?"FOVEAL OFF":"SHADER LOCK"):opt.upscaler>2?"SPATIAL UPSCALER":temporalAA&&supportsTAA()?"TAA OFF":fxaa?"FXAA OFF":"DOF OFF";
            if(aerMode&&why=="SHADER LOCK")why="SHADER";
            if(aerMode&&why=="DYNAMIC OFF")why="DYNAMIC";
            if(why=="SPATIAL UPSCALER")why="UPSCALER";
            return HUD::graphicsOption("AER+",(aerMode?std::string("PAUSED: "):std::string("N/A: "))+why);
        }
        return HUD::graphicsOption("AER+",aerMode?"ON":"OFF");
    }
    bool foveationLocked() const {return opt.desktop||fsrActive()|| (opt.dlssInteractive&&dlssActive()) || (profileEnabled()&&!capFoveated);}
    Graphics::HybridFoveation dlssFoveation;
    void syncDlssFoveation(){
        if(!opt.dlssInteractive)return;
        if(dlssFoveation.sync(dlssActive(),false,foveated)){dynamic.reset();resetHistory();}
        if(dlssActive()||!capFoveated)foveated=false;
    }
    Settings::Ini shaderProfile() const {
        const auto& sc=scenes[selected];const bool temporal=taaCompatible(sc.key)&&!sc.library;
        return Graphics::openProfile(ini,sc.key,temporal,temporal&&Graphics::aerSupported(sc.key),temporal);
    }
    void selectProfileUpscaler(int requested){
        nextUpscaler=Graphics::allowedUpscaler(requested,opt.fsrInteractive&&fsrSceneCompatible(),opt.dlssInteractive&&ngx.ready&&capDlss&&!scenes[selected].library&&Graphics::aerSupported(scenes[selected].key));
        if(opt.unified){
            const bool wasTemporal=fsrActive()||dlssActive();if(!wasTemporal){spatialFoveated=foveated;spatialDynamic=dynamic.enabled;}
            if(nextUpscaler==3){if(fsr3.ready){VK(vkDeviceWaitIdle(device));if(!fsr3.shutdown([&](const std::string& msg){shutdownLog(msg);}))throw std::runtime_error("FSR3 context destruction failed");fsrLoadedMode.clear();}opt.upscaler=3;if(!switchDlssMode(nextMode)){nextUpscaler=opt.upscaler=0;opt.scale=manualScale;foveated=spatialFoveated;dynamic.enabled=spatialDynamic;}else{opt.scale=dlssMax;foveated=false;dynamic.enabled=false;}resetHistory();dynamic.reset();for(auto& eye:eyes)eye.boundMode=-1;return;}
            if(dlssActive()){opt.upscaler=0;opt.scale=manualScale;foveated=spatialFoveated;dynamic.enabled=spatialDynamic;}
            if(nextUpscaler!=4&&fsr3.ready){VK(vkDeviceWaitIdle(device));if(!fsr3.shutdown([&](const std::string& msg){shutdownLog(msg);}))throw std::runtime_error("FSR3 context destruction failed");fsrLoadedMode.clear();opt.upscaler=0;opt.scale=manualScale;foveated=spatialFoveated;dynamic.enabled=spatialDynamic;}
            applyFsrSelection();return;
        }
        if(opt.fsrInteractive){applyFsrSelection();return;}
        if(opt.dlssInteractive){opt.upscaler=nextUpscaler;if(nextUpscaler==3&&!switchDlssMode(nextMode))nextUpscaler=opt.upscaler=0;syncDlssFoveation();opt.scale=dlssActive()?dlssMax:manualScale;
            if(dynamic.enabled)opt.scale=dlssActive()?std::clamp(opt.scale,dlssMin,std::max(dlssMin,std::min(dlssMax,dynamic.ceiling))):std::min(opt.scale,dynamic.ceiling);
            dynamic.reset();resetHistory();for(auto& eye:eyes)eye.boundMode=-1;}
    }
    void loadShaderProfile(){
        if(!profileEnabled())return;
        auto p=shaderProfile();const auto g=Graphics::profileSection(scenes[selected].key=="reflectoids",opt.dlssInteractive&&!opt.unified);
        capFsr=p.boolean("compatibility","fsr3",false);capDlss=p.boolean("compatibility","dlss",false);capTaa=p.boolean("compatibility","taa",false);
        capFoveated=p.boolean("compatibility","foveated",true);capDynamic=p.boolean("compatibility","dynamic",true);
        capAer=p.boolean("compatibility","aer_plus",false)&&Graphics::aerSupported(scenes[selected].key);
        capAerTemporal=p.boolean("compatibility","aer_temporal",false);
        profileAerLimits=Graphics::aerLimits(p,scenes[selected].key);
        aerMode=Graphics::aerPreference(p.integer(g,"aer_plus",0,0,2),scenes[selected].key);
        // Clear forced temporal state from the previous scene before applying this scene's spatial preferences.
        opt.upscaler=0;dlssFoveation={};
        manualScale=opt.scale=p.number(g,"render_scale",.65,.25,2.);radius=p.number(g,"foveal_radius",.55,.2,.9);peripheral=p.number(g,"peripheral_scale",.45,.25,1.);
        foveated=p.boolean(g,"foveated",true)&&capFoveated;dynamic.enabled=p.boolean(g,"dynamic",false)&&queries!=VK_NULL_HANDLE&&capDynamic;
        spatialFoveated=foveated;spatialDynamic=dynamic.enabled;
        dynamic.ceiling=p.number(g,"dynamic_ceiling",1.,.25,2.);dynamic.interval=p.number(g,"dynamic_response",.65,.35,1.65);
        dynamic.low=p.number(g,"dynamic_low",.70,.45,.85);dynamic.high=p.number(g,"dynamic_high",.92,.75,.99);if(dynamic.low+.10>dynamic.high+1e-8){dynamic.low=.70;dynamic.high=.92;}
        fxaa=p.boolean(g,"fxaa",false);dof=p.boolean(g,"dof",false);sharpness=0.f;
        temporalAA=false;centerAA=false;taaSharpness=0.f;
        virtualIPD=p.number("stereo","virtual_ipd",1.,.05,2.);world.referenceMultiplier=p.number("stereo","scale_reference",1.,.1,10.);opt.adaptiveScale=p.boolean(g,"adaptive_scale",true);opt.adaptive=p.boolean(g,"adaptive_march",true);collision=p.boolean(g,"collision",false);dofFocus=p.number(g,"dof_focus",1.,.25,20.);
        opt.autoHz=p.boolean(g,"auto_hz",true);opt.targetHz=p.number(g,"target_hz",72.,30.,240.);
        preset.maxSteps=p.integer("scene","raymarch_steps",preset.maxSteps,1,4096);
        opt.fsr3Mode=p.get("fsr3","mode","quality");if(opt.fsr3Mode!="native"&&opt.fsr3Mode!="quality"&&opt.fsr3Mode!="balanced"&&opt.fsr3Mode!="performance"&&opt.fsr3Mode!="ultraperformance")opt.fsr3Mode="quality";
        opt.fsr3Sharpness=0.f;dlssSharpness=0.f;
        nextMode=p.get("dlss","mode",opt.dlssMode);if(!dlssModes.empty()&&std::find(dlssModes.begin(),dlssModes.end(),nextMode)==dlssModes.end())nextMode=ngx.mode;
        int requested=p.integer(g,"upscaler",opt.dlssInteractive?3:4,0,4);
        if(opt.desktop){
            const auto d=Graphics::DesktopUpscale::load(p,opt.fsr3Mode,nextMode);
            requested=d.upscaler;opt.fsr3Mode=d.fsrMode;nextMode=d.dlssMode;
            if(opt.fsr3Mode!="native"&&opt.fsr3Mode!="quality"&&opt.fsr3Mode!="balanced"&&opt.fsr3Mode!="performance"&&opt.fsr3Mode!="ultraperformance")opt.fsr3Mode="quality";
            if(!dlssModes.empty()&&std::find(dlssModes.begin(),dlssModes.end(),nextMode)==dlssModes.end())nextMode=ngx.mode;
            manualScale=opt.scale=1.;foveated=spatialFoveated=false;dynamic.enabled=spatialDynamic=false;aerMode=0;opt.autoHz=false;opt.targetHz=desktopRefresh();
        }
        selectProfileUpscaler(requested);
        if(!profileReady&&world.referenceMultiplier!=1.&&(fs::exists(StartState::path(ini,scenes[selected].key))||fs::exists(StartState::defaultPath(assets,scenes[selected].key))))world.base=world.value/world.referenceMultiplier;world.enabled=opt.adaptiveScale;profileReady=true;
        shutdownLog("Shader profile loaded: "+scenes[selected].key+" "+g+" requested="+std::to_string(requested)+" actual="+std::to_string(opt.upscaler)+" aerPlus="+std::to_string(aerMode)+" path="+p.path.string());
    }
    void saveShaderProfile(){
        if(!profileReady||!ini.enabled||opt.desktop)return;
        try{auto p=shaderProfile();const auto g=Graphics::profileSection(scenes[selected].key=="reflectoids",opt.dlssInteractive&&!opt.unified);
        p.set(g,"upscaler",nextUpscaler);p.set(g,"render_scale",manualScale);if(capAer)p.set(g,"aer_plus",aerMode);
        if(capFoveated)p.set(g,"foveated",fsrActive()?spatialFoveated:dlssActive()?(opt.unified?spatialFoveated:dlssFoveation.spatial):foveated);
        if(capDynamic&&queries)p.set(g,"dynamic",(fsrActive()||(opt.unified&&dlssActive()))?spatialDynamic:dynamic.enabled);
        p.set(g,"foveal_radius",radius);p.set(g,"peripheral_scale",peripheral);p.set(g,"dynamic_ceiling",dynamic.ceiling);p.set(g,"dynamic_response",dynamic.interval);p.set(g,"dynamic_low",dynamic.low);p.set(g,"dynamic_high",dynamic.high);
        p.set(g,"fxaa",fxaa);p.set(g,"dof",dof);p.set(g,"dof_focus",dofFocus);p.set(g,"taa",temporalAA);p.set(g,"center_taa",centerAA);
        p.set("stereo","virtual_ipd",virtualIPD);p.set("stereo","scale_reference",world.referenceMultiplier);p.set(g,"adaptive_scale",opt.adaptiveScale);p.set(g,"adaptive_march",opt.adaptive);p.set(g,"collision",collision);p.set(g,"auto_hz",opt.autoHz);p.set(g,"target_hz",opt.targetHz);
        p.set("scene","raymarch_steps",preset.maxSteps);
        if(opt.fsrInteractive){p.set("fsr3","mode",opt.fsr3Mode);}if(opt.dlssInteractive){p.set("dlss","mode",nextMode);}
        if(!p.save())throw std::runtime_error("Cannot save "+p.path.string());
        }catch(const std::exception& e){shutdownLog(std::string("Shader profile save failed: ")+e.what());}
    }
    // The FSR Vulkan feature chain is prepared up front. Only the two eye contexts
    // are recreated on preset changes; all prior submissions have completed.
    void applyFsrSelection(){
        if(!fsrInteractiveReady)return;
        const bool was=opt.upscaler==4&&fsr3.ready;
        const bool want=nextUpscaler==4&&fsrSceneCompatible();
        if(want){
            if(!was){spatialFoveated=foveated;spatialDynamic=dynamic.enabled;}
            opt.upscaler=4;foveated=false;dynamic.enabled=false;opt.scale=FSR3::scale(opt.fsr3Mode);
            if(!fsr3.ready||fsrLoadedMode!=opt.fsr3Mode){
                VK(vkDeviceWaitIdle(device));
                if(!fsr3.shutdown([&](const std::string& msg){shutdownLog(msg);}))throw std::runtime_error("FSR3 context destruction failed");
                try{initFSR3();fsrLoadedMode=opt.fsr3Mode;}
                catch(const std::exception& e){shutdownLog(std::string("FSR3 interactive init failed: ")+e.what());fsr3.shutdown([&](const std::string& msg){shutdownLog(msg);});nextUpscaler=0;opt.upscaler=0;opt.scale=manualScale;foveated=spatialFoveated;dynamic.enabled=spatialDynamic;}
            }
        }else{
            opt.upscaler=nextUpscaler==4?0:nextUpscaler;
            if(was){opt.scale=manualScale;foveated=spatialFoveated;dynamic.enabled=spatialDynamic;}
            if(dynamic.enabled)opt.scale=std::min(opt.scale,dynamic.ceiling);
        }
        resetHistory();dynamic.reset();
        for(auto& eye:eyes)eye.boundMode=-1;
        shutdownLog("Interactive selection: scene="+scenes[selected].key+" requested="+std::to_string(nextUpscaler)+" actual="+std::to_string(opt.upscaler)+" fsrPreset="+opt.fsr3Mode);
    }
    static bool taaCompatible(const std::string& key){return key=="rrrola"||key=="reflectoids"||key=="pkleinian"||key=="pkleinian2"||key=="pkleinian_menger2"||key=="spentfuelrods"||key=="menger_sphere"||key=="colonoscopy"||key=="mandelbulb"||Graphics::aerAddedV1316(key)||Graphics::aerAddedV1321(key)||key=="kali3d2"||key=="ancient_temple";}
    bool supportsTAA() const {return taaCompatible(scenes[selected].key)&&!scenes[selected].library&&(!opt.interactiveTest||scenes[selected].key!="reflectoids")&&(!profileEnabled()||capTaa);}

    double targetHz() const {return opt.autoHz&&cadence.valid()?cadence.hz:opt.targetHz;}
    unsigned iterationFreshFrames=0;
    void changeIterations(int delta){
        const int old=preset.iters;preset.iters=Catalog::nextIteration(scenes[selected].key,old,delta);if(old==preset.iters)return;
        probeDistance=Distance::invalid();probeSubmitted=false;warpDepthEstimate=0.;
        if(opt.adaptiveScale&&supportsDE())world.geometryChanged();
        iterationFreshFrames=3;resetHistory();
    }
    void resetHistory(){for(auto& e:eyes){e.previousValid=false;e.centerPreviousValid=false;e.jitterIndex=0;e.warpTime=0;}}
    void loadRegistry(){scenes=Catalog::loadScenes(assets);
#ifdef BOXPLORER_RRROLA_ONLY
        scenes.resize(1);
#endif
        if(profileEnabled()&&ini.enabled){for(size_t i=0;i<scenes.size();++i){const auto& sc=scenes[i];const bool temporal=taaCompatible(sc.key)&&!sc.library;Graphics::openProfile(ini,sc.key,temporal,temporal&&Graphics::aerSupported(sc.key),temporal);}}catalog=Catalog::load(assets/"catalog.tsv",scenes);
        Catalog::removeUnplayable(catalog);
        for(const auto& sc:scenes)if(ini.boolean("hidden_shaders",sc.key,false))Catalog::hide(catalog,sc.key);
        // Recover an accessible scene if a manually edited INI hid every entry.
        if(Catalog::playable(catalog).empty()&&!scenes.empty()){ini.set("hidden_shaders",scenes.front().key,0);catalog[Catalog::browseCategory(scenes.front().category,scenes.front().key)].push_back({scenes.front().title,0,scenes.front().author,scenes.front().key});saveIni();}
#ifdef BOXPLORER_RRROLA_ONLY
        for(auto& list:catalog)list.erase(std::remove_if(list.begin(),list.end(),[](const auto& entry){return entry.scene!=0;}),list.end());
#endif
        std::vector<std::string> keys;for(auto& x:scenes)keys.push_back(x.key);HUD::loadExtraParams((assets/"extra_params.tsv").string(),keys);pipelines.resize(scenes.size());dePipelines.resize(scenes.size());}
    bool supportsDE()const{return selected<2||(selected<int(dePipelines.size())&&dePipelines[selected]);}
    bool supportsCollision()const{return selected<2;}
    VkPipeline makeDE(const std::string& key){VkShaderModule sh=module(assets/"shaders"/(key+"_de.comp.spv"));VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=sh;ci.stage.pName="main";ci.layout=pipelineLayout;VkPipeline p{};auto res=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&p);vkDestroyShaderModule(device,sh,nullptr);VK(res);return p;}
    void bindSceneTexture(int idx){
        const auto key=scenes[idx].key;const auto path=assets/"textures"/(key+".tga");if(!fs::is_regular_file(path))return;
        auto& t=sceneTextures[key];if(!t.view){auto pixels=Tga::read(path);t.w=pixels.levels[0].w;t.h=pixels.levels[0].h;const auto levels=uint32_t(pixels.levels.size());
            VkBuffer staging=VK_NULL_HANDLE;VkDeviceMemory stagingMem=VK_NULL_HANDLE;VkCommandBuffer cmd=VK_NULL_HANDLE;
            auto release=[&](){if(cmd)vkFreeCommandBuffers(device,commandPool,1,&cmd);if(staging)vkDestroyBuffer(device,staging,nullptr);if(stagingMem)vkFreeMemory(device,stagingMem,nullptr);};
            try{VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=pixels.rgba.size();bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&bi,nullptr,&staging));VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(device,staging,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&stagingMem));VK(vkBindBufferMemory(device,staging,stagingMem,0));void* mapped=nullptr;VK(vkMapMemory(device,stagingMem,0,bi.size,0,&mapped));std::memcpy(mapped,pixels.rgba.data(),pixels.rgba.size());vkUnmapMemory(device,stagingMem);
                VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};ci.imageType=VK_IMAGE_TYPE_2D;ci.format=VK_FORMAT_R8G8B8A8_UNORM;ci.extent={t.w,t.h,1};ci.mipLevels=levels;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;VK(vkCreateImage(device,&ci,nullptr,&t.image));vkGetImageMemoryRequirements(device,t.image,&mr);mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&t.memory));VK(vkBindImageMemory(device,t.image,t.memory,0));
                VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ai.commandPool=commandPool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=1;VK(vkAllocateCommandBuffers(device,&ai,&cmd));VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;VK(vkBeginCommandBuffer(cmd,&begin));VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=t.image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
                std::vector<VkBufferImageCopy> regions;for(uint32_t l=0;l<levels;++l){const auto& m=pixels.levels[l];VkBufferImageCopy c{};c.bufferOffset=m.offset;c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,l,0,1};c.imageExtent={m.w,m.h,1};regions.push_back(c);}vkCmdCopyBufferToImage(cmd,staging,t.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,levels,regions.data());b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);VK(vkEndCommandBuffer(cmd));VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cmd;VK(vkQueueSubmit(queue,1,&si,VK_NULL_HANDLE));VK(vkQueueWaitIdle(queue));release();cmd=VK_NULL_HANDLE;staging=VK_NULL_HANDLE;stagingMem=VK_NULL_HANDLE;
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=t.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=ci.format;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};VK(vkCreateImageView(device,&vi,nullptr,&t.view));std::cout<<"TGA texture: "<<key<<" "<<t.w<<"x"<<t.h<<" mips="<<levels<<std::endl;
            }catch(...){vkDeviceWaitIdle(device);release();destroyTarget(t);throw;}
        }
        VkDescriptorImageInfo info{textureSampler,t.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};wr.dstBinding=10;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;wr.pImageInfo=&info;for(auto& e:eyes)for(auto ds:{e.set,e.centerSet}){wr.dstSet=ds;vkUpdateDescriptorSets(device,1,&wr,0,nullptr);}
    }
    void ensureScene(int idx){bindSceneTexture(idx);if(!pipelines[idx])pipelines[idx]=makePipeline(scenes[idx].key.c_str(),scenePass);if(scenes[idx].gpuDE&&!dePipelines[idx]){try{dePipelines[idx]=makeDE(scenes[idx].key);}catch(const std::exception& e){std::cerr<<"DE unavailable: "<<e.what()<<std::endl;scenes[idx].gpuDE=false;}}}
    void flushMoveSpeed(){if(!moveSpeedDirty||scenes.empty())return;if(Graphics::saveMovementSpeed(ini,scenes[selected].key,moveSpeed))moveSpeedDirty=false;else shutdownLog("Movement speed profile save failed: "+scenes[selected].key);}
    void changeMoveSpeed(int detents){moveSpeed=Desktop::wheelSpeed(moveSpeed,detents);moveSpeedDirty=true;flushMoveSpeed();}
    void loadScene(int idx,bool custom){if(scenes.empty())loadRegistry();if(idx<0||idx>=int(scenes.size()))throw std::runtime_error("Invalid scene");auto& info=scenes[idx];auto file=custom&&!opt.preset.empty()?fs::path(opt.preset):info.library?assets/"library"/info.key/"preset.cfg":assets/"presets"/(info.key+".cfg");auto next=Scene::load(file.string());double savedWorld=0.;if(!custom||opt.preset.empty())StartState::load(ini,info.key,next,savedWorld,assets);if(device&&scenePass)ensureScene(idx);
        flushMoveSpeed();if(profileReady)saveShaderProfile();
        selected=idx;iterationFreshFrames=0;preset=initialPreset=next;moveSpeed=Graphics::movementSpeed(ini,info.key,globalMoveSpeed);moveSpeedDirty=false;
        if(profileEnabled()&&device&&scenePass)loadShaderProfile();
        else if(!profileEnabled()&&opt.interactiveTest&&ngx.ready&&opt.upscaler==3){opt.scale=dlssActive()?dlssMax:.65;manualScale=dlssActive()?std::max(dlssMax,.65):.65;}
        resetHistory();HUD::navigateUsed(selected,paramIndex,paramComponent,0,0,true);if((!profileEnabled()||!profileReady)&&(!custom||opt.preset.empty())){preset.maxSteps=ini.integer("scene."+info.key,"raymarch_steps",preset.maxSteps,1,4096);}if(custom&&opt.iters)preset.iters=opt.iters;if(opt.steps)preset.maxSteps=opt.steps;tracking.pending=true;dynamic.reset();world.reset(savedWorld>0.?savedWorld:info.key.rfind("legacy_",0)==0?ini.number("scene."+info.key,"world_scale",std::clamp(double(preset.speed)*31.25,1e-8,1000.),1e-8,1000.):opt.worldScale);if(opt.desktop){Settings::Ini p(Graphics::profilePath(ini,info.key),true);world.referenceMultiplier=p.number("stereo","scale_reference",1.,.1,10.);opt.adaptiveScale=p.boolean(info.key=="reflectoids"?"graphics.spatial":"graphics.fsr3","adaptive_scale",true);}if(savedWorld>0.&&(profileReady||opt.desktop)){world.base=savedWorld/world.referenceMultiplier;world.value=savedWorld;}world.enabled=opt.adaptiveScale;probeDistance=Distance::invalid();probeSubmitted=false;iterationToast=false;toastAt=Clock::now();std::cout<<"Scene: "<<info.key<<" iters="<<preset.iters<<" steps="<<preset.maxSteps<<std::endl;}
    bool tryScene(int idx,XrPosef head){try{loadScene(idx,false);tracking.reset(head);return true;}catch(const std::exception& e){std::cerr<<"Cannot load scene: "<<e.what()<<std::endl;return false;}}
    void initXR(){
        uint32_t n=0;XR(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr));std::vector<XrExtensionProperties> exts(n,{XR_TYPE_EXTENSION_PROPERTIES});XR(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,exts.data()));
        bool available=false;for(auto& x:exts)if(std::strcmp(x.extensionName,XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME)==0)available=true;
        if(!available)throw std::runtime_error("Active OpenXR runtime does not expose XR_KHR_vulkan_enable2. Use SteamVR OpenXR or the OpenGL V6 fallback.");
        const char* extensions[]={XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};std::strncpy(ci.applicationInfo.applicationName,"Boxplorer2 Vulkan V12",XR_MAX_APPLICATION_NAME_SIZE-1);ci.applicationInfo.applicationVersion=12;std::strncpy(ci.applicationInfo.engineName,"Boxplorer2",XR_MAX_ENGINE_NAME_SIZE-1);ci.applicationInfo.engineVersion=12;ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);ci.enabledExtensionCount=1;ci.enabledExtensionNames=extensions;XR(xrCreateInstance(&ci,&instance));
        XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};XR(xrGetInstanceProperties(instance,&ip));std::cout<<"Runtime: "<<ip.runtimeName<<" "<<XR_VERSION_MAJOR(ip.runtimeVersion)<<"."<<XR_VERSION_MINOR(ip.runtimeVersion)<<"."<<XR_VERSION_PATCH(ip.runtimeVersion)<<std::endl;if(opt.debug){std::ofstream(assets/"vulkan_validation.log",std::ios::app)<<"=== runtime: "<<ip.runtimeName<<" "<<XR_VERSION_MAJOR(ip.runtimeVersion)<<"."<<XR_VERSION_MINOR(ip.runtimeVersion)<<"."<<XR_VERSION_PATCH(ip.runtimeVersion)<<" ==="<<std::endl;}
        if(opt.steamvrObserve||opt.fsrVrBenchmark){
            if(std::strcmp(ip.runtimeName,"SteamVR/OpenXR")!=0 || ip.runtimeVersion!=XR_MAKE_VERSION(2,19,7))throw std::runtime_error("Observation mode is limited to the tested SteamVR/OpenXR 2.19.7 runtime; use strict validation for other versions");
            observeRuntimeConfirmed=opt.steamvrObserve;shutdownLog(opt.fsrVrBenchmark?"Performance benchmark: Vulkan validation OFF; not a validation pass":"Observation mode: SteamVR 2.19.7 baseline only; nonzero exit if ANY validation error");
        }
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;XR(xrGetSystem(instance,&si,&system));
        XR(xrEnumerateEnvironmentBlendModes(instance,system,Stereo,0,&n,nullptr));std::vector<XrEnvironmentBlendMode> modes(n);XR(xrEnumerateEnvironmentBlendModes(instance,system,Stereo,n,&n,modes.data()));if(std::find(modes.begin(),modes.end(),XR_ENVIRONMENT_BLEND_MODE_OPAQUE)==modes.end())throw std::runtime_error("Prototype requires opaque environment blend mode");
    }
    // Narrow, opt-in observation of the exact synchronous runtime-only probe signatures.
    // Never classify asynchronous, application, NGX, or destruction messages as baseline.
    static bool knownRuntimeFrameError(const char* context,const char* id,const char* message){
        if(!context||std::strcmp(context,"xrEndFrame(session,&ei)")!=0||!id||!message)return false;
        auto has=[&](const char* part){return std::strstr(message,part)!=nullptr;};
        if(std::strcmp(id,"VUID-VkImageCreateInfo-initialLayout-12478")==0)
            return has("vkCreateImage()")&&has("VK_IMAGE_LAYOUT_PREINITIALIZED")&&has("VK_IMAGE_TILING_OPTIMAL");
        if(std::strcmp(id,"VUID-VkImageCreateInfo-pNext-01443")==0)
            return has("vkCreateImage()")&&has("VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_KMT_BIT")&&has("VK_IMAGE_LAYOUT_PREINITIALIZED");
        if(std::strcmp(id,"SYNC-HAZARD-WRITE-AFTER-WRITE")==0)
            return has("vkCmdCopyImage()")&&has("WRITE_AFTER_WRITE")&&has("image layout transition")&&has("VK_ACCESS_2_TRANSFER_WRITE_BIT")&&has("VK_PIPELINE_STAGE_2_COPY_BIT");
        if(std::strcmp(id,"VUID-vkCmdDraw-None-09600")==0)
            return has("vkQueueSubmit()")&&has("[BlankEyeBuffer]")&&has("VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL")&&has("VK_IMAGE_LAYOUT_UNDEFINED");
        return false;
    }
    static VKAPI_ATTR VkBool32 VKAPI_CALL validationCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* data,void* user){
        auto* self=static_cast<App*>(user);bool observed=false;
        // Validation classifies storage image format mismatch as WARNING even though
        // the Vulkan specification says the resulting contents are undefined.
        const std::string msg=data&&data->pMessage?data->pMessage:"";
        const bool unsafeFormat=self->opt.upscaler==4 &&
            (severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) &&
            msg.find("storage image descriptor")!=std::string::npos &&
            msg.find("doesn't match")!=std::string::npos;
        if(unsafeFormat)++self->validationErrors;
        if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT){
            if(self->observeRuntimeConfirmed&&data&&knownRuntimeFrameError(validationContext,data->pMessageIdName,data->pMessage)){
                // Bound the exception even when a layer reports repeated runtime messages.
                unsigned n=self->observedRuntimeErrors.load();
                while(n<40&&!self->observedRuntimeErrors.compare_exchange_weak(n,n+1)){}
                observed=n<40;
            }
            if(!observed)++self->validationErrors;
        }
        try{std::lock_guard<std::mutex> lock(self->debugMutex);std::ofstream f(self->assets/"vulkan_validation.log",std::ios::app);f<<(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT?"ERROR ":"WARNING ")<<(data&&data->pMessage?data->pMessage:"")<<std::endl;
        if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT){f<<"  disposition="<<(observed?"observed-runtime-baseline":"blocking")<<" context="<<validationContext<<" thread="<<std::this_thread::get_id()<<" id="<<(data&&data->pMessageIdName?data->pMessageIdName:"unknown")<<std::endl;if(data&&data->pObjects)for(uint32_t i=0;i<data->objectCount;++i){const auto& obj=data->pObjects[i];f<<"  object type="<<int(obj.objectType)<<" handle=0x"<<std::hex<<obj.objectHandle<<std::dec<<" name="<<(obj.pObjectName?obj.pObjectName:"-")<<std::endl;}}if(unsafeFormat)f<<"  disposition=blocking-fsr-storage-format-warning"<<std::endl;std::cerr<<(observed?"[validation: observed SteamVR baseline] ":"[validation] ")<<(data&&data->pMessage?data->pMessage:"")<<std::endl;}catch(...){}return VK_FALSE;
    }
    bool desktopQueueOK(VkPhysicalDevice gpu,uint32_t index) const {
#ifdef _WIN32
        if(opt.desktop){VkBool32 supported=VK_FALSE;return vkGetPhysicalDeviceSurfaceSupportKHR(gpu,index,desktopSurface,&supported)==VK_SUCCESS&&supported;}
#endif
        return true;
    }
    bool desktopDeviceOK(VkPhysicalDevice gpu) const {
        if(!opt.desktop)return true;
        uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,nullptr);std::vector<VkQueueFamilyProperties> f(n);vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,f.data());
        uint32_t m=0;if(vkEnumerateDeviceExtensionProperties(gpu,nullptr,&m,nullptr)!=VK_SUCCESS)return false;std::vector<VkExtensionProperties> ex(m);if(vkEnumerateDeviceExtensionProperties(gpu,nullptr,&m,ex.data())!=VK_SUCCESS)return false;
        if(std::none_of(ex.begin(),ex.end(),[](const auto& x){return std::strcmp(x.extensionName,VK_KHR_SWAPCHAIN_EXTENSION_NAME)==0;}))return false;
        for(uint32_t i=0;i<n;++i)if(f[i].queueCount&&(f[i].queueFlags&(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))==(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT)&&desktopQueueOK(gpu,i))return true;
        return false;
    }
    void initVulkan(){
        XrGraphicsRequirementsVulkan2KHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR};if(opt.offscreenProbe){requirements.minApiVersionSupported=XR_MAKE_VERSION(1,2,0);requirements.maxApiVersionSupported=XR_MAKE_VERSION(1,2,0);}else{XR(xrProc<PFN_xrGetVulkanGraphicsRequirements2KHR>(instance,"xrGetVulkanGraphicsRequirements2KHR")(instance,system,&requirements));}
        const uint32_t minApi=VK_MAKE_API_VERSION(0,XR_VERSION_MAJOR(requirements.minApiVersionSupported),XR_VERSION_MINOR(requirements.minApiVersionSupported),0);
        const uint32_t maxApi=VK_MAKE_API_VERSION(0,XR_VERSION_MAJOR(requirements.maxApiVersionSupported),XR_VERSION_MINOR(requirements.maxApiVersionSupported),0);
        uint32_t loaderApi=VK_API_VERSION_1_0;
        auto enumVersion=reinterpret_cast<PFN_vkEnumerateInstanceVersion>(vkGetInstanceProcAddr(VK_NULL_HANDLE,"vkEnumerateInstanceVersion"));if(enumVersion)VK(enumVersion(&loaderApi));
        const uint32_t api=std::min({loaderApi,maxApi,(opt.upscaler==4||opt.fsrInteractive)?VK_API_VERSION_1_2:VK_API_VERSION_1_3});if(api<minApi)throw std::runtime_error("Vulkan loader below OpenXR minimum");
        VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};ai.pApplicationName="Boxplorer2 Vulkan";ai.applicationVersion=12;ai.pEngineName="Boxplorer2";ai.apiVersion=api;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&ai;
        ngx.requested=opt.upscaler==3||(opt.unified&&(!opt.desktop||opt.dlssInteractive));ngx.verbose=opt.debug;ngx.mode=opt.dlssMode;ngx.preset=opt.dlssPreset;
        std::vector<const char*> ngxInstanceExt;if(ngx.requested&&(api<VK_API_VERSION_1_2||!ngx.instanceExtensions(assets,ngxInstanceExt))){ngx.requested=false;ngxInstanceExt.clear();std::cerr<<"DLSS instance requirements not met; Bilinear fallback.\n";}
        const char* validation="VK_LAYER_KHRONOS_validation";VkDebugUtilsMessengerCreateInfoEXT debugCI{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        VkLayerSettingsCreateInfoEXT layerCI{VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT};VkBool32 yes=VK_TRUE;VkLayerSettingEXT settings[]={{validation,"validate_sync",VK_LAYER_SETTING_TYPE_BOOL32_EXT,1,&yes},{validation,"gpuav_enable",VK_LAYER_SETTING_TYPE_BOOL32_EXT,1,&yes}};
        if(opt.debug){uint32_t count=0;VK(vkEnumerateInstanceLayerProperties(&count,nullptr));std::vector<VkLayerProperties> layers(count);VK(vkEnumerateInstanceLayerProperties(&count,layers.data()));if(std::none_of(layers.begin(),layers.end(),[&](const auto& x){return std::strcmp(x.layerName,validation)==0;}))throw std::runtime_error("Validation layer missing. Install Vulkan SDK validation layers.");
            auto hasExt=[&](const char* layer,const char* name){uint32_t n=0;if(vkEnumerateInstanceExtensionProperties(layer,&n,nullptr)!=VK_SUCCESS)return false;std::vector<VkExtensionProperties> ex(n);if(vkEnumerateInstanceExtensionProperties(layer,&n,ex.data())!=VK_SUCCESS)return false;return std::any_of(ex.begin(),ex.end(),[&](const auto& x){return std::strcmp(x.extensionName,name)==0;});};
            auto add=[&](const char* name){if(std::none_of(ngxInstanceExt.begin(),ngxInstanceExt.end(),[&](const char* x){return std::strcmp(x,name)==0;}))ngxInstanceExt.push_back(name);};
            if(!hasExt(nullptr,VK_EXT_DEBUG_UTILS_EXTENSION_NAME)&&!hasExt(validation,VK_EXT_DEBUG_UTILS_EXTENSION_NAME))throw std::runtime_error("VK_EXT_debug_utils unavailable");add(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            if(!hasExt(validation,VK_EXT_LAYER_SETTINGS_EXTENSION_NAME)&&!hasExt(nullptr,VK_EXT_LAYER_SETTINGS_EXTENSION_NAME))throw std::runtime_error("VK_EXT_layer_settings unavailable; update Vulkan validation SDK");add(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME);
            ci.enabledLayerCount=1;ci.ppEnabledLayerNames=&validation;debugCI.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;debugCI.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;debugCI.pfnUserCallback=validationCallback;debugCI.pUserData=this;layerCI.settingCount=1;layerCI.pSettings=opt.debugGpu?settings+1:settings;layerCI.pNext=&debugCI;ci.pNext=&layerCI;
            std::ofstream(assets/"vulkan_validation.log",std::ios::app)<<"=== V12.4.11 FSR3 VR interactive validation session ("<<(opt.debugGpu?"GPU assisted":"synchronization")<<") ===\n";
        }
        #ifdef _WIN32
        if(opt.desktop){for(const char* ext:{VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_WIN32_SURFACE_EXTENSION_NAME})if(std::none_of(ngxInstanceExt.begin(),ngxInstanceExt.end(),[&](const char* x){return std::strcmp(x,ext)==0;}))ngxInstanceExt.push_back(ext);}
#endif
        ci.enabledExtensionCount=uint32_t(ngxInstanceExt.size());ci.ppEnabledExtensionNames=ngxInstanceExt.data();
        XrVulkanInstanceCreateInfoKHR xci{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};xci.systemId=system;xci.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;xci.vulkanCreateInfo=&ci;VkResult result=VK_SUCCESS;
        if(opt.offscreenProbe){VK(vkCreateInstance(&ci,nullptr,&vkInstance));}else{XR(xrProc<PFN_xrCreateVulkanInstanceKHR>(instance,"xrCreateVulkanInstanceKHR")(instance,&xci,&vkInstance,&result));VK(result);}
        if(opt.debug){auto fn=reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(vkInstance,"vkCreateDebugUtilsMessengerEXT"));if(!fn)throw std::runtime_error("Debug messenger missing");VK(fn(vkInstance,&debugCI,nullptr,&debugMessenger));std::cout<<"Vulkan validation enabled ("<<(opt.debugGpu?"GPU assisted":"synchronization")<<")\n";}
#ifdef _WIN32
        if(opt.desktop){VkWin32SurfaceCreateInfoKHR surface{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};surface.hinstance=GetModuleHandleW(nullptr);surface.hwnd=desktopWindow;VK(vkCreateWin32SurfaceKHR(vkInstance,&surface,nullptr,&desktopSurface));}
#endif
        XrVulkanGraphicsDeviceGetInfoKHR gi{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR};gi.systemId=system;gi.vulkanInstance=vkInstance;if(opt.offscreenProbe){uint32_t count=0;VK(vkEnumeratePhysicalDevices(vkInstance,&count,nullptr));std::vector<VkPhysicalDevice> devices(count);VK(vkEnumeratePhysicalDevices(vkInstance,&count,devices.data()));for(auto candidate:devices){VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(candidate,&p);if(desktopDeviceOK(candidate)&&std::string(p.deviceName).find("RTX 5070 Ti")!=std::string::npos){physical=candidate;break;}}if(!physical&&opt.desktop){for(auto candidate:devices){VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(candidate,&p);if(desktopDeviceOK(candidate)&&p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU){physical=candidate;break;}}}if(!physical&&!opt.offscreenDLSS)for(auto candidate:devices)if(desktopDeviceOK(candidate)){physical=candidate;break;}if(!physical)throw std::runtime_error("Offscreen diagnostic requires compatible Vulkan device (RTX 5070 Ti for NGX test)");}else{XR(xrProc<PFN_xrGetVulkanGraphicsDevice2KHR>(instance,"xrGetVulkanGraphicsDevice2KHR")(instance,&gi,&physical));}
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);std::cout<<"GPU: "<<props.deviceName<<" API "<<VK_VERSION_MAJOR(api)<<'.'<<VK_VERSION_MINOR(api)<<std::endl;
        uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(physical,&n,nullptr);std::vector<VkQueueFamilyProperties> families(n);vkGetPhysicalDeviceQueueFamilyProperties(physical,&n,families.data());bool found=false;for(uint32_t i=0;i<n;++i)if(families[i].queueCount&&((families[i].queueFlags&(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))==(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))&&desktopQueueOK(physical,i)){family=i;found=true;break;}if(!found)throw std::runtime_error("No Vulkan graphics queue");timestampBits=families[family].timestampValidBits;timestampPeriod=props.limits.timestampPeriod;uboStride=(sizeof(Scene::FrameUBO)+props.limits.minUniformBufferOffsetAlignment-1)/props.limits.minUniformBufferOffsetAlignment*props.limits.minUniformBufferOffsetAlignment;
        float priority=1;VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qi.queueFamilyIndex=family;qi.queueCount=1;qi.pQueuePriorities=&priority;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
        // SteamVR can create geometry-capable shader modules on the application's
        // logical device. Request only features advertised by this physical GPU.
        VkPhysicalDeviceFeatures availableCore{};vkGetPhysicalDeviceFeatures(physical,&availableCore);
        VkPhysicalDeviceFeatures runtimeFeatures{};runtimeFeatures.geometryShader=availableCore.geometryShader;
        if(opt.aerPixelStats){if(!availableCore.fragmentStoresAndAtomics)throw std::runtime_error("AER pixel stats require fragmentStoresAndAtomics");runtimeFeatures.fragmentStoresAndAtomics=VK_TRUE;}
        VkPhysicalDeviceFeatures enabled=runtimeFeatures;di.pEnabledFeatures=&enabled;
        std::cout<<"OpenXR geometryShader compatibility: "<<(enabled.geometryShader?"enabled":"not supported")<<std::endl;
        if(props.vendorID!=0x10de)ngx.requested=false;std::vector<const char*> ngxDeviceExt;VkPhysicalDeviceBufferDeviceAddressFeatures bda{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
        if(ngx.requested){
            VkPhysicalDeviceFeatures2 available{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};available.pNext=&bda;vkGetPhysicalDeviceFeatures2(physical,&available);
            VkFormatProperties depthProps{},motionProps{},outputProps{};vkGetPhysicalDeviceFormatProperties(physical,VK_FORMAT_R32_SFLOAT,&depthProps);vkGetPhysicalDeviceFormatProperties(physical,VK_FORMAT_R32G32_SFLOAT,&motionProps);vkGetPhysicalDeviceFormatProperties(physical,VK_FORMAT_R16G16B16A16_SFLOAT,&outputProps);
            const VkFormatFeatureFlags needed=VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if(!available.features.shaderStorageImageWriteWithoutFormat)std::cerr<<"NGX requires shaderStorageImageWriteWithoutFormat, not supported by this device.\n";
            if(!available.features.shaderStorageImageWriteWithoutFormat||!available.features.shaderStorageImageExtendedFormats||!bda.bufferDeviceAddress||(depthProps.optimalTilingFeatures&needed)!=needed||(motionProps.optimalTilingFeatures&needed)!=needed||(outputProps.optimalTilingFeatures&needed)!=needed||!ngx.deviceExtensions(vkInstance,physical,ngxDeviceExt)){ngx.requested=false;ngxDeviceExt.clear();std::cerr<<"DLSS device requirements not met; Bilinear fallback.\n";}
            else {enabled.shaderStorageImageExtendedFormats=VK_TRUE;enabled.shaderStorageImageWriteWithoutFormat=available.features.shaderStorageImageWriteWithoutFormat;enabled.shaderStorageImageReadWithoutFormat=available.features.shaderStorageImageReadWithoutFormat;std::cout<<"NGX shaderStorageImageWriteWithoutFormat: enabled; shaderStorageImageReadWithoutFormat: "<<(enabled.shaderStorageImageReadWithoutFormat?"enabled":"not supported")<<std::endl;enabled.shaderInt64=available.features.shaderInt64;di.pEnabledFeatures=&enabled;bda.bufferDeviceAddressCaptureReplay=VK_FALSE;bda.bufferDeviceAddressMultiDevice=VK_FALSE;di.pNext=&bda;di.enabledExtensionCount=uint32_t(ngxDeviceExt.size());di.ppEnabledExtensionNames=ngxDeviceExt.data();}
        }
        // OpenXR runtimes can create their own shader modules on our device. In
        // Vulkan 1.2 the old combined ShaderViewportIndexLayerEXT capability
        // is not covered merely by using a newer API version. Enable the
        // legacy NV alias if advertised; do not require it on other GPUs.
        uint32_t compatCount=0;VK(vkEnumerateDeviceExtensionProperties(physical,nullptr,&compatCount,nullptr));
        std::vector<VkExtensionProperties> compatProps(compatCount);VK(vkEnumerateDeviceExtensionProperties(physical,nullptr,&compatCount,compatProps.data()));
        const uint32_t deviceApi=std::min(api,props.apiVersion);
        auto supports=[&](const char* name){return std::any_of(compatProps.begin(),compatProps.end(),[&](const auto& e){return std::strcmp(e.extensionName,name)==0;});};
        std::vector<const char*> compatibilityExt;
        if(opt.desktop){compatibilityExt.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
#ifndef BOXPLORER_FSR3_LEGACY
            if(opt.fsrInteractive){VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR d{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR};VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};f.pNext=&d;if(supports(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME))vkGetPhysicalDeviceFeatures2(physical,&f);if(deviceApi<VK_API_VERSION_1_2||!d.computeDerivativeGroupLinear){opt.fsrInteractive=false;std::cerr<<"Desktop: FSR3 requirements unavailable; spatial fallback.\n";}}
#endif
        }
        VkPhysicalDeviceVulkan11Features fsr11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
        VkPhysicalDeviceVulkan12Features fsr12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        // Individual Vulkan 1.2 feature structs for OpenXR: SteamVR appends its own timeline semaphore feature struct.
        VkPhysicalDeviceShaderFloat16Int8Features vrFloat{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES};
        VkPhysicalDevice8BitStorageFeatures vrStorage8{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_8BIT_STORAGE_FEATURES};
        VkPhysicalDeviceDescriptorIndexingFeatures vrIndex{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
        VkPhysicalDeviceVulkanMemoryModelFeatures vrMemory{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES};
        VkPhysicalDeviceShaderSubgroupExtendedTypesFeatures vrSubTypes{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_EXTENDED_TYPES_FEATURES};
        VkPhysicalDeviceSynchronization2Features fsrSync{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES};
        VkPhysicalDeviceSubgroupSizeControlFeatures fsrSub{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES};
        VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR fsrDerivatives{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR};
        if(opt.upscaler==4||opt.fsrInteractive){
            std::cout<<"FSR3 adapter vendor="<<props.vendorID<<" device="<<props.deviceID<<std::endl;
            if(deviceApi<VK_API_VERSION_1_2)throw std::runtime_error("FSR3 probe requires Vulkan 1.2");
            // Advertised capability queries in AMD's backend select FP16 and wave-size permutations.
            // Mirror supported feature bits rather than enabling unsupported ones.
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};features.pNext=&fsr11;fsr11.pNext=&fsr12;
            void** tail=&fsr12.pNext;
            if(supports(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME)){*tail=&fsrSync;tail=&fsrSync.pNext;compatibilityExt.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);}
            if(supports(VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME)){*tail=&fsrSub;tail=&fsrSub.pNext;compatibilityExt.push_back(VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME);}
            const bool derivativesSupported=supports(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME);
#ifndef BOXPLORER_FSR3_LEGACY
            if(!derivativesSupported)throw std::runtime_error("FSR3 requires VK_KHR_compute_shader_derivatives; extension not advertised");
#endif
            if(derivativesSupported){*tail=&fsrDerivatives;tail=&fsrDerivatives.pNext;compatibilityExt.push_back(VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME);}
            *tail=nullptr;vkGetPhysicalDeviceFeatures2(physical,&features);
#ifndef BOXPLORER_FSR3_LEGACY
            if(!fsrDerivatives.computeDerivativeGroupLinear)throw std::runtime_error("FSR3 requires computeDerivativeGroupLinear; feature not supported");
#endif
            std::cout<<"FSR3 compute derivatives: linear="<<fsrDerivatives.computeDerivativeGroupLinear<<" quads="<<fsrDerivatives.computeDerivativeGroupQuads<<std::endl;
            // Sparse residency and protected memory are not needed. Keep enabled features local to this separate device.
            enabled=runtimeFeatures;
            enabled.shaderStorageImageExtendedFormats=features.features.shaderStorageImageExtendedFormats;
            enabled.shaderStorageImageReadWithoutFormat=features.features.shaderStorageImageReadWithoutFormat;
            enabled.shaderStorageImageWriteWithoutFormat=features.features.shaderStorageImageWriteWithoutFormat;
            enabled.shaderInt16=features.features.shaderInt16;enabled.shaderInt64=features.features.shaderInt64;
            enabled.shaderImageGatherExtended=features.features.shaderImageGatherExtended;
            enabled.shaderSampledImageArrayDynamicIndexing=features.features.shaderSampledImageArrayDynamicIndexing;
            enabled.shaderStorageImageArrayDynamicIndexing=features.features.shaderStorageImageArrayDynamicIndexing;
            enabled.shaderStorageBufferArrayDynamicIndexing=features.features.shaderStorageBufferArrayDynamicIndexing;
            enabled.samplerAnisotropy=features.features.samplerAnisotropy;
            auto f11=fsr11;auto f12=fsr12;
            fsr11={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};fsr11.pNext=&fsr12;fsr11.storageBuffer16BitAccess=f11.storageBuffer16BitAccess;fsr11.uniformAndStorageBuffer16BitAccess=f11.uniformAndStorageBuffer16BitAccess;
            fsr12={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};fsr12.pNext=f12.pNext;
            fsr12.shaderFloat16=f12.shaderFloat16;fsr12.shaderInt8=f12.shaderInt8;fsr12.storageBuffer8BitAccess=f12.storageBuffer8BitAccess;fsr12.uniformAndStorageBuffer8BitAccess=f12.uniformAndStorageBuffer8BitAccess;
            fsr12.descriptorIndexing=f12.descriptorIndexing;fsr12.descriptorBindingPartiallyBound=f12.descriptorBindingPartiallyBound;fsr12.runtimeDescriptorArray=f12.runtimeDescriptorArray;
            fsr12.shaderSampledImageArrayNonUniformIndexing=f12.shaderSampledImageArrayNonUniformIndexing;fsr12.shaderStorageImageArrayNonUniformIndexing=f12.shaderStorageImageArrayNonUniformIndexing;fsr12.shaderStorageBufferArrayNonUniformIndexing=f12.shaderStorageBufferArrayNonUniformIndexing;
            fsr12.vulkanMemoryModel=f12.vulkanMemoryModel;fsr12.vulkanMemoryModelDeviceScope=f12.vulkanMemoryModelDeviceScope;fsr12.shaderSubgroupExtendedTypes=f12.shaderSubgroupExtendedTypes;
            di.pEnabledFeatures=&enabled;di.pNext=&fsr11;
            if(!opt.offscreenProbe){
                // Keep the queried feature bits, but do not submit the aggregate Vulkan12 struct to OpenXR.
                // SteamVR 2.19.7 adds VkPhysicalDeviceTimelineSemaphoreFeatures; VUID 02830 forbids both.
                vrFloat.shaderFloat16=fsr12.shaderFloat16;vrFloat.shaderInt8=fsr12.shaderInt8;
                vrStorage8.storageBuffer8BitAccess=fsr12.storageBuffer8BitAccess;vrStorage8.uniformAndStorageBuffer8BitAccess=fsr12.uniformAndStorageBuffer8BitAccess;
                vrIndex.descriptorBindingPartiallyBound=fsr12.descriptorBindingPartiallyBound;vrIndex.runtimeDescriptorArray=fsr12.runtimeDescriptorArray;
                vrIndex.shaderSampledImageArrayNonUniformIndexing=fsr12.shaderSampledImageArrayNonUniformIndexing;vrIndex.shaderStorageImageArrayNonUniformIndexing=fsr12.shaderStorageImageArrayNonUniformIndexing;vrIndex.shaderStorageBufferArrayNonUniformIndexing=fsr12.shaderStorageBufferArrayNonUniformIndexing;
                vrMemory.vulkanMemoryModel=fsr12.vulkanMemoryModel;vrMemory.vulkanMemoryModelDeviceScope=fsr12.vulkanMemoryModelDeviceScope;
                vrSubTypes.shaderSubgroupExtendedTypes=fsr12.shaderSubgroupExtendedTypes;
                fsr11.pNext=&vrFloat;vrFloat.pNext=&vrStorage8;vrStorage8.pNext=&vrIndex;vrIndex.pNext=&vrMemory;vrMemory.pNext=&vrSubTypes;vrSubTypes.pNext=fsr12.pNext;
                std::cout<<"FSR3 OpenXR: individual Vulkan 1.2 features (runtime owns timeline semaphore feature)"<<std::endl;
            }

            if(supports(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME))compatibilityExt.push_back(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
            if(supports(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME))compatibilityExt.push_back(VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME);
            // The legacy FFX backend tests advertised dedicated allocation support, then
            // calls the KHR spelling of vkGetBufferMemoryRequirements2 unconditionally.
            // Core Vulkan 1.1 promotion does not guarantee that the KHR name is exposed.
            const bool dedicatedAllocation=supports(VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME);
            const bool memoryRequirements2=supports(VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME);
#ifdef BOXPLORER_FSR3_LEGACY
            if(dedicatedAllocation&&!memoryRequirements2)throw std::runtime_error("Legacy FSR3 needs VK_KHR_get_memory_requirements2 with advertised dedicated allocation");
#endif
            if(memoryRequirements2)compatibilityExt.push_back(VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME);
            if(dedicatedAllocation)compatibilityExt.push_back(VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME);
            std::cout<<"FSR3 memory extensions: requirements2="<<memoryRequirements2<<" dedicatedAllocation="<<dedicatedAllocation<<std::endl;
            std::cout<<"FSR3 Vulkan features: fp16="<<fsr12.shaderFloat16<<" storage16="<<fsr11.storageBuffer16BitAccess<<" sync2="<<fsrSync.synchronization2<<" subgroupSizeControl="<<fsrSub.subgroupSizeControl<<std::endl;
        }
        if(deviceApi<VK_API_VERSION_1_2&&supports(VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME))compatibilityExt.push_back(VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME);
        else if(supports(VK_NV_VIEWPORT_ARRAY2_EXTENSION_NAME))compatibilityExt.push_back(VK_NV_VIEWPORT_ARRAY2_EXTENSION_NAME);
        auto addCompatibility=[&](){for(const char* ext:compatibilityExt)if(std::none_of(ngxDeviceExt.begin(),ngxDeviceExt.end(),[&](const char* e){return std::strcmp(e,ext)==0;}))ngxDeviceExt.push_back(ext);di.enabledExtensionCount=uint32_t(ngxDeviceExt.size());di.ppEnabledExtensionNames=ngxDeviceExt.empty()?nullptr:ngxDeviceExt.data();};
        addCompatibility();
        // FSR and NGX require separate feature chains; combine only individual structs in VR.
        if(opt.unified&&ngx.requested&&opt.fsrInteractive){if(opt.desktop){fsr12.bufferDeviceAddress=VK_TRUE;}else{bda.pNext=const_cast<void*>(di.pNext);di.pNext=&bda;}}
        std::cout<<"Legacy shader viewport/layer compatibility: "<<(compatibilityExt.empty()?"not advertised":compatibilityExt.front())<<std::endl;
        XrVulkanDeviceCreateInfoKHR xdi{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};xdi.systemId=system;xdi.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;xdi.vulkanPhysicalDevice=physical;xdi.vulkanCreateInfo=&di;
        if(opt.offscreenProbe){auto r=vkCreateDevice(physical,&di,nullptr,&device);if(opt.desktop&&r!=VK_SUCCESS&&ngx.requested){ngx.requested=false;device=VK_NULL_HANDLE;di.pNext=opt.fsrInteractive?static_cast<void*>(&fsr11):nullptr;fsr12.bufferDeviceAddress=VK_FALSE;ngxDeviceExt.clear();addCompatibility();r=vkCreateDevice(physical,&di,nullptr,&device);}VK(r);}else{auto createDevice=xrProc<PFN_xrCreateVulkanDeviceKHR>(instance,"xrCreateVulkanDeviceKHR");XrResult xrDevice=createDevice(instance,&xdi,&device,&result);
        if(ngx.requested&&device==VK_NULL_HANDLE&&(XR_FAILED(xrDevice)||result!=VK_SUCCESS)){std::cerr<<"DLSS Vulkan device creation rejected; retry normal device.\n";ngx.requested=false;di.pNext=opt.unified?static_cast<void*>(&fsr11):nullptr;if(!opt.unified)enabled=runtimeFeatures;di.pEnabledFeatures=&enabled;ngxDeviceExt.clear();addCompatibility();result=VK_SUCCESS;xrDevice=createDevice(instance,&xdi,&device,&result);}XR(xrDevice);VK(result);}vkGetDeviceQueue(device,family,0,&queue);
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.queueFamilyIndex=family;pi.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;VK(vkCreateCommandPool(device,&pi,nullptr,&commandPool));
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};VK(vkCreateFence(device,&fi,nullptr,&fence));
        if(timestampBits){VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};q.queryType=VK_QUERY_TYPE_TIMESTAMP;q.queryCount=10;if(vkCreateQueryPool(device,&q,nullptr,&queries)!=VK_SUCCESS)queries=VK_NULL_HANDLE;}
    }
    void initSession(){
        XrGraphicsBindingVulkan2KHR binding{XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR};binding.instance=vkInstance;binding.physicalDevice=physical;binding.device=device;binding.queueFamilyIndex=family;binding.queueIndex=0;
        XrSessionCreateInfo ci{XR_TYPE_SESSION_CREATE_INFO};ci.next=&binding;ci.systemId=system;XR(xrCreateSession(instance,&ci,&session));
        XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;ri.poseInReferenceSpace.orientation.w=1;XR(xrCreateReferenceSpace(session,&ri,&space));
        uint32_t n=0;XR(xrEnumerateSwapchainFormats(session,0,&n,nullptr));std::vector<int64_t> formats(n);XR(xrEnumerateSwapchainFormats(session,n,&n,formats.data()));
        for(auto f:{VK_FORMAT_R8G8B8A8_SRGB,VK_FORMAT_B8G8R8A8_SRGB,VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_B8G8R8A8_UNORM})if(std::find(formats.begin(),formats.end(),int64_t(f))!=formats.end()){format=f;break;}
        if(format==VK_FORMAT_UNDEFINED)throw std::runtime_error("No supported 8-bit RGBA/BGRA swapchain format");srgb=format==VK_FORMAT_R8G8B8A8_SRGB||format==VK_FORMAT_B8G8R8A8_SRGB;
        XR(xrEnumerateViewConfigurationViews(instance,system,Stereo,0,&n,nullptr));if(n!=2)throw std::runtime_error("Expected 2 primary stereo views");std::vector<XrViewConfigurationView> views(n,{XR_TYPE_VIEW_CONFIGURATION_VIEW});XR(xrEnumerateViewConfigurationViews(instance,system,Stereo,n,&n,views.data()));
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);maxTargetW=std::min(props.limits.maxFramebufferWidth,props.limits.maxImageDimension2D);maxTargetH=std::min(props.limits.maxFramebufferHeight,props.limits.maxImageDimension2D);
        for(int i=0;i<2;++i){auto& e=eyes[i];auto& v=views[i];e.width=int(std::max(1.,std::min({double(v.maxImageRectWidth),double(props.limits.maxFramebufferWidth),std::round(v.recommendedImageRectWidth)})));e.height=int(std::max(1.,std::min({double(v.maxImageRectHeight),double(props.limits.maxFramebufferHeight),std::round(v.recommendedImageRectHeight)})));
            XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};sc.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;sc.format=format;sc.sampleCount=1;sc.width=e.width;sc.height=e.height;sc.faceCount=1;sc.arraySize=1;sc.mipCount=1;XR(xrCreateSwapchain(session,&sc,&e.swap));
            uint32_t count=0;XR(xrEnumerateSwapchainImages(e.swap,0,&count,nullptr));e.images.resize(count,{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});XR(xrEnumerateSwapchainImages(e.swap,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.images.data())));std::cout<<"Eye "<<i<<": "<<e.width<<'x'<<e.height<<", "<<count<<" images"<<std::endl;
        }
    }
    VkShaderModule module(const fs::path& path){std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)throw std::runtime_error("Cannot open SPIR-V: "+path.string());auto length=in.tellg();if(length<=0||std::streamoff(length)%4)throw std::runtime_error("Invalid SPIR-V size");std::vector<uint32_t> code(size_t(std::streamoff(length)/4));in.seekg(0);in.read(reinterpret_cast<char*>(code.data()),std::streamsize(length));if(!in||code[0]!=0x07230203)throw std::runtime_error("Invalid SPIR-V module");VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=code.size()*4;ci.pCode=code.data();VkShaderModule out{};const unsigned errorsBefore=validationErrors.load();VK(vkCreateShaderModule(device,&ci,nullptr,&out));if(opt.debug&&validationErrors.load()!=errorsBefore){std::lock_guard<std::mutex> lock(debugMutex);std::ofstream(assets/"vulkan_validation.log",std::ios::app)<<"Application shader creation reported validation errors: "<<path.string()<<std::endl;}return out;}
    VkPipeline makePipeline(const char* shader,VkRenderPass pass){
        VkShaderModule vert=module(assets/"shaders/fullscreen.vert.spv"),frag=VK_NULL_HANDLE;VkPipeline out=VK_NULL_HANDLE;
        try{frag=module(assets/"shaders"/(std::string(shader)+".frag.spv"));VkPipelineShaderStageCreateInfo stages[2]={{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vert;stages[0].pName="main";stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=frag;stages[1].pName="main";
            VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=1;vp.scissorCount=1;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1;
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
            VkPipelineColorBlendAttachmentState ca{};ca.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
            VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cb.attachmentCount=1;cb.pAttachments=&ca;
            VkDynamicState ds[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};dy.dynamicStateCount=2;dy.pDynamicStates=ds;
            VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};ci.stageCount=2;ci.pStages=stages;ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vp;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pColorBlendState=&cb;ci.pDynamicState=&dy;ci.layout=pipelineLayout;ci.renderPass=pass;ci.subpass=0;VK(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&out));
        }catch(...){if(frag)vkDestroyShaderModule(device,frag,nullptr);vkDestroyShaderModule(device,vert,nullptr);if(out)vkDestroyPipeline(device,out,nullptr);throw;}
        vkDestroyShaderModule(device,frag,nullptr);vkDestroyShaderModule(device,vert,nullptr);return out;
    }
    uint32_t memoryType(uint32_t bits,VkMemoryPropertyFlags required){VkPhysicalDeviceMemoryProperties mp{};vkGetPhysicalDeviceMemoryProperties(physical,&mp);for(uint32_t i=0;i<mp.memoryTypeCount;++i)if((bits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&required)==required)return i;throw std::runtime_error("No coherent host-visible Vulkan memory");}
    void initRender(){
        VkAttachmentDescription ad{};ad.format=format;ad.samples=VK_SAMPLE_COUNT_1_BIT;ad.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;ad.storeOp=VK_ATTACHMENT_STORE_OP_STORE;ad.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;ad.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;ad.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;ad.finalLayout=opt.desktop?VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        VkAttachmentReference ar{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&ar;
        VkSubpassDependency dep{};dep.srcSubpass=VK_SUBPASS_EXTERNAL;dep.dstSubpass=0;dep.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dep.dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dep.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};ri.attachmentCount=1;ri.pAttachments=&ad;ri.subpassCount=1;ri.pSubpasses=&sub;ri.dependencyCount=1;ri.pDependencies=&dep;VK(vkCreateRenderPass(device,&ri,nullptr,&renderPass));
        // Source and reconstructed images store display-encoded RGB in UNORM, not sRGB.
        ad.format=VK_FORMAT_R8G8B8A8_UNORM;ad.finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkSubpassDependency deps[2]={dep,{}};
        deps[1].srcSubpass=0;deps[1].dstSubpass=VK_SUBPASS_EXTERNAL;deps[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;deps[1].dstStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;deps[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;deps[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        ri.dependencyCount=2;ri.pDependencies=deps;VK(vkCreateRenderPass(device,&ri,nullptr,&offPass));
        ad.format=VK_FORMAT_R16G16B16A16_SFLOAT;VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(physical,ad.format,&fp);const VkFormatFeatureFlags needed=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;if((fp.optimalTilingFeatures&needed)!=needed)throw std::runtime_error("GPU lacks filterable RGBA16F render targets");VK(vkCreateRenderPass(device,&ri,nullptr,&scenePass));
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sci.magFilter=VK_FILTER_LINEAR;sci.minFilter=VK_FILTER_LINEAR;sci.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;sci.addressModeU=sci.addressModeV=sci.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;sci.maxLod=0;VK(vkCreateSampler(device,&sci,nullptr,&sampler));sci.addressModeU=sci.addressModeV=sci.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;sci.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;sci.maxLod=14;VK(vkCreateSampler(device,&sci,nullptr,&textureSampler));
        VkDescriptorSetLayoutBinding b[11]{};b[0]={0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_COMPUTE_BIT,nullptr};b[1]={1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_COMPUTE_BIT,nullptr};b[2]={2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};b[3]={3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};b[4]={4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};b[5]={5,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
        b[6]={6,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        b[7]={7,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};b[8]={8,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};b[9]={9,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};b[10]={10,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};li.bindingCount=11;li.pBindings=b;VK(vkCreateDescriptorSetLayout(device,&li,nullptr,&setLayout));
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pli.setLayoutCount=1;pli.pSetLayouts=&setLayout;VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,112};pli.pushConstantRangeCount=1;pli.pPushConstantRanges=&pc;VK(vkCreatePipelineLayout(device,&pli,nullptr,&pipelineLayout));
        VkDescriptorPoolSize ps[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,12},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,48},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,36},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,36u}};VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=12;pi.poolSizeCount=4;pi.pPoolSizes=ps;VK(vkCreateDescriptorPool(device,&pi,nullptr,&descriptorPool));
        VkDescriptorSetLayout layouts[12];std::fill_n(layouts,12,setLayout);VkDescriptorSetAllocateInfo sai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};sai.descriptorPool=descriptorPool;sai.descriptorSetCount=12;sai.pSetLayouts=layouts;VkDescriptorSet sets[12]{};VK(vkAllocateDescriptorSets(device,&sai,sets));
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};cai.commandPool=commandPool;cai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;cai.commandBufferCount=2;VkCommandBuffer cmds[2]{};VK(vkAllocateCommandBuffers(device,&cai,cmds));
        for(int i=0;i<2;++i){auto& e=eyes[i];e.set=sets[i*4];e.postSource=sets[i*4+1];e.postRecon=sets[i*4+2];e.centerSet=sets[i*4+3];e.taaSet=sets[8+i];e.centerTaaSet=sets[10+i];e.cmd=cmds[i];
            for(auto& image:e.images){VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=image.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};VkImageView iv{};VK(vkCreateImageView(device,&vi,nullptr,&iv));e.views.push_back(iv);VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fi.renderPass=renderPass;fi.attachmentCount=1;fi.pAttachments=&e.views.back();fi.width=e.width;fi.height=e.height;fi.layers=1;VkFramebuffer fb{};VK(vkCreateFramebuffer(device,&fi,nullptr,&fb));e.framebuffers.push_back(fb);}
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=uboStride*2;bi.usage=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&bi,nullptr,&e.buffer));VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(device,e.buffer,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&e.memory));VK(vkBindBufferMemory(device,e.buffer,e.memory,0));VK(vkMapMemory(device,e.memory,0,uboStride*2,0,&e.mapped));
            VkDescriptorBufferInfo db{e.buffer,0,sizeof(Scene::FrameUBO)};VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};wr.dstSet=e.set;wr.dstBinding=0;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;wr.pBufferInfo=&db;for(auto ds:{e.set,e.postSource,e.postRecon,e.taaSet}){wr.dstSet=ds;vkUpdateDescriptorSets(device,1,&wr,0,nullptr);}db.offset=uboStride;for(auto ds:{e.centerSet,e.centerTaaSet}){wr.dstSet=ds;vkUpdateDescriptorSets(device,1,&wr,0,nullptr);}
        }
        if(opt.aerPixelStats){for(auto& e:eyes){
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=2*sizeof(uint32_t);bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&bi,nullptr,&e.statsBuffer));
            VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(device,e.statsBuffer,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&e.statsMemory));VK(vkBindBufferMemory(device,e.statsBuffer,e.statsMemory,0));void* mapped=nullptr;VK(vkMapMemory(device,e.statsMemory,0,bi.size,0,&mapped));e.statsMapped=static_cast<uint32_t*>(mapped);e.statsMapped[0]=e.statsMapped[1]=0;
            VkDescriptorBufferInfo db{e.statsBuffer,0,bi.size};VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};wr.dstBinding=9;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=&db;for(auto ds:{e.postSource,e.centerTaaSet}){wr.dstSet=ds;vkUpdateDescriptorSets(device,1,&wr,0,nullptr);}
        }}
        VkBufferCreateInfo pb{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};pb.size=sizeof(float);pb.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;pb.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&pb,nullptr,&probeBuffer));VkMemoryRequirements pm{};vkGetBufferMemoryRequirements(device,probeBuffer,&pm);VkMemoryAllocateInfo pa{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};pa.allocationSize=pm.size;pa.memoryTypeIndex=memoryType(pm.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&pa,nullptr,&probeMemory));VK(vkBindBufferMemory(device,probeBuffer,probeMemory,0));void* mapped=nullptr;VK(vkMapMemory(device,probeMemory,0,sizeof(float),0,&mapped));probeMapped=static_cast<float*>(mapped);*probeMapped=0.f;
        VkDescriptorBufferInfo db{probeBuffer,0,sizeof(float)};VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};wr.dstSet=eyes[0].set;wr.dstBinding=5;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=&db;vkUpdateDescriptorSets(device,1,&wr,0,nullptr);
        // Preview pixels are independent of FrameUBO (minimum UBO size is only 16 KiB).
        VkBufferCreateInfo pv{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};pv.size=PreviewW*PreviewH*sizeof(uint32_t);pv.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;pv.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&pv,nullptr,&previewBuffer));
        VkMemoryRequirements pr{};vkGetBufferMemoryRequirements(device,previewBuffer,&pr);VkMemoryAllocateInfo pa2{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};pa2.allocationSize=pr.size;pa2.memoryTypeIndex=memoryType(pr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&pa2,nullptr,&previewMemory));VK(vkBindBufferMemory(device,previewBuffer,previewMemory,0));void* pvMapped=nullptr;VK(vkMapMemory(device,previewMemory,0,pv.size,0,&pvMapped));previewMapped=static_cast<uint32_t*>(pvMapped);std::fill_n(previewMapped,PreviewW*PreviewH,0u);
        VkDescriptorBufferInfo pdi{previewBuffer,0,pv.size};VkWriteDescriptorSet pw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};pw.dstBinding=6;pw.descriptorCount=1;pw.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;pw.pBufferInfo=&pdi;for(auto& e:eyes)for(auto ds:{e.postSource,e.postRecon}){pw.dstSet=ds;vkUpdateDescriptorSets(device,1,&pw,0,nullptr);}
        if(scenes.empty())loadRegistry();ensureScene(selected);
        finalPipeline=makePipeline("composite",renderPass);if(opt.warpProbe&&opt.warpMode!=Warp::Off)warpPipeline=opt.warpRepair?makePipeline(repairShaderName(temporalWarpProbe()).c_str(),scenePass):makePipeline("afw_warp",renderPass);easuPipeline=makePipeline("easu",offPass);taaPipeline=makePipeline("taa",scenePass);
        VkShaderModule ns=module(assets/"shaders/nis.comp.spv");VkComputePipelineCreateInfo nc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};nc.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};nc.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;nc.stage.module=ns;nc.stage.pName="main";nc.layout=pipelineLayout;VkResult nr=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&nc,nullptr,&nisPipeline);vkDestroyShaderModule(device,ns,nullptr);if(nr!=VK_SUCCESS){nisPipeline=VK_NULL_HANDLE;std::cerr<<"NIS unavailable: VkResult "<<nr<<std::endl;}
    }
    void destroyTarget(Target& t){if(t.fb)vkDestroyFramebuffer(device,t.fb,nullptr);if(t.view)vkDestroyImageView(device,t.view,nullptr);if(t.image)vkDestroyImage(device,t.image,nullptr);if(t.memory)vkFreeMemory(device,t.memory,nullptr);t={};}
    void ensureTarget(Target& t,uint32_t w,uint32_t h,bool storage){
        if(t.w==w&&t.h==h&&t.fb)return;destroyTarget(t);t.w=w;t.h=h;
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};ci.imageType=VK_IMAGE_TYPE_2D;ci.format=storage?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_R16G16B16A16_SFLOAT;ci.extent={w,h,1};ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|(storage?VK_IMAGE_USAGE_STORAGE_BIT:0);ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;VK(vkCreateImage(device,&ci,nullptr,&t.image));
        VkMemoryRequirements mr{};vkGetImageMemoryRequirements(device,t.image,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&t.memory));VK(vkBindImageMemory(device,t.image,t.memory,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=t.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=ci.format;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};VK(vkCreateImageView(device,&vi,nullptr,&t.view));
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fi.renderPass=storage?offPass:scenePass;fi.attachmentCount=1;fi.pAttachments=&t.view;fi.width=w;fi.height=h;fi.layers=1;VK(vkCreateFramebuffer(device,&fi,nullptr,&t.fb));
    }
    void ensureStorage(Target& t,uint32_t w,uint32_t h,VkFormat fmt){
        if(t.image&&t.w==w&&t.h==h)return;destroyTarget(t);t.w=w;t.h=h;
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};ci.imageType=VK_IMAGE_TYPE_2D;ci.format=fmt;ci.extent={w,h,1};ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateImage(device,&ci,nullptr,&t.image));
        VkMemoryRequirements mr{};vkGetImageMemoryRequirements(device,t.image,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&t.memory));VK(vkBindImageMemory(device,t.image,t.memory,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=t.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=fmt;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};VK(vkCreateImageView(device,&vi,nullptr,&t.view));
    }
    void initDLSS(){
        if(opt.upscaler!=3&&!opt.unified)return;
        auto fallback=[&](){ngx.releaseFeatures();opt.upscaler=0;std::cerr<<"DLSS unavailable; using Bilinear.\n";};
        if(!ngx.requested||!ngx.init(vkInstance,physical,device)){fallback();return;}
        for(int i=0;i<2;++i)if(!ngx.size(i,eyes[i].width,eyes[i].height)){fallback();return;}
        if(!temporalPipeline){VkShaderModule sh=module(assets/"shaders/temporal.comp.spv");VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=sh;ci.stage.pName="main";ci.layout=pipelineLayout;auto r=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&temporalPipeline);vkDestroyShaderModule(device,sh,nullptr);if(r!=VK_SUCCESS){fallback();return;}}
        // Separate histories and feature instances. Submit creation before evaluation.
        for(int i=0;i<2;i++){auto cmd=eyes[i].cmd;VK(vkResetCommandBuffer(cmd,0));VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;VK(vkBeginCommandBuffer(cmd,&bi));bool ok=ngx.create(i,cmd,eyes[i].width,eyes[i].height);VK(vkEndCommandBuffer(cmd));if(opt.debug&&validationErrors.load()){VK(vkResetCommandBuffer(cmd,0));throw std::runtime_error("NGX creation validation error");}if(!ok){VK(vkResetCommandBuffer(cmd,0));fallback();return;}VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cmd;VK(vkResetFences(device,1,&fence));VK(vkQueueSubmit(queue,1,&si,fence));VK(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX));if(opt.debug&&validationErrors.load())throw std::runtime_error("NGX creation submission validation error");std::cout<<"DLSS eye "<<i<<": "<<ngx.sizes[i].w<<"x"<<ngx.sizes[i].h<<" -> "<<eyes[i].width<<"x"<<eyes[i].height<<std::endl;}
        ngx.ready=true;opt.scale=double(ngx.sizes[0].w)/eyes[0].width;
        dlssMin=0.;dlssMax=1.;for(int i=0;i<2;++i){dlssMin=std::max({dlssMin,double(ngx.minSizes[i].w)/eyes[i].width,double(ngx.minSizes[i].h)/eyes[i].height});dlssMax=std::min({dlssMax,double(ngx.sizes[i].w)/eyes[i].width,double(ngx.sizes[i].h)/eyes[i].height});}if(dlssMin>dlssMax)dlssMin=dlssMax=opt.scale;
        if(ngx.mode=="dlaa")dlssMin=dlssMax=1.;
        // Conservative: never render above optimal size; allocation is fixed at creation size.
        opt.scale=std::clamp(opt.scale,dlssMin,dlssMax);
        std::cout<<"DLSS experimental enabled: "<<ngx.mode<<" preset "<<ngx.preset<<". Allowed render scale "<<dlssMin*100<<".."<<dlssMax*100<<"%; interactive foveation locked OFF.\n";
    }
    void queryDlssModes(){
        dlssModes.clear();if(!ngx.ready)return;
        std::array<DLSS::Size,2> out{{{uint32_t(eyes[0].width),uint32_t(eyes[0].height)},{uint32_t(eyes[1].width),uint32_t(eyes[1].height)}}};
        for(const auto* m:{"dlaa","quality","balanced","performance","ultraperformance"})if(ngx.modeSupported(m,out))dlssModes.emplace_back(m);
        if(dlssModes.empty())dlssModes.push_back(ngx.mode);
    }
    bool switchDlssMode(std::string desired){
        if(!ngx.ready)return false;
        const auto old=ngx.mode;
        if(desired==old){nextMode=old;return true;}
        if(std::find(dlssModes.begin(),dlssModes.end(),desired)==dlssModes.end()){nextMode=old;return true;}
        VK(vkDeviceWaitIdle(device));ngx.releaseFeatures();ngx.mode=desired;opt.upscaler=3;initDLSS();
        if(!ngx.ready){ngx.mode=old;opt.upscaler=3;initDLSS();dlssModes.erase(std::remove(dlssModes.begin(),dlssModes.end(),desired),dlssModes.end());}
        nextMode=ngx.mode;opt.dlssMode=ngx.mode;resetHistory();dynamic.reset();for(auto& eye:eyes)eye.boundMode=-1;
        shutdownLog("DLSS preset requested="+desired+" actual="+ngx.mode+" ready="+std::to_string(ngx.ready));return ngx.ready;
    }
    void initFSR3(){
        if(opt.upscaler!=4)return;
        if(!opt.fsrInteractive&&selected>1&&!(temporalWarpProbe()&&Graphics::aerSupported(scenes[selected].key)))throw std::runtime_error("FSR3 first probe only supports rrrola and reflectoids");
        opt.scale=FSR3::scale(opt.fsr3Mode);
        std::array<DLSS::Size,2> in{},out{};
        for(int i=0;i<2;++i){out[i]={uint32_t(eyes[i].width),uint32_t(eyes[i].height)};in[i]={uint32_t(std::round(out[i].w*opt.scale)),uint32_t(std::round(out[i].h*opt.scale))};}
        shutdownLog("FSR3: entering backend initialization");
#ifdef BOXPLORER_FSR3_LEGACY
        // Prevent a null indirect call in the old SDK if the KHR entry point is absent.
        uint32_t extensionCount=0;VK(vkEnumerateDeviceExtensionProperties(physical,nullptr,&extensionCount,nullptr));
        std::vector<VkExtensionProperties> extensions(extensionCount);VK(vkEnumerateDeviceExtensionProperties(physical,nullptr,&extensionCount,extensions.data()));
        const bool dedicated=std::any_of(extensions.begin(),extensions.end(),[](const auto& e){return std::strcmp(e.extensionName,VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME)==0;});
        const bool requirementsKHR=vkGetDeviceProcAddr(device,"vkGetBufferMemoryRequirements2KHR")!=nullptr;
        const bool requirementsCore=vkGetDeviceProcAddr(device,"vkGetBufferMemoryRequirements2")!=nullptr;
        shutdownLog("FSR3 legacy memory functions: KHR="+std::to_string(requirementsKHR)+" core="+std::to_string(requirementsCore)+" dedicated="+std::to_string(dedicated));
        if(dedicated&&!requirementsKHR)throw std::runtime_error("Legacy FSR3: vkGetBufferMemoryRequirements2KHR is null; abort before AMD context creation");
#endif
        fsr3.init(physical,device,in,out);
        shutdownLog("FSR3: backend initialization returned; creating prepare pipeline");
        if(!fsrPreparePipeline){VkShaderModule sh=module(assets/"shaders/fsr3_prepare.comp.spv");VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=sh;ci.stage.pName="main";ci.layout=pipelineLayout;auto r=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&fsrPreparePipeline);vkDestroyShaderModule(device,sh,nullptr);VK(r);}
        shutdownLog("FSR3 both contexts initialized, mode="+opt.fsr3Mode);
    }
    static DLSS::Image resource(const Target& t,VkFormat f){return {t.image,t.view,f,t.w,t.h};}
    void temporalInputs(Eye& e,VkCommandBuffer cmd){
        for(auto* t:{&e.depth,&e.motion})barrier(cmd,t->image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,VK_ACCESS_SHADER_WRITE_BIT);
        if(opt.upscaler==4)barrier(cmd,e.fsr3Color.image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,opt.upscaler==4?fsrPreparePipeline:temporalPipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,&e.postSource,0,nullptr);vkCmdDispatch(cmd,(e.actualW+7)/8,(e.actualH+7)/8,1);
        for(auto* t:{&e.depth,&e.motion})barrier(cmd,t->image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        if(opt.upscaler==4)barrier(cmd,e.fsr3Color.image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
    }
    void bindImage(VkDescriptorSet ds,uint32_t binding,VkImageView view,bool storage){VkDescriptorImageInfo ii{storage?VK_NULL_HANDLE:sampler,view,storage?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};wr.dstSet=ds;wr.dstBinding=binding;wr.descriptorCount=1;wr.descriptorType=storage?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;wr.pImageInfo=&ii;vkUpdateDescriptorSets(device,1,&wr,0,nullptr);}
    void drawPass(VkCommandBuffer cmd,VkRenderPass pass,VkFramebuffer fb,uint32_t w,uint32_t h,VkPipeline pipeline,VkDescriptorSet ds){VkClearValue clear{};clear.color.float32[3]=1;VkRenderPassBeginInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};ri.renderPass=pass;ri.framebuffer=fb;ri.renderArea.extent={w,h};ri.clearValueCount=1;ri.pClearValues=&clear;vkCmdBeginRenderPass(cmd,&ri,VK_SUBPASS_CONTENTS_INLINE);VkViewport vp{0,0,float(w),float(h),0,1};VkRect2D rect{{0,0},{w,h}};vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rect);vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineLayout,0,1,&ds,0,nullptr);vkCmdDraw(cmd,3,1,0,0);vkCmdEndRenderPass(cmd);}
    void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout oldLayout,VkImageLayout newLayout,VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags accessSrc,VkAccessFlags accessDst){VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=oldLayout;b.newLayout=newLayout;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};b.srcAccessMask=accessSrc;b.dstAccessMask=accessDst;vkCmdPipelineBarrier(cmd,src,dst,0,0,nullptr,0,nullptr,1,&b);}
    int internalWidth(const Eye& e)const{return std::clamp(int(std::round(e.width*opt.scale)),1,int(maxTargetW));}
    int internalHeight(const Eye& e)const{return std::clamp(int(std::round(e.height*opt.scale)),1,int(maxTargetH));}
    double baseScale()const{return opt.scale*(foveated?peripheral:1.);}
    const char* upscaleName()const{if(opt.upscaler==4)return FSR3::probeName;if(opt.fsrInteractive&&nextUpscaler==4&&!fsrSceneCompatible())return "BILINEAR (FSR3 N/A)";if(dlssSelected())return dlssActive()?(ngx.mode=="dlaa"?"DLAA":"DLSS"):"BILINEAR (DLSS N/A)";double sc=baseScale();if(sc>1.)return "BILINEAR (SSAA)";return opt.upscaler==1?(sc<1?"FSR1":"BILINEAR (NATIVE)"):opt.upscaler==2?(!nisPipeline?"BILINEAR (NIS N/A)":sc>=.5&&sc<1?"NIS":"BILINEAR (RANGE)"):"BILINEAR";}
    void shutdownLog(const std::string& msg) noexcept {try{std::cerr<<"[shutdown] "<<msg<<std::endl;std::ofstream f(assets/"shutdown_v124.log",std::ios::app);f<<msg<<std::endl;}catch(...){}}
    static std::string cycleOption(const std::string& value,std::initializer_list<std::string> list,int delta){std::vector<std::string> a(list);auto it=std::find(a.begin(),a.end(),value);int n=int(a.size()),i=it==a.end()?0:int(it-a.begin());return a[(i+delta+n)%n];}
    std::vector<int> graphicsRows() const {auto rows=HUD::visibleGraphics(fsrActive(),dlssActive(),false,foveated&&!foveationLocked(),false,dof&&scenes[selected].depth&&!fsrActive()&&!dlssActive());if(opt.desktop){rows.erase(std::remove_if(rows.begin(),rows.end(),[](int a){return a==27||a==29||a==31||a==32||a==8||a==9||a==10;}),rows.end());}rows.push_back(33);return rows;}
    void saveIni(){for(auto& section:ini.sections)if(section.first.rfind("scene.",0)==0)section.second.erase("iterations");if(!ini.save())std::cerr<<"Cannot save settings: "<<ini.path<<std::endl;}
    void saveDesktopUpscale(int action){
        if(!opt.desktop||!ini.enabled||!profileReady||(action!=7&&action!=15&&action!=16))return;
        try{auto p=shaderProfile();Graphics::DesktopUpscale{nextUpscaler,opt.fsr3Mode,nextMode}.store(p,action);
            if(!p.save())throw std::runtime_error("Cannot save "+p.path.string());
            shutdownLog("Desktop upscaler saved: "+scenes[selected].key+" requested="+std::to_string(nextUpscaler));
        }catch(const std::exception& e){shutdownLog(std::string("Desktop profile save failed: ")+e.what());}
    }
    void saveMenuRow(){if(!ini.enabled||opt.desktop)return;const std::string g="graphics",sp=g,c="controls",scene="scene."+scenes[selected].key;
        if(menuTab==0&&profileReady){saveShaderProfile();ini.set("menu","tab",menuTab);ini.set("menu","graphics_action_v1318",savedRows[0]);ini.set("menu","controls_row",savedRows[1]);saveIni();return;}
        if(menuTab==0){switch(menuRow){
        case 0:break; // Iterations are transient.
        case 1:if(scenes[selected].steps)ini.set(scene,"raymarch_steps",preset.maxSteps);break;
        case 2:if(supportsDE())ini.set(g,"adaptive_scale",opt.adaptiveScale);break;
        case 3:if(supportsCollision())ini.set(g,"collision",collision);break;
        case 4:if(scenes[selected].adaptive)ini.set(g,"adaptive_march",opt.adaptive);break;
        case 6:if(fsrActive())break;if((dlssActive()&&foveated)||(!dlssActive()&&!dynamic.enabled))ini.set(sp,"render_scale",manualScale);break;
        case 7:if(opt.fsrInteractive){ini.set(g,"upscaler",nextUpscaler);break;}ini.set("dlss","enabled",nextUpscaler==3);if(nextUpscaler<3)ini.set(g,"upscaler",nextUpscaler);break;
        case 8:if(!fsrActive()){if(opt.dlssInteractive&&dlssActive())ini.set("dlss","hybrid_foveated",foveated);else ini.set(sp,"foveated",foveated);}break;
        case 9:if(foveated)ini.set(sp,"foveal_radius",radius);break;
        case 10:if(foveated&&!dlssActive())ini.set(sp,"peripheral_scale",peripheral);break;
        case 11:if(!fsrActive()&&queries){ini.set(sp,"dynamic",dynamic.enabled);if(!dlssActive())ini.set(sp,"render_scale",manualScale);}break;
        case 12:if(dynamic.enabled)ini.set(sp,"dynamic_ceiling",dynamic.ceiling);break;
        case 13:if(!fsrActive()&&!dlssActive())ini.set(sp,"fxaa",fxaa);break;
        case 14:if(!fsrActive()&&!dlssActive()&&scenes[selected].depth)ini.set(sp,"dof",dof);break;
        case 28:ini.set(sp,"dof_focus",dofFocus);break;
        case 15:if(opt.fsrInteractive)ini.set("fsr3","mode",opt.fsr3Mode);break;
        case 16:ini.set("dlss","preset",nextPreset);if(nextUpscaler==3)ini.set("dlss","enabled",1);break;
        case 17:break;
        case 18:ini.set(g,"taa",temporalAA);break;
        case 19:ini.set(g,"center_taa",centerAA);break;
        case 20:break;
        case 21:ini.set(sp,"dynamic_response",dynamic.interval);break;
        case 22:break;
        case 23:ini.set(sp,"dynamic_low",dynamic.low);break;
        case 24:ini.set(sp,"dynamic_high",dynamic.high);break;
        case 25:ini.set(g,"auto_hz",opt.autoHz);break;
        case 26:ini.set(g,"target_hz",opt.targetHz);break;
        }}else{switch(menuRow){case 0:ini.set(c,"rotation_speed",turnSpeed);break;case 1:flushMoveSpeed();break;case 2:ini.set(c,"roll_speed",rollSpeed);break;case 3:ini.set(c,"invert_y",invertY);break;case 4:ini.set(c,"boost_toggle",boostToggle);break;case 5:if(profileReady)saveShaderProfile();else ini.set(g,"collision",collision);break;}}
        ini.set("menu","tab",menuTab);ini.set("menu","graphics_action_v1318",savedRows[0]);ini.set("menu","controls_row",savedRows[1]);saveIni();
    }
    void poll(){XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};while(true){XrResult r=XR_CALL(xrPollEvent(instance,&event));if(r==XR_EVENT_UNAVAILABLE)break;XR(r);
            if(event.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){const auto& change=*reinterpret_cast<const XrEventDataSessionStateChanged*>(&event);if(change.session==session){state=change.state;std::cout<<"Session state "<<int(state)<<std::endl;if(state==XR_SESSION_STATE_READY&&!running&&!exitRequested){XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};bi.primaryViewConfigurationType=Stereo;XR(xrBeginSession(session,&bi));running=true;cadence.reset();lastSubmittedDisplay=0;dynamic.reset();resetHistory();}else if(state==XR_SESSION_STATE_STOPPING&&running){shutdownLog("xrEndSession begin");XR(xrEndSession(session));running=false;shutdownLog("xrEndSession OK");if(exitRequested)stoppedAt=Clock::now();}else if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)quit=true;}}
            else if(event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)quit=true;
            event={XR_TYPE_EVENT_DATA_BUFFER};}}
    void updateScale(XrPosef rawHead,double dt){
        double head[16];tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),head);
        double d=selected<2?Distance::sample(preset,selected,head+12):probeDistance;double old=world.value;
        world.enabled=opt.adaptiveScale&&supportsDE();
        world.update(d,dt,opt.desktop?0.:.5*physicalIPD*virtualIPD);warpDepthEstimate=std::isfinite(d)&&d>0?std::max(0.,d-.5*physicalIPD*virtualIPD*world.value):0.;auto local=tracking.local(rawHead);float t[]={local.position.x,local.position.y,local.position.z};
        VRMath::anchorScale(preset.camera,t,old*virtualIPD,world.value*virtualIPD);
    }
    bool keyboardHelp() const {
#ifdef _WIN32
        return (opt.desktop||desktopWindow)&&!desktopPadActive;
#else
        return false;
#endif
    }
    void input(XrPosef rawHead,double dt){
#ifdef _WIN32
        const bool menuWasClosable=HUD::cancelMenu(menu);auto now=Clock::now();if(!opt.desktop&&!keyboardHelp()&&!vrCursorMoved&&!desktopClickPending&&!confirmStart&&menu==2&&now-menuAt>std::chrono::seconds(5)){if(menu==3)blockEditUntilRelease=true;menu=0;}
        XINPUT_STATE p{}; WORD mousePulse=0; int mouseParamStep=0; bool desktopMenuOpened=false;
        const bool keyboardFocus=desktopWindow&&GetForegroundWindow()==desktopWindow;
        if(!keyboardFocus){releaseMouse(false);desktopClickPending=false;desktopWheel=desktopWheelRemainder=0;desktopEsc=desktopF1=desktopF2=false;}
        if((!opt.desktop&&state!=XR_SESSION_STATE_FOCUSED)||(opt.desktop&&!keyboardFocus)){releaseMouse(false);desktopClickPending=false;desktopWheel=desktopWheelRemainder=0;desktopEsc=desktopF1=desktopF2=false;buttons=lastDpad=0;blockParamUntilRelease=false;previousLT=previousRT=false;boost=false;return;}
        if(keyboardFocus){
            auto down=[](int k){return (GetAsyncKeyState(k)&0x8000)!=0;};
            auto physical=[&](UINT sc){return down(int(MapVirtualKeyW(sc,MAPVK_VSC_TO_VK_EX)));};
            auto bit=[&](int k,WORD b){if(down(k))p.Gamepad.wButtons|=b;};
            const bool esc=down(VK_ESCAPE),f1=down(VK_F1),f2=down(VK_F2);
            const bool escEdge=esc&&!desktopEsc,f1Edge=f1&&!desktopF1,f2Edge=f2&&!desktopF2;
            desktopEsc=esc;desktopF1=f1;desktopF2=f2;
            bit(VK_UP,XINPUT_GAMEPAD_DPAD_UP);bit(VK_DOWN,XINPUT_GAMEPAD_DPAD_DOWN);bit(VK_LEFT,XINPUT_GAMEPAD_DPAD_LEFT);bit(VK_RIGHT,XINPUT_GAMEPAD_DPAD_RIGHT);
            if(escEdge)mousePulse|=menu?XINPUT_GAMEPAD_B:XINPUT_GAMEPAD_START;
            if(f1Edge)mousePulse|=XINPUT_GAMEPAD_BACK;
            if(f2Edge&&!confirmHide&&!confirmStart&&!confirmQuit){menu=menu==2?0:2;menuAt=now;desktopMenuOpened=true;if(menu==2)HUD::navigateUsed(selected,paramIndex,paramComponent,0,0,true);}
            if(menu)bit(VK_RETURN,XINPUT_GAMEPAD_A);
            if(menu==2||menu==3)bit(VK_DELETE,XINPUT_GAMEPAD_Y);
            if(menu==0){bit(VK_PRIOR,XINPUT_GAMEPAD_X);bit(VK_NEXT,XINPUT_GAMEPAD_Y);}bit(VK_HOME,XINPUT_GAMEPAD_RIGHT_THUMB);bit(VK_SHIFT,XINPUT_GAMEPAD_LEFT_THUMB);
            if(menu==0){bit(VK_OEM_MINUS,XINPUT_GAMEPAD_A);bit(VK_OEM_PLUS,XINPUT_GAMEPAD_B);bit(VK_SUBTRACT,XINPUT_GAMEPAD_A);bit(VK_ADD,XINPUT_GAMEPAD_B);}
            if(physical(0x10))p.Gamepad.wButtons|=XINPUT_GAMEPAD_LEFT_SHOULDER;if(physical(0x12))p.Gamepad.wButtons|=XINPUT_GAMEPAD_RIGHT_SHOULDER;
            const UINT forwardKey=MapVirtualKeyW(0x11,MAPVK_VSC_TO_VK_EX);
            if(menu!=1&&menu!=3){p.Gamepad.sThumbLX=SHORT(32767*(int(physical(0x20))-int(physical(0x1e))));p.Gamepad.sThumbLY=SHORT(32767*(int(physical(0x11)&&!(menu==2&&(forwardKey=='W'||(opt.desktop&&forwardKey=='Z'))))-int(physical(0x1f))));}
            if(down(VK_OEM_4)||down(VK_F7)||((menu==0||menu==2)&&down('C')))p.Gamepad.bLeftTrigger=180;
            if(down(VK_OEM_6)||down(VK_F8)||(opt.desktop?Desktop::parameterIncrease(menu,forwardKey=='W',forwardKey=='Z',down('W'),down('Z')):((menu==2||(menu==0&&forwardKey!='W'))&&down('W'))))p.Gamepad.bRightTrigger=180;
            const double dxMouse=mouseDX,dyMouse=mouseDY;mouseDX=mouseDY=0.;
            const bool mouseMoved=dxMouse!=0.||dyMouse!=0.;
            const bool menuMouseMoved=vrCursorMoved;vrCursorMoved=false;
            const bool drag=mouseMode==Desktop::MouseMode::Look&&down(VK_RBUTTON)&&menu==0&&!escEdge&&!f1Edge&&!f2Edge;
            if(drag&&mouseMoved){double before[16],after[16];tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),before);Scene::rotate(preset.camera,-dxMouse*.0025,(invertY?-1.:1.)*-dyMouse*.0025);tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),after);for(int i=0;i<3;++i)preset.camera[12+i]+=before[12+i]-after[12+i];}
            if(menuMouseMoved&&menu)menuAt=now;
            const bool kbActivity=p.Gamepad.wButtons||p.Gamepad.sThumbLX||p.Gamepad.sThumbLY||p.Gamepad.bLeftTrigger||p.Gamepad.bRightTrigger||escEdge||f1Edge||f2Edge||desktopClickPending||desktopWheel||(mouseMoved&&drag)||menuMouseMoved;
            XINPUT_STATE pad{};bool padActivity=false;
            for(DWORD i=0;i<XUSER_MAX_COUNT;++i){XINPUT_STATE candidate{};if(XInputGetState(i,&candidate)!=ERROR_SUCCESS)continue;
                const auto& g=candidate.Gamepad;
                if(g.wButtons||g.bLeftTrigger>64||g.bRightTrigger>64||std::abs(int(g.sThumbLX))>XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE||std::abs(int(g.sThumbLY))>XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE||std::abs(int(g.sThumbRX))>XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE||std::abs(int(g.sThumbRY))>XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE){pad=candidate;padActivity=true;break;}}
            if(kbActivity)desktopPadActive=false;else if(padActivity)desktopPadActive=true;
            if(desktopPadActive&&padActivity)p=pad;
            if(desktopWheel&&!desktopClickPending){if(confirmQuit||confirmHide||confirmStart){desktopWheel=0;}else if(!menu){changeMoveSpeed(desktopWheel);desktopWheel=0;}else if(menu==2){mouseParamStep=desktopWheel;desktopWheel=0;menuAt=now;}else{const int direction=desktopWheel>0?1:-1;desktopWheel-=direction;mousePulse|=direction>0?XINPUT_GAMEPAD_DPAD_UP:XINPUT_GAMEPAD_DPAD_DOWN;}}
            if(desktopClickPending){desktopClickPending=false;RECT rc{};GetClientRect(desktopWindow,&rc);
                auto hit=opt.desktop?Desktop::hit(desktopHudRect,desktopHudRows,desktopClick.x,desktopClick.y,rc.right,rc.bottom):vrClickCursor.hit(desktopHudRows);
                const bool modal=confirmQuit||confirmHide||confirmStart;
                if(menu&&desktopHudMenu==menu&&desktopHudModal==modal&&desktopHudTab==(menu==1?menuTab:menu==3?loadTab:-1)&&hit.row>=0&&hit.row<desktopHudRows&&hit.row<int(desktopHudLines.size())){
                    menuAt=now;
                    const auto& line=desktopHudLines[hit.row];
                    if(confirmQuit||confirmHide||confirmStart){if(line.find("CONFIRM")!=std::string::npos)mousePulse|=hit.column<18?XINPUT_GAMEPAD_A:XINPUT_GAMEPAD_B;}
                    else if(menu==1){
                        if(hit.row==1){savedRows[menuTab]=menuRow;menuTab=hit.column<18?0:1;menuRow=savedRows[menuTab];}
                        else if(line.find("ESC CLOSE")!=std::string::npos||line.find("B/START CLOSE")!=std::string::npos)mousePulse|=XINPUT_GAMEPAD_B;
                        else if(menuTab==0){int action=Desktop::graphicsHitAction(desktopHudActions,hit.row);if(action>=0){menuRow=action;if(menuRow==33)confirmQuit=true;else mousePulse|=hit.column<18?XINPUT_GAMEPAD_DPAD_LEFT:XINPUT_GAMEPAD_DPAD_RIGHT;}}
                        else if(hit.row>=3&&hit.row<3+HUD::rowCount(1)){menuRow=hit.row-3;mousePulse|=hit.column<18?XINPUT_GAMEPAD_DPAD_LEFT:XINPUT_GAMEPAD_DPAD_RIGHT;}
                    }else if(menu==3){
                        if(hit.row==1)loadTab=hit.column<18?0:1;
                        else if(hit.row>=2&&hit.row<2+Catalog::loadingVisible){auto& list=catalog[loadTab];int idx=Catalog::firstVisible(loadRows[loadTab],int(list.size()))+hit.row-2;if(idx<int(list.size())){if(loadRows[loadTab]==idx)mousePulse|=XINPUT_GAMEPAD_A;loadRows[loadTab]=idx;}}
                        else if((desktopHudPreview&&Desktop::previewHit(hit,4+Catalog::loadingVisible))||line.find("PREVIEW")!=std::string::npos||line.find("ENTER LOAD")!=std::string::npos||line.find("A LOAD")!=std::string::npos)mousePulse|=XINPUT_GAMEPAD_A;
                        else if(line.find("DELETE HIDE")!=std::string::npos||line.find("DELETE SHADER")!=std::string::npos)mousePulse|=hit.column<18?XINPUT_GAMEPAD_B:XINPUT_GAMEPAD_Y;
                    }else if(menu==2){
                        if(hit.row>=2&&hit.row<12&&hit.column>=2&&hit.column<35){int r=hit.row-2,c=(hit.column-2)/11;if(HUD::paramName(selected,r,c)){paramIndex=r;paramComponent=c;}}
                        else if(line.find("PARAM -")!=std::string::npos||line.find("LT/RT EDIT")!=std::string::npos)mouseParamStep=hit.column<18?-1:1;
                        else if(line.find("RESET PARAMETER")!=std::string::npos)mousePulse|=hit.column>=25?XINPUT_GAMEPAD_B:XINPUT_GAMEPAD_RIGHT_THUMB;
                        else if(line.find("ENTER SAVE")!=std::string::npos||line.find("A SAVE START")!=std::string::npos)mousePulse|=hit.column<18?XINPUT_GAMEPAD_A:XINPUT_GAMEPAD_Y;
                        else if(line.find("ESC CLOSE")!=std::string::npos)mousePulse|=XINPUT_GAMEPAD_B;
                    }
                }
            }
        }else {bool found=false;for(DWORD i=0;i<XUSER_MAX_COUNT;++i){if(XInputGetState(i,&p)==ERROR_SUCCESS){found=true;break;}}if(!found){buttons=lastDpad=0;blockParamUntilRelease=false;previousLT=previousRT=false;boost=false;return;}if(p.Gamepad.wButtons||p.Gamepad.bLeftTrigger>64||p.Gamepad.bRightTrigger>64||std::abs(int(p.Gamepad.sThumbLX))>XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE||std::abs(int(p.Gamepad.sThumbLY))>XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE||std::abs(int(p.Gamepad.sThumbRX))>XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE||std::abs(int(p.Gamepad.sThumbRY))>XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE)desktopPadActive=true;}
        auto cur=p.Gamepad.wButtons;
        if(opt.warpProbe||opt.experimentalFsrVr||(opt.experimentalNgxVr&&!opt.interactiveTest)){const bool exitChord=(cur&XINPUT_GAMEPAD_START)&&(cur&XINPUT_GAMEPAD_BACK);cur&=uint16_t(XINPUT_GAMEPAD_LEFT_THUMB|XINPUT_GAMEPAD_RIGHT_THUMB|XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER);if(exitChord)cur|=XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK;p.Gamepad.bLeftTrigger=p.Gamepad.bRightTrigger=0;}
        const auto edge=uint16_t((cur&~buttons)|mousePulse);buttons=cur;
        boost=Graphics::speedBoost(boostToggle,(cur&XINPUT_GAMEPAD_LEFT_THUMB)!=0,(edge&XINPUT_GAMEPAD_LEFT_THUMB)!=0,boost);
        if(exitRequested)return;if(!opt.desktop&&(cur&XINPUT_GAMEPAD_START)&&(cur&XINPUT_GAMEPAD_BACK)){if(profileReady)saveShaderProfile();shutdownLog("xrRequestExitSession begin");XR(xrRequestExitSession(session));exitRequested=true;shutdownLog("xrRequestExitSession OK");return;}
        const bool lt=p.Gamepad.bLeftTrigger>=64,rt=p.Gamepad.bRightTrigger>=64;
        const bool startEdge=(edge&XINPUT_GAMEPAD_START)!=0;
        if(p.Gamepad.bLeftTrigger<=20&&p.Gamepad.bRightTrigger<=20)blockEditUntilRelease=false;
        if(confirmQuit){if(edge&(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK)){confirmQuit=false;return;}if(edge&XINPUT_GAMEPAD_A){flushMoveSpeed();if(profileReady)saveShaderProfile();if(opt.desktop)quit=true;else{shutdownLog("xrRequestExitSession begin");XR(xrRequestExitSession(session));exitRequested=true;shutdownLog("xrRequestExitSession OK");}return;}return;}
        if(menu==3&&confirmHide){
            previousLT=lt;previousRT=rt;
            if(edge&(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK)){confirmHide=false;return;}
            if(edge&XINPUT_GAMEPAD_A){
                confirmHide=false;auto& list=catalog[loadTab];if(list.empty())return;
                const auto entry=list[loadRows[loadTab]];auto ids=Catalog::playable(catalog);if(ids.size()<2||entry.scene<0)return;
                if(entry.scene==selected){auto next=std::find_if(ids.begin(),ids.end(),[&](int id){return id!=selected;});if(next==ids.end()||!tryScene(*next,rawHead))return;}
                ini.set("hidden_shaders",entry.key,1);if(ini.enabled&&!ini.save()){ini.set("hidden_shaders",entry.key,0);std::cerr<<"Cannot save hidden shader"<<std::endl;return;}
                Catalog::hide(catalog,entry.key);for(int i=0;i<Catalog::categoryCount;i++)loadRows[i]=std::clamp(loadRows[i],0,std::max(0,int(catalog[i].size())-1));
                std::cout<<"Shader hidden: "<<entry.key<<std::endl;menuAt=now;
            }return;
        }
        if(menu==2&&confirmStart){previousLT=lt;previousRT=rt;if(edge&(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_START|XINPUT_GAMEPAD_BACK)){confirmStart=0;return;}if(edge&XINPUT_GAMEPAD_A){int action=confirmStart;confirmStart=0;const auto key=scenes[selected].key;if(action==1){double head[16];tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),head);if(StartState::save(ini,key,preset,head,world.value)){std::cout<<"Start state saved: "<<key<<std::endl;std::error_code ec;fs::remove(ini.path.parent_path()/"shader_profiles"/key/"preview.jpg",ec);fs::remove(ini.path.parent_path()/"shader_profiles"/key/"preview.rgb888",ec);fs::remove(ini.path.parent_path()/"shader_profiles"/key/"preview.rgb565",ec);previewKey.clear();}else std::cerr<<"Start state save failed"<<std::endl;}else if(StartState::restore(ini,key)){tryScene(selected,rawHead);std::error_code ec;fs::remove(ini.path.parent_path()/"shader_profiles"/key/"preview.jpg",ec);fs::remove(ini.path.parent_path()/"shader_profiles"/key/"preview.rgb888",ec);fs::remove(ini.path.parent_path()/"shader_profiles"/key/"preview.rgb565",ec);previewKey.clear();}menuAt=now;}return;}
        if(menu==2&&(edge&(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_Y))){confirmStart=(edge&XINPUT_GAMEPAD_A)?1:2;menuAt=now;return;}
        if((edge&XINPUT_GAMEPAD_B)&&menuWasClosable){
            if(menu==1&&ini.enabled&&!opt.desktop){ini.set("menu","tab",menuTab);ini.set("menu","graphics_action_v1318",savedRows[0]);ini.set("menu","controls_row",savedRows[1]);saveIni();}
            if(p.Gamepad.bLeftTrigger>20||p.Gamepad.bRightTrigger>20)blockEditUntilRelease=true;
            blockParamUntilRelease=(cur&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT))!=0;menu=0;previousLT=lt;previousRT=rt;return;
        }
        if(startEdge){if(menu==1&&ini.enabled&&!opt.desktop){ini.set("menu","tab",menuTab);ini.set("menu","graphics_action_v1318",savedRows[0]);ini.set("menu","controls_row",savedRows[1]);saveIni();}if(menu==1&&(p.Gamepad.bLeftTrigger>20||p.Gamepad.bRightTrigger>20))blockEditUntilRelease=true;menu=menu==1?0:1;menuRow=savedRows[menuTab];previousLT=lt;previousRT=rt;}
        if(edge&XINPUT_GAMEPAD_BACK){if((menu==1||menu==3)&&(p.Gamepad.bLeftTrigger>20||p.Gamepad.bRightTrigger>20))blockEditUntilRelease=true;menu=menu==3?0:3;menuAt=now;if(menu==3){/* retain last browsed entry */}}
        if((menu==0||menu==2)&&(edge&(XINPUT_GAMEPAD_X|XINPUT_GAMEPAD_Y))){int delta=HUD::shaderDelta((edge&XINPUT_GAMEPAD_X)!=0,(edge&XINPUT_GAMEPAD_Y)!=0);int next=Catalog::adjacent(catalog,selected,delta);if(next!=selected&&tryScene(next,rawHead)){menu=0;blockEditUntilRelease=true;return;}}
        double head[16];tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),head);
        if((edge&XINPUT_GAMEPAD_RIGHT_THUMB)&&menu==2){if(HUD::paramName(selected,paramIndex,paramComponent)){HUD::component(preset.par[paramIndex],paramComponent)=HUD::component(initialPreset.par[paramIndex],paramComponent);resetHistory();menuAt=now;}return;}
        if(edge&XINPUT_GAMEPAD_RIGHT_THUMB){double ref[16];std::copy_n(preset.reference,16,ref);auto up=VRMath::worldUp(scenes[selected].key,scenes[selected].category,ref);for(int i=0;i<3;i++)ref[4+i]=up[i];std::copy_n(head,16,preset.camera);VRMath::levelHorizon(preset.camera,ref);tracking.reset(rawHead);resetHistory();return;}
        // A/B are iteration shortcuts in exploration. B in any menu was consumed above.
        if(menu==0&&scenes[selected].iterations){
            const int delta=HUD::iterationDelta((edge&XINPUT_GAMEPAD_A)!=0,(edge&XINPUT_GAMEPAD_B)!=0);
            if(delta){changeIterations(delta);
                iterationToast=true;toastAt=now;std::cout<<"Iterations "<<preset.iters<<std::endl;}
        }
        const uint16_t mask=XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT;
        uint16_t held=cur&mask,nav=edge&mask;
        if(!held)blockParamUntilRelease=false;
        if(blockParamUntilRelease){held=0;nav=0;}
        if(held!=lastDpad){dpadSince=now;repeatAt=now+std::chrono::milliseconds(320);}
        else if(held&&now>=repeatAt){nav=held;const bool navigate=menu!=1||(held&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN));repeatAt=now+std::chrono::milliseconds(navigate?HUD::navigationRepeatMs(std::chrono::duration<double>(now-dpadSince).count()):110);}
        lastDpad=held;
        const int dy=int(bool(nav&XINPUT_GAMEPAD_DPAD_DOWN))-int(bool(nav&XINPUT_GAMEPAD_DPAD_UP));
        const int dx=int(bool(nav&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(nav&XINPUT_GAMEPAD_DPAD_LEFT));
        if(menu==1){
            if(menuTab==0&&menuRow==33&&(edge&XINPUT_GAMEPAD_A)){confirmQuit=true;return;}
            // Both triggers and bumpers are tab shortcuts only in Start.
            int tab=HUD::tabInput(menuTab,previousLT,previousRT,lt,rt);
            if(edge&XINPUT_GAMEPAD_LEFT_SHOULDER)tab=0;
            if(edge&XINPUT_GAMEPAD_RIGHT_SHOULDER)tab=1;
            if(tab!=menuTab){savedRows[menuTab]=menuRow;menuTab=tab;menuRow=savedRows[menuTab];}
            else if(menuTab==1){const int n=HUD::rowCount(1);menuRow=(menuRow+dy+n)%n;}
            if(menuTab==0){auto rows=graphicsRows();menuRow=HUD::moveVisible(rows,menuRow,dy);if(edge&XINPUT_GAMEPAD_X)menuRow=rows.front();else if(edge&XINPUT_GAMEPAD_Y)menuRow=rows.back();}
            savedRows[menuTab]=menuRow;
            if(dx){
                const int editedAction=menuTab==0?menuRow:-1;
                const int oldUpscaler=nextUpscaler;const auto oldFsrMode=opt.fsr3Mode,oldDlssMode=nextMode;
                if(menuTab==0){switch(menuRow){
                    case 0:if(scenes[selected].iterations)changeIterations(dx);break;
                    case 1:if(scenes[selected].steps)preset.maxSteps=std::clamp(preset.maxSteps+dx*16,16,4096);break;
                    case 2:if(supportsDE()&&(edge&mask)){world.enabled=!world.enabled;opt.adaptiveScale=world.enabled;resetHistory();}break;
                    case 3:if(supportsCollision()&&(edge&mask))collision=!collision;break;
                    case 4:if(scenes[selected].adaptive&&(edge&mask))opt.adaptive=!opt.adaptive;break;
                    case 5:if(supportsDE()&&(edge&mask))world.calibrate();break;
                    case 6:if(fsrActive())break;if(dlssActive()&&foveated){manualScale=std::clamp(manualScale+dx*.05,.25,2.);}else if(!dlssActive()&&!dynamic.enabled){opt.scale=VRMath::clamp(opt.scale+dx*.05,.25,2.);manualScale=opt.scale;}break;
                    case 7:if(profileEnabled()){if(edge&mask){std::vector<int> choices={0};if(opt.fsrInteractive&&fsrSceneCompatible())choices.push_back(4);if(opt.dlssInteractive&&ngx.ready&&capDlss&&!scenes[selected].library&&Graphics::aerSupported(scenes[selected].key))choices.push_back(3);int k=int(std::find(choices.begin(),choices.end(),nextUpscaler)-choices.begin());if(k>=int(choices.size()))k=0;selectProfileUpscaler(choices[(k+dx+int(choices.size()))%int(choices.size())]);}break;}if((edge&mask)&&!dlssSelected()){nextUpscaler=0;opt.upscaler=0;resetHistory();}break;
                    case 8:if(foveationLocked())break;if(edge&mask){foveated=!foveated;dynamic.reset();resetHistory();}break;
                    case 9:if(foveated)radius=std::clamp(radius+dx*.05,.2,.9);break;
                    case 10:if(foveated&&!dlssActive())peripheral=std::clamp(peripheral+dx*.05,.25,1.);break;
                    case 11:if(fsrActive()||(opt.unified&&dlssActive())||(profileEnabled()&&!capDynamic))break;if((edge&mask)&&queries){int mode=dynamic.enabled?(dynamic.ceiling>1.0001&&!dlssActive()?2:1):0;int count=dlssActive()?2:3;int next=Catalog::wrap(mode+dx,count);if(!dynamic.enabled&&next)manualScale=opt.scale;dynamic.enabled=next!=0;dynamic.ceiling=next==2?2.:1.;dynamic.reset();if(dlssActive())opt.scale=dlssMax;else opt.scale=dynamic.enabled?std::min(opt.scale,dynamic.ceiling):manualScale;resetHistory();std::cout<<"Dynamic mode "<<next<<" scale="<<opt.scale*100<<"%"<<std::endl;}break;
                    case 12:if(dynamic.enabled){dynamic.ceiling=std::clamp(dynamic.ceiling+dx*.05,.25,2.);if(dlssActive()&&opt.interactiveTest&&foveated)manualScale=std::clamp(manualScale,dlssMax,std::max(dlssMax,dynamic.ceiling));else if(dlssActive())opt.scale=std::clamp(opt.scale,dlssMin,std::max(dlssMin,std::min(dlssMax,dynamic.ceiling)));else opt.scale=std::min(opt.scale,dynamic.ceiling);}break;
                    case 13:if(!fsrActive()&&!dlssActive()&&(edge&mask))fxaa=!fxaa;break;
                    case 14:if(!fsrActive()&&!dlssActive()&&scenes[selected].depth&&(edge&mask))dof=!dof;break;
                    case 29:{const double old=virtualIPD;virtualIPD=std::clamp(virtualIPD*std::pow(1.10,dx),.05,2.);auto local=tracking.local(rawHead);float t[]={local.position.x,local.position.y,local.position.z};VRMath::anchorScale(preset.camera,t,world.value*old,world.value*virtualIPD);resetHistory();break;}
                    case 30:world.referenceMultiplier=std::clamp(world.referenceMultiplier*std::pow(1.10,dx),.1,10.);resetHistory();break;
                    case 31:case 32:{double& value=menuRow==31?fovHorizontal:fovVertical;value=std::clamp(value+dx*.02,.70,1.);ini.set("view","fov_horizontal",fovHorizontal);ini.set("view","fov_vertical",fovVertical);resetHistory();dynamic.reset();std::cout<<"FOV tangent multipliers: "<<fovHorizontal<<" x "<<fovVertical<<std::endl;break;}
                    case 28:if(dof&&!fsrActive()&&!dlssActive()&&scenes[selected].depth)dofFocus=std::clamp(dofFocus+dx*(dofFocus>4?.25:.05),.25,20.);break;
                    case 15:if(opt.fsrInteractive&&fsrActive()&&(edge&mask)){opt.fsr3Mode=cycleOption(opt.fsr3Mode,{"native","quality","balanced","performance","ultraperformance"},dx);applyFsrSelection();}break;
                    case 16:if(dlssActive()&&(edge&mask)&&!dlssModes.empty()){auto it=std::find(dlssModes.begin(),dlssModes.end(),ngx.mode);int i=it==dlssModes.end()?0:int(it-dlssModes.begin());nextMode=dlssModes[Catalog::wrap(i+dx,int(dlssModes.size()))];selectProfileUpscaler(3);}break;
                    case 17:break;
                    case 18:if(!fsrActive()&&!dlssActive()&&supportsTAA()&&(edge&mask)){temporalAA=!temporalAA;resetHistory();}break;
                    case 19:if(!fsrActive()&&!dlssActive()&&foveated&&temporalAA&&supportsTAA()&&(edge&mask)){centerAA=!centerAA;resetHistory();}break;
                    case 20:break;
                    case 21:if(fsrActive())break;dynamic.interval=std::clamp(dynamic.interval+dx*.10,.35,1.65);dynamic.reset();break;
                    case 22:break;
                    case 23:if(dynamic.enabled){dynamic.low=std::clamp(dynamic.low+dx*.02,.45,std::min(.85,dynamic.high-.10));dynamic.reset();}break;
                    case 24:if(dynamic.enabled){dynamic.high=std::clamp(dynamic.high+dx*.02,std::max(.75,dynamic.low+.10),.99);dynamic.reset();}break;
                    case 25:if(edge&mask){opt.autoHz=!opt.autoHz;dynamic.reset();}break;
                    case 26:if(!opt.autoHz){opt.targetHz=std::clamp(opt.targetHz+dx*1.,30.,240.);dynamic.reset();}break;
                    case 33:if(edge&mask)confirmQuit=true;break;
                    case 27:if(aerCompatible()&&(edge&mask)){aerMode=aerMode?0:1;resetHistory();}break;
                }}else{switch(menuRow){
                    case 0:turnSpeed=HUD::rotationSensitivity(turnSpeed,dx);break;
                    case 1:changeMoveSpeed(dx);break;
                    case 2:rollSpeed=HUD::rotationSensitivity(rollSpeed,dx);break;
                    case 3:if(edge&mask)invertY=!invertY;break;
                    case 4:if(edge&mask){boostToggle=!boostToggle;boost=false;}break;
                    case 5:if(supportsCollision()&&(edge&mask))collision=!collision;break;
                }}
                if(menuTab==0){menuRow=HUD::moveVisible(graphicsRows(),menuRow,0);savedRows[0]=menuRow;}
                if(opt.desktop&&(oldUpscaler!=nextUpscaler||oldFsrMode!=opt.fsr3Mode||oldDlssMode!=nextMode))saveDesktopUpscale(editedAction);
                saveMenuRow();
            }
        }else if(menu==3){
            int tabDelta=dx+int((edge&XINPUT_GAMEPAD_RIGHT_SHOULDER)!=0|| (rt&&!previousRT))-int((edge&XINPUT_GAMEPAD_LEFT_SHOULDER)!=0||(lt&&!previousLT));
            if(tabDelta){loadTab=Catalog::wrap(loadTab+tabDelta,Catalog::categoryCount);menuAt=now;}
            if(held)menuAt=now;
            if(dy&&!catalog[loadTab].empty()){
                auto& r=loadRows[loadTab];r=Catalog::wrap(r+dy,int(catalog[loadTab].size()));
            }
            if((edge&XINPUT_GAMEPAD_Y)&&!catalog[loadTab].empty()&&Catalog::playable(catalog).size()>1){confirmHide=true;menuAt=now;return;}
            if((edge&XINPUT_GAMEPAD_A)&&!catalog[loadTab].empty()){int id=catalog[loadTab][loadRows[loadTab]].scene;menuAt=now;if(id>=0){if(!tryScene(id,rawHead))return;blockEditUntilRelease=true;menu=3;return;}}
        }
        else {
            double amount=blockEditUntilRelease?0.:HUD::trigger(p.Gamepad.bRightTrigger)-HUD::trigger(p.Gamepad.bLeftTrigger);
            bool opening=menu!=2;
            if(held||nav||desktopMenuOpened){if(held||nav){menu=2;menuAt=now;HUD::navigateUsed(selected,paramIndex,paramComponent,dy,dx,opening);}}
            if(menu==2&&mouseParamStep&&HUD::paramName(selected,paramIndex,paramComponent)){auto& v=HUD::component(preset.par[paramIndex],paramComponent);for(int i=0;i<std::abs(mouseParamStep);++i)v=HUD::edit(v,mouseParamStep>0?1:-1,HUD::editRate(selected,paramIndex,paramComponent),.06);resetHistory();}
            if(menu==2&&amount!=0.)menuAt=now;
            if((held||amount!=0.)&&HUD::paramName(selected,paramIndex,paramComponent)){
                float& val=HUD::component(preset.par[paramIndex],paramComponent);
                // Quadratic trigger response; fine edits near the dead zone, fast at full pressure.
                double rate=HUD::editRate(selected,paramIndex,paramComponent);
                val=HUD::edit(val,amount,rate,dt);
                if(nav)std::cout<<"Parameter "<<paramIndex<<"."<<"XYZ"[paramComponent]<<std::endl;
            }
        }
        previousLT=lt;previousRT=rt;
        auto axis=[](SHORT v,int deadzone){double a=v;return std::abs(a)<=deadzone?0.:std::copysign(std::min(1.,(std::abs(a)-deadzone)/(32767.-deadzone)),a);};
        double x=axis(p.Gamepad.sThumbLX,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE),z=axis(p.Gamepad.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        if(opt.desktop&&(menu==1||menu==3)){x=z=0.;}
        double movement=world.movement(preset.speed)*dt*moveSpeed*(boost?2.:1.);double delta[3];for(int i=0;i<3;++i)delta[i]=(head[i]*x+head[8+i]*z)*movement;
        double fraction=1.;if(collision&&supportsCollision()&&(x||z)){double initial=Distance::signedSample(preset,selected,head+12);fraction=VRMath::sweepFraction(delta,std::max(1e-10,world.value*.04),[&](double t){double pos[3];for(int i=0;i<3;++i)pos[i]=head[12+i]+delta[i]*t;double d=Distance::signedSample(preset,selected,pos);return (std::signbit(d)!=std::signbit(initial)||!std::isfinite(initial))?Distance::invalid():std::abs(d);});}
        for(int i=0;i<3;++i)preset.camera[12+i]+=delta[i]*fraction;
        tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),head);
        const double turn=turnSpeed*3.141592653589793/180.*dt;
        if(!opt.desktop||(menu!=1&&menu!=3))Scene::rotate(preset.camera,-axis(p.Gamepad.sThumbRX,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE)*turn,(invertY?-1.:1.)*axis(p.Gamepad.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE)*turn);
        int roll=int(bool(cur&XINPUT_GAMEPAD_LEFT_SHOULDER))-int(bool(cur&XINPUT_GAMEPAD_RIGHT_SHOULDER));if(menu!=1&&menu!=3)Scene::roll(preset.camera,roll*rollSpeed*3.141592653589793/180.*dt);
        double rotated[16];tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),rotated);for(int i=0;i<3;++i)preset.camera[12+i]+=head[12+i]-rotated[12+i];
#else
        (void)rawHead;(void)dt;
#endif
    }
    void fillHUD(Scene::FrameUBO& u,XrPosef eye,XrPosef head){
        const auto hudNow=Clock::now();
        if(opt.desktop&&desktopWelcomeAt==Clock::time_point{})desktopWelcomeAt=hudNow;
        if(opt.desktop&&(menu||toastAt>desktopWelcomeAt))desktopWelcomeDismissed=true;
        const float welcome=opt.desktop&&!desktopWelcomeDismissed?Desktop::welcomeAlpha(std::chrono::duration<double>(hudNow-desktopWelcomeAt).count()):0.f;
        double toastAge=std::chrono::duration<double>(hudNow-toastAt).count();if(!menu&&welcome<=0.f&&(toastAge<0.||toastAge>=3.5)){
#ifdef _WIN32
            desktopHudMenu=0;desktopHudLines.clear();desktopHudRows=0;desktopHudModal=false;desktopHudPreview=false;
#endif
            return;}std::vector<std::string> lines;std::vector<int> actions;int row=-1,comp=-1;
        HUD::Panel panel=HUD::Panel::Graphics;
        char stats[64],scale[64],rotation[48],movement[48],roll[48];
        std::snprintf(stats,sizeof(stats),"%s | %5.1f FPS",scenes[selected].title.c_str(),fps);
        std::snprintf(scale,sizeof(scale),"S %.3g DE %.3g IPD %.1fMM",world.value,world.distance,physicalIPD*1000.);
        std::snprintf(rotation,sizeof(rotation),"ROTATION SPEED    %3.0f DEG/S",turnSpeed);
        std::snprintf(movement,sizeof(movement),"SHADER MOVE SPEED %.2fx",moveSpeed);
        std::snprintf(roll,sizeof(roll),"ROLL SPEED        %3.0f DEG/S",rollSpeed);
        if(!menu&&welcome>0.f){panel=HUD::Panel::Welcome;lines={"Explore: WASD + right mouse button","Menus: Esc, F1, F2","Adjust parameters: Z / C"};u.post.z=welcome;}
        else if(!menu){panel=HUD::Panel::Toast;if(iterationToast)lines={"ITERATIONS: "+std::to_string(preset.iters)};else lines={scenes[selected].title,scenes[selected].author};u.post.z=HUD::toastAlpha(toastAge);}
        else if(menu==2){panel=HUD::Panel::Parameters;lines={"FRACTAL PARAMETERS", "       X          Y          Z"};for(int i=0;i<10;i++){lines.push_back(HUD::parameterLineNamed(selected,i,preset.par[i]));for(int j=0;j<3;j++)if(!HUD::paramName(selected,i,j))u.unusedMask.x|=1u<<(i*3+j);}HUD::barData(u,preset,initialPreset,selected);auto name=HUD::paramName(selected,paramIndex,paramComponent);lines.push_back(name?std::string(name):"NO EDITABLE PARAMETERS");if(name){char value[64];auto v=preset.par[paramIndex];float a[]={v.x,v.y,v.z};std::snprintf(value,sizeof(value),"PAR %d.%c  VALUE %.6g",paramIndex,"XYZ"[paramComponent],a[paramComponent]);lines.push_back(value);}lines.push_back(HUD::paramDescription(selected,paramIndex,paramComponent));lines.push_back("DPAD SELECT LT/RT EDIT B CLOSE");lines.push_back("R3 RESET PARAMETER");lines.push_back("A SAVE START      Y RESTORE DEFAULT ");lines.push_back(stats);row=paramIndex+2;comp=paramComponent;if(confirmStart){panel=HUD::Panel::Graphics;lines={confirmStart==1?"SAVE START STATE?":"RESTORE DEFAULT START?",scenes[selected].title,"","CAMERA / PARAMETERS / SCALE","ITERATIONS ARE NOT SAVED","","A CONFIRM         B CANCEL"};row=-1;comp=-1;}}
        else if(menu==3){panel=HUD::Panel::Loading;lines={"LOAD SHADER","     FRACTALS             MISC"};const auto& list=catalog[loadTab];int cursor=loadRows[loadTab],first=Catalog::firstVisible(cursor,int(list.size()));for(int j=0;j<Catalog::loadingVisible;j++){int k=first+j;if(k<int(list.size())){const auto& x=list[k];lines.push_back(std::string(x.scene<0?"* ":x.scene==selected?"> ":"  ")+x.title.substr(0,34));}else lines.push_back("");}
            int id=list.empty()?-1:list[cursor].scene;bool hasPreview=!list.empty()&&getPreview(list[cursor]);lines.push_back("AUTHOR: "+(list.empty()?std::string("--"):list[cursor].author));lines.push_back(id>=0?"PREVIEW - A TO LOAD":"NOT PORTED TO VULKAN");for(int k=0;k<6;k++)lines.push_back(k==2&&!hasPreview?"          NO PREVIEW YET":"");lines.push_back("LB/RB TAB  DPAD BROWSE  A LOAD");lines.push_back("B CLOSE           Y DELETE SHADER");row=list.empty()?-1:2+cursor-first;comp=loadTab;if(hasPreview){u.postFlags.w=1;}
            if(confirmHide&&!list.empty()){lines={"DELETE SHADER?", "", list[cursor].title.substr(0,36), "", "REMOVE FROM ACTIVE LIBRARY", "SOURCE AND PROFILE ARE KEPT", "", "A CONFIRM         B CANCEL"};row=-1;comp=-1;u.postFlags.w=0;}}
        else {
            panel=menuTab==0?HUD::Panel::Graphics:HUD::Panel::Controls;
            char timing[64];const double budget=1000./targetHz();
            if(hudTiming.valid)std::snprintf(timing,sizeof(timing),opt.desktop?"GPU %5.1fMS/%4.1fMS %3.0fFPS PC%.0fHZ":"GPU %5.1fMS/%4.1fMS %3.0fFPS XR%.0fHZ",hudTiming.values[0],budget,fps,targetHz());
            else std::snprintf(timing,sizeof(timing),opt.desktop?"GPU    --/%4.1fMS %3.0fFPS PC%.0fHZ":"GPU    --/%4.1fMS %3.0fFPS XR%.0fHZ",budget,fps,targetHz());
            u.unusedMask.z=hudTiming.valid?(hudTiming.values[0]>budget?2u:1u):0u;
            lines={menuTab==0?HUD::graphicsTitle(scenes[selected].title,scenes[selected].key):"BOXPLORER 2 / CONTROLS","      GRAPHICS          CONTROLS",timing};
            if(menuTab==0){std::vector<std::string> labels;
                labels.push_back("ITERATIONS        "+(scenes[selected].iterations?std::to_string(preset.iters):std::string("N/A")));
                labels.push_back("RAYMARCH STEPS    "+(scenes[selected].steps?std::to_string(preset.maxSteps):std::string("N/A")));
                labels.push_back(std::string("ADAPTIVE SCALE    ")+(!supportsDE()?"N/A":world.enabled?"ON":"OFF"));
                labels.push_back(std::string("SURFACE COLLISION ")+(!supportsCollision()?"N/A":collision?"ON":"OFF"));
                labels.push_back(std::string("ADAPTIVE MARCH    ")+(!scenes[selected].adaptive?"N/A":opt.adaptive?"ON":"OFF"));
                labels.push_back("RECALIBRATE SCALE");
                char res[48];std::snprintf(res,sizeof(res),"RENDER %s%.0f%% %d X %d",dynamic.enabled?"AUTO ":"",opt.scale*100.,internalWidth(eyes[0]),internalHeight(eyes[0]));labels.push_back(dlssActive()&&foveated?"CENTER RES        "+std::to_string(int(std::round(std::max(opt.scale,manualScale)*100)))+"%":std::string(res));
                std::string upscalerValue=upscaleName();
                if(upscalerValue=="BILINEAR (FSR3 N/A)")upscalerValue="BILINEAR FSR3 N/A";
                if(upscalerValue=="BILINEAR (DLSS N/A)")upscalerValue="BILINEAR DLSS N/A";
                labels.push_back(HUD::graphicsOption("UPSCALER",upscalerValue));
                labels.push_back(std::string("FOVEATED          ")+(foveationLocked()?"N/A (LOCKED)":foveated?"ON":"OFF"));
                labels.push_back("FOVEAL RADIUS     "+std::to_string(int(std::round(radius*100)))+"%");
                labels.push_back(dlssActive()?"PERIPHERAL = DLSS INPUT":"PERIPHERAL RES    "+std::to_string(int(std::round(peripheral*100)))+"%");
                labels.push_back(std::string("DYNAMIC RES       ")+(fsrActive()?"FIXED FSR3":(opt.unified&&dlssActive())?"FIXED DLSS":!queries?"N/A":dynamic.enabled?(dynamic.ceiling>1.0001&&!dlssActive()?"ON + SSAA":"ON"):"OFF"));
                labels.push_back("DYNAMIC CEILING   "+std::to_string(int(std::round(dynamic.ceiling*100)))+"%");
                labels.push_back(std::string("FXAA              ")+(fsrActive()||dlssActive()?"N/A":fxaa?"ON":"OFF"));
                labels.push_back(HUD::graphicsOption("DOF",!scenes[selected].depth||fsrActive()||dlssActive()?"N/A":dof?"ON":"OFF"));
                labels.push_back(opt.fsrInteractive?HUD::graphicsOption("FSR3 MODE",fsrActive()?opt.fsr3Mode:!fsrSceneCompatible()?std::string("N/A ON SHADER"):std::string("N/A")):HUD::graphicsOption("NGX MODE",dlssActive()?ngx.mode:"N/A"));
                labels.push_back("DLSS MODE         "+ngx.mode);
                labels.push_back("");
                labels.push_back(std::string("TAA               ")+(fsrActive()||!supportsTAA()||dlssActive()?"N/A":temporalAA?"ON":"OFF"));
                labels.push_back(std::string("CENTER TAA        ")+(!temporalAA||!foveated||!supportsTAA()||dlssActive()?"N/A":centerAA?"ON":"OFF"));
                labels.push_back("");
                char response[48];std::snprintf(response,sizeof(response),"DYNAMIC INTERVAL  %.2f S",dynamic.interval);labels.push_back(response);
                labels.push_back("");
                labels.push_back("DYNAMIC LOW       "+std::to_string(int(std::round(dynamic.low*100)))+"% GPU");
                labels.push_back("DYNAMIC HIGH      "+std::to_string(int(std::round(dynamic.high*100)))+"% GPU");
                labels.push_back(std::string("TARGET MODE       ")+(opt.autoHz?"AUTO":"MANUAL"));
                char hz[64];std::snprintf(hz,sizeof(hz),"MANUAL TARGET     %.0f HZ",opt.targetHz);labels.push_back(hz);labels.push_back(aerLabel());
                labels.push_back("DOF FOCUS         "+std::to_string(int(std::round(dofFocus*100)))+"%");
                labels.push_back("VIRTUAL IPD       "+std::to_string(int(std::round(virtualIPD*100)))+"%");
                labels.push_back("SCALE REFERENCE   "+std::to_string(int(std::round(world.referenceMultiplier*100)))+"%");
                labels.push_back("HORIZONTAL FOV    "+std::to_string(int(std::round(fovHorizontal*100)))+"%");
                labels.push_back("VERTICAL FOV      "+std::to_string(int(std::round(fovVertical*100)))+"%");labels.push_back("       QUIT BOXPLORER2 OPENXR");
                const auto visible=graphicsRows();const auto active=HUD::moveVisible(visible,menuRow,0);
                auto disabled=[&](int a){switch(a){
                    case 0:return !scenes[selected].iterations;case 1:return !scenes[selected].steps;
                    case 2:return !supportsDE();case 3:return !supportsCollision();
                    case 6:return fsrActive()||(dlssActive()&&!foveated)||(dynamic.enabled&&!(dlssActive()&&foveated));
                    case 7:return dlssSelected()&&!profileEnabled();case 8:return foveationLocked();case 10:return dlssActive();
                    case 11:return fsrActive()||(opt.unified&&dlssActive())||!queries||(profileEnabled()&&!capDynamic);
                    case 13:case 14:return fsrActive()||dlssActive()||(a==14&&!scenes[selected].depth);
                    case 18:return fsrActive()||dlssActive()||!supportsTAA();case 27:return !aerCompatible();default:return false;}};
                actions=Desktop::graphicsPage(visible,active);for(size_t slot=0;slot<actions.size();++slot){const int a=actions[slot],r=int(lines.size());if(a<0){lines.push_back(a==Desktop::graphicsSeparator?"------------------------------------":a==Desktop::graphicsHelpRow?HUD::graphicsHelp(active):"");continue;}if(a==active)row=r;if(disabled(a))u.unusedMask.y|=1u<<r;if(a==33)u.unusedMask.x=uint32_t(r+1);lines.push_back(labels.at(a));}
            }else{
                lines.push_back(rotation);lines.push_back(movement);lines.push_back(roll);lines.push_back(std::string("Y INVERSED        ")+(invertY?"ON":"OFF"));
                lines.push_back(std::string("L3 BOOST MODE     ")+(boostToggle?"TOGGLE":"HOLD"));lines.push_back(std::string("SURFACE COLLISION ")+(!supportsCollision()?"N/A":collision?"ON":"OFF"));row=menuRow+3;
                lines.push_back("------------------------------------");
                if(keyboardHelp()){lines.push_back("WASD / ZQSD MOVE    RMB LOOK");lines.push_back("Q/E OR A/E ROLL   WHEEL SPEED");lines.push_back("SHIFT BOOST    HOME RESET");lines.push_back("PGUP/PGDN PREVIOUS/NEXT SHADER");lines.push_back("ESC SETTINGS   F1 LOAD   F2 PARAM");lines.push_back(opt.desktop?"F11 / DOUBLE CLICK FULLSCREEN":"VR: CLICK MENUS IN HEADSET");lines.push_back(opt.desktop?"Z/C PARAM +/-  F8/F7 ALTERNATIVE":"W/C PARAM +/-  F8/F7 ALTERNATIVE");lines.push_back("ENTER LOAD/SAVE   DELETE HIDE");lines.push_back("ALT+F4 QUIT      -/+ ITERATIONS");}else{lines.push_back("PARAM -      LOAD  SETTINGS  PARAM +");
                lines.push_back("ROLL -                        ROLL +");
                lines.push_back("");
                lines.push_back("MOVE                     NEXT SHADER");
                lines.push_back("BOOST                    ITERATION +");
                lines.push_back("                         ITERATION -");
                lines.push_back("PARAMETERS               PREV SHADER");
                lines.push_back("                                LOOK");
                lines.push_back("                          RESET VIEW");
                lines.push_back("IN PARAMETERS: RESET SELECTED VALUE");}
            }
            if(opt.desktop&&menuTab!=0)while(lines.size()<HUD::maxRows-3)lines.push_back("");
            lines.push_back("------------------------------------");
            lines.push_back(keyboardHelp()?"WHEEL SELECT / CLICK TABS":menuTab==0?"X FIRST / Y LAST   LB/RB OR LT/RT TAB":"LT/RT OR LB/RB: SWITCH TAB");lines.push_back(keyboardHelp()?"CLICK LEFT/RIGHT EDIT  ESC CLOSE":"DPAD SELECT/EDIT  B/START CLOSE");
        }
        if(confirmQuit){panel=HUD::Panel::Graphics;lines={"QUIT BOXPLORER2 OPENXR?","",desktopPadActive?"A CONFIRM         B CANCEL":"ENTER CONFIRM     ESC CANCEL"};row=-1;comp=-1;}
        if(keyboardHelp()){if(panel==HUD::Panel::Parameters&&lines.size()>15){for(auto& l:lines){if(l=="DPAD SELECT LT/RT EDIT B CLOSE")l="PARAM -       WHEEL EDIT     PARAM +";if(l=="R3 RESET PARAMETER")l="HOME RESET PARAMETER      ESC CLOSE";if(l=="A SAVE START      Y RESTORE DEFAULT ")l="ENTER SAVE        DELETE RESTORE";}}if(panel==HUD::Panel::Loading){for(auto& l:lines){if(l=="LB/RB TAB  DPAD BROWSE  A LOAD")l="CLICK ROW TWICE / ENTER LOAD";if(l=="B CLOSE           Y DELETE SHADER")l="ESC CLOSE         DELETE HIDE SHADER";if(l=="PREVIEW - A TO LOAD")l="PREVIEW - ENTER TO LOAD";}}for(auto& l:lines){if(l=="A CONFIRM         B CANCEL")l="ENTER CONFIRM     ESC CANCEL";}}
        // Modal confirmations must not inherit the top-aligned Start menu position or tab decoration.
        if(confirmQuit||confirmHide||confirmStart)panel=HUD::Panel::Modal;
        HUD::fill(u,lines,row,comp,panel);
        if(opt.desktop)u.unusedMask.w=desktopPadActive?3u:1u;
        if(keyboardHelp())u.unusedMask.w|=4u;
#ifdef _WIN32
        if(desktopWindow){
            desktopHudRows=u.hudState.y;desktopHudMenu=menu;desktopHudTab=menu==1?menuTab:menu==3?loadTab:-1;
            desktopHudLines=lines;desktopHudActions=actions;const bool isModal=panel==HUD::Panel::Modal;
            if(!opt.desktop&&isModal!=desktopHudModal&&menu&&mouseMode==Desktop::MouseMode::Menu)vrCursor.center();
            desktopHudModal=isModal;desktopHudPreview=u.postFlags.w!=0;
            if(opt.desktop){desktopHudRect=Desktop::panelRect(eyes[0].width,eyes[0].height,desktopHudRows,int(panel));u.hudRect={desktopHudRect.x,desktopHudRect.y,desktopHudRect.w,desktopHudRect.h};}
            else if(menu&&mouseMode==Desktop::MouseMode::Menu&&!desktopPadActive)u.unusedMask.w|=vrCursor.packed();
        }
#endif

        auto q=normalized(head.orientation);XrQuaternionf inv{-q.x,-q.y,-q.z,q.w};auto relative=mul(inv,eye.orientation);
        auto e=rotate(inv,{eye.position.x-head.position.x,eye.position.y-head.position.y,eye.position.z-head.position.z});
        auto r=rotate(relative,{1,0,0}),up=rotate(relative,{0,1,0}),f=rotate(relative,{0,0,-1});
        u.hudEye={e.x,e.y,e.z,0};u.hudR={r.x,r.y,r.z,0};u.hudU={up.x,up.y,up.z,0};u.hudF={f.x,f.y,f.z,0};
    }
    bool getPreview(const Catalog::Entry& entry){
        const auto key=Catalog::previewKey(entry);if(key==previewKey)return previewValid;previewKey=key;previewValid=false;if(!previewMapped)return false;
        auto load=[&](const fs::path& base){
            auto file=[&](const char* suffix){auto p=base;p+=suffix;return p;};
            if(PreviewCodec::loadJpeg(file(".jpg"),previewMapped,PreviewW,PreviewH))return true;
            std::ifstream in(file(".rgb888"),std::ios::binary);
            if(in){in.read(reinterpret_cast<char*>(previewMapped),PreviewW*PreviewH*sizeof(uint32_t));if(in&&in.peek()==std::char_traits<char>::eof())return true;}
            // Compatibility with V11 imported libraries and older custom previews.
            std::ifstream legacy(file(".rgb565"),std::ios::binary);std::array<uint16_t,96*54> pixels{};
            if(!legacy.read(reinterpret_cast<char*>(pixels.data()),sizeof(pixels))||legacy.peek()!=std::char_traits<char>::eof())return false;
            for(uint32_t y=0;y<PreviewH;y++)for(uint32_t x=0;x<PreviewW;x++){uint32_t v=pixels[(y*54/PreviewH)*96+x*96/PreviewW];previewMapped[y*PreviewW+x]=(((v>>11)&31u)*255/31)|((((v>>5)&63u)*255/63)<<8)|(((v&31u)*255/31)<<16);}
            return true;
        };
        if(load(ini.path.parent_path()/"shader_profiles"/key/"preview"))return previewValid=true;
        if(fs::exists(StartState::path(ini,key)))return false;
        return previewValid=load(assets/"previews"/key)||load(assets/"library"/key/"preview");
    }
    void statsHostBarrier(Eye& e){if(!e.statsMapped)return;VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_HOST_READ_BIT;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=e.statsBuffer;b.offset=0;b.size=2*sizeof(uint32_t);vkCmdPipelineBarrier(e.cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&b,0,nullptr);}
    void stamp(VkCommandBuffer cmd,int q){if(queries)vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,q);}
    void readTimings(double dt){gpuTimingValid=false;if(!queries)return;uint64_t t[10]{};if(vkGetQueryPoolResults(device,queries,0,10,sizeof(t),t,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return;gpuTimingValid=true;
        auto ms=[&](uint64_t a,uint64_t b){uint64_t mask=timestampBits==64?UINT64_MAX:((uint64_t(1)<<timestampBits)-1);return double((b-a)&mask)*timestampPeriod/1e6;};
        rayMs=upMs=postMs=prepMs=ngxMs=0;for(int i=0;i<10;i+=5){auto& phase=eyePhase[i/5];for(int j=0;j<4;++j)phase[j]=ms(t[i+j],t[i+j+1]);rayMs+=phase[0];prepMs+=phase[1];upMs+=phase[2];postMs+=phase[3];}gpuMs=ms(t[0],t[9]);if(dlssActive())ngxMs=upMs;
        if((opt.experimentalNgxHybrid||(opt.interactiveTest&&foveated))&&dynamic.enabled&&dlssActive()){
            if(dynamic.update(gpuMs,dt,targetHz(),manualScale,dlssMax,std::max(dlssMax,dynamic.ceiling)))
                std::cout<<"Dynamic center: "<<manualScale*100<<"% | fixed DLSS input "<<opt.scale*100<<"% | GPU "<<gpuMs<<" ms"<<std::endl;
            return;
        }
        double old=opt.scale;if(dynamic.enabled&&dlssActive()){double cap=std::max(dlssMin,std::min(dlssMax,dynamic.ceiling));dynamic.update(gpuMs,dt,targetHz(),opt.scale,dlssMin,cap);}else dynamic.update(gpuMs,dt,targetHz(),opt.scale);if(std::abs(old-opt.scale)>1e-7){resetHistory();std::cout<<"Dynamic: "<<opt.scale*100<<"% | GPU "<<gpuMs<<" ms"<<std::endl;}
    }
    void record(Eye& e,uint32_t index,Scene::FrameUBO ubo,const double* preciseOrigin=nullptr,int temporalRepair=0,VkPipeline repairPipeline=VK_NULL_HANDLE){
        if(index>=e.framebuffers.size())throw std::runtime_error("Invalid swapchain image index");
        auto dim=[](double x,uint32_t lim){return uint32_t(std::clamp(std::round(x),1.,double(lim)));};
        int eyeIndex=(&e==&eyes[0])?0:1;bool useDlss=dlssActive();bool useFsr3=opt.upscaler==4&&fsr3.ready;bool useTaa=temporalAA&&!useDlss&&!useFsr3&&supportsTAA();const bool useCenterTaa=useTaa&&foveated&&centerAA;const bool temporalWarp=temporalWarpPath();if(temporalRepair&&(!temporalWarp||(!useDlss&&!useFsr3)||!preciseOrigin||!e.previousValid||!repairPipeline))throw std::runtime_error("Invalid temporal repair request");Target& src=(useDlss||(useFsr3&&temporalWarp))?(temporalRepair?e.history[0]:e.dlssSource):e.source;uint32_t w=useDlss?std::clamp(dim(e.width*opt.scale,maxTargetW),ngx.minSizes[eyeIndex].w,ngx.sizes[eyeIndex].w):dim(e.width*baseScale(),maxTargetW),h=useDlss?std::clamp(dim(e.height*opt.scale,maxTargetH),ngx.minSizes[eyeIndex].h,ngx.sizes[eyeIndex].h):dim(e.height*baseScale(),maxTargetH);if(temporalWarp&&useDlss){w=ngx.sizes[eyeIndex].w;h=ngx.sizes[eyeIndex].h;}if(e.actualW!=w||e.actualH!=h)e.previousValid=false;e.actualW=w;e.actualH=h;uint32_t allocW=useDlss?ngx.sizes[eyeIndex].w:w,allocH=useDlss?ngx.sizes[eyeIndex].h:h;bool useFsr=(opt.upscaler==1||(dlssSelected()&&!useDlss))&&baseScale()<1.;
        NISConfig nc{};bool useNis=nisPipeline&&opt.upscaler==2&&baseScale()>=.5&&baseScale()<1.&&NVScalerUpdateConfig(nc,sharpness,0,0,w,h,w,h,0,0,e.width,e.height,e.width,e.height);
        if(src.w!=allocW||src.h!=allocH)++e.generation;ensureTarget(src,allocW,allocH,false);if(useFsr||useNis){if(e.recon.w!=uint32_t(e.width)||e.recon.h!=uint32_t(e.height))++e.generation;ensureTarget(e.recon,e.width,e.height,true);}
        if(useDlss||useFsr3){if(e.depth.w!=allocW||e.depth.h!=allocH||e.dlssOutput.w!=uint32_t(e.width)||e.dlssOutput.h!=uint32_t(e.height))++e.generation;ensureStorage(e.depth,allocW,allocH,VK_FORMAT_R32_SFLOAT);ensureStorage(e.motion,allocW,allocH,VK_FORMAT_R32G32_SFLOAT);ensureStorage(e.dlssOutput,e.width,e.height,VK_FORMAT_R16G16B16A16_SFLOAT);if(useFsr3)ensureStorage(e.fsr3Color,allocW,allocH,VK_FORMAT_R16G16B16A16_SFLOAT);}
        // Same geometry for fresh and repaired foveal regions.
        Scene::FrameUBO centreUBO=ubo;const auto f=ubo.frustum;
        double spanX=f.y-f.x,spanY=f.w-f.z;
        const auto crop=Warp::fovealCrop(f.x,f.y,f.z,f.w,radius);
        ubo.fovea={crop.left,crop.top,crop.width,crop.height};
        if(foveated){double central=useDlss?std::max(opt.scale,manualScale):opt.scale;uint32_t fw=dim(e.width*central*crop.width,maxTargetW),fh=dim(e.height*central*crop.height,maxTargetH);if(e.center.w!=fw||e.center.h!=fh)++e.generation;ensureTarget(e.center,fw,fh,false);setFovealFrame(centreUBO,crop,fw,fh);}
        ubo.viewportData.x=float(w);ubo.viewportData.y=float(h);ubo.controls1.y=std::max(float(spanX/w),float(spanY/h));
        ubo.flags.z=useFsr?1:0;ubo.flags.w=useFsr3?1:0;ubo.postFlags.x=foveated;ubo.postFlags.y=fxaa&&!useDlss&&!useFsr3;ubo.postFlags.z=dof&&!useDlss&&!useFsr3&&scenes[selected].depth;
        ubo.post.w=sharpness;ubo.controls1.w=useDlss?dlssSharpness:useTaa?taaSharpness:0.f;ubo.post.x=centreUBO.post.x=float(world.value);ubo.post.y=float(std::log2(1.+dofFocus*std::max(world.distance,world.value)/std::max(1e-10,world.value)));
        auto finalSet=(useFsr||useNis||useDlss||useFsr3)?e.postRecon:e.postSource;int mode=(useDlss||useFsr3?3:useFsr?1:useNis?2:0)+(foveated?4:0)+(useTaa?8:0)+(useCenterTaa?16:0)+(temporalRepair?32:0);
        if(e.boundGeneration!=e.generation||e.boundMode!=mode){bindImage(e.postSource,1,src.view,false);if(useFsr||useNis){bindImage(e.postRecon,1,e.recon.view,false);bindImage(e.postSource,2,e.recon.view,true);}if(useDlss||useFsr3){if(useFsr3)bindImage(e.postSource,2,e.fsr3Color.view,true);bindImage(e.postRecon,1,e.dlssOutput.view,false);bindImage(e.postSource,7,e.depth.view,true);bindImage(e.postSource,8,e.motion.view,true);}bindImage(finalSet,3,foveated?e.center.view:src.view,false);bindImage(finalSet,4,src.view,false);e.boundGeneration=e.generation;e.boundMode=mode;}e.actualMode=mode;
        std::array<double,3> currentOrigin{ubo.origin.x,ubo.origin.y,ubo.origin.z};if(preciseOrigin)std::copy_n(preciseOrigin,3,currentOrigin.begin());
        if(useDlss||useFsr3||useTaa){
            auto& prev=e.previous;bool reset=frameDt>.075||!e.previousValid||std::memcmp(ubo.par,prev.par,sizeof(ubo.par))||std::memcmp(&ubo.counts,&prev.counts,sizeof(ubo.counts))||ubo.flags.x!=prev.flags.x||std::abs(std::log(std::max(1e-10f,ubo.post.x)/std::max(1e-10f,prev.post.x)))>.08||((ubo.basisF.x*prev.basisF.x+ubo.basisF.y*prev.basisF.y+ubo.basisF.z*prev.basisF.z)<.94f);
            if(useDlss||useFsr3){
                const float rollDot=ubo.basisR.x*prev.basisR.x+ubo.basisR.y*prev.basisR.y+ubo.basisR.z*prev.basisR.z;
                const bool changedFov=std::abs(ubo.frustum.x-prev.frustum.x)>.025f||std::abs(ubo.frustum.y-prev.frustum.y)>.025f||std::abs(ubo.frustum.z-prev.frustum.z)>.025f||std::abs(ubo.frustum.w-prev.frustum.w)>.025f;
                reset=reset||(!opt.offscreenProbe&&ngxDiscontinuity)||rollDot<.94f||changedFov;
            }
            if(reset)e.jitterIndex=0;unsigned ji=(e.jitterIndex++%64)+1;ubo.temporal={DLSS::halton(ji,2)-.5f,DLSS::halton(ji,3)-.5f,reset?1.f:0.f,1.f};
            if(useFsr3){auto jitter=fsr3.jitter(eyeIndex,e.jitterIndex-1);ubo.temporal.x=jitter[0];ubo.temporal.y=jitter[1];}
            const auto& ref=reset?ubo:prev;ubo.prevR=ref.basisR;ubo.prevU=ref.basisU;ubo.prevF=ref.basisF;ubo.prevOrigin={reset?0.f:float(currentOrigin[0]-e.previousOrigin[0]),reset?0.f:float(currentOrigin[1]-e.previousOrigin[1]),reset?0.f:float(currentOrigin[2]-e.previousOrigin[2]),ref.post.x};ubo.prevFrustum=ref.frustum;
        }else e.previousValid=false;
        Target* taaOut=nullptr;if(useTaa){int write=1-e.historyIndex;if(e.history[write].w!=w||e.history[write].h!=h){ensureTarget(e.history[write],w,h,false);e.previousValid=false;ubo.temporal.z=1.f;}auto& prev=e.history[e.historyIndex];if(prev.w!=w||prev.h!=h){e.previousValid=false;ubo.temporal.z=1.f;}taaOut=&e.history[write];bindImage(e.taaSet,1,src.view,false);bindImage(e.taaSet,3,e.previousValid&&ubo.temporal.z<.5f?prev.view:src.view,false);bindImage(e.postSource,1,taaOut->view,false);}
        // Independent, cropped-frustum temporal history for the foveal patch.
        // Both regions use the same subpixel sequence, but their own dimensions,
        // previous frustum, camera origin and ping-pong images.
        Target* centerTaaOut=nullptr;
        if(useCenterTaa){
            const int write=1-e.centerHistoryIndex;
            const auto fw=e.center.w,fh=e.center.h;
            auto& old=e.centerHistory[e.centerHistoryIndex];
            auto& next=e.centerHistory[write];
            const bool resize=old.w!=fw||old.h!=fh||next.w!=fw||next.h!=fh;
            ensureTarget(next,fw,fh,false);
            const bool reset=ubo.temporal.z>.5f||!e.centerPreviousValid||resize;
            const auto& prev=reset?centreUBO:e.centerPrevious;
            centreUBO.temporal={ubo.temporal.x,ubo.temporal.y,reset?1.f:0.f,1.f};
            centreUBO.prevR=prev.basisR;centreUBO.prevU=prev.basisU;centreUBO.prevF=prev.basisF;
            centreUBO.prevFrustum=prev.frustum;
            centreUBO.prevOrigin={reset?0.f:float(currentOrigin[0]-e.centerPreviousOrigin[0]),reset?0.f:float(currentOrigin[1]-e.centerPreviousOrigin[1]),reset?0.f:float(currentOrigin[2]-e.centerPreviousOrigin[2]),prev.post.x};
            centerTaaOut=&next;
            bindImage(e.centerTaaSet,1,e.center.view,false);
            bindImage(e.centerTaaSet,3,reset?e.center.view:old.view,false);
            // Final composite must sample the current resolved image, not raw center.
            bindImage(finalSet,3,next.view,false);
        }else e.centerPreviousValid=false;
        std::memcpy(e.mapped,&ubo,sizeof(ubo));if(foveated)std::memcpy(static_cast<char*>(e.mapped)+uboStride,&centreUBO,sizeof(centreUBO));
        if(temporalRepair){
            // Offset 0: current jitter/motion for the temporal upscaler; offset 1: fresh source pose for repair.
            // The previous evaluated image was fresh (canWarp requires last submitted time).
            Scene::FrameUBO repairUBO=ubo;
            repairUBO.prevR=e.warpSource.basisR;repairUBO.prevU=e.warpSource.basisU;repairUBO.prevF=e.warpSource.basisF;repairUBO.prevFrustum=e.warpSource.frustum;
            repairUBO.prevOrigin={float((currentOrigin[0]-e.warpOrigin[0])/e.warpScale),float((currentOrigin[1]-e.warpOrigin[1])/e.warpScale),float((currentOrigin[2]-e.warpOrigin[2])/e.warpScale),float(e.warpScale)};
            repairUBO.temporal.z=float(temporalRepair);
            repairUBO.fovea={e.previous.temporal.x/float(w),e.previous.temporal.y/float(h),0.f,0.f};
            bindImage(e.centerTaaSet,1,e.dlssSource.view,false);
            std::memcpy(static_cast<char*>(e.mapped)+uboStride,&repairUBO,sizeof(repairUBO));
        }
        VK(vkResetCommandBuffer(e.cmd,0));VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;VK(vkBeginCommandBuffer(e.cmd,&bi));
        int q=(&e==&eyes[0])?0:5;if(queries){vkCmdResetQueryPool(e.cmd,queries,q,5);vkCmdWriteTimestamp(e.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,q);}
        if(&e==&eyes[0]&&selected>=2&&dePipelines[selected]){vkCmdBindPipeline(e.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,dePipelines[selected]);vkCmdBindDescriptorSets(e.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,&e.set,0,nullptr);vkCmdDispatch(e.cmd,1,1,1);VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};mb.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;vkCmdPipelineBarrier(e.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&mb,0,nullptr,0,nullptr);probeSubmitted=true;}
        if(temporalRepair)drawPass(e.cmd,scenePass,src.fb,w,h,repairPipeline,e.centerTaaSet);else drawPass(e.cmd,scenePass,src.fb,w,h,pipelines[selected],e.set);
        if(foveated)drawPass(e.cmd,scenePass,e.center.fb,e.center.w,e.center.h,pipelines[selected],e.centerSet);
        stamp(e.cmd,q+1);
        if(useTaa){drawPass(e.cmd,scenePass,taaOut->fb,w,h,taaPipeline,e.taaSet);e.historyIndex=1-e.historyIndex;e.previous=ubo;e.previousOrigin=currentOrigin;e.previousValid=true;}
        if(useCenterTaa){
            drawPass(e.cmd,scenePass,centerTaaOut->fb,e.center.w,e.center.h,taaPipeline,e.centerTaaSet);
            e.centerHistoryIndex=1-e.centerHistoryIndex;e.centerPrevious=centreUBO;e.centerPreviousOrigin=currentOrigin;e.centerPreviousValid=true;
        }
        if(useDlss||useFsr3)temporalInputs(e,e.cmd);
        stamp(e.cmd,q+2);
        if(useFsr)drawPass(e.cmd,offPass,e.recon.fb,e.width,e.height,easuPipeline,e.postSource);
        if(useNis){
            barrier(e.cmd,e.recon.image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,VK_ACCESS_SHADER_WRITE_BIT);
            vkCmdBindPipeline(e.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,nisPipeline);vkCmdBindDescriptorSets(e.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,&e.postSource,0,nullptr);static_assert(offsetof(NISConfig,reserved1)==108,"NIS push layout");vkCmdPushConstants(e.cmd,pipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,112,&nc);vkCmdDispatch(e.cmd,(e.width+31)/32,(e.height+23)/24,1);
            barrier(e.cmd,e.recon.image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        }
        if(useDlss){
            // NGX can clear its output using transfer commands as well as dispatch compute.
            constexpr VkPipelineStageFlags ngxWriteStages=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT;
            constexpr VkAccessFlags ngxWriteAccess=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier(e.cmd,e.dlssOutput.image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,ngxWriteStages,0,ngxWriteAccess);
            if(!ngx.evaluate(eyeIndex,e.cmd,resource(src,VK_FORMAT_R16G16B16A16_SFLOAT),resource(e.depth,VK_FORMAT_R32_SFLOAT),resource(e.motion,VK_FORMAT_R32G32_SFLOAT),resource(e.dlssOutput,VK_FORMAT_R16G16B16A16_SFLOAT),float(opt.ngxJitterSign)*ubo.temporal.x,float(opt.ngxJitterSign)*ubo.temporal.y,ubo.temporal.z>.5f,float((opt.offscreenProbe?frameDt:ngxFrameDt)*1000.),w,h))throw DLSS::Error("NGX evaluation failed");
            if(temporalWarp){if(temporalRepair)++ngxProbeRepaired[eyeIndex];else ++ngxProbeFresh[eyeIndex];if(ubo.temporal.z>.5f)++ngxProbeResets[eyeIndex];}
            barrier(e.cmd,e.dlssOutput.image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,ngxWriteStages,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,ngxWriteAccess,VK_ACCESS_SHADER_READ_BIT);e.previous=ubo;e.previousOrigin=currentOrigin;e.previousValid=true;
        }
        if(useFsr3){
            constexpr VkPipelineStageFlags stages=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT;
            constexpr VkAccessFlags writes=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier(e.cmd,e.dlssOutput.image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,stages,0,VK_ACCESS_SHADER_READ_BIT|writes);
            const float fovy=std::atan(ubo.frustum.w)-std::atan(ubo.frustum.z);
            fsr3.dispatch(eyeIndex,e.cmd,resource(e.fsr3Color,VK_FORMAT_R16G16B16A16_SFLOAT),resource(e.depth,VK_FORMAT_R32_SFLOAT),resource(e.motion,VK_FORMAT_R32G32_SFLOAT),resource(e.dlssOutput,VK_FORMAT_R16G16B16A16_SFLOAT),-ubo.temporal.x,-ubo.temporal.y,ubo.temporal.z>.5f,float((opt.offscreenProbe?frameDt:ngxFrameDt)*1000.),fovy,opt.fsr3Sharpness);
            if(temporalWarp){if(temporalRepair)++fsrProbeRepaired[eyeIndex];else ++fsrProbeFresh[eyeIndex];if(ubo.temporal.z>.5f)++fsrProbeResets[eyeIndex];}
            // SDK restores registered resources to initial states before returning (UnregisterResourcesVK).
            barrier(e.cmd,e.dlssOutput.image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,stages,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,writes,VK_ACCESS_SHADER_READ_BIT);
            e.previous=ubo;e.previousOrigin=currentOrigin;e.previousValid=true;
        }
        stamp(e.cmd,q+3);drawPass(e.cmd,renderPass,e.framebuffers[index],e.width,e.height,finalPipeline,finalSet);stamp(e.cmd,q+4);
        if(opt.visualCapture&&captureThisFrame&&eyeIndex==0){
            auto image=offscreenOutputs[0].image;
            barrier(e.cmd,image,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
            VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={uint32_t(e.width),uint32_t(e.height),1};
            vkCmdCopyImageToBuffer(e.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,captureBuffer,1,&copy);
            VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};bb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;bb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;bb.srcQueueFamilyIndex=bb.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;bb.buffer=captureBuffer;bb.size=VK_WHOLE_SIZE;
            vkCmdPipelineBarrier(e.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&bb,0,nullptr);
        }
        if(temporalRepair)statsHostBarrier(e);
        VK(vkEndCommandBuffer(e.cmd));
    }
    static void setFovealFrame(Scene::FrameUBO& u,const Warp::Crop& c,uint32_t w,uint32_t h){
        const auto f=u.frustum;const float sx=f.y-f.x,sy=f.w-f.z;
        u.frustum={f.x+sx*c.left,f.x+sx*(c.left+c.width),f.w-sy*(c.top+c.height),f.w-sy*c.top};
        u.viewportData.x=float(w);u.viewportData.y=float(h);
        u.controls1.y=std::max((u.frustum.y-u.frustum.x)/w,(u.frustum.w-u.frustum.z)/h);
    }
    Warp::Limits currentWarpLimits(int repair) const {
        Warp::Limits v{};
        if(repair&&!opt.warpLegacyThresholds)v=opt.warpProbe?Warp::defaults(scenes[selected].key):profileAerLimits;
        if(repair!=1||opt.warpFixedTranslation||opt.warpLegacyThresholds)v.adaptiveTranslation=false;
        return repair==2?Warp::strictLimits(v):v;
    }
    unsigned canWarp(const Eye& e,const Scene::FrameUBO& u,const std::array<double,3>& origin,XrTime time,XrDuration period,int repair,Warp::Limits limits,unsigned& legacy,unsigned& fixed,double& appliedLimit) const {
        auto fail=[&](unsigned reason){legacy=fixed=reason;return reason;};
        const bool temporal=temporalWarpPath();const Target& raw=temporal?e.dlssSource:e.source;
        if(!e.warpTime||!raw.view||e.warpScale<=0||(temporal&&!e.previousValid))return fail(Warp::Missing);
        if(temporal&&ngxDiscontinuity)return fail(Warp::Age);
        if(period<=0)return fail(Warp::Invalid);
        // Never reuse an eye older than the immediately preceding submitted frame.
        if(e.warpTime!=lastSubmittedDisplay)return fail(Warp::Stale);
        auto dot=[](Scene::V4 a,Scene::V4 b){return double(a.x)*b.x+double(a.y)*b.y+double(a.z)*b.z;};
        double d2=0;for(int k=0;k<3;++k){const double d=(origin[k]-e.warpOrigin[k])/e.warpScale;d2+=d*d;}
        const auto& old=e.warpSource;
        if(std::memcmp(&old.frustum,&u.frustum,sizeof(u.frustum)))return fail(Warp::Frustum);
        if(std::memcmp(old.par,u.par,sizeof(u.par))||std::memcmp(&old.counts,&u.counts,sizeof(u.counts)))return fail(Warp::Geometry);
        if(!Warp::sameLayout(e.warpFoveated,e.warpRadius,e.warpPeripheral,e.warpRenderScale,foveated,radius,peripheral,opt.scale))return fail(Warp::Layout);
        auto dim=[](double x,uint32_t lim){return uint32_t(std::clamp(std::round(x),1.,double(lim)));};
        if(temporal&&dlssActive()){const int i=(&e==&eyes[0])?0:1;if(raw.w!=ngx.sizes[i].w||raw.h!=ngx.sizes[i].h)return fail(Warp::Layout);}else if(raw.w!=dim(e.width*baseScale(),maxTargetW)||raw.h!=dim(e.height*baseScale(),maxTargetH))return fail(Warp::Layout);
        if(old.flags.x!=u.flags.x||std::memcmp(&old.controls0,&u.controls0,sizeof(u.controls0))||old.controls1.x!=u.controls1.x)return fail(Warp::Geometry);
        if(foveated){const auto f=u.frustum;const auto c=Warp::fovealCrop(f.x,f.y,f.z,f.w,radius);
            if(!repair||!e.center.view||e.center.w!=dim(e.width*opt.scale*c.width,maxTargetW)||e.center.h!=dim(e.height*opt.scale*c.height,maxTargetH))return fail(Warp::Layout);
        }
        const double age=double(time-e.warpTime)*1e-9, tick=double(period)*1e-9;
        const double basis=std::min({dot(old.basisR,u.basisR),dot(old.basisU,u.basisU),dot(old.basisF,u.basisF)}), delta=std::sqrt(d2), ratio=world.value/e.warpScale;
        legacy=Warp::reject(age,tick,basis,delta,ratio,repair==2?Warp::strictLimits({}):Warp::Limits{});
        fixed=Warp::reject(age,tick,basis,delta,ratio,limits);
        const auto f=old.frustum;
        appliedLimit=Warp::adaptiveLimit(limits,e.warpDepthEstimate/e.warpScale,warpDepthEstimate/e.warpScale,f.x,f.y,f.z,f.w);
        limits.translation=appliedLimit;
        return Warp::reject(age,tick,basis,delta,ratio,limits);
    }
    void logWarpRejections(){
        for(const auto& item:warpRejectStats){const auto& a=item.second;
            std::string line="V13.16 AER eligibility: scene/mode="+item.first+" attempts="+std::to_string(a.attempts)+" accepted="+std::to_string(a.accepted)+" rejected="+std::to_string(a.rejected)+" legacyAccepted="+std::to_string(a.legacyAccepted)+" recovered="+std::to_string(a.recovered)+" fixedAccepted="+std::to_string(a.fixedAccepted)+" adaptiveRecovered="+std::to_string(a.adaptiveRecovered)+" adaptiveSamples="+std::to_string(a.adaptiveSamples)+" meanTranslationLimit="+std::to_string(a.adaptiveSamples?a.limitSum/a.adaptiveSamples:0.)+" maxTranslationLimit="+std::to_string(a.limitMax);
            for(unsigned i=0;i<a.reasons.size();++i)line+=" "+std::string(Warp::reasonNames[i])+"="+std::to_string(a.reasons[i])+" legacy_"+Warp::reasonNames[i]+"="+std::to_string(a.legacyReasons[i]);
            shutdownLog(line);
        }
    }
    void recordWarp(Eye& e,uint32_t index,Scene::FrameUBO u,const std::array<double,3>& origin,int repair,VkPipeline pipeline){
        if(!pipeline||index>=e.framebuffers.size()||!e.source.view)throw std::runtime_error("Warp source unavailable");
        u.prevR=e.warpSource.basisR;u.prevU=e.warpSource.basisU;u.prevF=e.warpSource.basisF;u.prevFrustum=e.warpSource.frustum;
        u.prevOrigin={float((origin[0]-e.warpOrigin[0])/e.warpScale),float((origin[1]-e.warpOrigin[1])/e.warpScale),float((origin[2]-e.warpOrigin[2])/e.warpScale),0};
        u.temporal={0,0,float(repair),opt.warpDepth?1.f:0.f};
        Scene::FrameUBO centerWarp{};
        NISConfig nc{};
        const bool useFsr=repair&&opt.upscaler==1&&baseScale()<1.;
        const bool useNis=repair&&nisPipeline&&opt.upscaler==2&&baseScale()>=.5&&baseScale()<1.&&NVScalerUpdateConfig(nc,sharpness,0,0,e.source.w,e.source.h,e.source.w,e.source.h,0,0,e.width,e.height,e.width,e.height);
        u.flags.z=useFsr?1:0;u.flags.w=0;u.post.w=sharpness;u.controls1.w=0.f;u.postFlags.y=0;u.postFlags.z=0;
        e.actualMode=(useFsr?1:useNis?2:0)+(foveated?4:0);
        if(repair){
            u.prevOrigin.w=float(e.warpScale);u.post.x=float(world.value);
            u.viewportData.x=float(e.source.w);u.viewportData.y=float(e.source.h);
            u.controls1.y=std::max((u.frustum.y-u.frustum.x)/u.viewportData.x,(u.frustum.w-u.frustum.z)/u.viewportData.y);
            // Dedicated scratch image from the unused TAA history; TAA is prohibited in warp probes.
            // Source color/depth stays untouched for later fresh frames and is never sampled while attached.
            ensureTarget(e.history[0],e.source.w,e.source.h,false);
            if(useFsr||useNis){
                ensureTarget(e.recon,e.width,e.height,true);
                bindImage(e.taaSet,1,e.history[0].view,false);
                if(useNis)bindImage(e.taaSet,2,e.recon.view,true);
                bindImage(e.postRecon,1,e.recon.view,false);
            }else bindImage(e.postRecon,1,e.history[0].view,false);
            bindImage(e.postRecon,3,e.history[0].view,false);
            bindImage(e.postRecon,4,e.history[0].view,false);
            u.postFlags.x=foveated?1:0;
            if(foveated){
                // Histories are raw fresh color/depth, not composited or previously warped images.
                const auto f=u.frustum;const auto crop=Warp::fovealCrop(f.x,f.y,f.z,f.w,radius);
                u.fovea={crop.left,crop.top,crop.width,crop.height};
                centerWarp=u;setFovealFrame(centerWarp,crop,e.center.w,e.center.h);
                // canWarp has checked the old full frustum and crop parameters exactly.
                centerWarp.prevFrustum=centerWarp.frustum;
                ensureTarget(e.centerHistory[0],e.center.w,e.center.h,false);
                bindImage(e.centerTaaSet,1,e.center.view,false);
                bindImage(e.postRecon,3,e.centerHistory[0].view,false);
                std::memcpy(static_cast<char*>(e.mapped)+uboStride,&centerWarp,sizeof(centerWarp));
            }
        }
        std::memcpy(e.mapped,&u,sizeof(u));
        // Previous queue submission completed before acquisition of this frame. Source remains shader-read-only.
        bindImage(e.postSource,1,e.source.view,false);
        VK(vkResetCommandBuffer(e.cmd,0));VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;VK(vkBeginCommandBuffer(e.cmd,&bi));
        int q=(&e==&eyes[0])?0:5;if(queries){vkCmdResetQueryPool(e.cmd,queries,q,5);vkCmdWriteTimestamp(e.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,queries,q);}
        if(repair){
            drawPass(e.cmd,scenePass,e.history[0].fb,e.source.w,e.source.h,pipeline,e.postSource);
            if(foveated){drawPass(e.cmd,scenePass,e.centerHistory[0].fb,e.center.w,e.center.h,pipeline,e.centerTaaSet);
                if(!loggedFovealWarp){loggedFovealWarp=true;shutdownLog("AER+ foveal repair recorded: peripheral="+std::to_string(e.source.w)+"x"+std::to_string(e.source.h)+" center="+std::to_string(e.center.w)+"x"+std::to_string(e.center.h));}}

            stamp(e.cmd,q+1);stamp(e.cmd,q+2);
            if(useFsr)drawPass(e.cmd,offPass,e.recon.fb,e.width,e.height,easuPipeline,e.taaSet);
            if(useNis){
                barrier(e.cmd,e.recon.image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,VK_ACCESS_SHADER_WRITE_BIT);
                vkCmdBindPipeline(e.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,nisPipeline);
                vkCmdBindDescriptorSets(e.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout,0,1,&e.taaSet,0,nullptr);
                vkCmdPushConstants(e.cmd,pipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,112,&nc);
                vkCmdDispatch(e.cmd,(e.width+31)/32,(e.height+23)/24,1);
                barrier(e.cmd,e.recon.image,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
            }
            stamp(e.cmd,q+3);
            drawPass(e.cmd,renderPass,e.framebuffers[index],e.width,e.height,finalPipeline,e.postRecon);
        }else{
            stamp(e.cmd,q+1);stamp(e.cmd,q+2);stamp(e.cmd,q+3);
            drawPass(e.cmd,renderPass,e.framebuffers[index],e.width,e.height,pipeline,e.postSource);
        }stamp(e.cmd,q+4);
        if(repair)statsHostBarrier(e);
        VK(vkEndCommandBuffer(e.cmd));
        e.boundMode=-1; // postRecon now points at the repair scratch; force ordinary descriptor rebinding.
    }
    void renderFrame(){
        if(opt.debug&&!exitRequested&&validationErrors.load())throw std::runtime_error("Validation error before frame begin; see vulkan_validation.log");
        auto cpuStart=Clock::now(),cpuMark=cpuStart;std::array<double,8> cpu{};auto mark=[&](size_t k){auto t=Clock::now();cpu[k]+=std::chrono::duration<double,std::milli>(t-cpuMark).count();cpuMark=t;};
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};XrFrameState fs{XR_TYPE_FRAME_STATE};XR(xrWaitFrame(session,&wi,&fs));mark(0);XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};XR(xrBeginFrame(session,&bi));mark(1);
        XrCompositionLayerProjectionView pv[2]={{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=space;layer.viewCount=2;layer.views=pv;
        const XrCompositionLayerBaseHeader* layers[]={reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer)};
        bool acquired[2]={},waited[2]={},submitted=false;bool ready=false;std::array<Scene::FrameUBO,2> frames{};std::array<std::array<double,3>,2> origins{};uint32_t indices[2]{};unsigned freshMask=3;bool useWarp=false;int repairMode=0;VkPipeline currentWarp=VK_NULL_HANDLE;
        auto release=[&](){for(int i=0;i<2;++i)if(acquired[i]&&waited[i]){XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};XR(xrReleaseSwapchainImage(eyes[i].swap,&ri));acquired[i]=false;}};
        auto finish=[&](bool draw){XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};ei.displayTime=fs.predictedDisplayTime;ei.environmentBlendMode=blend;ei.layerCount=draw?1:0;ei.layers=draw?layers:nullptr;XR(xrEndFrame(session,&ei));};
        try{
            if(opt.debug&&!exitRequested&&validationErrors.load())throw std::runtime_error("Validation error during OpenXR frame begin; see vulkan_validation.log");
            auto now=Clock::now();double dt=VRMath::clamp(std::chrono::duration<double>(now-last).count(),0,.1);last=now;frameDt=dt;
            if(cadence.sample(fs.predictedDisplayPeriod)){if(opt.autoHz)dynamic.reset();std::cout<<"OpenXR application cadence: "<<cadence.hz<<" Hz; target "<<targetHz()<<" Hz ("<<(opt.autoHz?"AUTO":"MANUAL")<<")"<<std::endl;}
            const double nominal=cadence.valid()?1./cadence.hz:1./targetHz();
            const double displayDelta=lastSubmittedDisplay>0&&fs.predictedDisplayTime>lastSubmittedDisplay?double(fs.predictedDisplayTime-lastSubmittedDisplay)*1e-9:0.;
            ngxDiscontinuity=displayDelta<=0.||displayDelta>std::max(.075,nominal*2.5);ngxFrameDt=ngxDiscontinuity?nominal:displayDelta;
            if(fs.shouldRender&&!exitRequested){XrView views[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};li.viewConfigurationType=Stereo;li.displayTime=fs.predictedDisplayTime;li.space=space;XrViewState vs{XR_TYPE_VIEW_STATE};uint32_t count=0;XR(xrLocateViews(session,&li,&vs,2,&count,views));const XrViewStateFlags valid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;
                if(count==2&&(vs.viewStateFlags&valid)==valid){auto rawHead=centre(views);const auto a=views[0].pose.position,b=views[1].pose.position;physicalIPD=std::sqrt(double(a.x-b.x)*(a.x-b.x)+double(a.y-b.y)*(a.y-b.y)+double(a.z-b.z)*(a.z-b.z));if(tracking.pending)tracking.reset(rawHead);updateScale(rawHead,dt);input(rawHead,dt);
#ifdef _WIN32
                    syncMouseCapture();
#endif
                    if(!exitRequested){double head[16];tracking.compose(preset.camera,rawHead,VRMath::trackingScale(world.value,virtualIPD),head);float t=float(std::chrono::duration<double>(now-start).count());
                    for(int i=0;i<2;++i){auto& e=eyes[i];XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};uint32_t idx=0;XR(xrAcquireSwapchainImage(e.swap,&ai,&idx));acquired[i]=true;XrSwapchainImageWaitInfo sw{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};sw.timeout=XR_INFINITE_DURATION;XrResult r=XR_CALL(xrWaitSwapchainImage(e.swap,&sw));if(r!=XR_SUCCESS)throw std::runtime_error("xrWaitSwapchainImage did not succeed: "+std::to_string(int(r)));waited[i]=true;
                        double eye[16];tracking.compose(preset.camera,views[i].pose,VRMath::trackingScale(world.value,virtualIPD),eye);for(int j=0;j<3;j++)origins[i][j]=eye[12+j];auto f=views[i].fov;f.angleLeft=VRMath::cropFovAngle(f.angleLeft,fovHorizontal);f.angleRight=VRMath::cropFovAngle(f.angleRight,fovHorizontal);f.angleDown=VRMath::cropFovAngle(f.angleDown,fovVertical);f.angleUp=VRMath::cropFovAngle(f.angleUp,fovVertical);Scene::V4 tangents{std::tan(f.angleLeft),std::tan(f.angleRight),std::tan(f.angleDown),std::tan(f.angleUp)};
                        auto data=Scene::frame(preset,eye,head,tangents,internalWidth(e),internalHeight(e),world.value,srgb,t,opt.adaptive);data.basisR.w=float(head[12]);data.basisU.w=float(head[13]);data.basisF.w=float(head[14]);fillHUD(data,views[i].pose,rawHead);if(opt.warpProbe)data.hudState.x=0;data.hudEye.w=float(e.width);data.hudR.w=float(e.height);frames[i]=data;indices[i]=idx;
                        pv[i].pose=views[i].pose;pv[i].fov=f;pv[i].subImage.swapchain=e.swap;pv[i].subImage.imageRect.extent={e.width,e.height};pv[i].subImage.imageArrayIndex=0;
                    }
                    if(opt.debug&&validationErrors.load())throw std::runtime_error("Validation error before application recording; see vulkan_validation.log");
                    mark(2);{ValidationScope scope("application record");
                        const bool interactiveAer=aerActive();
                        if(interactiveAer!=aerWasActive){resetHistory();for(auto& eye:eyes)eye.boundMode=-1;aerWasActive=interactiveAer;shutdownLog(std::string("AER+ interactive ")+(interactiveAer?"ACTIVE":"INACTIVE")+" scene="+scenes[selected].key);}
                        useWarp=opt.warpProbe||interactiveAer;
                        if(useWarp){
                            repairMode=opt.warpProbe?opt.warpRepair:aerMode;
                            const auto mode=opt.warpProbe?opt.warpMode:Warp::Alternate;
                            currentWarp=opt.warpProbe?warpPipeline:activeAerPipeline();
                            const unsigned desired=iterationFreshFrames?3u:Warp::freshMask(mode,warpFrames,true,true);
                            freshMask=desired;
                            const auto limits=currentWarpLimits(repairMode);
                            bool rejected=false;
                            for(int i=0;i<2;++i)if(!(desired&(1u<<i))){
                                unsigned legacy=0,fixed=0;double appliedLimit=0.;const unsigned reasons=canWarp(eyes[i],frames[i],origins[i],fs.predictedDisplayTime,fs.predictedDisplayPeriod,repairMode,limits,legacy,fixed,appliedLimit);
                                const std::string key=scenes[selected].key+":"+std::to_string(repairMode)+(foveated?":foveated":":full");
                                auto it=warpLoggedLimits.find(key);
                                if(it==warpLoggedLimits.end()||it->second.rotationDeg!=limits.rotationDeg||it->second.translation!=limits.translation||it->second.scaleChange!=limits.scaleChange||it->second.agePeriods!=limits.agePeriods||it->second.adaptiveTranslation!=limits.adaptiveTranslation||it->second.screenShift!=limits.screenShift||it->second.translationCap!=limits.translationCap){warpLoggedLimits[key]=limits;shutdownLog("V13.16 AER limits: "+key+" rotation_deg="+std::to_string(limits.rotationDeg)+" translation_scale="+std::to_string(limits.translation)+" scale_change="+std::to_string(limits.scaleChange)+" age_periods="+std::to_string(limits.agePeriods)+" adaptive_translation="+std::to_string(limits.adaptiveTranslation)+" screen_shift="+std::to_string(limits.screenShift)+" translation_cap="+std::to_string(limits.translationCap));}
                                auto& stats=warpRejectStats[key];
                                stats.addAdaptive(reasons,legacy,fixed,appliedLimit);if(reasons)rejected=true;
                            }
                            if(rejected){freshMask=3;++warpFallback;}
                        }else for(auto& e:eyes)e.warpTime=0;
                        for(int i=0;i<2;i++)if(freshMask&(1u<<i))record(eyes[i],indices[i],frames[i],origins[i].data());else if(temporalWarpPath())record(eyes[i],indices[i],frames[i],origins[i].data(),repairMode,currentWarp);else recordWarp(eyes[i],indices[i],frames[i],origins[i],repairMode,currentWarp);
                    }
                    for(auto& e:eyes)if(e.statsMapped)e.statsMapped[0]=e.statsMapped[1]=0;
                    mark(3);if(opt.debug&&validationErrors.load())throw std::runtime_error("Validation error before GPU submission; see vulkan_validation.log");
                    VkCommandBuffer cmds[]={eyes[0].cmd,eyes[1].cmd};VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=2;si.pCommandBuffers=cmds;ValidationScope scope("application submit/wait");VK(vkResetFences(device,1,&fence));VK(vkQueueSubmit(queue,1,&si,fence));submitted=true;VK(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX));submitted=false;mark(4);if(probeSubmitted){probeDistance=std::isfinite(*probeMapped)?std::abs(double(*probeMapped)):Distance::invalid();probeSubmitted=false;}lastRenderedScale=opt.scale;readTimings(dt);const bool layoutChanged=Warp::scaleChanged(lastRenderedScale,opt.scale);release();mark(5);ready=true;if(iterationFreshFrames)--iterationFreshFrames;
                    if(useWarp){if(layoutChanged){++warpScaleChanges;resetHistory();}for(int i=0;i<2;++i){auto& e=eyes[i];const bool fresh=bool(freshMask&(1u<<i));const unsigned group=fresh?0u:1u;if(gpuTimingValid){++eyePhaseCount[group];for(int k=0;k<4;++k)eyePhaseSum[group][k]+=eyePhase[i][k];}if(!fresh&&e.statsMapped){pixelSamples[0]+=e.statsMapped[0];pixelSamples[1]+=e.statsMapped[1];}const int actual=e.actualMode&3;if(actual<3){if(fresh)++warpSpatialFresh[actual];else ++warpSpatialReused[actual];}if(fresh){if(!layoutChanged){e.warpSource=frames[i];e.warpOrigin=origins[i];e.warpTime=fs.predictedDisplayTime;e.warpScale=world.value;e.warpDepthEstimate=warpDepthEstimate;e.warpFoveated=foveated;e.warpRadius=radius;e.warpPeripheral=peripheral;e.warpRenderScale=lastRenderedScale;}++warpFresh[i];}else ++warpReused[i];}unsigned n=(freshMask&1?1:0)+(freshMask&2?1:0);if(gpuTimingValid){warpGpuSum[n]+=gpuMs;++warpGpuSamples[n];}if(!opt.warpProbe){auto& a=aerStats[scenes[selected].key+":"+std::to_string(repairMode)+(foveated?":foveated":":full")+(dlssActive()?":DLSS":fsrActive()?":FSR314":":spatial")];++a.frames;a.fresh+=n;a.reused+=2-n;if(gpuTimingValid){a.gpu+=gpuMs;++a.samples;}}}
                }}
            }
        }catch(...){if(submitted)vkDeviceWaitIdle(device);try{release();}catch(...){}try{finish(false);}catch(...){}throw;}
        if(!ready)resetHistory();finish(ready);mark(6);if(ready&&(opt.warpProbe||opt.experimentalFsrVr||opt.fsrInteractive)){cpu[7]=std::chrono::duration<double,std::milli>(Clock::now()-cpuStart).count();++cpuSamples;for(size_t k=0;k<cpu.size();++k){cpuSum[k]+=cpu[k];cpuMax[k]=std::max(cpuMax[k],cpu[k]);}}if((opt.experimentalNgxVr||opt.experimentalFsrVr)&&!exitRequested&&validationErrors.load())throw std::runtime_error("New validation error after xrEndFrame");
        if(ready){if(useWarp)++warpFrames;if(opt.fsrInteractive&&fsrActive()){if(fsr3.frames[0]!=fsr3.frames[1])throw std::runtime_error("FSR3 stereo counts differ");++experimentalStereoFrames;}if(opt.experimentalFsrVr){if(!fsr3.ready||fsr3.frames[0]!=fsr3.frames[1]||fsr3.frames[0]!=experimentalStereoFrames+1)throw std::runtime_error("Unexpected FSR3 stereo dispatch count");if(++experimentalStereoFrames==1)shutdownLog("Experimental FSR3 VR: first FSR stereo frame submitted");}if(opt.experimentalNgxVr&&(!opt.interactiveTest||dlssActive())){if((eyes[0].boundMode&3)!=3||(eyes[1].boundMode&3)!=3||(opt.experimentalNgxHybrid&&(!(eyes[0].boundMode&4)||!(eyes[1].boundMode&4))))throw std::runtime_error("Unexpected non-DLSS or non-hybrid frame in NGX VR experiment");if(++experimentalStereoFrames==1)shutdownLog("Experimental NGX VR: first DLSS stereo frame submitted");}lastSubmittedDisplay=fs.predictedDisplayTime;if(opt.steamvrObserve&&observeFirstFrame){shutdownLog("Observation: first application stereo frame submitted");observeFirstFrame=false;}++renderedFrames;++fpsFrames;}
        auto measured=Clock::now();double hudElapsed=std::chrono::duration<double>(measured-fpsAt).count();
        if(ready&&gpuTimingValid)hudTiming.add({gpuMs,rayMs,upMs,postMs,prepMs,ngxMs});
        if(hudElapsed>=1.0){fps=fpsFrames/hudElapsed;fpsFrames=0;fpsAt=measured;hudTiming.publish();}
        double elapsed=std::chrono::duration<double>(measured-logAt).count();
        if(elapsed>=5.){std::cout<<"Vulkan submitted stereo frames/s: "<<renderedFrames/elapsed<<" | scale="<<world.value<<" DE="<<world.distance<<" | internal="<<eyes[0].actualW<<"x"<<eyes[0].actualH<<" | center="<<(foveated?eyes[0].center.w:0)<<"x"<<(foveated?eyes[0].center.h:0)<<" | render="<<lastRenderedScale*100<<"% nextRender="<<opt.scale*100<<"% centerScale="<<(foveated?(dlssActive()?std::max(lastRenderedScale,manualScale):lastRenderedScale)*100:0.)<<"% dynamic="<<(dynamic.enabled?"ON":"OFF")<<" foveated="<<(foveated?"ON":"OFF")<<" | actual="<<(opt.upscaler==4?FSR3::probeName:(eyes[0].actualMode&3)==3?(ngx.mode=="dlaa"?"DLAA":"DLSS"):(eyes[0].actualMode&3)==1?"FSR1":(eyes[0].actualMode&3)==2?"NIS":"BILINEAR")<<" | FSR3_MODE="<<(fsrActive()?opt.fsr3Mode:"N/A")<<" | TAA="<<((eyes[0].actualMode&8)?"ON":"OFF")<<" | CENTER_TAA="<<((eyes[0].actualMode&16)?"ON":"OFF")<<" | sharp="<<sharpness<<" taaSharp="<<taaSharpness<<" ngxSharp="<<dlssSharpness<<" | XR_HZ="<<(cadence.valid()?cadence.hz:0.)<<" targetHz="<<targetHz()<<" | GPU "<<gpuMs<<" ms (ray "<<rayMs<<" prep "<<prepMs<<" up "<<upMs<<" ngx "<<ngxMs<<" post "<<postMs<<")"<<std::endl;renderedFrames=0;logAt=measured;}
    }
    void initOffscreenOutputs(){
        format=VK_FORMAT_R8G8B8A8_SRGB;srgb=true;
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);maxTargetW=std::min(props.limits.maxFramebufferWidth,props.limits.maxImageDimension2D);maxTargetH=std::min(props.limits.maxFramebufferHeight,props.limits.maxImageDimension2D);
        for(int i=0;i<2;++i){auto& e=eyes[i];auto& t=offscreenOutputs[i];e.width=opt.desktop?1280:opt.thumbnailCapture?640:(opt.visualCapture||opt.upscaler==4)?1280:(opt.offscreenDLSS?1280:768);e.height=opt.desktop?720:opt.thumbnailCapture?360:(opt.visualCapture||opt.upscaler==4)?1344:(opt.offscreenDLSS?1344:800);t.w=e.width;t.h=e.height;
            VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;ci.extent={t.w,t.h,1};ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|(opt.visualCapture?VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0);ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;VK(vkCreateImage(device,&ci,nullptr,&t.image));
            VkMemoryRequirements mr{};vkGetImageMemoryRequirements(device,t.image,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&t.memory));VK(vkBindImageMemory(device,t.image,t.memory,0));
            e.images.resize(1,{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});e.images[0].image=t.image;
        }
    }
    double desktopRefresh() const {
#ifdef _WIN32
        DEVMODEW mode{};mode.dmSize=sizeof(mode);MONITORINFOEXW mi{};mi.cbSize=sizeof(mi);
        if(desktopWindow&&GetMonitorInfoW(MonitorFromWindow(desktopWindow,MONITOR_DEFAULTTONEAREST),reinterpret_cast<MONITORINFO*>(&mi))&&EnumDisplaySettingsW(mi.szDevice,ENUM_CURRENT_SETTINGS,&mode)&&mode.dmDisplayFrequency)return Desktop::displayHz(mode.dmDisplayFrequency);
#endif
        return 60.;
    }
#ifdef _WIN32
    bool mouseFocused() const {
        return desktopWindow&&GetForegroundWindow()==desktopWindow&&!IsIconic(desktopWindow)&&
            !controlClose&&!exitRequested&&!quit&&(opt.desktop||state==XR_SESSION_STATE_FOCUSED);
    }
    void releaseMouse(bool restore){
        if(cursorLocked){
            ClipCursor(nullptr);
            if(restore&&desktopWindow&&GetForegroundWindow()==desktopWindow)SetCursorPos(mouseRestore.x,mouseRestore.y);
            SetCursor(LoadCursor(nullptr,IDC_ARROW));
        }
        cursorLocked=false;mouseMode=Desktop::MouseMode::Free;mouseDX=mouseDY=0.;absoluteMouseValid=false;vrCursorMoved=false;menuMouseValid=false;
    }
    bool hideMouseCursor()const{return Desktop::cursorHidden(opt.desktop,mouseFocused(),cursorLocked,menu!=0,desktopPadActive);}
    void refreshDesktopCursor(){
        if(!opt.desktop||!mouseFocused())return;
        POINT p{};RECT rc{};if(GetCursorPos(&p)&&ScreenToClient(desktopWindow,&p)&&GetClientRect(desktopWindow,&rc)&&PtInRect(&rc,p))SetCursor(hideMouseCursor()?nullptr:LoadCursor(nullptr,IDC_ARROW));
    }
    void syncMouseCapture(){
        const auto next=Desktop::mouseMode(opt.desktop,mouseFocused(),menu!=0,(GetAsyncKeyState(VK_RBUTTON)&0x8000)!=0);
        if(next==Desktop::MouseMode::Free){if(mouseMode!=next||cursorLocked)releaseMouse(opt.desktop&&mouseFocused());refreshDesktopCursor();return;}
        RECT rc{};if(!GetClientRect(desktopWindow,&rc)||rc.right<=0||rc.bottom<=0){releaseMouse(false);return;}
        POINT tl{rc.left,rc.top},br{rc.right,rc.bottom};
        if(!ClientToScreen(desktopWindow,&tl)||!ClientToScreen(desktopWindow,&br)){releaseMouse(false);return;}
        RECT client{tl.x,tl.y,br.x,br.y};
        const LONG sx=GetSystemMetrics(SM_XVIRTUALSCREEN),sy=GetSystemMetrics(SM_YVIRTUALSCREEN);
        RECT screen{sx,sy,sx+GetSystemMetrics(SM_CXVIRTUALSCREEN),sy+GetSystemMetrics(SM_CYVIRTUALSCREEN)},clip{};
        if(!IntersectRect(&clip,&client,&screen)){releaseMouse(false);return;}
        POINT center{clip.left+(clip.right-clip.left)/2,clip.top+(clip.bottom-clip.top)/2};
        const bool changed=next!=mouseMode;
        RECT actualClip{};
        if(!cursorLocked||!EqualRect(&clip,&mouseClip)||!GetClipCursor(&actualClip)||!EqualRect(&clip,&actualClip)){
            if(!cursorLocked)GetCursorPos(&mouseRestore);
            if(!ClipCursor(&clip)){releaseMouse(false);return;}
            cursorLocked=true;mouseClip=clip;mouseAnchor=center;
            SetCursorPos(center.x,center.y);
            mouseDX=mouseDY=0.;absoluteMouseValid=false;vrCursorMoved=false;
        }
        if(changed){
            mouseDX=mouseDY=0.;absoluteMouseValid=false;vrCursorMoved=false;
            if(next==Desktop::MouseMode::Menu)vrCursor.center();
            if(!rawMouseRegistered)SetCursorPos(center.x,center.y);
        }
        mouseMode=next;SetCursor(nullptr);
    }
    void addMouseDelta(double dx,double dy){
        if(mouseMode==Desktop::MouseMode::Menu&&(dx!=0.||dy!=0.)){
            vrCursor.move(dx,dy,desktopHudRows);vrCursorMoved=true;
        }else if(mouseMode==Desktop::MouseMode::Look){
            mouseDX=std::clamp(mouseDX+dx,-8192.,8192.);mouseDY=std::clamp(mouseDY+dy,-8192.,8192.);
        }
    }
    void rawMouseInput(HRAWINPUT handle){
        RAWINPUT input{};UINT size=sizeof(input);
        if(GetRawInputData(handle,RID_INPUT,&input,&size,sizeof(RAWINPUTHEADER))!=sizeof(RAWINPUT)||input.header.dwType!=RIM_TYPEMOUSE||!mouseFocused())return;
        const auto& m=input.data.mouse;
        if(!cursorLocked){if(opt.desktop&&menu&&!(m.usFlags&MOUSE_MOVE_ABSOLUTE)&&(m.lLastX||m.lLastY))vrCursorMoved=true;return;}
        if(m.usFlags&MOUSE_MOVE_ABSOLUTE){
            const bool virtualDesktop=(m.usFlags&MOUSE_VIRTUAL_DESKTOP)!=0;
            const int w=GetSystemMetrics(virtualDesktop?SM_CXVIRTUALSCREEN:SM_CXSCREEN),h=GetSystemMetrics(virtualDesktop?SM_CYVIRTUALSCREEN:SM_CYSCREEN);
            POINT pos{LONG(double(m.lLastX)*w/65535.),LONG(double(m.lLastY)*h/65535.)};
            if(absoluteMouseValid&&absoluteMouseDevice==input.header.hDevice)addMouseDelta(pos.x-absoluteMouseLast.x,pos.y-absoluteMouseLast.y);
            absoluteMouseLast=pos;absoluteMouseDevice=input.header.hDevice;absoluteMouseValid=true;
        }else{absoluteMouseValid=false;addMouseDelta(m.lLastX,m.lLastY);}
    }
    void fallbackMouseInput(){
        if(rawMouseRegistered||!cursorLocked||!mouseFocused())return;
        POINT p{};if(GetCursorPos(&p)){addMouseDelta(p.x-mouseAnchor.x,p.y-mouseAnchor.y);SetCursorPos(mouseAnchor.x,mouseAnchor.y);}
    }
    void paintControl(HWND h){
        PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);RECT rc{};GetClientRect(h,&rc);
        FillRect(dc,&rc,reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(205,226,240));
        const char* text="Boxplorer2 VR | Keyboard / mouse input window";
        TextOutA(dc,16,16,text,int(std::strlen(text)));
        const char* help="Click here once, then use the menus and pointer inside the headset.";
        TextOutA(dc,16,40,help,int(std::strlen(help)));
        const char* note="Esc / F1 / F2: menus | Right mouse: look | Alt+Tab: release mouse";
        TextOutA(dc,16,64,note,int(std::strlen(note)));
        EndPaint(h,&ps);
    }
    void pumpControlMessages(){
        syncMouseCapture();fallbackMouseInput();
        MSG msg;while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT){controlClose=true;releaseMouse(false);break;}
            if(msg.hwnd==desktopWindow){
                if(msg.message==WM_CLOSE){controlClose=true;releaseMouse(false);break;}
                if(mouseFocused()){
                    if(msg.message==WM_MOUSEMOVE&&opt.desktop){
                        POINT p{LONG(SHORT(LOWORD(msg.lParam))),LONG(SHORT(HIWORD(msg.lParam)))};
                        if(menu&&menuMouseValid&&(p.x!=menuMouseLast.x||p.y!=menuMouseLast.y))vrCursorMoved=true;
                        menuMouseLast=p;menuMouseValid=true;
                    }else if(msg.message==WM_MOUSEWHEEL){
                        desktopWheelRemainder+=int(SHORT(HIWORD(msg.wParam)));
                        desktopWheel=std::clamp(desktopWheel+desktopWheelRemainder/WHEEL_DELTA,-24,24);desktopWheelRemainder%=WHEEL_DELTA;
                    }else if(msg.message==WM_LBUTTONDOWN||msg.message==WM_LBUTTONDBLCLK){
                        if(Desktop::fullscreenDoubleClick(opt.desktop,menu,msg.message==WM_LBUTTONDBLCLK)&&mouseMode!=Desktop::MouseMode::Look){desktopDoubleClick=true;desktopClickPending=false;}
                        else if(menu&&(opt.desktop||mouseMode==Desktop::MouseMode::Menu)){desktopClick={LONG(SHORT(LOWORD(msg.lParam))),LONG(SHORT(HIWORD(msg.lParam)))};vrClickCursor=vrCursor;desktopClickPending=true;}
                    }
                }
            }
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        syncMouseCapture();
    }
#endif
    void openDesktop(){
#ifdef _WIN32
        SetProcessDPIAware();WNDCLASSW wc{};wc.style=CS_DBLCLKS;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"Boxplorer2Desktop102";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        wc.lpfnWndProc=[](HWND h,UINT msg,WPARAM w,LPARAM l)->LRESULT{auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));if(msg==WM_NCCREATE){app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}if(app){
            if(msg==WM_INPUT){app->rawMouseInput(reinterpret_cast<HRAWINPUT>(l));return DefWindowProcW(h,msg,w,l);}
            if(msg==WM_KILLFOCUS||msg==WM_CANCELMODE||(msg==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE)||(msg==WM_SIZE&&w==SIZE_MINIMIZED)){app->releaseMouse(false);app->desktopClickPending=false;app->desktopWheel=app->desktopWheelRemainder=0;}
            if(msg==WM_SETCURSOR&&LOWORD(l)==HTCLIENT&&app->hideMouseCursor()){SetCursor(nullptr);return TRUE;}
            if(msg==WM_PAINT&&!app->opt.desktop){app->paintControl(h);return 0;}
        }if(msg==WM_CLOSE||msg==WM_DESTROY){if(app)app->releaseMouse(false);PostQuitMessage(0);return 0;}if(msg==WM_ERASEBKGND)return 1;return DefWindowProcW(h,msg,w,l);};
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Desktop window registration failed");
        RECT bounds{0,0,opt.desktop?1280:1000,opt.desktop?720:720};AdjustWindowRect(&bounds,WS_OVERLAPPEDWINDOW,FALSE);
        desktopWindow=CreateWindowExW(0,wc.lpszClassName,opt.desktop?L"Boxplorer2 Desktop | Esc Settings | F1 Loading | F2 Parameters | F11 Fullscreen":L"Boxplorer2 VR - input focus | menus in headset",WS_OVERLAPPEDWINDOW|(opt.desktop?0:WS_VISIBLE),CW_USEDEFAULT,CW_USEDEFAULT,bounds.right-bounds.left,bounds.bottom-bounds.top,nullptr,nullptr,wc.hInstance,this);
        if(!desktopWindow)throw std::runtime_error("Control window creation failed");
        if(opt.desktop){toggleDesktopFullscreen();ShowWindow(desktopWindow,SW_SHOW);}
        RAWINPUTDEVICE mouse{0x01,0x02,0,desktopWindow};rawMouseRegistered=RegisterRawInputDevices(&mouse,1,sizeof(mouse))!=FALSE;
        std::cout<<"V1.06 mouse: "<<(rawMouseRegistered?"Raw Input (relative)":"centered fallback")<<std::endl;
        if(!opt.desktop)desktopPadActive=true;
#endif
    }
    void initDesktopSwap(bool resize=false){
#ifdef _WIN32
        VkSurfaceCapabilitiesKHR caps{};VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical,desktopSurface,&caps));
        RECT rc{};GetClientRect(desktopWindow,&rc);if(rc.right<=0||rc.bottom<=0)throw std::runtime_error("Desktop window has no drawable area");
        VkExtent2D extent=caps.currentExtent;if(extent.width==UINT32_MAX){extent.width=std::clamp(uint32_t(rc.right),caps.minImageExtent.width,caps.maxImageExtent.width);extent.height=std::clamp(uint32_t(rc.bottom),caps.minImageExtent.height,caps.maxImageExtent.height);}
        uint32_t n=0;VK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical,desktopSurface,&n,nullptr));std::vector<VkSurfaceFormatKHR> fm(n);VK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical,desktopSurface,&n,fm.data()));
        VkSurfaceFormatKHR chosen{};bool found=false;for(auto preferred:{VK_FORMAT_B8G8R8A8_SRGB,VK_FORMAT_R8G8B8A8_SRGB,VK_FORMAT_B8G8R8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM}){if(resize&&preferred!=format)continue;for(auto a:fm)if((a.format==preferred||a.format==VK_FORMAT_UNDEFINED)&&a.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR){chosen={preferred,a.colorSpace};found=true;break;}if(found)break;}
        if(!found)throw std::runtime_error("Desktop: compatible SDR swapchain format unavailable");
        format=chosen.format;srgb=format==VK_FORMAT_B8G8R8A8_SRGB||format==VK_FORMAT_R8G8B8A8_SRGB;
        if(!(caps.supportedUsageFlags&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))throw std::runtime_error("Desktop: swapchain cannot be a color attachment");
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);maxTargetW=std::min(props.limits.maxFramebufferWidth,props.limits.maxImageDimension2D);maxTargetH=std::min(props.limits.maxFramebufferHeight,props.limits.maxImageDimension2D);
        if(extent.width>maxTargetW||extent.height>maxTargetH)throw std::runtime_error("Desktop: window exceeds Vulkan limits");
        if(resize){VK(vkDeviceWaitIdle(device));VK(vkResetCommandPool(device,commandPool,0));for(auto& e:eyes){for(auto fb:e.framebuffers)vkDestroyFramebuffer(device,fb,nullptr);for(auto iv:e.views)vkDestroyImageView(device,iv,nullptr);e.framebuffers.clear();e.views.clear();e.images.clear();e.boundMode=-1;}}
        VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};sc.surface=desktopSurface;sc.minImageCount=caps.minImageCount+1;if(caps.maxImageCount)sc.minImageCount=std::min(sc.minImageCount,caps.maxImageCount);sc.imageFormat=format;sc.imageColorSpace=chosen.colorSpace;sc.imageExtent=extent;sc.imageArrayLayers=1;sc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;sc.preTransform=caps.currentTransform;
        for(auto alpha:{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})if(caps.supportedCompositeAlpha&alpha){sc.compositeAlpha=alpha;break;}
        sc.presentMode=VK_PRESENT_MODE_FIFO_KHR;sc.clipped=VK_TRUE;sc.oldSwapchain=desktopSwap;VkSwapchainKHR next=VK_NULL_HANDLE;VK(vkCreateSwapchainKHR(device,&sc,nullptr,&next));if(desktopSwap)vkDestroySwapchainKHR(device,desktopSwap,nullptr);desktopSwap=next;
        for(auto sem:desktopPresent)vkDestroySemaphore(device,sem,nullptr);desktopPresent.clear();
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};if(!desktopAcquire)VK(vkCreateSemaphore(device,&si,nullptr,&desktopAcquire));
        VK(vkGetSwapchainImagesKHR(device,desktopSwap,&n,nullptr));std::vector<VkImage> images(n);VK(vkGetSwapchainImagesKHR(device,desktopSwap,&n,images.data()));
        auto& e=eyes[0];for(auto& eye:eyes){eye.width=extent.width;eye.height=extent.height;}
        for(auto image:images){XrSwapchainImageVulkan2KHR x{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR};x.image=image;e.images.push_back(x);VkSemaphore sem=VK_NULL_HANDLE;VK(vkCreateSemaphore(device,&si,nullptr,&sem));desktopPresent.push_back(sem);}
        if(resize){for(auto image:images){VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};VkImageView iv=VK_NULL_HANDLE;VK(vkCreateImageView(device,&vi,nullptr,&iv));e.views.push_back(iv);VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fi.renderPass=renderPass;fi.attachmentCount=1;fi.pAttachments=&e.views.back();fi.width=extent.width;fi.height=extent.height;fi.layers=1;VkFramebuffer fb=VK_NULL_HANDLE;VK(vkCreateFramebuffer(device,&fi,nullptr,&fb));e.framebuffers.push_back(fb);}
            const int desired=nextUpscaler;const auto mode=nextMode;const double oldScale=opt.scale;const bool oldDynamic=dynamic.enabled;
            if(fsr3.ready){if(!fsr3.shutdown([&](const std::string& msg){shutdownLog(msg);}))throw std::runtime_error("Desktop FSR resize teardown failed");fsrLoadedMode.clear();}
            if(ngx.requested){ngx.releaseFeatures();ngx.mode=mode;initDLSS();queryDlssModes();}
            opt.upscaler=0;opt.scale=oldScale;dynamic.enabled=oldDynamic;nextMode=mode;selectProfileUpscaler(desired);resetHistory();dynamic.reset();}
        opt.targetHz=desktopRefresh();std::cout<<"Desktop swapchain: "<<extent.width<<"x"<<extent.height<<" images="<<n<<" FIFO refresh="<<opt.targetHz<<std::endl;
#endif
    }
    void toggleDesktopFullscreen(){
#ifdef _WIN32
        if(!desktopFullscreen){GetWindowRect(desktopWindow,&desktopSaved);MONITORINFO mi{};mi.cbSize=sizeof(mi);if(!GetMonitorInfoW(MonitorFromWindow(desktopWindow,MONITOR_DEFAULTTONEAREST),&mi))return;SetWindowLongPtrW(desktopWindow,GWL_STYLE,WS_POPUP|(GetWindowLongPtrW(desktopWindow,GWL_STYLE)&WS_VISIBLE));SetWindowPos(desktopWindow,HWND_TOP,mi.rcMonitor.left,mi.rcMonitor.top,mi.rcMonitor.right-mi.rcMonitor.left,mi.rcMonitor.bottom-mi.rcMonitor.top,SWP_FRAMECHANGED|SWP_NOOWNERZORDER);}
        else{SetWindowLongPtrW(desktopWindow,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);SetWindowPos(desktopWindow,nullptr,desktopSaved.left,desktopSaved.top,desktopSaved.right-desktopSaved.left,desktopSaved.bottom-desktopSaved.top,SWP_FRAMECHANGED|SWP_NOZORDER|SWP_NOOWNERZORDER);}
        desktopFullscreen=!desktopFullscreen;
#endif
    }
    void runDesktop(){
#ifdef _WIN32
        XrPosef pose{};pose.orientation.w=1;auto prev=Clock::now(),first=prev;fpsAt=prev;unsigned frames=0;bool rebuild=false;
        initDLSS();queryDlssModes();opt.upscaler=0;opt.scale=manualScale=1.;fsrInteractiveReady=opt.fsrInteractive;dynamic.enabled=false;if(profileEnabled())loadShaderProfile();
        std::cout<<"Desktop native Vulkan WSI: mono, no GPU readback, no OpenXR session. Esc Start, F1 Loading, F2/Arrows Parameters, F11 fullscreen.\n";
        while(!quit&&IsWindow(desktopWindow)){
            pumpControlMessages();if(controlClose){quit=true;break;}if(quit||!IsWindow(desktopWindow))break;
            RECT rc{};GetClientRect(desktopWindow,&rc);if(IsIconic(desktopWindow)||rc.right<=0||rc.bottom<=0){std::this_thread::sleep_for(std::chrono::milliseconds(30));prev=Clock::now();resetHistory();continue;}
            const bool f11=GetForegroundWindow()==desktopWindow&&(GetAsyncKeyState(VK_F11)&0x8000);if((f11&&!desktopF11)||desktopDoubleClick){toggleDesktopFullscreen();rebuild=true;}desktopDoubleClick=false;desktopF11=f11;GetClientRect(desktopWindow,&rc);
            auto& e=eyes[0];if(rebuild||rc.right!=e.width||rc.bottom!=e.height){initDesktopSwap(true);rebuild=false;prev=Clock::now();}
            auto now=Clock::now();frameDt=std::clamp(std::chrono::duration<double>(now-prev).count(),.001,.1);prev=now;
            if(tracking.pending)tracking.reset(pose);updateScale(pose,frameDt);input(pose,frameDt);syncMouseCapture();if(quit||!IsWindow(desktopWindow))break;
            uint32_t index=0;auto acquire=vkAcquireNextImageKHR(device,desktopSwap,UINT64_MAX,desktopAcquire,VK_NULL_HANDLE,&index);if(acquire==VK_ERROR_OUT_OF_DATE_KHR){rebuild=true;continue;}if(acquire!=VK_SUBOPTIMAL_KHR)VK(acquire);else rebuild=true;
            double head[16];std::copy_n(preset.camera,16,head);const auto f=Desktop::tangents(e.width,e.height);Scene::V4 tangents{f[0],f[1],f[2],f[3]};
            auto data=Scene::frame(preset,head,head,tangents,internalWidth(e),internalHeight(e),world.value,srgb,float(std::chrono::duration<double>(now-first).count()),opt.adaptive);
            data.basisR.w=float(head[12]);data.basisU.w=float(head[13]);data.basisF.w=float(head[14]);fillHUD(data,pose,pose);data.hudEye.w=float(e.width);data.hudR.w=float(e.height);record(e,index,data,head+12);
            VkPipelineStageFlags stage=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.waitSemaphoreCount=1;si.pWaitSemaphores=&desktopAcquire;si.pWaitDstStageMask=&stage;si.commandBufferCount=1;si.pCommandBuffers=&e.cmd;si.signalSemaphoreCount=1;si.pSignalSemaphores=&desktopPresent[index];VK(vkResetFences(device,1,&fence));VK(vkQueueSubmit(queue,1,&si,fence));
            VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};pi.waitSemaphoreCount=1;pi.pWaitSemaphores=&desktopPresent[index];pi.swapchainCount=1;pi.pSwapchains=&desktopSwap;pi.pImageIndices=&index;auto presented=vkQueuePresentKHR(queue,&pi);VK(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX));if(presented==VK_ERROR_OUT_OF_DATE_KHR||presented==VK_SUBOPTIMAL_KHR)rebuild=true;else VK(presented);
            if(probeSubmitted){probeDistance=std::isfinite(*probeMapped)?std::abs(double(*probeMapped)):Distance::invalid();probeSubmitted=false;}
            if(queries){uint64_t q[5]{};if(vkGetQueryPoolResults(device,queries,0,5,sizeof(q),q,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)==VK_SUCCESS){uint64_t mask=timestampBits==64?UINT64_MAX:((uint64_t(1)<<timestampBits)-1);auto ms=[&](int a,int b){return double((q[b]-q[a])&mask)*timestampPeriod/1e6;};gpuMs=ms(0,4);hudTiming.add({gpuMs,ms(0,1),ms(2,3),ms(3,4),ms(1,2),0});if(dynamic.enabled&&!fsrActive()&&!dlssActive()){if(dynamic.update(gpuMs,frameDt,targetHz(),opt.scale))resetHistory();}}}
            ++frames;++renderedFrames;double elapsed=std::chrono::duration<double>(Clock::now()-fpsAt).count();if(elapsed>=1){fps=frames/elapsed;frames=0;fpsAt=Clock::now();hudTiming.publish();opt.targetHz=desktopRefresh();std::cout<<"Desktop FPS="<<fps<<" GPU="<<gpuMs<<" ms "<<e.width<<"x"<<e.height<<" scale="<<opt.scale*100<<"% upscaler="<<upscaleName()<<"\n";}
        }
        VK(vkDeviceWaitIdle(device));
#else
        throw std::runtime_error("Desktop requires Windows");
#endif
    }
    void runThumbnailCapture(){
        ValidationScope scope("application thumbnail capture");
        opt.scale=1.;opt.upscaler=0;temporalAA=centerAA=foveated=dynamic.enabled=fxaa=dof=false;frameDt=1./72.;
        const uint32_t w=640,h=360;const VkDeviceSize size=VkDeviceSize(w)*h*4;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=size;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&bi,nullptr,&captureBuffer));
        VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(device,captureBuffer,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&captureMemory));VK(vkBindBufferMemory(device,captureBuffer,captureMemory,0));VK(vkMapMemory(device,captureMemory,0,size,0,&captureMapped));
        captureThisFrame=true;unsigned done=0,skipped=0;
        for(int idx:Catalog::playable(catalog)){
            auto directory=ini.path.parent_path()/"shader_profiles"/scenes[idx].key;
            auto file=directory/"preview.jpg",raw=directory/"preview.rgb888";
            std::vector<uint32_t> oldPixels(size_t(w)*h);
            if(PreviewCodec::loadJpeg(file,oldPixels.data(),w,h)){++skipped;continue;}
            auto saveCompressed=[&](const uint32_t* pixels){
                fs::create_directories(directory);auto tmp=file;tmp+=".tmp";std::error_code ec;
                fs::remove(tmp,ec);
                if(!PreviewCodec::saveJpeg(tmp,pixels,w,h)){fs::remove(tmp,ec);return false;}
                // The old raw image is only removed after a successful JPEG write.
                fs::remove(file,ec);fs::rename(tmp,file,ec);if(ec){fs::remove(tmp,ec);return false;}
                fs::remove(raw,ec);fs::remove(directory/"preview.rgb565",ec);return true;
            };
            if(fs::is_regular_file(raw)&&fs::file_size(raw)==size){
                std::ifstream previous(raw,std::ios::binary);
                if(previous.read(reinterpret_cast<char*>(oldPixels.data()),std::streamsize(size))){previous.close();if(saveCompressed(oldPixels.data())){++done;continue;}++skipped;continue;}
            }
            loadScene(idx,false);auto& e=eyes[0];double head[16];std::copy_n(preset.camera,16,head);
            Scene::V4 tangents{-1.f,1.f,-.5625f,.5625f};auto data=Scene::frame(preset,head,head,tangents,w,h,world.value,srgb,3.f,opt.adaptive);data.basisR.w=float(head[12]);data.basisU.w=float(head[13]);data.basisF.w=float(head[14]);data.hudEye.w=float(w);data.hudR.w=float(h);record(e,0,data,head+12);
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&e.cmd;VK(vkResetFences(device,1,&fence));VK(vkQueueSubmit(queue,1,&si,fence));VK(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX));
            if(!saveCompressed(static_cast<const uint32_t*>(captureMapped))){
                fs::create_directories(directory);auto tmp=raw;tmp+=".tmp";std::ofstream out(tmp,std::ios::binary|std::ios::trunc);out.write(static_cast<const char*>(captureMapped),std::streamsize(size));out.close();if(!out)throw std::runtime_error("Failed to save thumbnail");std::error_code ec;fs::remove(raw,ec);fs::rename(tmp,raw);
            }
            ++done;std::cout<<"Thumbnail: "<<scenes[idx].key<<std::endl;
        }std::cout<<"Thumbnails generated="<<done<<" unchanged="<<skipped<<std::endl;
    }
    void runVisualCapture(){
        ValidationScope scope("application visual capture");
        if(opt.offscreenDLSS&&!dlssActive())throw std::runtime_error("NGX fallback is not a visual comparison");
        temporalAA=!opt.offscreenDLSS&&opt.upscaler!=4&&supportsTAA();centerAA=foveated=dynamic.enabled=false;frameDt=1./72.;
        if(opt.offscreenDLSS)opt.scale=dlssMax;
        const auto w=uint32_t(eyes[0].width),h=uint32_t(eyes[0].height);
        const VkDeviceSize size=VkDeviceSize(w)*h*4;
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=size;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device,&bi,nullptr,&captureBuffer));
        VkMemoryRequirements mr{};vkGetBufferMemoryRequirements(device,captureBuffer,&mr);VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mi.allocationSize=mr.size;mi.memoryTypeIndex=memoryType(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);VK(vkAllocateMemory(device,&mi,nullptr,&captureMemory));VK(vkBindBufferMemory(device,captureBuffer,captureMemory,0));VK(vkMapMemory(device,captureMemory,0,size,0,&captureMapped));
        auto dir=assets/"visual_frames";if(fs::exists(dir))throw std::runtime_error("visual_frames already exists; preserve or remove it first");fs::create_directory(dir);
        std::ofstream csv(dir/"timings.csv");csv<<"frame,input_width,input_height,reset,ray_ms,prep_ms,up_ms,post_ms,gpu_ms\n";
        if(!csv)throw std::runtime_error("Cannot create timings CSV");
        std::cout<<"Visual capture: "<<scenes[selected].key<<", "<<upscaleName()<<(opt.upscaler==4?" "+opt.fsr3Mode:std::string())<<", fixed scale "<<opt.scale<<", output "<<w<<"x"<<h<<", 80 stereo frames, left-eye captures only\n";
        const int snapshots[]={23,39,55,56,57,60,67,79};
        for(int j=0;j<80;++j){
            if(validationErrors.load())throw std::runtime_error("Visual capture validation before recording");
            captureThisFrame=std::find(std::begin(snapshots),std::end(snapshots),j)!=std::end(snapshots);
            // Fixed head trajectory: stationary warmup, lateral pan and yaw, stationary recovery.
            const double t=std::clamp((j-23)/32.,0.,1.);const double angle=t*0.20943951023931953;const double c=std::cos(angle),sn=std::sin(angle);
            double head[16];std::copy_n(preset.camera,16,head);
            for(int k=0;k<3;++k){head[k]=preset.camera[k]*c-preset.camera[8+k]*sn;head[8+k]=preset.camera[8+k]*c+preset.camera[k]*sn;head[12+k]+=preset.camera[k]*t*world.value*.4;}
            for(int i=0;i<2;++i){auto& e=eyes[i];double eye[16];std::copy_n(head,16,eye);for(int k=0;k<3;++k)eye[12+k]+=head[k]*(i?1.:-1.)*.032*world.value;Scene::V4 tangents{-1.f,1.f,-1.f,1.f};auto data=Scene::frame(preset,eye,head,tangents,internalWidth(e),internalHeight(e),world.value,srgb,float(j)/72.f,opt.adaptive);data.basisR.w=float(head[12]);data.basisU.w=float(head[13]);data.basisF.w=float(head[14]);data.hudEye.w=float(e.width);data.hudR.w=float(e.height);record(e,0,data,eye+12);}
            if(validationErrors.load())throw std::runtime_error("Visual capture validation before submission");
            if(opt.offscreenDLSS&&((eyes[0].boundMode&3)!=3||(eyes[1].boundMode&3)!=3))throw std::runtime_error("Visual capture missing DLSS evaluation");
            VkCommandBuffer cmds[]={eyes[0].cmd,eyes[1].cmd};VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=2;si.pCommandBuffers=cmds;VK(vkResetFences(device,1,&fence));VK(vkQueueSubmit(queue,1,&si,fence));VK(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX));if(validationErrors.load())throw std::runtime_error("Visual capture validation after GPU wait");
            readTimings(frameDt);csv<<j<<','<<eyes[0].actualW<<','<<eyes[0].actualH<<','<<eyes[0].previous.temporal.z<<','<<rayMs<<','<<prepMs<<','<<upMs<<','<<postMs<<','<<gpuMs<<'\n';
            if(captureThisFrame){auto* rgba=static_cast<const unsigned char*>(captureMapped);std::vector<unsigned char> rgb(size_t(w)*h*3);for(size_t k=0;k<size_t(w)*h;++k)std::copy_n(rgba+k*4,3,rgb.data()+k*3);auto name="frame_"+std::to_string(1000+j).substr(1)+".ppm";std::ofstream out(dir/name,std::ios::binary);out<<"P6\n"<<w<<' '<<h<<"\n255\n";out.write(reinterpret_cast<const char*>(rgb.data()),std::streamsize(rgb.size()));out.close();if(!out)throw std::runtime_error("Failed to save capture");std::cout<<"Captured "<<name<<std::endl;}
        }
        csv.close();if(!csv)throw std::runtime_error("Failed to write timings CSV");
        if(opt.upscaler==4){if(fsr3.frames[0]!=80||fsr3.frames[1]!=80)throw std::runtime_error("FSR3 incorrect dispatch count");shutdownLog("FSR3 actual dispatches: left=80 right=80");}
        shutdownLog("Visual capture: 80 stereo frames, 8 left-eye captures; errors before cleanup="+std::to_string(validationErrors.load()));
    }
    void runOffscreenProbe(){
        struct Case{const char* name;int scene;int upscale;bool taa,fov;double scale;int frames;bool center=true;float taaSharp=-1.f;double centerScale=-1.;};
        std::vector<Case> spatialCases={{"rrrola FSR1",0,1,false,false,.60,2},{"rrrola FSR1 TAA",0,1,true,false,.60,4},{"reflectoids FSR1 TAA foveated",1,1,true,true,.70,4},{"reflectoids resolution change",1,1,true,true,.60,3},{"reflectoids NIS TAA",1,2,true,false,.60,3},{"reflectoids FSR1 no TAA",1,1,false,false,.60,2},{"reflectoids center TAA reenabled",1,1,true,true,.60,4},{"rrrola center TAA scene change",0,1,true,true,.70,4},{"rrrola foveated no TAA",0,1,false,true,.70,2},{"rrrola center TAA restored",0,1,true,true,.70,4}};
        for(int i=2;i<int(scenes.size());++i)if(taaCompatible(scenes[i].key)&&!scenes[i].library)spatialCases.push_back({scenes[i].key.c_str(),i,1,true,true,.65,4});
        for(int i=18;i<int(scenes.size());++i)if(!scenes[i].library)spatialCases.push_back({scenes[i].key.c_str(),i,1,false,true,.65,2});
        spatialCases.push_back({"rrrola center TAA disabled",0,1,true,true,.65,4,false});
        spatialCases.push_back({"rrrola center TAA enabled",0,1,true,true,.65,4,true,.25f});
        // Force repeatable changes at the actual NGX limits, independent of GPU load.
        // This exercises the resize path, not the live automatic timing controller.
        const Case dlssCases[]={
            {"rrrola DLSS fixed",0,3,false,false,dlssMax,3},
            {"rrrola DLSS reduced",0,3,false,false,dlssMin,3},
            {"rrrola DLSS restored",0,3,false,false,dlssMax,3},
            {"reflectoids DLSS foveated",1,3,false,true,dlssMax,3},
            {"reflectoids DLSS foveated reduced",1,3,false,true,dlssMin,3},
            {"reflectoids DLSS foveated restored",1,3,false,true,dlssMax,3},
            {"reflectoids DLSS foveation off",1,3,false,false,dlssMax,3}};
        const Case dlaaCases[]={{"rrrola DLAA native",0,3,false,false,1.,3},{"reflectoids DLAA native",1,3,false,false,1.,3}};
        const bool native=opt.offscreenDLSS&&ngx.mode=="dlaa";
        const bool performance=opt.offscreenDLSS&&ngx.mode=="performance";
        const Case performanceCases[]={
            {"rrrola DLSS Performance fixed",0,3,false,false,dlssMax,3},
            {"reflectoids DLSS Performance fixed",1,3,false,false,dlssMax,3},
            {"reflectoids Performance center 65",1,3,false,true,dlssMax,3,true,-1.f,.65},
            {"reflectoids Performance center 50",1,3,false,true,dlssMax,3,true,-1.f,.50},
            {"reflectoids Performance center 80",1,3,false,true,dlssMax,3,true,-1.f,.80},
            {"reflectoids Performance center 65 restored",1,3,false,true,dlssMax,3,true,-1.f,.65},
            {"reflectoids Performance foveation off",1,3,false,false,dlssMax,3}};
        if(opt.offscreenDLSS&&!native&&!performance&&dlssMax-dlssMin<.01)throw std::runtime_error("NGX probe requires a nontrivial dynamic input range");
        std::array<std::array<VkImage,4>,2> persistent{};
        const Case* cases=opt.offscreenDLSS?(native?dlaaCases:(performance?performanceCases:dlssCases)):spatialCases.data();const size_t count=opt.offscreenDLSS?(native?std::size(dlaaCases):(performance?std::size(performanceCases):std::size(dlssCases))):spatialCases.size();
        unsigned completed=0;int previousScene=selected;
        for(size_t ci=0;ci<count;++ci){const auto& c=cases[ci];ValidationScope scope("application offscreen case");std::cout<<"Offscreen case: "<<c.name<<std::endl;if(c.scene!=previousScene){loadScene(c.scene,false);previousScene=c.scene;}opt.upscaler=c.upscale;temporalAA=c.taa;if(foveated!=c.fov||centerAA!=c.center)resetHistory();centerAA=c.center;taaSharpness=c.taaSharp>=0?c.taaSharp:opt.taaSharpness;foveated=c.fov;opt.scale=c.scale;manualScale=c.centerScale>0?c.centerScale:(opt.offscreenDLSS&&c.fov?.85:c.scale);dynamic.enabled=false;frameDt=1./72.;
            for(int j=0;j<c.frames;++j){if(validationErrors.load())throw std::runtime_error("Offscreen validation error before recording");
                double head[16];std::copy_n(preset.camera,16,head);for(int k=0;k<3;++k)head[12+k]+=head[8+k]*j*world.value*.02;
                for(int i=0;i<2;++i){auto& e=eyes[i];double eye[16];std::copy_n(head,16,eye);for(int k=0;k<3;++k)eye[12+k]+=head[k]*(i?1.:-1.)*.032*world.value;Scene::V4 tangents{-1.f,1.f,-1.f,1.f};auto data=Scene::frame(preset,eye,head,tangents,internalWidth(e),internalHeight(e),world.value,srgb,float(completed)/72.f,opt.adaptive);data.basisR.w=float(head[12]);data.basisU.w=float(head[13]);data.basisF.w=float(head[14]);data.hudEye.w=float(e.width);data.hudR.w=float(e.height);record(e,0,data,eye+12);}
                if(!opt.offscreenDLSS){
                    const bool expected=c.taa&&c.fov&&c.center&&supportsTAA();
                    const bool expectedOuter=c.taa&&supportsTAA();
                    for(int i=0;i<2;++i){const auto& e=eyes[i];
                        if(bool(e.boundMode&8)!=expectedOuter||e.previousValid!=expectedOuter||bool(e.boundMode&16)!=expected||e.centerPreviousValid!=expected)throw std::runtime_error("Offscreen probe: incorrect center TAA state");
                        if(expected){const auto& h=e.centerHistory[e.centerHistoryIndex];if(!h.image||h.image==e.center.image||h.image==e.history[e.historyIndex].image||h.w!=e.center.w||h.h!=e.center.h)throw std::runtime_error("Offscreen probe: incorrect center history allocation");
                            if(j==0)std::cout<<"Center TAA eye "<<i<<": "<<h.w<<"x"<<h.h<<" independent history; reset="<<e.centerPrevious.temporal.z<<"\n";
                            if(j>=2&&e.centerPrevious.temporal.z>.5f)throw std::runtime_error("Offscreen probe: center history never converged");
                        }
                    }
                    if(expected&&eyes[0].centerHistory[eyes[0].centerHistoryIndex].image==eyes[1].centerHistory[eyes[1].centerHistoryIndex].image)throw std::runtime_error("Offscreen probe: shared stereo history");
                }
                if(opt.offscreenDLSS){
                    if(!dlssActive())throw std::runtime_error("NGX probe did not record DLSS");
                    for(int i=0;i<2;++i){auto& e=eyes[i];auto& lo=ngx.minSizes[i];auto& hi=ngx.sizes[i];
                        const uint32_t expectedW=std::clamp(uint32_t(std::round(e.width*c.scale)),lo.w,hi.w),expectedH=std::clamp(uint32_t(std::round(e.height*c.scale)),lo.h,hi.h);
                        if((e.boundMode&3)!=3||bool(e.boundMode&4)!=c.fov||e.actualW!=expectedW||e.actualH!=expectedH||(c.fov&&(!e.center.image||!e.center.w||!e.center.h)))throw std::runtime_error("NGX probe wrong mode or input/center dimensions");
                        if(c.centerScale>0){const double central=std::max(c.scale,c.centerScale);const uint32_t expectedCW=uint32_t(std::round(e.width*central*radius)),expectedCH=uint32_t(std::round(e.height*central*radius));if(e.center.w!=expectedCW||e.center.h!=expectedCH)throw std::runtime_error("Performance probe: incorrect central dimensions");}
                        std::array<VkImage,4> now{e.dlssSource.image,e.depth.image,e.motion.image,e.dlssOutput.image};
                        if(ci==0&&j==0)persistent[i]=now;else if(now!=persistent[i])throw std::runtime_error("NGX probe unexpectedly recreated persistent DLSS images");
                        if(j==0)std::cout<<"NGX probe eye "<<i<<": input="<<e.actualW<<"x"<<e.actualH<<" allocation="<<e.dlssSource.w<<"x"<<e.dlssSource.h<<" center="<<(c.fov?e.center.w:0)<<"x"<<(c.fov?e.center.h:0)<<" scale="<<c.scale<<"\n";
                    }
                }if(validationErrors.load())throw std::runtime_error("Offscreen validation error before GPU submission");VkCommandBuffer cmds[]={eyes[0].cmd,eyes[1].cmd};VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=2;si.pCommandBuffers=cmds;VK(vkResetFences(device,1,&fence));VK(vkQueueSubmit(queue,1,&si,fence));VK(vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX));if(validationErrors.load())throw std::runtime_error("Offscreen validation error at GPU submission/wait");++completed;readTimings(frameDt);
            }std::cout<<"Offscreen case passed: "<<c.name<<"; cumulative stereo frames="<<completed<<std::endl;
            if(opt.offscreenDLSS){shutdownLog(std::string("NGX case passed: ")+c.name);if(queries)std::cout<<"Last frame GPU timings (ms): total="<<gpuMs<<" ray="<<rayMs<<" prep="<<prepMs<<" NGX="<<ngxMs<<" post="<<postMs<<std::endl;}
        }
        shutdownLog("Offscreen probe: "+std::to_string(completed)+" stereo frames submitted; errors before cleanup="+std::to_string(validationErrors.load()));
    }
    // Minimal runtime-only probe. No render pipelines, application images,
    // command buffer recording, swapchain acquisition, or app queue submission.
    // A blank frame may still cause the runtime itself to issue Vulkan calls.
    void runRuntimeProbe(){
        std::cout<<"Runtime probe: no application rendering or NGX. Requesting exit after at most one initial empty frame."<<std::endl;
        const auto startProbe=Clock::now();auto deadline=startProbe+std::chrono::seconds(15);bool initialFrame=false;
        while(!quit){
            poll();if(quit)break;
            if(Clock::now()>=deadline){shutdownLog("runtime probe: event wait timeout");throw std::runtime_error("Runtime probe timed out waiting for session state");}
            if(!running){std::this_thread::sleep_for(std::chrono::milliseconds(25));continue;}
            if(!exitRequested&&(initialFrame||validationErrors.load())){
                XR(xrRequestExitSession(session));exitRequested=true;deadline=Clock::now()+std::chrono::seconds(5);shutdownLog("runtime probe: exit requested");continue;
            }
            // Pump only empty OpenXR frames, including while waiting for STOPPING.
            XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};XrFrameState fs{XR_TYPE_FRAME_STATE};XR(xrWaitFrame(session,&wi,&fs));
            XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};XR(xrBeginFrame(session,&bi));
            XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};ei.displayTime=fs.predictedDisplayTime;ei.environmentBlendMode=blend;ei.layerCount=0;ei.layers=nullptr;XR(xrEndFrame(session,&ei));
            initialFrame=true;
        }
        shutdownLog("runtime probe completed; validation errors before cleanup="+std::to_string(validationErrors.load()));
        if(validationErrors.load())throw std::runtime_error("Runtime-only probe detected validation errors; see vulkan_validation.log");
    }
public:
    App(Options options,fs::path path,unsigned* resultErrors=nullptr):opt(std::move(options)),assets(std::move(path)),ini(Settings::fileFor(assets),opt.config){finalValidationErrors=resultErrors;
        nextUpscaler=opt.upscaler;nextMode=opt.dlssMode;nextPreset=opt.dlssPreset;temporalAA=opt.taa;centerAA=opt.centerTaa;sharpness=opt.sharpness;taaSharpness=opt.taaSharpness;dlssSharpness=opt.dlssSharpness;dynamic.interval=opt.dynamicResponse;dynamic.low=opt.dynamicLow;dynamic.high=opt.dynamicHigh;collision=ini.boolean("graphics","collision",false);dofFocus=ini.number("graphics","dof_focus",1.,.25,20.);turnSpeed=ini.number("controls","rotation_speed",120.,15.,360.);globalMoveSpeed=moveSpeed=ini.number("controls","movement_speed",1.,.02,50.);rollSpeed=ini.number("controls","roll_speed",120.,15.,360.);invertY=ini.boolean("controls","invert_y",false);boostToggle=ini.boolean("controls","boost_toggle",false);menuTab=ini.integer("menu","tab",0,0,1);fovHorizontal=ini.number("view","fov_horizontal",1.,.70,1.);fovVertical=ini.number("view","fov_vertical",1.,.70,1.);savedRows[0]=ini.integer("menu","graphics_action_v1318",7,0,33);savedRows[1]=ini.integer("menu","controls_row",0,0,HUD::rowCount(1)-1);menuRow=savedRows[menuTab];
    }
    ~App(){
        flushMoveSpeed();
#ifdef _WIN32
        releaseMouse(opt.desktop);if(rawMouseRegistered){RAWINPUTDEVICE mouse{0x01,0x02,RIDEV_REMOVE,nullptr};RegisterRawInputDevices(&mouse,1,sizeof(mouse));rawMouseRegistered=false;}
#endif
        for(unsigned g=0;g<2;++g)if(eyePhaseCount[g]){const auto n=double(eyePhaseCount[g]);const auto& t=eyePhaseSum[g];shutdownLog("V13.16 AER eye timings: kind="+std::string(g?"reprojected":"fresh")+" samples="+std::to_string(eyePhaseCount[g])+" ray_ms="+std::to_string(t[0]/n)+" prep_ms="+std::to_string(t[1]/n)+" up_ms="+std::to_string(t[2]/n)+" post_ms="+std::to_string(t[3]/n));}if(opt.aerPixelStats)shutdownLog("V13.16 AER pixel sample (1/64 spatial hash): reused="+std::to_string(pixelSamples[0])+" repaired="+std::to_string(pixelSamples[1])+" rate="+std::to_string(pixelSamples[0]+pixelSamples[1]?100.*double(pixelSamples[1])/double(pixelSamples[0]+pixelSamples[1]):0.));if(ngxProbeFresh[0]||ngxProbeFresh[1]||ngxProbeRepaired[0]||ngxProbeRepaired[1])shutdownLog("V13.16 NGX AER summary: freshLeft="+std::to_string(ngxProbeFresh[0])+" freshRight="+std::to_string(ngxProbeFresh[1])+" repairedLeft="+std::to_string(ngxProbeRepaired[0])+" repairedRight="+std::to_string(ngxProbeRepaired[1])+" resetLeft="+std::to_string(ngxProbeResets[0])+" resetRight="+std::to_string(ngxProbeResets[1]));if(fsrProbeFresh[0]||fsrProbeFresh[1]||fsrProbeRepaired[0]||fsrProbeRepaired[1])shutdownLog("V13.16 FSR AER summary: freshLeft="+std::to_string(fsrProbeFresh[0])+" freshRight="+std::to_string(fsrProbeFresh[1])+" repairedLeft="+std::to_string(fsrProbeRepaired[0])+" repairedRight="+std::to_string(fsrProbeRepaired[1])+" resetLeft="+std::to_string(fsrProbeResets[0])+" resetRight="+std::to_string(fsrProbeResets[1]));logWarpRejections();if(opt.warpProbe||warpFrames){shutdownLog("V13 spatial summary: scaleChanges="+std::to_string(warpScaleChanges)+" bilinearFresh="+std::to_string(warpSpatialFresh[0])+" bilinearReused="+std::to_string(warpSpatialReused[0])+" fsr1Fresh="+std::to_string(warpSpatialFresh[1])+" fsr1Reused="+std::to_string(warpSpatialReused[1])+" nisFresh="+std::to_string(warpSpatialFresh[2])+" nisReused="+std::to_string(warpSpatialReused[2]));if(!opt.warpProbe){shutdownLog("AER+ interactive summary: active frames only; modes may vary");for(const auto& item:aerStats){const auto& a=item.second;shutdownLog("AER+ scene/mode="+item.first+" stereo="+std::to_string(a.frames)+" fresh="+std::to_string(a.fresh)+" reused="+std::to_string(a.reused)+" gpu_samples="+std::to_string(a.samples)+" mean_ms="+std::to_string(a.samples?a.gpu/a.samples:0.));}}shutdownLog("V13 warp summary: mode="+std::to_string(int(opt.warpProbe?opt.warpMode:Warp::Alternate))+" depth="+std::to_string(opt.warpDepth)+" stereo="+std::to_string(warpFrames)+" freshLeft="+std::to_string(warpFresh[0])+" freshRight="+std::to_string(warpFresh[1])+" reusedLeft="+std::to_string(warpReused[0])+" reusedRight="+std::to_string(warpReused[1])+" fallbacks="+std::to_string(warpFallback)+" repair="+(opt.warpProbe?std::to_string(opt.warpRepair):std::string("mixed")));for(unsigned n=0;n<3;++n)if(warpGpuSamples[n])shutdownLog("V13 GPU freshEyes="+std::to_string(n)+" samples="+std::to_string(warpGpuSamples[n])+" mean_ms="+std::to_string(warpGpuSum[n]/warpGpuSamples[n]));}if(opt.warpProbe||opt.experimentalFsrVr||opt.fsrInteractive){if(cpuSamples){const char* labels[]={"xrWaitFrame","xrBeginFrame","prepare+acquire","record","submit+fence","queries+release","xrEndFrame","total"};shutdownLog("CPU timing samples="+std::to_string(cpuSamples));for(size_t k=0;k<cpuSum.size();++k)shutdownLog(std::string("CPU ")+labels[k]+" mean_ms="+std::to_string(cpuSum[k]/cpuSamples)+" max_ms="+std::to_string(cpuMax[k]));}if(!opt.warpProbe||opt.experimentalFsrVr){shutdownLog("FSR cameraNear warning occurrences="+std::to_string(fsr3.nearWarningCount()));shutdownLog(std::string(opt.fsrInteractive?"Interactive FSR3 VR: stereo frames submitted=":"Experimental FSR3 VR: stereo frames submitted=")+std::to_string(experimentalStereoFrames));shutdownLog("FSR3 actual dispatches: left="+std::to_string(fsr3.frames[0])+" right="+std::to_string(fsr3.frames[1]));}}if(opt.experimentalNgxVr)shutdownLog("Experimental NGX VR: DLSS stereo frames submitted="+std::to_string(experimentalStereoFrames));shutdownLog("cleanup begin");if(device){shutdownLog("vkDeviceWaitIdle begin");auto r=vkDeviceWaitIdle(device);shutdownLog("vkDeviceWaitIdle result "+std::to_string(int(r)));if(commandPool&&r==VK_SUCCESS){auto c=vkResetCommandPool(device,commandPool,0);shutdownLog("vkResetCommandPool result "+std::to_string(int(c)));}}shutdownLog(std::string("NGX shutdown begin (requested=")+(ngx.requested?"yes":"no")+", ready="+(ngx.ready?"yes":"no")+")");ngx.shutdown([&](const std::string& msg){shutdownLog(msg);});shutdownLog("NGX shutdown end");if(!fsr3.shutdown([&](const std::string& msg){shutdownLog(msg);}))++validationErrors;
        shutdownLog("Vulkan application resources begin");
        if(device){for(auto& e:eyes){destroyTarget(e.source);destroyTarget(e.dlssSource);destroyTarget(e.recon);destroyTarget(e.center);destroyTarget(e.depth);destroyTarget(e.motion);destroyTarget(e.dlssOutput);destroyTarget(e.fsr3Color);for(auto& t:e.history)destroyTarget(t);for(auto& t:e.centerHistory)destroyTarget(t);for(auto fb:e.framebuffers)vkDestroyFramebuffer(device,fb,nullptr);for(auto iv:e.views)vkDestroyImageView(device,iv,nullptr);if(e.statsMapped)vkUnmapMemory(device,e.statsMemory);if(e.statsBuffer)vkDestroyBuffer(device,e.statsBuffer,nullptr);if(e.statsMemory)vkFreeMemory(device,e.statsMemory,nullptr);if(e.mapped)vkUnmapMemory(device,e.memory);if(e.buffer)vkDestroyBuffer(device,e.buffer,nullptr);if(e.memory)vkFreeMemory(device,e.memory,nullptr);}for(auto& item:aerPipelines)if(item.second)vkDestroyPipeline(device,item.second,nullptr);for(auto p:pipelines)if(p)vkDestroyPipeline(device,p,nullptr);for(auto p:dePipelines)if(p)vkDestroyPipeline(device,p,nullptr);if(previewMapped)vkUnmapMemory(device,previewMemory);if(previewBuffer)vkDestroyBuffer(device,previewBuffer,nullptr);if(previewMemory)vkFreeMemory(device,previewMemory,nullptr);if(probeMapped)vkUnmapMemory(device,probeMemory);if(probeBuffer)vkDestroyBuffer(device,probeBuffer,nullptr);if(probeMemory)vkFreeMemory(device,probeMemory,nullptr);for(auto p:{finalPipeline,easuPipeline,nisPipeline,temporalPipeline,fsrPreparePipeline,taaPipeline,warpPipeline})if(p)vkDestroyPipeline(device,p,nullptr);for(auto& item:sceneTextures)destroyTarget(item.second);if(textureSampler)vkDestroySampler(device,textureSampler,nullptr);if(sampler)vkDestroySampler(device,sampler,nullptr);if(offPass)vkDestroyRenderPass(device,offPass,nullptr);if(scenePass)vkDestroyRenderPass(device,scenePass,nullptr);if(queries)vkDestroyQueryPool(device,queries,nullptr);if(fence)vkDestroyFence(device,fence,nullptr);if(commandPool)vkDestroyCommandPool(device,commandPool,nullptr);if(descriptorPool)vkDestroyDescriptorPool(device,descriptorPool,nullptr);if(pipelineLayout)vkDestroyPipelineLayout(device,pipelineLayout,nullptr);if(setLayout)vkDestroyDescriptorSetLayout(device,setLayout,nullptr);if(renderPass)vkDestroyRenderPass(device,renderPass,nullptr);}
        if(device){if(captureMapped)vkUnmapMemory(device,captureMemory);if(captureBuffer)vkDestroyBuffer(device,captureBuffer,nullptr);if(captureMemory)vkFreeMemory(device,captureMemory,nullptr);for(auto& t:offscreenOutputs)destroyTarget(t);}
#ifdef _WIN32
        if(device){for(auto sem:desktopPresent)vkDestroySemaphore(device,sem,nullptr);if(desktopAcquire)vkDestroySemaphore(device,desktopAcquire,nullptr);if(desktopSwap)vkDestroySwapchainKHR(device,desktopSwap,nullptr);}
        if(vkInstance&&desktopSurface)vkDestroySurfaceKHR(vkInstance,desktopSurface,nullptr);if(desktopWindow&&IsWindow(desktopWindow))DestroyWindow(desktopWindow);
#endif
        shutdownLog("Vulkan application resources end");
        for(int i=0;i<2;++i)if(eyes[i].swap!=XR_NULL_HANDLE){shutdownLog("xrDestroySwapchain "+std::to_string(i)+" begin");auto r=XR_CALL(xrDestroySwapchain(eyes[i].swap));shutdownLog("xrDestroySwapchain result "+std::to_string(int(r)));}if(space!=XR_NULL_HANDLE){auto r=XR_CALL(xrDestroySpace(space));shutdownLog("xrDestroySpace result "+std::to_string(int(r)));}if(session!=XR_NULL_HANDLE){shutdownLog("xrDestroySession begin");auto r=XR_CALL(xrDestroySession(session));shutdownLog("xrDestroySession result "+std::to_string(int(r)));}if(device&&(opt.warpProbe||opt.experimentalNgxVr||opt.experimentalFsrVr||opt.fsrInteractive)){ValidationScope scope("application final device wait after XR teardown");shutdownLog("Final vkDeviceWaitIdle after XR teardown begin");auto r=vkDeviceWaitIdle(device);shutdownLog("Final vkDeviceWaitIdle after XR teardown result "+std::to_string(int(r)));if(r!=VK_SUCCESS)++validationErrors;}if(device){shutdownLog("vkDestroyDevice begin");{ValidationScope scope("application vkDestroyDevice");vkDestroyDevice(device,nullptr);}shutdownLog("vkDestroyDevice end");}if(vkInstance){if(debugMessenger){auto fn=reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(vkInstance,"vkDestroyDebugUtilsMessengerEXT"));if(fn)fn(vkInstance,debugMessenger,nullptr);}shutdownLog("vkDestroyInstance begin");vkDestroyInstance(vkInstance,nullptr);shutdownLog("vkDestroyInstance end");}if(instance!=XR_NULL_HANDLE){shutdownLog("xrDestroyInstance begin");auto r=XR_CALL(xrDestroyInstance(instance));shutdownLog("xrDestroyInstance result "+std::to_string(int(r)));}shutdownLog("cleanup end");if(opt.debug){if(opt.steamvrObserve){shutdownLog("Observed SteamVR baseline errors: "+std::to_string(observedRuntimeErrors.load()));shutdownLog("Blocking or unclassified errors: "+std::to_string(validationErrors.load()));}shutdownLog("total validation errors including cleanup: "+std::to_string(validationErrors.load()+observedRuntimeErrors.load()));}if(finalValidationErrors)*finalValidationErrors=validationErrors.load()+observedRuntimeErrors.load();
    }
    void run(){if(opt.experimentalFsrVr||opt.fsrInteractive)fsr3.limitNearWarning();shutdownLog(opt.warpProbe?"=== V13.21 synchronous AFW/AER probe ===":"=== V1.06 interactive AER+ / shader profiles ===");std::cout<<"V1.06 catalog settings: "<<(ini.enabled?ini.path.string():"disabled")<<std::endl;
        if(ini.enabled){if(!fs::exists(ini.path)){// Write actual defaults, not temporary command-line or DLSS overrides.
            ini.set("graphics","auto_hz",1);ini.set("graphics","target_hz",72.);ini.set("graphics","render_scale",.65);ini.set("graphics","upscaler",0);ini.set("graphics","taa",0);ini.set("graphics","center_taa",0);ini.set("graphics","sharpness",.5);ini.set("graphics","taa_sharpness",0.);ini.set("graphics","dynamic_response",.65);ini.set("graphics","dynamic_low",.70);ini.set("graphics","dynamic_high",.92);ini.set("dlss","enabled",0);ini.set("dlss","sharpness",0.);ini.set("graphics","adaptive_scale",1);ini.set("graphics","adaptive_march",1);ini.set("graphics","collision",0);ini.set("graphics","dof_focus",1.);ini.set("graphics","foveated",1);ini.set("graphics","foveal_radius",.55);ini.set("graphics","peripheral_scale",.45);ini.set("graphics","dynamic",1);ini.set("graphics","dynamic_ceiling",1.);ini.set("graphics","fxaa",0);ini.set("graphics","dof",0);ini.set("controls","rotation_speed",120);ini.set("controls","movement_speed",1);ini.set("controls","roll_speed",120);ini.set("controls","invert_y",0);ini.set("controls","boost_toggle",0);ini.set("dlss","hybrid_foveated",0);ini.set("menu","tab",0);ini.set("menu","graphics_action_v1318",0);ini.set("menu","controls_row",0);saveIni();}}
        manualScale=opt.scale;foveated=opt.foveated;fxaa=opt.fxaa;dof=opt.dof;radius=opt.radius;peripheral=opt.peripheral;dynamic.ceiling=opt.ceiling;loadRegistry();auto it=std::find_if(scenes.begin(),scenes.end(),[&](const auto& x){return x.key==opt.scene;});if(it==scenes.end())throw std::runtime_error("Unknown scene: "+opt.scene);{int startScene=int(it-scenes.begin());auto ids=Catalog::playable(catalog);if(std::find(ids.begin(),ids.end(),startScene)==ids.end()&&!ids.empty())startScene=ids.front();loadScene(startScene,true);}if(!opt.offscreenProbe)initXR();else std::cout<<(opt.desktop?"Desktop: no OpenXR session, native window extent.":opt.visualCapture?"Visual comparison: no OpenXR calls or SteamVR. 1280x1344 per eye.":opt.upscaler==4?"Offscreen FSR3 probe: no OpenXR calls or SteamVR. 1280x1344 per eye.":opt.offscreenDLSS?"Offscreen NGX probe: no OpenXR calls or SteamVR. 1280x1344 per eye.":"Offscreen probe: no OpenXR calls, no SteamVR, no NGX. 768x800 per eye.")<<std::endl;
        auto validationPhase=[&](const char* phase){if(opt.debug){std::lock_guard<std::mutex> lock(debugMutex);std::ofstream(assets/"vulkan_validation.log",std::ios::app)<<"=== phase: "<<phase<<"; errors="<<validationErrors.load()<<" ==="<<std::endl;if(validationErrors.load())throw std::runtime_error(std::string("Validation errors during ")+phase+"; see vulkan_validation.log");}};
        if(opt.desktop)openDesktop();initVulkan();validationPhase("Vulkan device initialization");if(opt.desktop){initDesktopSwap();initRender();runDesktop();return;}if(opt.offscreenProbe){initOffscreenOutputs();initRender();validationPhase("offscreen render pipelines");if(opt.offscreenDLSS){ValidationScope scope("application NGX initialization");shutdownLog("NGX ray-sample jitter multiplier: "+std::to_string(opt.ngxJitterSign));shutdownLog("NGX probe: initializing both eyes");initDLSS();validationPhase("offscreen NGX initialization");if(!ngx.ready||opt.upscaler!=3)throw std::runtime_error("NGX probe requires actual DLSS; fallback is not a pass");shutdownLog("NGX probe: both features initialized");if(opt.offscreenInitOnly){shutdownLog("NGX init-only probe: no DLSS evaluation requested");return;}}if(opt.upscaler==4){ValidationScope scope("application FSR3 initialization");initFSR3();validationPhase("offscreen FSR3 initialization");if(opt.fsr3InitOnly){shutdownLog("FSR3 init-only: no dispatch");return;}}
        if(opt.desktop)runDesktop();else if(opt.thumbnailCapture)runThumbnailCapture();else if(opt.visualCapture)runVisualCapture();else runOffscreenProbe();return;}initSession();validationPhase("OpenXR session/swapchains");if(opt.runtimeProbe){runRuntimeProbe();return;}initRender();validationPhase("application render pipelines");if(opt.experimentalFsrVr){ValidationScope scope("application FSR3 initialization");initFSR3();validationPhase("application FSR3 initialization");if(!fsr3.ready)throw std::runtime_error("FSR3 VR requires actual FSR, no fallback");shutdownLog("Experimental FSR3 VR: both contexts initialized; fixed "+opt.fsr3Mode);}{ValidationScope scope("application NGX initialization");if(opt.experimentalNgxVr)shutdownLog("Experimental NGX VR: "+opt.dlssMode+" K, negative jitter, "+(opt.experimentalNgxHybrid?"dynamic center, ":"fixed resolution, ")+(opt.interactiveTest?std::string("free session; manual exit"):std::to_string(observationSeconds(opt))+" seconds maximum active session"));initDLSS();queryDlssModes();}validationPhase("application NGX initialization");if(opt.experimentalNgxVr){if(!ngx.ready||(!opt.interactiveTest&&!dlssActive()))throw std::runtime_error("Experimental NGX VR requires actual DLSS, no FSR fallback");opt.scale=dlssMax;manualScale=opt.interactiveTest?std::max(dlssMax,.65):dlssMax;
            if(opt.experimentalNgxHybrid){if(!queries||std::abs(dlssMax-.5)>.002||std::abs(dlssMin-dlssMax)>.002)throw std::runtime_error("Hybrid profile requires GPU timestamps and fixed Performance NGX input near 50 percent");manualScale=.65;shutdownLog("Hybrid profile: fixed Performance input; dynamic center .50..80, initial .65, radius .55");}
            if(opt.dlssInteractive&&!dlssActive()&&scenes[selected].key!="reflectoids"){opt.scale=.65;manualScale=.65;}shutdownLog("Experimental NGX VR: both features initialized; jitter=-1");}dynamic.enabled=opt.dynamic&&queries!=VK_NULL_HANDLE;if(opt.fsrInteractive){opt.upscaler=0;fsrInteractiveReady=true;}if(!opt.unified)syncDlssFoveation();if(profileEnabled()){loadShaderProfile();validationPhase("shader profile initialization");}if(dynamic.enabled)opt.scale=dlssActive()?std::clamp(opt.scale,dlssMin,std::max(dlssMin,std::min(dlssMax,dynamic.ceiling))):std::min(opt.scale,dynamic.ceiling);std::cout<<"Vulkan stereo ready. X/Y: previous/next scene | A/B: -/+ iterations | L3: speed boost | R3: recenter | DPAD: select | LT/RT: edit | LB/RB: roll | START: settings | BACK: loading | B: close any menu | Start+Back: exit\n";logAt=last=fpsAt=Clock::now();Clock::time_point observeStart{};
#ifdef _WIN32
        if(opt.interactiveTest||(!opt.warpProbe&&!opt.steamvrObserve&&!opt.fsrVrBenchmark&&!opt.experimentalNgxVr&&!opt.experimentalFsrVr)){try{openDesktop();}catch(const std::exception& e){std::cerr<<"VR keyboard window unavailable: "<<e.what()<<std::endl;}}
#endif
        while(!quit){poll();if(quit)break;
#ifdef _WIN32
            if(desktopWindow){pumpControlMessages();if(controlClose&&!exitRequested){if(running){XR(xrRequestExitSession(session));exitRequested=true;}else{quit=true;break;}}}
#endif
        if((opt.warpProbe||opt.steamvrObserve||opt.fsrVrBenchmark)&&!opt.interactiveTest&&running&&!exitRequested){if(observeStart==Clock::time_point{})observeStart=Clock::now();if(Clock::now()-observeStart>=std::chrono::seconds(opt.warpProbe?20:observationSeconds(opt))){shutdownLog("Observation time limit: requesting normal exit");XR(xrRequestExitSession(session));exitRequested=true;}}
        if(exitRequested&&!running&&stoppedAt!=Clock::time_point{}&&Clock::now()-stoppedAt>std::chrono::seconds(5)){shutdownLog("EXITING timeout after xrEndSession; destroying stopped session");break;}if(running){try{renderFrame();}catch(const std::exception& e){shutdownLog(std::string("render error: ")+e.what());if(!exitRequested){auto rr=XR_CALL(xrRequestExitSession(session));shutdownLog("error exit request result "+std::to_string(int(rr)));exitRequested=XR_SUCCEEDED(rr);}if(!exitRequested)throw;auto until=Clock::now()+std::chrono::seconds(5);while(!quit&&Clock::now()<until){poll();if(running&&!quit){try{renderFrame();}catch(...){break;}}else if(!quit)std::this_thread::sleep_for(std::chrono::milliseconds(25));}throw;}}else std::this_thread::sleep_for(std::chrono::milliseconds(25));}}
};
int main(int argc,char** argv){try{Options opt;auto assets=fs::absolute(argv[0]).parent_path();for(int i=1;i<argc;++i)if(std::string(argv[i])=="--no-config"||std::string(argv[i])=="--offscreen-probe")opt.config=false;
        Settings::Ini cfg(Settings::fileFor(assets),opt.config);const std::string g="graphics";opt.autoHz=cfg.boolean(g,"auto_hz",true);opt.targetHz=cfg.number(g,"target_hz",72.,30.,240.);opt.scale=cfg.number(g,"render_scale",opt.scale,.25,2.);opt.upscaler=cfg.integer(g,"upscaler",opt.upscaler,0,4);opt.fsr3Mode=cfg.get("fsr3","mode","quality");opt.fsr3Sharpness=float(cfg.number("fsr3","sharpness",.25,0.,1.));opt.adaptiveScale=cfg.boolean(g,"adaptive_scale",opt.adaptiveScale);opt.adaptive=cfg.boolean(g,"adaptive_march",opt.adaptive);opt.foveated=cfg.boolean(g,"foveated",opt.foveated);opt.radius=cfg.number(g,"foveal_radius",opt.radius,.2,.9);opt.peripheral=cfg.number(g,"peripheral_scale",opt.peripheral,.25,1.);opt.dynamic=cfg.boolean(g,"dynamic",opt.dynamic);opt.ceiling=cfg.number(g,"dynamic_ceiling",opt.ceiling,.25,2.);opt.fxaa=cfg.boolean(g,"fxaa",opt.fxaa);opt.dof=cfg.boolean(g,"dof",opt.dof);opt.taa=cfg.boolean(g,"taa",opt.taa);opt.centerTaa=cfg.boolean(g,"center_taa",opt.centerTaa);opt.taaSharpness=float(cfg.number(g,"taa_sharpness",0.,0.,1.));opt.dlssSharpness=float(cfg.number("dlss","sharpness",0.,0.,1.));opt.dynamicResponse=cfg.number(g,"dynamic_response",.65,.35,1.65);opt.dynamicLow=cfg.number(g,"dynamic_low",.70,.45,.85);opt.dynamicHigh=cfg.number(g,"dynamic_high",.92,.75,.99);if(opt.dynamicLow+.10>opt.dynamicHigh+1e-8){opt.dynamicLow=.70;opt.dynamicHigh=.92;}opt.sharpness=float(cfg.number(g,"sharpness",.5,0,1));opt.dlssMode=cfg.get("dlss","mode","quality");opt.dlssPreset=cfg.get("dlss","preset","k");if(opt.dlssMode!="quality"&&opt.dlssMode!="balanced"&&opt.dlssMode!="performance"&&opt.dlssMode!="ultraperformance"&&opt.dlssMode!="dlaa")opt.dlssMode="quality";if(opt.dlssPreset!="k")opt.dlssPreset="k";
        for(int i=1;i<argc;++i)if(std::string(argv[i])=="--enable-dlss"&&cfg.boolean("dlss","enabled",false))opt.upscaler=3;
        for(int i=1;i<argc;++i){std::string arg=argv[i];auto value=[&](){if(i+1>=argc)throw std::runtime_error("Missing value for "+arg);return std::string(argv[++i]);};if(arg=="--desktop"){opt.desktop=true;}else if(arg=="--no-config"||arg=="--enable-dlss"){}else if(arg=="--fsr3-interactive"){opt.fsrInteractive=true;opt.interactiveTest=true;}else if(arg=="--dlss-interactive"){opt.dlssInteractive=true;opt.interactiveTest=true;opt.experimentalNgxVr=true;opt.upscaler=3;}else if(arg=="--warp-probe"){opt.warpProbe=true;auto mode=value();if(mode=="baseline")opt.warpMode=Warp::Off;else if(mode=="afw")opt.warpMode=Warp::Stereo;else if(mode=="aer")opt.warpMode=Warp::Alternate;else throw std::runtime_error("--warp-probe baseline|afw|aer");}else if(arg=="--warp-legacy-thresholds")opt.warpLegacyThresholds=true;else if(arg=="--warp-fixed-translation")opt.warpFixedTranslation=true;else if(arg=="--aer-pixel-stats")opt.aerPixelStats=true;else if(arg=="--aer-legacy-repair")opt.aerLegacyRepair=true;else if(arg=="--aer-no-cache")opt.aerNoCache=true;else if(arg=="--aer-use-cache")opt.aerUseCache=true;else if(arg=="--warp-rotation-only")opt.warpDepth=false;else if(arg=="--warp-repair"){auto v=value();if(v=="normal")opt.warpRepair=1;else if(v=="strict")opt.warpRepair=2;else throw std::runtime_error("--warp-repair normal|strict");}else if(arg=="--debug-vulkan")opt.debug=true;else if(arg=="--steamvr-observe")opt.debug=opt.steamvrObserve=true;else if(arg=="--interactive-test")opt.interactiveTest=true;else if(arg=="--fsr3-vr-benchmark")opt.fsrVrBenchmark=true;else if(arg=="--experimental-fsr3-vr")opt.experimentalFsrVr=true;else if(arg=="--experimental-ngx-vr")opt.experimentalNgxVr=true;else if(arg=="--experimental-ngx-hybrid")opt.experimentalNgxHybrid=true;else if(arg=="--experimental-ngx-endurance")opt.experimentalNgxEndurance=true;else if(arg=="--runtime-probe")opt.runtimeProbe=true;else if(arg=="--offscreen-probe")opt.offscreenProbe=true;else if(arg=="--visual-capture")opt.visualCapture=true;else if(arg=="--generate-thumbnails"){opt.thumbnailCapture=true;opt.visualCapture=true;opt.offscreenProbe=true;opt.upscaler=1;}else if(arg=="--unified-interactive"){opt.unified=true;opt.fsrInteractive=opt.dlssInteractive=opt.interactiveTest=true;opt.upscaler=1;}else if(arg=="--ngx-jitter-sign"){const auto sign=value();if(sign=="positive")opt.ngxJitterSign=1;else if(sign=="negative")opt.ngxJitterSign=-1;else throw std::runtime_error("--ngx-jitter-sign requires positive or negative");}else if(arg=="--fsr3-init-only")opt.fsr3InitOnly=true;else if(arg=="--fsr3-mode")opt.fsr3Mode=value();else if(arg=="--fsr3-sharpness")opt.fsr3Sharpness=std::stof(value());else if(arg=="--ngx-init-only")opt.offscreenInitOnly=true;else if(arg=="--debug-gpu")opt.debug=opt.debugGpu=true;else if(arg=="--taa")opt.taa=true;else if(arg=="--no-taa")opt.taa=false;else if(arg=="--center-taa")opt.centerTaa=true;else if(arg=="--no-center-taa")opt.centerTaa=false;else if(arg=="--taa-sharpness")opt.taaSharpness=std::stof(value());else if(arg=="--dlss-sharpness")opt.dlssSharpness=std::stof(value());else if(arg=="--dynamic-response")opt.dynamicResponse=std::stod(value());else if(arg=="--dynamic-low")opt.dynamicLow=std::stod(value());else if(arg=="--dynamic-high")opt.dynamicHigh=std::stod(value());else if(arg=="--sharpness")opt.sharpness=std::stof(value());else if(arg=="--scene")opt.scene=value();else if(arg=="--preset")opt.preset=value();else if(arg=="--scale")opt.scale=std::stod(value());else if(arg=="--target-hz"){auto v=value();opt.autoHz=v=="auto";if(!opt.autoHz)opt.targetHz=std::stod(v);}else if(arg=="--world-scale")opt.worldScale=std::stod(value());else if(arg=="--iters")opt.iters=std::stoi(value());else if(arg=="--steps")opt.steps=std::stoi(value());else if(arg=="--upscaler"){auto u=value();if(u=="fsr1")opt.upscaler=1;else if(u=="nis")opt.upscaler=2;else if(u=="linear"||u=="bilinear")opt.upscaler=0;else if(u=="fsr3")opt.upscaler=4;else if(u=="dlss")opt.upscaler=3;else if(u=="dlaa"){opt.upscaler=3;opt.dlssMode="dlaa";}else throw std::runtime_error("Unknown upscaler");}else if(arg=="--dlss-mode"){opt.dlssMode=value();if(opt.dlssMode=="ultra-performance")opt.dlssMode="ultraperformance";if(opt.dlssMode!="quality"&&opt.dlssMode!="balanced"&&opt.dlssMode!="performance"&&opt.dlssMode!="ultraperformance"&&opt.dlssMode!="dlaa")throw std::runtime_error("Invalid DLSS mode");}else if(arg=="--dlss-preset"){opt.dlssPreset=value();for(auto& ch:opt.dlssPreset)ch=char(std::tolower(static_cast<unsigned char>(ch)));if(opt.dlssPreset!="k")throw std::runtime_error("V12.4.11 FSR3 VR interactive supports preset K only");}else if(arg=="--foveated")opt.foveated=true;else if(arg=="--no-foveated")opt.foveated=false;else if(arg=="--no-dynamic")opt.dynamic=false;else if(arg=="--no-fxaa")opt.fxaa=false;else if(arg=="--no-dof")opt.dof=false;else if(arg=="--radius")opt.radius=std::stod(value());else if(arg=="--peripheral")opt.peripheral=std::stod(value());else if(arg=="--dynamic")opt.dynamic=true;else if(arg=="--dynamic-ceiling")opt.ceiling=std::stod(value());else if(arg=="--fxaa")opt.fxaa=true;else if(arg=="--dof")opt.dof=true;else if(arg=="--no-adaptive")opt.adaptive=false;else if(arg=="--no-adaptive-scale")opt.adaptiveScale=false;else if(arg=="--help"){std::cout<<"--warp-probe baseline|afw|aer --warp-legacy-thresholds --warp-fixed-translation --warp-rotation-only --warp-repair normal|strict --scene <key from scenes.tsv or library> --preset file.cfg --scale 0.25..2.0 --upscaler bilinear|fsr1|nis|dlss|dlaa|fsr3 --fsr3-mode native|quality|balanced|performance|ultraperformance --fsr3-sharpness 0..1 --fsr3-init-only --dlss-mode quality|balanced|performance|ultraperformance|dlaa --dlss-preset k --target-hz auto|30..240 --visual-capture --ngx-jitter-sign positive|negative --world-scale units/metre --iters 1..500 --steps 1..4096 --foveated --radius 0.2..0.9 --peripheral 0.25..1 --dynamic --dynamic-ceiling 0.25..2 --fxaa --dof --no-adaptive --no-adaptive-scale --debug-vulkan --steamvr-observe --fsr3-interactive --dlss-interactive --experimental-fsr3-vr --experimental-ngx-vr --experimental-ngx-hybrid --experimental-ngx-endurance --interactive-test --debug-gpu --runtime-probe --offscreen-probe [--ngx-init-only] --enable-dlss --taa --no-taa --center-taa --no-center-taa --taa-sharpness 0..1 --dlss-sharpness 0..1 --dynamic-response 0.35..1.65 --dynamic-low 0.45..0.85 --dynamic-high 0.75..0.99 --sharpness 0..1 --no-config --no-foveated --no-dynamic --no-fxaa --no-dof\n";return 0;}else throw std::runtime_error("Unknown argument "+arg);}
        if(opt.desktop){
#ifndef _WIN32
            throw std::runtime_error("Desktop preview is Windows only");
#else
            opt.offscreenProbe=true;opt.visualCapture=false;opt.thumbnailCapture=false;opt.upscaler=0;opt.offscreenDLSS=false;opt.unified=true;
#ifdef BOXPLORER_FSR3
            opt.fsrInteractive=true;
#endif
#ifdef BOXPLORER_NGX
            opt.dlssInteractive=true;
#endif
            opt.interactiveTest=true;opt.experimentalNgxVr=opt.experimentalFsrVr=opt.steamvrObserve=opt.warpProbe=false;opt.taa=opt.centerTaa=opt.foveated=opt.dynamic=opt.dof=opt.fxaa=false;opt.scale=1.;opt.autoHz=false;opt.targetHz=60.;opt.config=true;
            unsigned errors=0;{App app(opt,assets,&errors);app.run();}return errors?1:0;
#endif
        }
        if(!std::isfinite(opt.dynamicLow)||opt.dynamicLow<.45||opt.dynamicLow>.85||!std::isfinite(opt.dynamicHigh)||opt.dynamicHigh<.75||opt.dynamicHigh>.99||opt.dynamicLow+.10>opt.dynamicHigh+1e-8||!std::isfinite(opt.taaSharpness)||opt.taaSharpness<0||opt.taaSharpness>1||!std::isfinite(opt.dlssSharpness)||opt.dlssSharpness<0||opt.dlssSharpness>1||!std::isfinite(opt.dynamicResponse)||opt.dynamicResponse<.35||opt.dynamicResponse>1.65||!std::isfinite(opt.sharpness)||opt.sharpness<0||opt.sharpness>1||!Catalog::safeKey(opt.scene)||!std::isfinite(opt.radius)||opt.radius<.2||opt.radius>.9||!std::isfinite(opt.peripheral)||opt.peripheral<.25||opt.peripheral>1||!std::isfinite(opt.ceiling)||opt.ceiling<.25||opt.ceiling>2||!std::isfinite(opt.targetHz)||opt.targetHz<30||opt.targetHz>240||!std::isfinite(opt.scale)||opt.scale<.25||opt.scale>2.||!std::isfinite(opt.worldScale)||opt.worldScale<=0||opt.worldScale>10||opt.iters<0||opt.iters>500||opt.steps<0||opt.steps>4096)throw std::runtime_error("Invalid scene or parameter range; use --help");
        if((opt.aerPixelStats||opt.aerLegacyRepair||opt.aerNoCache||opt.aerUseCache)&&(!opt.warpProbe||!opt.warpRepair||opt.warpMode==Warp::Off))throw std::runtime_error("AER diagnostics require a repair probe");
        if(opt.aerPixelStats&&opt.foveated)throw std::runtime_error("AER pixel stats require non-foveated input");
        if(int(opt.aerPixelStats)+int(opt.aerLegacyRepair)+int(opt.aerNoCache)+int(opt.aerUseCache)>1)throw std::runtime_error("Use one AER diagnostic variant per run");
        if(opt.warpRepair&&(!opt.warpProbe||opt.warpMode==Warp::Off||!opt.warpDepth))throw std::runtime_error("Warp repair requires a depth warp probe");
        if(opt.warpProbe&&opt.scene!="rrrola"&&(!Graphics::aerSupported(opt.scene)||(opt.warpMode!=Warp::Off&&(opt.warpMode!=Warp::Alternate||opt.warpRepair!=1))))throw std::runtime_error("New shader probes support baseline or AER+ Normal only");
        const bool ngxWarp=opt.warpProbe&&opt.experimentalNgxVr;
        const bool fsrWarp=opt.warpProbe&&opt.experimentalFsrVr;
        if(fsrWarp&&(!Graphics::aerSupported(opt.scene)||opt.upscaler!=4||opt.dynamic||opt.foveated||!opt.warpDepth||(opt.warpMode!=Warp::Off&&(opt.warpMode!=Warp::Alternate||!opt.warpRepair))))throw std::runtime_error("FSR warp probe requires fixed supported-scene FSR3 baseline or AER repair");
        if(ngxWarp&&(!Graphics::aerSupported(opt.scene)||opt.upscaler!=3||opt.dynamic||opt.foveated||!opt.warpDepth||opt.experimentalNgxHybrid||opt.experimentalNgxEndurance||(opt.warpMode!=Warp::Off&&(opt.warpMode!=Warp::Alternate||!opt.warpRepair))))throw std::runtime_error("NGX warp probe requires fixed supported-scene DLSS/DLAA, baseline or AER repair, no foveation");
        if(opt.warpProbe&&(opt.config||!Graphics::aerSupported(opt.scene)||(opt.upscaler>2&&!ngxWarp&&!fsrWarp)||((opt.upscaler!=0||opt.dynamic||opt.foveated)&&opt.warpMode!=Warp::Off&&(opt.warpMode!=Warp::Alternate||!opt.warpRepair))||opt.taa||opt.fxaa||opt.dof||opt.fsrInteractive||opt.dlssInteractive||opt.offscreenProbe||opt.runtimeProbe||(opt.experimentalNgxVr&&!ngxWarp)||(opt.experimentalFsrVr&&!fsrWarp)||opt.interactiveTest||opt.visualCapture||opt.debugGpu||!opt.preset.empty()))throw std::runtime_error("Warp probe requires no-config, a supported scene, spatial upscaler, no temporal effects; spatial upscale/dynamic/foveation require baseline or AER repair");
        if(opt.unified){
#if !defined(BOXPLORER_FSR3_LEGACY) || !defined(BOXPLORER_NGX)
            throw std::runtime_error("Unified mode requires a build with both SDKs");
#endif
        }
        if(opt.fsrInteractive){
#ifndef BOXPLORER_FSR3_LEGACY
          throw std::runtime_error("Interactive FSR3 requires SDK 1.1.4");
#endif
          if(opt.offscreenProbe||opt.runtimeProbe||opt.experimentalNgxVr||opt.experimentalFsrVr||opt.fsrVrBenchmark||opt.debugGpu||opt.fsr3InitOnly)throw std::runtime_error("Interactive FSR3 is a normal VR session, not a probe");
          if(opt.upscaler==3)opt.upscaler=4;
          (void)FSR3::scale(opt.fsr3Mode);
          if(!std::isfinite(opt.fsr3Sharpness)||opt.fsr3Sharpness<0||opt.fsr3Sharpness>1)throw std::runtime_error("Invalid FSR3 sharpness");
        }else if(opt.upscaler==4){
#ifndef BOXPLORER_FSR3
          throw std::runtime_error("Build lacks FSR3 SDK");
#endif
          if(opt.config||opt.runtimeProbe||opt.debugGpu||opt.experimentalNgxVr||opt.interactiveTest||opt.offscreenInitOnly||(opt.scene!="rrrola"&&opt.scene!="reflectoids"&&!(fsrWarp&&Graphics::aerSupported(opt.scene))))throw std::runtime_error("FSR3 probe requires no-config and supported scene");
          if(opt.offscreenProbe){if(opt.experimentalFsrVr||opt.steamvrObserve||opt.visualCapture==opt.fsr3InitOnly)throw std::runtime_error("FSR3 offscreen requires exactly one of visual-capture or fsr3-init-only");}
          else {
#ifndef BOXPLORER_FSR3_LEGACY
            throw std::runtime_error("FSR3 VR only supports audited provider 3.1.4");
#endif
            if(!opt.experimentalFsrVr||(!opt.fsrVrBenchmark&&(!opt.steamvrObserve||!opt.debug))||(opt.fsrVrBenchmark&&(opt.steamvrObserve||opt.debug))||opt.visualCapture||opt.fsr3InitOnly||opt.foveated||opt.dynamic||opt.taa||opt.fxaa||opt.dof||!opt.preset.empty()||opt.iters||opt.steps)throw std::runtime_error("FSR3 VR requires explicit experimental opt-in, fixed preset, SteamVR observation, no TAA/foveation/dynamic/FXAA/DOF");
          }
          if(!std::isfinite(opt.fsr3Sharpness)||opt.fsr3Sharpness<0||opt.fsr3Sharpness>1)throw std::runtime_error("Invalid FSR3 sharpness");
          opt.scale=FSR3::scale(opt.fsr3Mode);
        }else if(opt.fsr3InitOnly||opt.experimentalFsrVr)throw std::runtime_error("FSR3 flags require --upscaler fsr3");
        if(opt.fsrVrBenchmark&&(!opt.experimentalFsrVr||opt.offscreenProbe||opt.debug||opt.steamvrObserve))throw std::runtime_error("Benchmark requires fixed FSR VR without validation");
        if(opt.visualCapture&&!opt.thumbnailCapture&&(!opt.offscreenProbe||opt.config||opt.runtimeProbe||opt.offscreenInitOnly||opt.steamvrObserve||opt.debugGpu||(opt.upscaler!=1&&opt.upscaler!=3&&opt.upscaler!=4)))throw std::runtime_error("Visual capture requires offscreen FSR1 or NGX");
        if(opt.experimentalNgxEndurance&&(!opt.experimentalNgxVr||opt.experimentalNgxHybrid||opt.scene!="rrrola"||opt.dlssMode!="quality"||std::abs(opt.scale-2.0/3.0)>.002||opt.autoHz||std::abs(opt.targetHz-72.)>.01))throw std::runtime_error("Endurance profile requires explicit fixed Rrrola Quality K, scale 2/3, manual target 72 Hz");
        if(opt.experimentalNgxHybrid&&(!opt.experimentalNgxVr||opt.scene!="reflectoids"||opt.dlssMode!="performance"||!opt.foveated||!opt.dynamic||opt.centerTaa||std::abs(opt.scale-.5)>1e-6||std::abs(opt.radius-.55)>1e-6||std::abs(opt.ceiling-.8)>1e-6))throw std::runtime_error("Hybrid experiment requires Reflectoids Performance K, input .5, radius .55, dynamic ceiling .8, no center TAA");
        if(opt.experimentalNgxVr&&!opt.interactiveTest&&((!ngxWarp&&(!opt.steamvrObserve||!opt.debug))||opt.config||opt.offscreenProbe||opt.runtimeProbe||opt.debugGpu||opt.upscaler!=3||(opt.dlssMode!="quality"&&opt.dlssMode!="dlaa"&&opt.dlssMode!="performance")||opt.dlssPreset!="k"||opt.ngxJitterSign!=-1||(!opt.experimentalNgxHybrid&&((opt.scene!="rrrola"&&(opt.scene!="reflectoids"||opt.dlssMode!="performance")&&!(ngxWarp&&Graphics::aerSupported(opt.scene)))||opt.foveated||opt.dynamic))||!opt.preset.empty()||opt.taa||opt.fxaa||opt.dof||opt.iters||opt.steps))throw std::runtime_error("Experimental NGX VR requires explicit fixed Rrrola, fixed Reflectoids Performance, or hybrid Reflectoids profile, K, negative jitter, --no-config, --steamvr-observe; no TAA/FXAA/DOF");
        if(opt.interactiveTest&&!opt.fsrInteractive&&!opt.dlssInteractive&&(!opt.steamvrObserve||!opt.debug||opt.offscreenProbe||opt.runtimeProbe||opt.debugGpu||opt.experimentalNgxHybrid||opt.experimentalNgxEndurance||opt.ngxJitterSign!=-1||(opt.upscaler==3&&(!opt.experimentalNgxVr||opt.dlssPreset!="k"||(opt.dlssMode!="quality"&&opt.dlssMode!="performance"&&opt.dlssMode!="dlaa")))||(opt.upscaler!=3&&opt.experimentalNgxVr)))throw std::runtime_error("Interactive test requires explicit observation and validated K mode for NGX");
        if(opt.dlssInteractive&&!opt.unified&&(opt.upscaler!=3||opt.offscreenProbe||opt.runtimeProbe||opt.debugGpu||opt.experimentalNgxHybrid||opt.experimentalNgxEndurance||(opt.dlssMode!="quality"&&opt.dlssMode!="performance"&&opt.dlssMode!="dlaa")))throw std::runtime_error("DLSS interactive launcher requires Quality, Performance or DLAA K");
        if(opt.upscaler==3&&!opt.offscreenProbe&&!opt.experimentalNgxVr)throw std::runtime_error("V12.4.11 FSR3 VR interactive: NGX VR requires explicit experimental opt-in");
        if(opt.steamvrObserve&&((opt.upscaler==3&&!opt.experimentalNgxVr)||opt.offscreenProbe||opt.runtimeProbe||opt.debugGpu||(opt.config&&!opt.interactiveTest)))throw std::runtime_error("Observation requires synchronization validation and spatial VR or explicit NGX experiment; config only allowed in interactive test");
        if(opt.runtimeProbe){if(opt.upscaler==3||opt.debugGpu)throw std::runtime_error("Runtime probe is spatial-only, without GPU-assisted validation");opt.debug=true;}
        if(opt.debugGpu&&opt.upscaler==3)throw std::runtime_error("GPU-assisted validation is spatial-only in V12.1; use --debug-vulkan for DLSS");if(opt.offscreenInitOnly&&(!opt.offscreenProbe||opt.upscaler!=3))throw std::runtime_error("--ngx-init-only requires --offscreen-probe --upscaler dlss");if(opt.offscreenProbe){if(opt.runtimeProbe||opt.debugGpu)throw std::runtime_error("Offscreen probe uses synchronization validation only");opt.offscreenDLSS=opt.upscaler==3;if(!opt.thumbnailCapture)opt.debug=true;if(opt.upscaler!=4&&(!opt.visualCapture||opt.offscreenDLSS))opt.scene="rrrola";opt.preset.clear();opt.iters=opt.steps=0;if(opt.upscaler!=4)opt.upscaler=opt.offscreenDLSS?3:1;opt.foveated=opt.dynamic=opt.taa=opt.fxaa=opt.dof=false;}
        #ifndef BOXPLORER_NGX
        if(opt.experimentalNgxVr)throw std::runtime_error("Experimental NGX VR requires the NGX build");
#endif
        unsigned finalErrors=0;{App app(opt,fs::absolute(argv[0]).parent_path(),&finalErrors);app.run();}if((opt.debug||opt.fsrVrBenchmark)&&finalErrors)throw std::runtime_error("Validation errors including cleanup; see vulkan_validation.log");return 0;
    }catch(const std::exception& e){std::cerr<<"V12.4.11 FSR3 VR interactive Vulkan: "<<e.what()<<std::endl;return 1;}}
