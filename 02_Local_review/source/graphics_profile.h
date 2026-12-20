#pragma once
#include "settings.h"
#include "warp_schedule.h"
#include <algorithm>
#include <stdexcept>
namespace Graphics {
// Normal DLSS sessions lock foveation OFF, retaining the spatial preference.
struct HybridFoveation {
    bool active=false, spatial=false;
    bool sync(bool useDlss, bool /*preferred*/, bool& foveated){
        if(useDlss==active)return false;
        if(useDlss){spatial=foveated;foveated=false;}
        else foveated=spatial;
        active=useDlss;return true;
    }
};
inline bool speedBoost(bool toggle,bool held,bool edge,bool previous){return toggle?(edge?!previous:previous):held;}

struct Spatial {
    int upscaler=1;
    double manualScale=.5, scale=.5, radius=.55, peripheral=.45, ceiling=1., interval=.65, low=.70, high=.92;
    bool foveated=true, dynamic=false, fxaa=false, dof=false;
    float sharpness=.5f;
    static Spatial reflectoids(const Settings::Ini& ini){
        const std::string g="graphics.reflectoids"; Spatial p;
        p.upscaler=ini.integer(g,"upscaler",1,0,2);
        p.manualScale=p.scale=ini.number(g,"render_scale",.5,.25,2.);
        p.foveated=ini.boolean(g,"foveated",true);p.radius=ini.number(g,"foveal_radius",.55,.2,.9);
        p.peripheral=ini.number(g,"peripheral_scale",.45,.25,1.);
        p.dynamic=ini.boolean(g,"dynamic",false);p.ceiling=ini.number(g,"dynamic_ceiling",1.,.25,2.);
        p.interval=ini.number(g,"dynamic_response",.65,.35,1.65);
        p.low=ini.number(g,"dynamic_low",.70,.45,.85);p.high=ini.number(g,"dynamic_high",.92,.75,.99);
        if(p.low+.10>p.high+1e-8){p.low=.70;p.high=.92;}
        p.fxaa=ini.boolean(g,"fxaa",false);p.dof=ini.boolean(g,"dof",false);
        p.sharpness=float(ini.number(g,"sharpness",.5,0.,1.));return p;
    }
};
// Persistent profiles live outside build/version directories. Compatibility is a
// restriction, never a way to enable a backend not supported by the renderer.
inline bool safeProfileKey(const std::string& k){return !k.empty()&&k.size()<=80&&std::all_of(k.begin(),k.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';});}
inline Settings::fs::path profilePath(const Settings::Ini& global,const std::string& key){if(!safeProfileKey(key))throw std::runtime_error("Invalid shader profile key");return global.path.parent_path()/"shader_profiles"/key/"settings.ini";}
// Repair shaders exist only for these built-in scenes. Strict DE check is Rrrola-only.
inline bool aerAddedV137(const std::string& key){return key=="pkleinian"||key=="pkleinian2"||key=="pkleinian_menger2"||key=="spentfuelrods"||key=="colonoscopy";}
inline bool aerAddedV1316(const std::string& key){return key=="apollonian"||key=="truchettentacles";}
inline bool aerAddedV1321(const std::string& key){return key=="legacy_alexl"||key=="legacy_boxplorer"||key=="legacy_blend_menger_sphere"||key=="legacy_icosakifs_cfg_data"||key=="legacy_knighty_mandel"||key=="legacy_knighty_pkleinian_menger"||key=="legacy_marius_1_cfg_data"||key=="legacy_marius_2_cfg_data"||key=="legacy_marius_3_cfg_data"||key=="legacy_octakifs"||key=="legacy_rotmenger"||key=="legacy_speelplaats_kalibox3d";}
inline bool aerSupported(const std::string& key){return key=="reflectoids"||key=="rrrola"||key=="mandelbulb"||key=="menger_sphere"||aerAddedV137(key)||aerAddedV1316(key)||aerAddedV1321(key)||key=="kali3d2"||key=="ancient_temple";}
// Public ON always selects the former Performance (1) path, not Quality (2).
inline int aerPreference(int mode,const std::string& key){return aerSupported(key)&&mode>0?1:0;}
inline bool aerCompatible(int upscaler,bool /*foveal*/,bool /*dynamic*/,bool taa,bool fxaa,bool dof){return upscaler>=0&&upscaler<=2&&!taa&&!fxaa&&!dof;}
inline bool aerDlssCompatible(const std::string& key,bool active,bool foveal,bool dynamic,bool fxaa,bool dof){return aerSupported(key)&&active&&!foveal&&!dynamic&&!fxaa&&!dof;}
inline bool aerFsrCompatible(const std::string& key,bool active,bool foveal,bool dynamic,bool fxaa,bool dof){return aerDlssCompatible(key,active,foveal,dynamic,fxaa,dof);}
inline Warp::Limits aerLimits(const Settings::Ini& p,const std::string& key){
    const auto d=Warp::defaults(key); const std::string g="aer_thresholds";
    return {p.number(g,"rotation_deg",d.rotationDeg,1.,8.),p.number(g,"translation_scale",d.translation,.02,.30),p.number(g,"scale_change",d.scaleChange,.01,.30),p.number(g,"age_periods",d.agePeriods,1.,2.2),p.boolean(g,"adaptive_translation",d.adaptiveTranslation),p.number(g,"screen_shift",d.screenShift,.02,.25),p.number(g,"translation_cap",d.translationCap,.30,3.)};
}
inline void seedAerLimits(Settings::Ini& p,const std::string& key){
    const auto d=Warp::defaults(key); const std::string g="aer_thresholds";
    if(p.get(g,"rotation_deg").empty())p.set(g,"rotation_deg",d.rotationDeg);
    if(p.get(g,"translation_scale").empty())p.set(g,"translation_scale",d.translation);
    if(p.get(g,"scale_change").empty())p.set(g,"scale_change",d.scaleChange);
    if(p.get(g,"age_periods").empty())p.set(g,"age_periods",d.agePeriods);
    if(p.get(g,"adaptive_translation").empty())p.set(g,"adaptive_translation",d.adaptiveTranslation?1:0);
    if(p.get(g,"screen_shift").empty())p.set(g,"screen_shift",d.screenShift);
    if(p.get(g,"translation_cap").empty())p.set(g,"translation_cap",d.translationCap);
}
inline Settings::Ini openProfile(const Settings::Ini& global,const std::string& key,bool allowFsr,bool allowDlss,bool allowTaa){
    Settings::Ini p(profilePath(global,key),global.enabled);
    const auto original=p.sections;
    const bool reflect=key=="reflectoids";
    auto copy=[&](const std::string& source,const std::string& target){auto it=global.sections.find(source);if(it!=global.sections.end())for(const auto& item:it->second)p.sections[target].emplace(item);};
    for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"}){
        if(!p.sections.count(g)){
            copy("graphics",g);if(reflect){auto it=global.sections.find("graphics.reflectoids");if(it!=global.sections.end())for(const auto& item:it->second)p.sections[g][item.first]=item.second;else{p.set(g,"render_scale",.5);p.set(g,"foveated",1);p.set(g,"dynamic",0);}}
            if(reflect){if(p.integer(g,"upscaler",1,0,4)>2)p.set(g,"upscaler",1);}else if(std::string(g)=="graphics.dlss")p.set(g,"upscaler",allowDlss?3:1);
            else if(std::string(g)=="graphics.fsr3"&&p.integer(g,"upscaler",4,0,4)==3)p.set(g,"upscaler",4);
        }
    }
    copy("fsr3","fsr3");copy("dlss","dlss");copy("scene."+key,"scene");
    if(auto it=p.sections.find("scene");it!=p.sections.end())it->second.erase("iterations");
    auto cap=[&](const char* name,bool allowed){if(!allowed||p.get("compatibility",name).empty())p.set("compatibility",name,allowed?1:0);};
    if(allowDlss&&aerSupported(key)&&key!="rrrola"&&p.get("compatibility","dlss_v1312_migrated").empty()){
        p.set("compatibility","dlss",1);p.set("compatibility","dlss_v1312_migrated",1);
    }
    if(aerAddedV1316(key)&&p.get("compatibility","aer_v1316_migrated").empty()){
        p.set("compatibility","aer_plus",1);p.set("compatibility","aer_temporal",1);
        if(allowFsr)p.set("compatibility","fsr3",1);if(allowDlss)p.set("compatibility","dlss",1);if(allowTaa)p.set("compatibility","taa",1);
        for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"})p.set(g,"aer_plus",0);
        p.set("compatibility","aer_v1316_migrated",1);
    }
    if(aerAddedV1321(key)&&p.get("compatibility","v1321_depth_migrated").empty()){
        p.set("compatibility","aer_plus",1);p.set("compatibility","aer_temporal",1);
        p.set("compatibility","fsr3",allowFsr?1:0);p.set("compatibility","dlss",allowDlss?1:0);
        for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"})p.set(g,"aer_plus",0);
        p.set("compatibility","v1321_depth_migrated",1);
    }
    if((key=="kali3d2"||key=="ancient_temple")&&p.get("compatibility","v1323_depth_migrated").empty()){
        p.set("compatibility","aer_plus",1);p.set("compatibility","aer_temporal",1);p.set("compatibility","fsr3",allowFsr?1:0);p.set("compatibility","dlss",allowDlss?1:0);
        for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"})p.set(g,"aer_plus",0);
        p.set("compatibility","v1323_depth_migrated",1);
    }
    for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"}){
        int old=p.integer(g,"upscaler",0,0,4);if(old==1||old==2)p.set(g,"upscaler",0);
        p.set(g,"taa",0);p.set(g,"center_taa",0);
    }
    // V1.01 restores reflective-scene support, preserving all selected modes.
    if(reflect&&p.get("compatibility","reflectoids_v101_migrated").empty()){
        p.set("compatibility","aer_plus",1);p.set("compatibility","aer_temporal",1);
        p.set("compatibility","fsr3",allowFsr?1:0);p.set("compatibility","dlss",allowDlss?1:0);
        p.set("compatibility","dlss_v1312_migrated",1);
        p.set("compatibility","reflectoids_v101_migrated",1);
        p.sections.erase("aer_thresholds");
    }
    cap("aer_temporal",aerSupported(key));
    cap("fsr3",allowFsr);cap("dlss",allowDlss);cap("taa",false);cap("foveated",true);cap("dynamic",true);
    // V13.6 wrote aer_plus=0 unconditionally for these previously unsupported keys.
    // Migrate eligibility once, never enable a rendering mode automatically.
    // A user can lock it again after migration; subsequent opens preserve that lock.
    if(aerAddedV137(key)&&p.get("compatibility","aer_v137_migrated").empty()){
        p.set("compatibility","aer_plus",1);
        p.set("compatibility","aer_v137_migrated",1);
        for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"})p.set(g,"aer_plus",0);
    }
    if(p.get("compatibility","collision_v1318_migrated").empty()){
        for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"})p.set(g,"collision",0);
        p.set("compatibility","collision_v1318_migrated",1);
    }
    cap("aer_plus",aerSupported(key));
    seedAerLimits(p,key);
    for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial"})p.set(g,"aer_plus",aerPreference(p.integer(g,"aer_plus",0,0,2),key));
    // Public rendering no longer exposes optional sharpening. Old local values
    // are ignored and removed on migration; CLI-only benchmark controls remain.
    for(auto g:{"graphics.fsr3","graphics.dlss","graphics.spatial","fsr3","dlss"}) {
        auto it=p.sections.find(g);if(it!=p.sections.end()){it->second.erase("sharpness");it->second.erase("taa_sharpness");}
    }
    if(p.enabled){Settings::fs::create_directories(p.path.parent_path());if((!Settings::fs::exists(p.path)||p.sections!=original)&&!p.save())throw std::runtime_error("Cannot update shader profile: "+p.path.string());}
    return p;
}
// Shared movement profile; Desktop must not rewrite VR graphics settings.
inline double movementSpeed(const Settings::Ini& global,const std::string& key,double fallback){
    const double legacy=std::clamp(fallback*(key=="legacy_glslsandbox_hyperbolic"?4.:1.),.02,50.);
    return Settings::Ini(profilePath(global,key),global.enabled).number("controls","movement_speed",legacy,.02,50.);
}
inline bool saveMovementSpeed(const Settings::Ini& global,const std::string& key,double value){
    if(!global.enabled)return true;
    try{Settings::Ini p(profilePath(global,key));Settings::fs::create_directories(p.path.parent_path());p.set("controls","movement_speed",std::clamp(value,.02,50.));return p.save();}catch(...){return false;}
}
inline int allowedUpscaler(int requested,bool fsr,bool dlss){return requested<0||requested>4||requested==1||requested==2||(requested==3&&!dlss)||(requested==4&&!fsr)?0:requested;}
// Desktop preferences are deliberately independent of VR. Legacy profiles
// without this section keep the previous Desktop startup default (Bilinear).
struct DesktopUpscale {
    int upscaler=0;
    std::string fsrMode="quality",dlssMode="quality";
    static DesktopUpscale load(const Settings::Ini& p,const std::string& fsrDefault,const std::string& dlssDefault){
        DesktopUpscale d;
        d.upscaler=allowedUpscaler(p.integer("graphics.desktop","upscaler",0,0,4),true,true);
        d.fsrMode=p.get("graphics.desktop","fsr3_mode",fsrDefault);
        d.dlssMode=p.get("graphics.desktop","dlss_mode",dlssDefault);
        return d;
    }
    void store(Settings::Ini& p,int action) const {
        if(action==7)p.set("graphics.desktop","upscaler",allowedUpscaler(upscaler,true,true));
        if(action==7||action==15)p.set("graphics.desktop","fsr3_mode",fsrMode);
        if(action==7||action==16)p.set("graphics.desktop","dlss_mode",dlssMode);
    }
};
inline std::string profileSection(bool reflect,bool dlss){return reflect?"graphics.spatial":dlss?"graphics.dlss":"graphics.fsr3";}
}
