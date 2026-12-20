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
} frame;
#define par frame.par
#define speed frame.viewportData.z
#define time frame.viewportData.w
#define xres frame.viewportData.x
#define yres frame.viewportData.y
#define iLightPos frame.lightPositionPower.xyz
#define iLightPower frame.lightPositionPower.w
#define iLightDir frame.lightDirection.xyz
#define min_dist frame.controls0.x
#define ao_eps frame.controls0.y
#define ao_strength frame.controls0.z
#define glow_strength frame.controls0.w
#define dist_to_color frame.controls1.x
#define vr_pixel_angle frame.controls1.y
#define vr_min_epsilon frame.controls1.z
#define iters frame.counts.x
#define color_iters frame.counts.y
#define max_steps frame.counts.z
#define julia (frame.counts.w!=0)
#define vr_adaptive frame.flags.x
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
  float x=mix(frame.frustum.x,frame.frustum.y,uv.x);
  float y=mix(frame.frustum.w,frame.frustum.z,uv.y);
  dir=frame.basisR.xyz*x+frame.basisU.xyz*y+frame.basisF.xyz;
  zoom=0.5*(frame.frustum.y-frame.frustum.x);
}
bool setup_ray(vec3 e,vec3 r,out vec3 eo,out vec3 ro) {eo=e;ro=normalize(r);return true;}
void write_pixel(vec3 ray,float distance,vec3 col) {emitColor(col);outColor.a=log2(1.0+max(0.,distance)/max(frame.post.x,1e-10));}



