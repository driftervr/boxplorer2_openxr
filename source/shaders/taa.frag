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
layout(set=0,binding=3) uniform sampler2D historyColor;
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
void main(){
 ivec2 size=textureSize(sourceColor,0),px=clamp(ivec2(gl_FragCoord.xy),ivec2(0),size-1);vec4 cur=texelFetch(sourceColor,px,0);outColor=cur;
 if(frame.temporal.z>.5||cur.a<0.||cur.a>=40.||isnan(cur.a)||isinf(cur.a))return;
 vec2 rayUV=(vec2(px)+.5+frame.temporal.xy)/vec2(size);
 vec3 ray=normalize(frame.basisF.xyz+frame.basisR.xyz*mix(frame.frustum.x,frame.frustum.y,rayUV.x)+frame.basisU.xyz*mix(frame.frustum.w,frame.frustum.z,rayUV.y));
 float dist=(exp2(cur.a)-1.)*max(frame.post.x,1e-10);vec3 rel=frame.prevOrigin.xyz+ray*dist;float z=dot(rel,frame.prevF.xyz);if(z<=1e-12)return;
 vec2 t=vec2(dot(rel,frame.prevR.xyz),dot(rel,frame.prevU.xyz))/z;vec2 p=vec2((t.x-frame.prevFrustum.x)/(frame.prevFrustum.y-frame.prevFrustum.x),(frame.prevFrustum.w-t.y)/(frame.prevFrustum.w-frame.prevFrustum.z));
 if(any(isnan(p))||any(isinf(p))||any(lessThan(p,vec2(0)))||any(greaterThanEqual(p,vec2(1))))return;
 float expected=log2(1.+length(rel)/max(frame.prevOrigin.w,1e-10));float hd=texelFetch(historyColor,clamp(ivec2(p*vec2(size)),ivec2(0),size-1),0).a;if(hd<0.||abs(hd-expected)>.05)return;
 vec3 lo=cur.rgb,hi=cur.rgb;for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){vec3 c=texelFetch(sourceColor,clamp(px+ivec2(x,y),ivec2(0),size-1),0).rgb;lo=min(lo,c);hi=max(hi,c);}
 vec3 hist=clamp(texture(historyColor,p).rgb,lo,hi);float movement=length((p-uv)*vec2(size));float weight=mix(.82,.15,smoothstep(.5,8.,movement));outColor.rgb=mix(cur.rgb,hist,weight);
}
