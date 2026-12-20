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

//by @paulofalcao, https://www.shadertoy.com/view/Xdj3Dt

float iGlobalTime = time;
vec2 iResolution = vec2(xres, yres);

float t=iGlobalTime;
vec2 iRes=iResolution.xy;

float stime=sin(t);
float ctime=cos(t);

float inObj(in vec3 p){
  float oP=length(p);
  p.x=sin(p.x)+stime;
  p.z=sin(p.z)+ctime;
  return float(min(length(p)-1.5-sin(oP-t*4.0),p.y+3.0));
}

void legacyMain(){
  vec2 iRes=vec2(iRes);
  vec2 vPos=-1.0+2.0*gl_FragCoord.xy/iRes;

  float zf=cos(t*0.2)*0.4+0.6;
  vec3 vuv=vec3(stime,1,0);
  vec3 vrp=vec3(sin(t*0.7)*10.0,0,cos(t*0.9)*10.0)*zf; 
  vec3 prp=vec3((sin(t*0.7)*20.0+20.0)*zf,stime*4.0+4.0+3.0,(cos(t*0.6)*20.0+14.0)*zf)+vrp;

  vec3 vpn=normalize(vrp-prp);
  vec3 u=normalize(cross(vuv,vpn));
  vec3 v=cross(vpn,u);
  vec3 scrCoord=vpn+vPos.x*u*iRes.x/iRes.y+vPos.y*v;
  vec3 scp=normalize(scrCoord);

  if (!setup_ray(eye, dir, prp, scp)) return;

  const vec3 e = vec3(0.1,0,0);
  const float maxd=80.0;

  float s=0.1;
  vec3 c,p,n;

#define FL -2.5
#define CL 3.5
  float f=-(prp.y-CL)/scp.y;
  if (f>0.0)
    p=prp+scp*f;
  else f=maxd;

  vec3 outc=vec3(0,0,0);

  float far=0.0;
  for (int ref=0;ref<=1;ref++){
    if (ref>0){
      scp=reflect(scp,n);
      prp=p;
      s=0.1;f=0.1;
    }
    for(int i=0;i<32;i++){
      f+=s;
      p=prp+scp*f;
      s=inObj(p);
      if (abs(s)<.01||f>maxd||p.y>CL||(ref>0&&i>16)) break;
    }
   
    if (f<maxd&&p.y<CL){
      if(p.y<FL){  // draw tile
        if (fract(p.x/4.0)>.5)
          if (fract(p.z/4.0)>.5)
            c=vec3(0,0,0);
          else
            c=vec3(1,1,1);
        else
          if (fract(p.z/4.0)>.5)
            c=vec3(1,1,1);
          else
            c=vec3(0,0,0);
        c=c*max(inObj(vec3(p.x,p.y+1.0,p.z)),0.5);
        n=vec3(0,1,0);
      } else {  // draw blob
        float d=length(p);
        c=vec3((sin(d*.25-t*4.0)+1.0)/2.0,
               (stime+1.0)/2.0,
               (sin(d-t*4.0)+1.0)/2.0);
        n=normalize(
          vec3(s-inObj(p-e.xyy),
               s-inObj(p-e.yxy),
               s-inObj(p-e.yyx)));
      }
      float b=dot(n,normalize(prp-p));
      if (ref==0) {
        outc=((b+0.2)*c+pow(b,54.0))*0.7;
        far=1.0-f*.01;
	    } else {
		    if (prp.y>FL+.1) outc+=(b+0.2)*c*0.3;
	    }
    }
    else break;
  }
  write_pixel(dir, far, outc*far);
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();outColor.a=-1.;}
