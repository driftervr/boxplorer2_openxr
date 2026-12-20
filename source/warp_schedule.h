#pragma once
#include <cmath>
#include <algorithm>
#include <string>
#include <array>
namespace Warp {
// Geometry shared by ordinary foveal raymarching and the repair pass.
struct Crop {float left,top,width,height;};
inline Crop fovealCrop(float l,float r,float d,float u,double radius){
    const double sx=r-l,sy=u-d,half=std::min(sx,sy)*.5*radius;
    const double cx=std::clamp(-l/sx,half/sx,1.-half/sx),cy=std::clamp(u/sy,half/sy,1.-half/sy);
    return {float(cx-half/sx),float(cy-half/sy),float(2*half/sx),float(2*half/sy)};
}
inline bool sameLayout(bool oldF,double oldR,double oldP,double oldS,bool f,double r,double p,double s){
    return oldF==f&&oldS==s&&(!f||(oldR==r&&oldP==p));
}
// If dynamic resolution changes after a submission, never publish that frame as a new history.
inline bool scaleChanged(double rendered,double next){return std::abs(rendered-next)>1e-7;}
enum Mode { Off=0, Stereo=1, Alternate=2 };
// Bit 0/1 = fresh left/right. Never reuse a frame more than one display interval.
inline unsigned freshMask(Mode mode, unsigned long long frame, bool left, bool right) {
    if(mode==Off || !left || !right || frame==0) return 3;
    if(mode==Stereo) return (frame&1)?0:3;
    return (frame&1)?1:2;
}
// Per-shader limits apply only to depth repair. They never bypass geometry/layout checks.
struct Limits {double rotationDeg=5., translation=.12, scaleChange=.05, agePeriods=1.6; bool adaptiveTranslation=false; double screenShift=.12, translationCap=2.;};
inline Limits defaults(const std::string& key){
    if(key=="reflectoids")return {5.,.04,.05,1.6,false,.06,2.};
    if(key=="pkleinian"||key=="pkleinian2"||key=="pkleinian_menger2")return {5.,.22,.20,1.6,true,.12,2.};
    if(key=="mandelbulb"||key=="spentfuelrods")return {5.,.20,.15,2.2,true,.12,2.};
    return {};
}
inline Limits strictLimits(Limits v){return {std::min(v.rotationDeg,5.),std::min(v.translation,.045),std::min(v.scaleChange,.05),std::min(v.agePeriods,1.6)};}
enum Reject : unsigned { Missing=1u, Geometry=2u, Layout=4u, Age=8u, Rotation=16u, Translation=32u, Scale=64u, Invalid=128u, Stale=256u, Frustum=512u };
inline constexpr std::array<const char*,10> reasonNames={"missing","geometry","layout","age","rotation","translation","scale","invalid","stale","frustum"};
inline unsigned reject(double age,double period,double basisDot,double deltaScaled,double scaleRatio,Limits v){
    if(!std::isfinite(age)||!std::isfinite(period)||!std::isfinite(basisDot)||!std::isfinite(deltaScaled)||!std::isfinite(scaleRatio)||period<=0||age<=0||deltaScaled<0||scaleRatio<=0)return Invalid;
    unsigned mask=0;
    if(age>std::min(.045,period*v.agePeriods))mask|=Age;
    // Preserve the exact old threshold at 5 degrees.
    const double minDot=v.rotationDeg==5.?.9961947:std::cos(v.rotationDeg*3.14159265358979323846/180.);
    if(basisDot<minDot)mask|=Rotation;
    if(deltaScaled>v.translation)mask|=Translation;
    if(scaleRatio<1.-v.scaleChange||scaleRatio>1.+v.scaleChange)mask|=Scale;
    return mask;
}
// A CPU eligibility heuristic, not a visibility test. Distances are conservative
// proxies from the head DE, in units of the source VR scale. The GPU still
// verifies every candidate and raymarches rejected pixels.
inline double adaptiveLimit(Limits v,double oldDepth,double newDepth,double l,double r,double d,double u){
    if(!v.adaptiveTranslation||!std::isfinite(oldDepth)||!std::isfinite(newDepth)||oldDepth<=0||newDepth<=0||!std::isfinite(l)||!std::isfinite(r)||!std::isfinite(d)||!std::isfinite(u)||r<=l||u<=d)return v.translation;
    const double span=std::min(r-l,u-d), tangent=std::max({std::abs(l),std::abs(r),std::abs(d),std::abs(u)});
    // Approximate edge-aware displacement delta/(depth-delta)*factor/span.
    // Solve for delta; never relax beyond the explicit hard cap.
    const double q=v.screenShift*span/std::sqrt(1.+tangent*tangent);
    if(!std::isfinite(q)||q<=0)return v.translation;
    const double limit=std::min(oldDepth,newDepth)*q/(1.+q);
    if(!std::isfinite(limit))return v.translation;
    return std::max(v.translation,std::min(v.translationCap,limit));
}
inline bool eligible(double age,double period,double basisDot,double deltaScaled,double scaleRatio){return !reject(age,period,basisDot,deltaScaled,scaleRatio,{});}
struct RejectionStats {
    unsigned long long attempts=0, accepted=0, rejected=0, legacyAccepted=0, recovered=0, fixedAccepted=0, adaptiveRecovered=0, adaptiveSamples=0; double limitSum=0., limitMax=0.;
    std::array<unsigned long long,reasonNames.size()> reasons{}, legacyReasons{};
    void addAdaptive(unsigned actual,unsigned legacy,unsigned fixed,double limit){
        add(actual,legacy);if(!fixed)++fixedAccepted;if(!actual&&fixed)++adaptiveRecovered;
        if(std::isfinite(limit)&&limit>0){++adaptiveSamples;limitSum+=limit;limitMax=std::max(limitMax,limit);}
    }
    void add(unsigned actual,unsigned legacy){++attempts;if(actual)++rejected;else ++accepted;if(!legacy)++legacyAccepted;if(!actual&&legacy)++recovered;for(unsigned i=0;i<reasons.size();++i){if(actual&(1u<<i))++reasons[i];if(legacy&(1u<<i))++legacyReasons[i];}}
};
// Ray/sphere intersection, in units of the previous VR scale. Used by GLSL.
inline double rayDistance(double b,double delta2,double radius) {
    double disc=b*b+radius*radius-delta2;
    return disc>=0 ? -b+std::sqrt(disc) : -1;
}
}
