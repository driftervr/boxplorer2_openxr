#version 450
#extension GL_GOOGLE_include_directive : require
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
layout(set=0,binding=1) uniform sampler2D inputImage;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#define FSR_EASU_F 1
AF4 FsrEasuRF(AF2 p){return textureGather(inputImage,p,0);}
AF4 FsrEasuGF(AF2 p){return textureGather(inputImage,p,1);}
AF4 FsrEasuBF(AF2 p){return textureGather(inputImage,p,2);}
#include "ffx_fsr1.h"
void main(){vec2 size=vec2(textureSize(inputImage,0));uvec4 c0,c1,c2,c3;FsrEasuCon(c0,c1,c2,c3,size.x,size.y,size.x,size.y,frame.hudEye.w,frame.hudR.w);vec3 c;FsrEasuF(c,uvec2(gl_FragCoord.xy),c0,c1,c2,c3);outColor=vec4(clamp(c,0.,1.),1.);}
