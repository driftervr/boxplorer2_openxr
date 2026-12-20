#pragma once
#include "vr_math.h"
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <stdexcept>
#include <algorithm>

namespace Scene {
struct alignas(16) V4 { float x=0,y=0,z=0,w=0; };
struct alignas(16) I4 { int32_t x=0,y=0,z=0,w=0; };
struct alignas(16) U4 { uint32_t x=0,y=0,z=0,w=0; };
struct alignas(16) FrameUBO {
    V4 basisR,basisU,basisF,origin,frustum,viewportData;
    V4 par[10]; V4 lightPositionPower,lightDirection,controls0,controls1;
    I4 counts,flags;
    V4 hudEye,hudR,hudU,hudF,hudRect;
    I4 hudState; // visible, rows, highlight row, highlight component
    U4 hudText[54],hudFont[214];
    V4 fovea,post; I4 postFlags; U4 unusedMask; U4 preview[648];
    V4 prevR,prevU,prevF,prevOrigin,prevFrustum,temporal;
};
static_assert(sizeof(V4)==16 && sizeof(FrameUBO)==15264 && offsetof(FrameUBO,par)==96 && offsetof(FrameUBO,counts)==320 && offsetof(FrameUBO,hudText)==448 && offsetof(FrameUBO,hudFont)==1312,"std140 mismatch");
struct Preset {
    double camera[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    double reference[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    V4 par[10]{};
    float speed=.001f, minDist=.0001f, aoEps=.0005f, aoStrength=.1f, glow=.25f, distColor=.2f;
    int iters=14,colorIters=10,maxSteps=128,julia=0;
};
inline void orthonormalize(double m[16]) {
    // Same forward/up convention as Boxplorer. Preserve the preset's pitch.
    double f[3]={m[8],m[9],m[10]}, u[3]={m[4],m[5],m[6]};
    auto norm=[](double *v){double n=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);if(!std::isfinite(n)||n<1e-10)return false;for(int i=0;i<3;i++)v[i]/=n;return true;};
    if(!norm(f)){f[0]=f[1]=0;f[2]=1;}
    auto project=[&](){double d=f[0]*u[0]+f[1]*u[1]+f[2]*u[2];for(int i=0;i<3;i++)u[i]-=d*f[i];return norm(u);};
    if(!project()){u[0]=0;u[1]=std::abs(f[1])<.9?1:0;u[2]=std::abs(f[1])<.9?0:1;project();}
    double r[3]={u[1]*f[2]-u[2]*f[1],u[2]*f[0]-u[0]*f[2],u[0]*f[1]-u[1]*f[0]};norm(r);
    for(int i=0;i<3;i++){m[i]=r[i];m[i+4]=u[i];m[i+8]=f[i];}m[3]=m[7]=m[11]=0;m[15]=1;
}
inline Preset load(const std::string &file) {
    Preset p;std::ifstream in(file);if(!in)throw std::runtime_error("Cannot open preset: "+file);
    std::string line,k;
    while(std::getline(in,line)){
        std::istringstream s(line);if(!(s>>k)||k[0]=='#')continue;
        if(k=="position")s>>p.camera[12]>>p.camera[13]>>p.camera[14];
        else if(k=="direction")s>>p.camera[8]>>p.camera[9]>>p.camera[10];
        else if(k=="upDirection")s>>p.camera[4]>>p.camera[5]>>p.camera[6];
        else if(k=="speed")s>>p.speed;
        else if(k=="min_dist")s>>p.minDist;
        else if(k=="ao_eps")s>>p.aoEps;
        else if(k=="ao_strength")s>>p.aoStrength;
        else if(k=="glow_strength")s>>p.glow;
        else if(k=="dist_to_color")s>>p.distColor;
        else if(k=="iters")s>>p.iters;
        else if(k=="color_iters")s>>p.colorIters;
        else if(k=="max_steps")s>>p.maxSteps;
        else if(k=="julia")s>>p.julia;
        else if(k.size()==4 && k.compare(0,3,"par")==0 && k[3]>='0'&&k[3]<='9'){
            auto &v=p.par[k[3]-'0'];s>>v.x>>v.y>>v.z;
        }
    }
    p.iters=std::clamp(p.iters,1,500);p.colorIters=std::clamp(p.colorIters,1,500);p.maxSteps=std::clamp(p.maxSteps,1,4096);
    p.speed=std::max(1e-9f,std::abs(p.speed));p.minDist=std::max(1e-9f,p.minDist);
    orthonormalize(p.camera);std::memcpy(p.reference,p.camera,sizeof(p.camera));return p;
}
inline void rotate(double m[16],double yaw,double pitch) {
    const float qy[4]={0,float(std::sin(yaw*.5)),0,float(std::cos(yaw*.5))};
    const float qx[4]={float(std::sin(pitch*.5)),0,0,float(std::cos(pitch*.5))};
    const float zero[3]={};double tmp[16],out[16];
    VRMath::compose(m,qy,zero,1,tmp);VRMath::compose(tmp,qx,zero,1,out);std::memcpy(m,out,sizeof(out));orthonormalize(m);
}
inline void roll(double m[16],double angle){const double c=std::cos(angle),s=std::sin(angle);for(int i=0;i<3;i++){double r=m[i],u=m[i+4];m[i]=c*r+s*u;m[i+4]=-s*r+c*u;}orthonormalize(m);}
inline V4 column(const double *m){return {float(m[0]),float(m[1]),float(m[2]),0};}
inline FrameUBO frame(const Preset &s,const double eye[16],const double head[16],V4 f,int w,int h,double worldScale,bool srgb,float seconds,bool adaptive) {
    FrameUBO o{};o.basisR=column(eye);o.basisU=column(eye+4);o.basisF=column(eye+8);o.origin=column(eye+12);
    o.frustum=f;o.viewportData={float(w),float(h),s.speed,seconds};
    std::memcpy(o.par,s.par,sizeof(o.par));
    double l[3];for(int i=0;i<3;i++)l[i]=head[12+i]+worldScale*(-.25*head[i]-.25*head[4+i]+.30*head[8+i]);
    o.lightPositionPower={float(l[0]),float(l[1]),float(l[2]),0};o.lightDirection=column(head+8);
    o.controls0={s.minDist,s.aoEps,s.aoStrength,s.glow};
    o.controls1={s.distColor,std::max((f.y-f.x)/w,(f.w-f.z)/h),float(std::max(1e-8,worldScale*.00005)),0};
    o.counts={s.iters,s.colorIters,s.maxSteps,s.julia};o.flags={adaptive?1:0,srgb?1:0,0,0};return o;
}
}
