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
  vec2 sampleUV=uv+frame.temporal.xy/frame.viewportData.xy;
  float x=mix(frame.frustum.x,frame.frustum.y,sampleUV.x);
  float y=mix(frame.frustum.w,frame.frustum.z,sampleUV.y);
  dir=frame.basisR.xyz*x+frame.basisU.xyz*y+frame.basisF.xyz;
  zoom=0.5*(frame.frustum.y-frame.frustum.x);
}
bool setup_ray(vec3 e,vec3 r,out vec3 eo,out vec3 ro) {eo=e;ro=normalize(r);return true;}
void write_pixel(vec3 ray,float distance,vec3 col) {emitColor(col);outColor.a=log2(1.0+max(0.,distance)/max(frame.post.x,1e-10));}




// Created by inigo quilez - iq/2013
// License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License.
//
// I can't recall where I learnt about this fractal.
//
// Coloring and fake occlusions are done by orbit trapping, as usual (unless somebody has invented
// something new in the last 4 years that i'm unaware of, that is)
//
// From: https://www.shadertoy.com/view/4ds3zn



                      // {min=1 max=1000} Number of fractal iterations.
                            // {min=1 max=1000} Number of fractal iterations.

vec2      iResolution = vec2(xres, yres);     // viewport resolution (in pixels)
float     iGlobalTime = time;     // shader playback time (in seconds)

                    
#define ss par[0].x  // {min=.1 max=2.0 step=.001}

float de( vec3 p ) {
  float scale = 1.0;  
  for( int i=0; i<iters; i++ ) {
    p = -1.0 + 2.0*fract(0.5*p+0.5);
    float r2 = dot(p,p);      
    float k = max(ss/r2,0.1);
    p     *= k;
    scale *= k;
  }
  return 0.25*abs(p.y)/scale;
}

float de_for_host(vec3 p) { return de(p); }

vec4 trap( vec3 p ) {
  vec4 orb = vec4(1000.0);  
  for( int i=0; i<color_iters; i++ ) {
    p = -1.0 + 2.0*fract(0.5*p+0.5);
    float r2 = dot(p,p);    
    orb = min( orb, vec4(abs(p),r2) );  
    float k = max(ss/r2,0.1);
    p     *= k;
  }
  return orb;
}

float trace( in vec3 ro, in vec3 rd, out bool hit ) {
  hit=false;
  float maxd = 100.0;
  float m_zoom = zoom * .5 / xres;
  float precis = 0.0001;
    float h = 0.0;
  float t = 0.0;
    for( int i=0; i<200; i++ ) {
      h = de( ro+rd*t );
    if( abs(h)<precis||t>maxd ) {hit=abs(h)<precis&&t<=maxd;break;}
        t += h;
      precis = m_zoom * t;
    }

    if( t>maxd ) t=-1.0;
    return t;
}

vec3 calcNormal( in vec3 pos ) {
  vec3 eps = vec3(.0001,0.0,0.0);
  vec3 nor;
  nor.x = de(pos+eps.xyy) - de(pos-eps.xyy);
  nor.y = de(pos+eps.yxy) - de(pos-eps.yxy);
  nor.z = de(pos+eps.yyx) - de(pos-eps.yyx);
  return normalize(nor);
}

void legacyMain(void) {
  vec3 ro;
  vec3 rd;
  if (!setup_ray(eye, dir, ro, rd)) {  // boxplorify view
    return;
  }

    // trace  
  vec3 col = vec3(0.0);
  bool hit=false;
  float t = trace( ro, rd, hit );
  if( t>0.0 ) {
    vec3 pos = ro + t*rd;
    vec4 tra = trap( pos );
    vec3 nor = calcNormal( pos );
    
    // lighting
    vec3  light1 = vec3(  0.577, 0.577, -0.577 );
    vec3  light2 = vec3( -0.707, 0.000,  0.707 );
    float key = clamp( dot( light1, nor ), 0.0, 1.0 );
    float bac = clamp( 0.2 + 0.8*dot( light2, nor ), 0.0, 1.0 );
    float amb = (0.7+0.3*nor.y);
    float ao = pow( clamp(tra.w*2.0,0.0,1.0), 1.2 );

    vec3 brdf  = 1.0*vec3(0.40,0.40,0.40)*amb*ao;
    brdf += 1.0*vec3(1.00,1.00,1.00)*key*ao;
    brdf += 1.0*vec3(0.40,0.40,0.40)*bac*ao;

    // material   
    vec3 rgb = vec3(tra.yzx);
    rgb = mix( rgb, vec3(1.0,0.80,0.2), clamp(6.0*tra.x,0.0,1.0) );
    rgb = mix( rgb, vec3(1.0,0.55,0.0), pow(clamp(1.0-2.0*tra.y,0.0,1.0),8.0) );

    // color
    col = rgb*brdf*exp(-0.2*t);
  }

  col = sqrt(col);
  
  col = mix( col, smoothstep( 0.0, 1.0, col ), 0.25 );
  
  write_pixel(dir, t, col);  // boxplorify write
  if(!hit||!(t>0.)||isnan(t)||isinf(t))outColor.a=-1.;
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();}
