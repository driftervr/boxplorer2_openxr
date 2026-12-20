#version 450
#define ST_OPENXR
#define ST_NONE
layout(std140, set=0, binding=0) uniform FrameData {
  vec4 basisR, basisU, basisF, origin;
  vec4 frustum; // left, right, down, up tangents
  vec4 viewportData; // width, height, speed, time
  vec3 par[10]; // array stride 16
  vec4 lightPositionPower;
  vec4 lightDirection;
  vec4 controls0; // min_dist, ao_eps, ao_strength, glow_strength
  vec4 controls1; // dist_to_color, pixel_angle, min_epsilon, reserved
  ivec4 counts; // iters, color_iters, max_steps, julia
  ivec4 flags; // adaptive, outputIsSRGB, unused, unused
  vec4 hudEye,hudR,hudU,hudF,hudRect;
  ivec4 hudState;
  uvec4 hudText[54],hudFont[214];
  vec4 fovea,post; ivec4 postFlags; uvec4 unusedMask; uvec4 preview[648];
  vec4 prevR,prevU,prevF,prevOrigin,prevFrustum,temporal;
} frame;
#define par frame.par
float speed = frame.viewportData.z;
float time = frame.viewportData.w;
float xres = frame.viewportData.x;
float yres = frame.viewportData.y;
vec3 iLightPos = frame.lightPositionPower.xyz;
float iLightPower = frame.lightPositionPower.w;
vec3 iLightDir = frame.lightDirection.xyz;
float min_dist = frame.controls0.x;
float ao_eps = frame.controls0.y;
float ao_strength = frame.controls0.z;
float glow_strength = frame.controls0.w;
float dist_to_color = frame.controls1.x;
float vr_pixel_angle = frame.controls1.y;
float vr_min_epsilon = frame.controls1.z;
int iters = frame.counts.x;
int color_iters = frame.counts.y;
int max_steps = frame.counts.z;
bool julia = (frame.counts.w!=0);
int vr_adaptive = frame.flags.x;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
// The legacy shader emits display-encoded RGB (as in V5). In an sRGB
// attachment the hardware performs the encoding, so decode once here.
vec3 srgbDecode(vec3 c) {
  c=clamp(c,0.0,1.0);
  return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),c));
}
void emitColor(vec3 c) { outColor=vec4(clamp(c,0.0,1.0),1.0); }
vec3 eye, dir;
float zoom;
const float detail=1.0;

void initRay() {
  eye=frame.origin.xyz;
  // Vulkan framebuffer y points down. uv.y=0 is top, so use U -> D.
  vec2 sampleUV=uv+frame.temporal.xy/frame.viewportData.xy;
  float x=mix(frame.frustum.x,frame.frustum.y,sampleUV.x);
  float y=mix(frame.frustum.w,frame.frustum.z,sampleUV.y);
  dir=frame.basisR.xyz*x+frame.basisU.xyz*y+frame.basisF.xyz;
  zoom=0.5*(frame.frustum.y-frame.frustum.x);
}
bool setup_ray(vec3 e,vec3 r,out vec3 eo,out vec3 ro) {eo=e;ro=normalize(r);return true;}
void write_pixel(vec3 ray,float distance,vec3 col) {emitColor(col);outColor.a=-1.;}





void write_pixel(vec3 ray,float distance,vec4 col){write_pixel(ray,distance,col.rgb);}

#define PI 3.141592653589793

// Fuzzy Field by eiffie (https://www.shadertoy.com/view/Md2Gzh)
// License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License.
// just trying to find a use for the new DoF renderer






vec2 size = vec2(xres, yres);

//const float focalDistance=1.5,aperature=0.01,fudgeFactor=0.9;
#define aperature par[1].x //{min=.001 max=0.5 step=.001}
#define focalDistance par[1].y  //{min=0 max=5 step=.01}
#define fudgeFactor par[2].y //{min=.001 max=1 step=.001}

#define TAO 6.283
// i got these from knighty and/or darkbeam
void Rotate(inout vec2 v,float angle) {v=cos(angle)*v+sin(angle)*vec2(v.y,-v.x);}
void Kaleido(inout vec2 v,float power){Rotate(v,floor(.5+atan(v.x,-v.y)*power/TAO)*TAO/power);}
float linstep(float a, float b, float t){return clamp((t-a)/(b-a),0.,1.);}

float rand(vec2 co){// implementation found at: lumina.sourceforge.net/Tutorials/Noise.html
  return fract(sin(dot(co*0.123,vec2(12.9898,78.233))) * 43758.5453);
}

