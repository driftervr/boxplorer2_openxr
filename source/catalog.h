#pragma once
#include <filesystem>
#include <fstream>
#include <sstream>
#include <array>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
namespace Catalog {
struct SceneInfo {std::string key,title,author;int category=0;bool gpuDE=false,iterations=true,steps=true,depth=true,adaptive=false,library=false;};
struct Entry {std::string title;int scene=-1;std::string author="Unknown / not verified",key;};inline constexpr int categoryCount=2, loadingVisible=12;using List=std::array<std::vector<Entry>,categoryCount>;
inline bool safeKey(const std::string& k){return !k.empty()&&k.size()<=80&&std::all_of(k.begin(),k.end(),[](unsigned char c){return std::isalnum(c)||c=='_';});}
inline std::vector<std::string> fields(const std::string& line){std::vector<std::string> out;std::istringstream s(line);std::string t;while(std::getline(s,t,'\t'))out.push_back(t);return out;}
// The Pkleinian-Menger Julia box has a two-cycle in its exterior fold.
 // A single iteration alternates two reflected configurations; stay on the
 // starting parity without changing the mathematical shader or CLI presets.
inline int nextIteration(const std::string& key,int current,int delta){
    if(key!="legacy_knighty_pkleinian_menger")return std::clamp(current+delta,1,500);
    const int first=current%2?1:2,last=current%2?499:500;
    return std::clamp(current+2*delta,first,last);
}
inline std::string displayTitle(std::string title){std::string lower=title;for(auto& c:lower)c=char(std::tolower(static_cast<unsigned char>(c)));for(const std::string prefix:{"knighty/","knighty\\","shadertoy/","glslsandbox/","shadertoy\\","glslsandbox\\","speelplaats/","speelplaats\\"})if(lower.rfind(prefix,0)==0)return title.substr(prefix.size());return title;}
inline std::vector<SceneInfo> loadScenes(const std::filesystem::path& root){std::vector<SceneInfo> s={{"rrrola","RRROLA","Rrrola / Tglad (formula)",0,false,true,true,true,true,false},{"reflectoids","REFLECTOIDS","Knighty / Theli-at (formula)",0,false,true,true,true,false,false}};
 for(auto file:{root/"scenes.tsv",root/"library"/"index.tsv"}){std::ifstream in(file);std::string l;while(std::getline(in,l)){if(!l.empty()&&l.back()=='\r')l.pop_back();auto f=fields(l);if(f.size()!=10||!safeKey(f[0])||(file.filename()=="index.tsv"&&f[0].rfind("import_",0)!=0)||f[1].size()!=1||f[1][0]<'0'||f[1][0]>'5')continue;if(std::any_of(s.begin(),s.end(),[&](const auto& x){return x.key==f[0];}))continue;s.push_back({f[0],displayTitle(f[2]),f[3],f[1][0]-'0',f[4]=="1",f[5]=="1",f[6]=="1",f[7]=="1",f[8]=="1",f[9]=="1"});}}return s;}
inline std::string previewKey(const Entry& e){if(!e.key.empty())return e.key;if(e.scene==0)return "rrrola";if(e.scene==1)return "reflectoids";std::string r;for(unsigned char c:e.title)r+=std::isalnum(c)?char(c):'_';return r;}
inline int wrap(int a,int n){return n>0?((a%n)+n)%n:0;}
inline int firstVisible(int cursor,int count){return std::clamp(cursor-5,0,std::max(0,count-loadingVisible));}
inline int browseCategory(int category,const std::string& key){
 if(key=="legacy_shadertoy_anotherkalisetmod"||key=="legacy_shadertoy_generatorsredux"||key=="legacy_shadertoy_xyptonjtroz")return 1;
 if(key=="colonoscopy"||key=="ancient_temple"||key=="legacy_shadertoy_coyote")return 0;
 return category==0?0:1;
}
inline List load(const std::filesystem::path& path,const std::vector<SceneInfo>& scenes){List out;for(size_t i=0;i<scenes.size();++i){auto& s=scenes[i];out[browseCategory(s.category,s.key)].push_back({s.title,int(i),s.author,s.key});}std::ifstream in(path);std::string line;while(std::getline(in,line)){if(line.size()<3||line[1]!='\t'||line[0]<'0'||line[0]>'5')continue;if(line.back()=='\r')line.pop_back();auto f=fields(line);if(f.size()<2)continue;int cat=browseCategory(line[0]-'0',{});if(std::any_of(out[cat].begin(),out[cat].end(),[&](const auto& x){return x.title==displayTitle(f[1]);}))continue;out[cat].push_back({displayTitle(f[1]),-1,f.size()>2?f[2]:"Unknown / not verified",{}});}return out;}
inline List load(const std::filesystem::path& path){return load(path,loadScenes(path.parent_path()));}
// Keep scene IDs stable. Hiding an entry affects browsing only, never deletes sources.
inline void removeUnplayable(List& list){for(auto& cat:list)cat.erase(std::remove_if(cat.begin(),cat.end(),[](const Entry& e){return e.scene<0;}),cat.end());}
inline void hide(List& list,const std::string& key){for(auto& cat:list)cat.erase(std::remove_if(cat.begin(),cat.end(),[&](const Entry& e){return e.key==key;}),cat.end());}
inline std::vector<int> playable(const List& list){std::vector<int> ids;for(const auto& cat:list)for(const auto& item:cat)if(item.scene>=0)ids.push_back(item.scene);return ids;}
inline int adjacent(const List& list,int current,int delta){auto ids=playable(list);if(ids.empty())return current;auto it=std::find(ids.begin(),ids.end(),current);return ids[wrap((it==ids.end()?0:int(it-ids.begin()))+delta,int(ids.size()))];}
}
