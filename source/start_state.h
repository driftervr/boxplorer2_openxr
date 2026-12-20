#pragma once
#include "scene.h"
#include "settings.h"
#include <limits>
namespace StartState {
inline std::filesystem::path path(const Settings::Ini& ini,const std::string& key){return ini.path.parent_path()/"shader_profiles"/key/"start_state.cfg";}
inline bool save(const Settings::Ini& ini,const std::string& key,const Scene::Preset& p,const double* camera,double scale){
 if(!ini.enabled||!std::isfinite(scale)||scale<=0)return false;for(int i=0;i<16;++i)if(!std::isfinite(camera[i]))return false;for(auto v:p.par)if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
 try{auto file=path(ini,key);std::filesystem::create_directories(file.parent_path());Settings::Ini s(file);s.sections.clear();s.set("state","version",1);for(int i=0;i<16;++i)s.set("camera",std::to_string(i),camera[i]);for(int i=0;i<10;++i){s.set("parameters",std::to_string(i)+"x",p.par[i].x);s.set("parameters",std::to_string(i)+"y",p.par[i].y);s.set("parameters",std::to_string(i)+"z",p.par[i].z);}s.set("state","world_scale",scale);return s.save();}catch(...){return false;}}
inline bool loadFile(const std::filesystem::path& file,Scene::Preset& p,double& scale){Settings::Ini s(file);if(s.integer("state","version",0,0,1)!=1)return false;auto next=p;double nan=std::numeric_limits<double>::quiet_NaN();for(int i=0;i<16;++i){next.camera[i]=s.number("camera",std::to_string(i),nan,-1e100,1e100);if(!std::isfinite(next.camera[i]))return false;}for(int i=0;i<10;++i){float* a[]={&next.par[i].x,&next.par[i].y,&next.par[i].z};for(int c=0;c<3;++c){double v=s.number("parameters",std::to_string(i)+"xyz"[c],nan,-1e30,1e30);if(!std::isfinite(v))return false;*a[c]=float(v);}}double w=s.number("state","world_scale",nan,1e-12,1e9);if(!std::isfinite(w))return false;Scene::orthonormalize(next.camera);p=next;scale=w;return true;}
inline std::filesystem::path defaultPath(const std::filesystem::path& assets,const std::string& key){return assets/"presets"/"default_states"/(key+".cfg");}
inline bool load(const Settings::Ini& ini,const std::string& key,Scene::Preset& p,double& scale,const std::filesystem::path& assets={}){if(!ini.enabled)return false;if(loadFile(path(ini,key),p,scale))return true;return !assets.empty()&&loadFile(defaultPath(assets,key),p,scale);}
inline bool restore(const Settings::Ini& ini,const std::string& key){if(!ini.enabled)return false;std::error_code ec;std::filesystem::remove(path(ini,key),ec);return !ec;}
}