float DE(vec3 z0)
{//a field of fuzzies
  vec4 z = vec4(z0,1.0);z.y=-z.y;//oops upsidedown
  float r=length(z.xz);
  z.xyz+=sin(vec3(z.z,length(z.xz)*0.5+(z.z+z.x)*0.5,z.x))*0.25;
  z.xz=abs(mod(z.xz,3.08)-1.54)-0.77;
  float d=max(abs(z.y)-1.0,length(z.xz+vec2(sin(z.y*3.14159)*0.04)))-0.015*clamp(1.5-abs(z.y),0.0,1.0);
  z.xyz+=sin(z.zxy*25.0)*0.01;
  z.y+=1.0;
  z*=3.0;
  Kaleido(z.xy,8.0);
  Kaleido(z.zy,8.0);
  d=min(d,(max(abs(z.y)-1.0,length(z.xz+vec2(sin(z.y*3.14159)*0.04)))-0.01*clamp(1.0-abs(z.y),0.0,1.0))*0.333);
  z.y+=1.0;
  z*=3.0;
  Kaleido(z.xy,8.0);
  Kaleido(z.zy,8.0);
  d=min(d,(max(abs(z.y)-1.0,length(z.xz+vec2(sin(z.y*3.14159)*0.04)))-0.01*clamp(1.0-abs(z.y),0.0,1.0))*0.111);
  return d;
}
vec3 mcol;
float CE(vec3 z0){mcol+=vec3(0.7)+sin(z0*10.0)*0.05;return DE(z0);}

float pixelSize;
float CircleOfConfusion(float t){//calculates the radius of the circle of confusion at length t
  return abs(focalDistance-t)*aperature+pixelSize*(1.0+t);
}
mat3 lookat(vec3 fw,vec3 up){
  fw=normalize(fw);vec3 rt=normalize(cross(fw,normalize(up)));return mat3(rt,cross(rt,fw),fw);
}

float de_for_host(vec3 p) { return DE(p); }

void legacyMain() {
  pixelSize=1.0/size.y;
  vec3 ro=vec3(time*0.7+cos(time),0.5+sin(time*0.7)*0.5,time+sin(time));
  vec3 rd=lookat(vec3(1.0,1.7-ro.y*0.75,0.7),vec3(0.0,1.0,0.0))*normalize(vec3((2.0*gl_FragCoord.xy-size.xy)/size.y,1.0));
  vec3 L=normalize(ro+vec3(0.5,2.5,0.5));
  if (!setup_ray(eye, dir, ro, rd)) {  // boxplorify view
    return;
  }
  vec4 col=vec4(0.0);//color accumulator
  float t=0.0;//distance traveled
  for(int i=1;i<48;i++){//march loop
    if(col.w>0.9 || t>20.0)continue;//bail if we hit a surface or go out of bounds
    float rCoC=CircleOfConfusion(t);//calc the radius of CoC
    float d=DE(ro)+0.5*rCoC;
    if(d<rCoC){//if we are inside add its contribution
      vec3 p=ro-rd*abs(d-rCoC);//back up to border of CoC
      mcol=vec3(0.0);//clear the color trap, collecting color samples with normal deltas
      vec2 v=vec2(rCoC*0.5,0.0);//use normal deltas based on CoC radius
      vec3 N=normalize(vec3(-CE(p-v.xyy)+CE(p+v.xyy),-CE(p-v.yxy)+CE(p+v.yxy),-CE(p-v.yyx)+CE(p+v.yyx)));
      vec3 scol=mcol*0.1666*(0.7+0.3*dot(N,L));
      scol+=pow(max(0.0,dot(reflect(rd,N),L)),8.0)*vec3(1.0,0.5,0.0);
      float alpha=fudgeFactor*(1.0-col.w)*linstep(-rCoC,rCoC,-d)/max(1.0,t);//calculate the mix like cloud density
      col+=vec4(scol*alpha,alpha);//blend in the new color
    }
    d=abs(fudgeFactor*d*(0.8+0.2*rand(gl_FragCoord.xy*vec2(i))));//add in noise to reduce banding and create fuzz
    ro+=d*rd;//march
    t+=d;
  }//mix in background color
  vec3 scol=mix(vec3(0.025,0.1,0.05)+rd*0.025,vec3(0.1,0.2,0.3)+rd*0.1,smoothstep(-0.1,0.1,rd.y));
  col.rgb+=scol*(1.0-clamp(col.w,0.0,1.0));

  //outColor = vec4(clamp(col.rgb,0.0,1.0),1.0);
  write_pixel(dir, t, clamp(col.rgb, 0.0, 1.0));  // boxplorify write
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();outColor.a=-1.;}
