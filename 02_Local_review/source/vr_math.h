#pragma once
#include <cmath>
#include <array>
#include <string_view>

namespace VRMath {
// Camera basis in Boxplorer is (+right,+up,+ahead); XR uses -Z forward.
// Convert pose with S R S, S=diag(1,1,-1), then apply navigation basis B.
inline void compose(const double base[16], const float q[4], const float p[3],
                    double unitsPerMetre, double out[16]) {
  const double n=std::sqrt(double(q[0])*q[0]+double(q[1])*q[1]+double(q[2])*q[2]+double(q[3])*q[3]);
  const double x=n>0?q[0]/n:0, y=n>0?q[1]/n:0, z=n>0?q[2]/n:0, w=n>0?q[3]/n:1;
  // Columns of S R S (not a view inverse; rays are transformed to world).
  const double r[3][3]={{1-2*(y*y+z*z), 2*(x*y+z*w), -2*(x*z-y*w)},
                      {2*(x*y-z*w),1-2*(x*x+z*z),-2*(y*z+x*w)},
                      {-2*(x*z+y*w),-2*(y*z-x*w),1-2*(x*x+y*y)}};
  for(int c=0;c<3;++c) {
    for(int i=0;i<3;++i) out[4*c+i]=base[i]*r[c][0]+base[4+i]*r[c][1]+base[8+i]*r[c][2];
    out[4*c+3]=0;
  }
  for(int i=0;i<3;++i) out[12+i]=base[12+i]+unitsPerMetre*(base[i]*p[0]+base[4+i]*p[1]-base[8+i]*p[2]);
  out[15]=1;
}
inline void adjustEyeBaseline(double eye[16],const double head[16],double factor){for(int i=0;i<3;++i)eye[12+i]=head[12+i]+factor*(eye[12+i]-head[12+i]);}
// Crop each signed tangent about the optical forward axis. Full resolution is retained.
inline float cropFovAngle(float angle,double fraction){return fraction>=1. ? angle : float(std::atan(std::tan(double(angle))*std::fmin(1.,std::fmax(.70,fraction))));}
inline double trackingScale(double scale,double ipd){return scale*ipd;}
struct Projection { float sx, ox, sy, oy; };
inline Projection projection(float l,float r,float d,float u) {
  return {(r-l)*.5f,(r+l)*.5f,(u-d)*.5f,(u+d)*.5f};
}
// Crop projection to a rectangle in normalized full-eye coordinates.
inline Projection subProjection(float l,float r,float d,float u,float x0,float y0,float x1,float y1) {
  return projection(l+(r-l)*x0,l+(r-l)*x1,d+(u-d)*y0,d+(u-d)*y1);
}
inline double clamp(double x,double lo,double hi) {return x<lo?lo:(x>hi?hi:x);}
// Separate authored geometric vertical from the initial camera orientation.
// Reflectoids' tube follows Z; categories with a terrain/architecture use Y.
// Other abstract/fractal scenes retain their authored reference pending verification.
inline std::array<double,3> worldUp(std::string_view key,int category,const double reference[16]){
  if(key=="reflectoids")return {0.,0.,1.};
  if(category==2||category==3)return {0.,1.,0.};
  return {reference[4],reference[5],reference[6]};
}
// Up is the selected world vertical (not a universal world Y axis).
// Keep heading projected onto that plane; if nearly vertical, use preset forward.
inline void levelHorizon(double base[16],const double reference[16]) {
  double up[3]={reference[4],reference[5],reference[6]};
  auto dot3=[](const double *a,const double *b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
  auto normalize3=[&](double *a){double n=std::sqrt(dot3(a,a));if(!(n>1e-8)||!std::isfinite(n))return false;for(int i=0;i<3;++i)a[i]/=n;return true;};
  if(!normalize3(up)){up[0]=0;up[1]=1;up[2]=0;}
  double f[3]={base[8],base[9],base[10]};
  auto flatten=[&](){double d=dot3(f,up);for(int i=0;i<3;++i)f[i]-=d*up[i];return normalize3(f);};
  if(!flatten()){for(int i=0;i<3;++i)f[i]=reference[8+i];if(!flatten()){f[0]=std::abs(up[0])<.9?1:0;f[1]=std::abs(up[0])<.9?0:1;f[2]=0;flatten();}}
  double r[3]={up[1]*f[2]-up[2]*f[1],up[2]*f[0]-up[0]*f[2],up[0]*f[1]-up[1]*f[0]};normalize3(r);
  for(int i=0;i<3;++i){base[i]=r[i];base[4+i]=up[i];base[8+i]=f[i];}
  base[3]=base[7]=base[11]=0.;base[15]=1.;
}
// Preserve V5's 2*step/90ms repeat rate, but integrate continuously per frame.
inline float continuousParam(float value,float step,int direction,int previous,double dt) {
  if(!direction)return value;
  const double increment=2.*(std::isfinite(step)&&step>0.?step:.001f);
  const double amount=increment*(direction!=previous?1.:clamp(dt,0.,.1)/.09);
  const double next=double(value)+direction*amount;
  return std::isfinite(next)&&std::abs(next)<1e30?float(next):value;
}
inline double smoothScale(double current,double target,double dt) {
  if(!(current>0 && target>0)) return target;
  // Logarithmic interpolation, with a bounded rate to avoid rapid size changes.
  const double delta=clamp(std::log(target/current),-2.0,2.0);
  return current*std::exp(delta*(1-std::exp(-clamp(dt,0.,.1)*5.)));
}
inline void anchorScale(double base[16],const float p[3],double oldScale,double newScale) {
  for(int i=0;i<3;++i) base[12+i]+=(oldScale-newScale)*(base[i]*p[0]+base[4+i]*p[1]-base[8+i]*p[2]);
}
// Foveal patch bounding box, circular in tangent-angle space. Pixel rounding
// changes only the outer radius by at most one pixel.
struct FovealRect {int x,y,w,h;};
inline FovealRect fovealRect(float l,float r,float d,float u,int w,int h,float radiusFraction=.55f){
  const double halfX=(r-l)*.5,halfY=(u-d)*.5;
  const double radius=clamp(radiusFraction,.2,.9)*(halfX<halfY?halfX:halfY);
  const double cx=clamp(0.,l+radius,r-radius),cy=clamp(0.,d+radius,u-radius);
  int x0=int(std::floor((cx-radius-l)/(r-l)*w)),x1=int(std::ceil((cx+radius-l)/(r-l)*w));
  int y0=int(std::floor((cy-radius-d)/(u-d)*h)),y1=int(std::ceil((cy+radius-d)/(u-d)*h));
  x0=int(clamp(x0,0,w-1));x1=int(clamp(x1,x0+1,w));
  y0=int(clamp(y0,0,h-1));y1=int(clamp(y1,y0+1,h));return {x0,y0,x1-x0,y1-y0};
}
// Enclose all four eye-frustum corner directions in a common head-space
// pinhole image; no hardcoded IPD/FOV or assumptions of parallel displays.
inline bool includeMonoFrustum(const float headQ[4],const float eyeQ[4],float l,float r,float d,float u,double &halfX,double &halfY){
  const double id[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};const float p[3]={};
  double head[16],eye[16];compose(id,headQ,p,1.,head);compose(id,eyeQ,p,1.,eye);
  for(int j=0;j<4;++j){
    const double x=j&1?r:l,y=j&2?u:d;double ex=0.,ey=0.,ez=0.;
    for(int i=0;i<3;++i){const double v=eye[i]*x+eye[4+i]*y+eye[8+i];ex+=v*head[i];ey+=v*head[4+i];ez+=v*head[8+i];}
    if(ez<=.05 || !std::isfinite(ez))return false;
    const double ax=std::abs(ex/ez),ay=std::abs(ey/ez);if(ax>halfX)halfX=ax;if(ay>halfY)halfY=ay;
  }
  return true;
}
// Project a head-relative rectangle into an eye. For mono the rectangle is
// directional (at infinity); for screen it is at a finite physical distance.
// Outputs homogeneous clip coordinates in BL, BR, TR, TL order.
inline bool presentationQuad(const float headQ[4],const float headP[3],
    const float eyeQ[4],const float eyeP[3],float l,float r,float d,float u,
    double halfX,double halfY,double distance,bool mono,float out[16]) {
  const double id[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  double head[16],eye[16];compose(id,headQ,headP,1.,head);compose(id,eyeQ,eyeP,1.,eye);
  for(int j=0;j<4;++j){
    const double x=(j==0||j==3)?-halfX:halfX,y=j<2?-halfY:halfY;
    double ex=0.,ey=0.,ez=0.;
    for(int i=0;i<3;++i){
      const double v=(mono?0.:head[12+i]-eye[12+i])+head[i]*x+head[4+i]*y+head[8+i]*distance;
      ex+=v*eye[i];ey+=v*eye[4+i];ez+=v*eye[8+i];
    }
    if(ez<=.001 || !std::isfinite(ez))return false;
    out[4*j]=float((2.*ex-(r+l)*ez)/(r-l));out[4*j+1]=float((2.*ey-(u+d)*ez)/(u-d));
    out[4*j+2]=0.;out[4*j+3]=float(ez);
  }
  return true;
}
// Conservative sphere tracing along the intended movement (not just endpoint
// overlap). If the estimator is invalid, stop rather than guessing a safe step.
// A small escape step is allowed from inside the safety margin only when the
// estimated distance increases. At most six GPU queries per movement frame.
template<class Distance>
inline double sweepFraction(const double delta[3],double radius,Distance sample){
  const double len=std::sqrt(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
  if(!std::isfinite(len)||len<=0.)return 0.;
  if(!(radius>0.))return 0.;
  double d=sample(0.),t=0.;
  if(!std::isfinite(d)||d<0.)return 0.;
  for(int i=0;i<5 && t<1.;++i){
    const bool escape=d<=radius;
    const double safe=escape?(radius*.15):(.45*(d-radius));
    if(safe<=len*1e-8)break;
    const double next=clamp(t+safe/len,t,1.);
    if(next<=t)break;
    const double nd=sample(next);
    if(!std::isfinite(nd)||nd<0.)break;
    if(escape ? nd<=d : nd<radius)break;
    t=next;d=nd;
  }
  return t;
}

}
