#pragma once
#include "scene.h"
#include <limits>
namespace Distance {
struct Vec { double x,y,z; double norm2()const{return x*x+y*y+z*z;} };
inline double fold(double x,double size){return 2.*VRMath::clamp(x,-size,size)-x;}
inline double invalid(){return std::numeric_limits<double>::quiet_NaN();}
inline double mandelbox(const Scene::Preset& s,Vec p){
    const auto* a=s.par; const double scale=a[0].y, minrad=VRMath::clamp(a[0].x,1e-9,1.); const double angle=a[4].x;
    if(std::abs(scale)<1e-12)return invalid();
    const Vec seed=s.julia?Vec{a[1].x,a[1].y,a[1].z}:p;const double seedW=s.julia?a[0].z:1.;double w=1.;
    Vec u{a[3].x,a[3].y,a[3].z};double n=std::sqrt(u.norm2());if(angle!=0. && n<1e-12)return invalid();if(n>0){u.x/=n;u.y/=n;u.z/=n;}
    const double co=std::cos(angle),si=std::sin(angle);
    for(int i=0;i<s.iters;i++){
        if(angle!=0.){double dot=u.x*p.x+u.y*p.y+u.z*p.z;Vec cross{u.y*p.z-u.z*p.y,u.z*p.x-u.x*p.z,u.x*p.y-u.y*p.x};p={co*p.x+(1-co)*dot*u.x-si*cross.x,co*p.y+(1-co)*dot*u.y-si*cross.y,co*p.z+(1-co)*dot*u.z-si*cross.z};}
        p={fold(p.x,1.),fold(p.y,1.),fold(p.z,1.)};double r2=p.norm2();double k=VRMath::clamp(std::max(minrad/std::max(r2,1e-300),minrad),0.,1.);
        double q=k*scale/minrad; p={p.x*q+seed.x,p.y*q+seed.y,p.z*q+seed.z};w=w*k*std::abs(scale)/minrad+seedW;
        if(!std::isfinite(w)||!std::isfinite(p.norm2()))return invalid();
    }
    if(std::abs(w)<1e-20)return invalid();
    return ((std::sqrt(p.norm2())-std::abs(scale-1.))/w-std::pow(std::abs(scale),1.-s.iters))*a[8].z;
}
inline double reflectoids(const Scene::Preset& s,Vec p){
    const auto* a=s.par;double factor=1.;if(a[1].x<0||a[1].y<0||a[2].y<0||a[8].y<0)return invalid();
    for(int i=0;i<s.iters;i++){
        p={fold(p.x,a[1].y),fold(p.y,a[1].x),fold(p.z,a[2].y)};double r2=p.norm2();if(r2<1e-30)return invalid();double k=std::max(double(a[0].y)/r2,1.);factor*=k;p={p.x*k+a[2].x,p.y*k+a[3].y,p.z*k+a[3].x};if(!std::isfinite(factor)||!std::isfinite(p.norm2()))return invalid();
    }
    p.x-=a[4].y;p.y-=a[4].x;p.z-=a[5].y;double xy=std::hypot(p.x,p.y),r=a[9].y;double rxy=(r>0?1.:r<0?-1.:0.)*(xy-std::abs(r));
    if(!std::isfinite(a[8].x)||std::abs(a[8].x)>1000)return invalid();
    for(int i=0;i<int(a[8].x);i++)p.z=fold(p.z,a[8].y);
    double thickness=a[5].x,den=std::sqrt(p.norm2()+std::abs(thickness));if(den<1e-30)return invalid();return a[9].x*std::max(rxy,-(xy*p.z-thickness)/den)/std::abs(factor)-a[0].x;
}
inline double signedSample(const Scene::Preset& s,int scene,const double* pos){Vec p{pos[0],pos[1],pos[2]};return scene?reflectoids(s,p):mandelbox(s,p);}
inline double sample(const Scene::Preset& s,int scene,const double* pos){return std::abs(signedSample(s,scene,pos));}
struct Scale {
    double value=.02,base=.02,reference=0.,distance=0.,speed=0.,referenceMultiplier=1.;bool enabled=true,geometryRebase=false;
    void reset(double s){value=base=s;reference=distance=speed=0.;geometryRebase=false;}
    void geometryChanged(){geometryRebase=true;}
    void calibrate(){base=value;reference=0.;}
    double update(double d,double dt,double eyeOffsetPerUnit=0.){
        // Changes to the DE formula (iteration count) are not camera motion.
        // On the first fresh DE, keep the current world scale if it keeps both
        // eyes near the central pose; shrink only when the new surface is too close.
        if(geometryRebase){
            if(!enabled)geometryRebase=false;
            else if(!std::isfinite(d)||d<0)return value;
            geometryRebase=false;
            if(enabled){
                const double safeDistance=std::max(1e-10,d);
                if(eyeOffsetPerUnit>0.)value=std::clamp(std::min(value,.5*safeDistance/eyeOffsetPerUnit),1e-9,1000.);
                base=value/referenceMultiplier;reference=distance=safeDistance;speed=6.*safeDistance;
                return value;
            }
        }
        if(std::isfinite(d)&&d>=0){distance=std::max(1e-10,d);if(reference<=0){reference=distance;speed=6.*distance;}}
        double target=base*referenceMultiplier*(enabled&&reference>0?VRMath::clamp(distance/reference,1e-6,1e6):1.);
        value=VRMath::smoothScale(value,VRMath::clamp(target,1e-9,1000.),dt);return value;}
    double movement(double presetSpeed) const {return enabled&&reference>0?speed*value/base:presetSpeed*60.*value/base;}
};
}
