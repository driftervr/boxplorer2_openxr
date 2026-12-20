#version 450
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
layout(set=0,binding=1) uniform sampler2D sourceColor;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
// Reverse reprojection: current ray -> previous source coordinates.
vec2 projectOld(vec3 v){
 float z=dot(v,frame.prevF.xyz);
 if(z<=1e-6)return vec2(-2.);
 vec2 t=vec2(dot(v,frame.prevR.xyz),dot(v,frame.prevU.xyz))/z;
 return vec2((t.x-frame.prevFrustum.x)/(frame.prevFrustum.y-frame.prevFrustum.x),(frame.prevFrustum.w-t.y)/(frame.prevFrustum.w-frame.prevFrustum.z));
}
bool inside(vec2 p){return all(greaterThanEqual(p,vec2(0.)))&&all(lessThanEqual(p,vec2(1.)));}
float depthAt(vec2 p){ivec2 sz=textureSize(sourceColor,0);return texelFetch(sourceColor,clamp(ivec2(p*vec2(sz)),ivec2(0),sz-1),0).a;}
void main(){
 vec3 ray=normalize(frame.basisF.xyz+frame.basisR.xyz*mix(frame.frustum.x,frame.frustum.y,uv.x)+frame.basisU.xyz*mix(frame.frustum.w,frame.frustum.z,uv.y));
 vec2 rot=projectOld(ray), p=rot;
 vec3 delta=frame.prevOrigin.xyz; // current minus source camera, in old VR-scale units
 // Locally constant radial depth approximation; avoid unstable foreground/background jumps.
 if(frame.temporal.w>0.5&&inside(rot)&&length(delta)>1e-6){
  float first=depthAt(rot);bool ok=first>=0.&&first<32.;
  for(int i=0;i<2&&ok;i++){
   float d=depthAt(p);if(!(d>=0.&&d<32.)||abs(d-first)>.20){ok=false;break;}
   float x=d*.69314718;float r=d<.001?x*(1.+.5*x):exp2(d)-1.;
   if(r<max(.002,4.*length(delta))){ok=false;break;}
   float b=dot(delta,ray),disc=b*b+r*r-dot(delta,delta);
   if(disc<=0.){ok=false;break;}
   float t=-b+sqrt(disc);if(t<=0.){ok=false;break;}
   vec2 next=projectOld(delta+t*ray);
   if(!inside(next)||length(next-rot)>.08){ok=false;break;}p=next;
  }
  if(!ok)p=rot;
 }
 // No invented disoccluded geometry; clamp exposed edges for this short probe.
 vec3 c=clamp(texture(sourceColor,clamp(p,vec2(0.),vec2(1.))).rgb,0.,1.);
 if(frame.flags.y!=0)c=mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(vec3(.04045),c));
 outColor=vec4(c,1.);
}
