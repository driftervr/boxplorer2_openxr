#pragma once
#include <algorithm>
#include <cmath>
#include <array>
namespace Perf {
// Presentation-only averages; never feed them into the dynamic resolution controller.
struct HudTiming {
 std::array<double,6> values{},sum{}; unsigned count=0; bool valid=false;
 void add(const std::array<double,6>& sample){for(double v:sample)if(!std::isfinite(v)||v<0.)return;for(size_t i=0;i<sum.size();++i)sum[i]+=sample[i];++count;}
 void publish(){valid=count!=0;if(valid)for(size_t i=0;i<sum.size();++i)values[i]=sum[i]/count;sum.fill(0.);count=0;}
};
// OpenXR predictedDisplayPeriod in nanoseconds. This is the application cadence,
// not necessarily the physical panel refresh. Debounce sustained changes.
struct Cadence {
 double hz=0.,candidate=0.; int count=0;
 bool valid()const{return hz>0.;}
 void reset(){hz=candidate=0.;count=0;}
 bool sample(long long ns){
   if(ns<=0){candidate=0.;count=0;return false;}
   const double value=1e9/double(ns);
   if(value<29.99||value>240.01){candidate=0.;count=0;return false;}
   if(valid()&&std::abs(value-hz)<=hz*.015){candidate=0.;count=0;return false;}
   if(!count||std::abs(value-candidate)>candidate*.015){candidate=value;count=1;return false;}
   candidate+=(value-candidate)/double(++count);
   if(count<8)return false;
   hz=std::clamp(candidate,30.,240.);candidate=0.;count=0;return true;
 }
};
struct Dynamic { double elapsed=0,avg=0; int samples=0; bool enabled=false; double ceiling=1.,interval=.65,low=.70,high=.92;
 void reset(){elapsed=avg=0;samples=0;}
 bool update(double gpuMs,double dt,double hz,double& scale,double floor=.25,double cap=2.){if(!enabled||gpuMs<=0||!std::isfinite(gpuMs))return false;
   elapsed+=std::clamp(dt,0.,.1);avg=samples?avg*.88+gpuMs*.12:gpuMs;++samples;
   if(elapsed<interval||samples<8)return false;elapsed=0;
   double budget=1000./std::max(30.,hz),old=scale;
   if(avg>budget*high)scale-=.05;else if(avg<budget*low)scale+=.05;
   scale=std::clamp(scale,floor,std::max(floor,std::min(cap,ceiling)));return std::abs(old-scale)>1e-7;
 }
};
inline double crop(double radius){return std::clamp(radius,.2,.9);}
}
