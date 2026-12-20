#pragma once
#include <filesystem>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <locale>
#include <map>
#include <string>
#include <cmath>
#include <iostream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace Settings {
namespace fs=std::filesystem;
inline fs::path fileFor(const fs::path& assets){
    auto build=assets.parent_path();
    return (build.filename().string().rfind("build-vulkan",0)==0?build.parent_path():assets)/"boxplorer2_v106.ini";
}
inline std::string trim(std::string s){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return {};return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
struct Ini {
    fs::path path; bool enabled=true; std::map<std::string,std::map<std::string,std::string>> sections;
    explicit Ini(fs::path p,bool e=true):path(std::move(p)),enabled(e){if(!enabled)return;std::ifstream f(path);std::string line,section;while(std::getline(f,line)){line=trim(line);if(line.empty()||line[0]=='#'||line[0]==';')continue;if(line.front()=='['&&line.back()==']'){section=trim(line.substr(1,line.size()-2));continue;}auto at=line.find('=');if(at!=std::string::npos&&!section.empty())sections[section][trim(line.substr(0,at))]=trim(line.substr(at+1));}}
    std::string get(const std::string& s,const std::string& k,const std::string& d="") const {auto a=sections.find(s);if(a==sections.end())return d;auto b=a->second.find(k);return b==a->second.end()?d:b->second;}
    double number(const std::string& s,const std::string& k,double d,double lo,double hi)const{std::istringstream in(get(s,k));in.imbue(std::locale::classic());double v=0;if(!(in>>v)||!std::isfinite(v)||v<lo||v>hi)return d;in>>std::ws;return in.eof()?v:d;}
    int integer(const std::string& s,const std::string& k,int d,int lo,int hi)const{double v=number(s,k,d,lo,hi);return std::floor(v)==v?int(v):d;}
    bool boolean(const std::string& s,const std::string& k,bool d)const{auto v=get(s,k);return v=="1"||v=="true"||v=="on"?true:v=="0"||v=="false"||v=="off"?false:d;}
    template<class T> void set(const std::string& s,const std::string& k,T v){std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(12)<<v;sections[s][k]=o.str();}
    bool save()const noexcept {if(!enabled)return true;try{auto tmp=path;tmp+=".tmp";{std::ofstream f(tmp,std::ios::trunc);f.imbue(std::locale::classic());f<<"; Boxplorer2 - settings saved from Start. CLI overrides for this run.\n";for(const auto& a:sections){f<<'['<<a.first<<"]\n";for(const auto& b:a.second)f<<b.first<<'='<<b.second<<'\n';f<<'\n';}f.flush();if(!f)return false;f.close();if(!f)return false;}
#ifdef _WIN32
        if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
#else
        fs::rename(tmp,path);
#endif
        return true;}catch(...){return false;}}
};
}
