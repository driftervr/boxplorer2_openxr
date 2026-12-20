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

// Vulkan/OpenXR adaptation, Boxplorer2 V12.3.5. Original license retained.
// From https://www.shadertoy.com/view/Xs2GDK

// License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License.

//Based on https://www.shadertoy.com/view/4ds3zn by IQ



vec2 iResolution = vec2(xres, yres);
vec3 iMouse = vec3(0., 0., 0.);
float iGlobalTime = time;

vec4 ot; 

//vec3 C =  //vec3(1.05);
 //vec3(.7,.9,1.41);
#define CVector  par[2]
float igt = iGlobalTime;
float kzoom=1.2;

float map( vec3 p )
{
  float dr = 1.0;
  
  ot = vec4(1000.0); 
  float r2;
  vec3 C = (abs(CVector));
  
  for( int i=0; i<iters; i++ )
  {
    r2 = max(dot(p, p),1e-12);
    if(r2>100.) break;

    ot = min( ot, vec4(abs(p),r2) );

    //Kali formula 
    p= abs(p)/r2-C; 

    dr= dr/r2;  // _not_ /length(p)
  } 
  return .1*(abs(p.x)+abs(p.y))*length(p)/dr;
  //return .15*length(p.xz)*length(p.xy)/dr;
  //return .125*sqrt(r2)*log(r2)/dr;
  //return .1*length(p)/dr;
}

//float de_for_host(vec3 p) { return map(p); }
const float maxd = 20.;

float trace( in vec3 ro, in vec3 rd, out bool hit )
{
  float precis = 0.001;
      
  float h=precis*2.0;
  float t = 0.0;
  for( int i=0; i<max_steps; i++ )
  {
    if( t>maxd || h<precis*(.1+t)) break;

    t += h;
    h = map( ro+rd*t );
  }

  hit=t<=maxd && h<precis*(.1+t) && !isnan(t) && !isinf(t);
  return t;
}

vec3 calcNormal( in vec3 pos )
{
  vec3  eps = vec3(.0001,0.0,0.0);
  vec3 nor;
  nor.x = map(pos+eps.xyy) - map(pos-eps.xyy);
  nor.y = map(pos+eps.yxy) - map(pos-eps.yxy);
  nor.z = map(pos+eps.yyx) - map(pos-eps.yyx);
  return normalize(nor);
}

void legacyMain(void)
{
  vec2 p = -1.0 + 2.0*gl_FragCoord.xy / iResolution.xy;
  p.x *= iResolution.x/iResolution.y;

  vec2 m = vec2(-0.5)*6.28;
  if( iMouse.z>0.0 )m = (iMouse.xy/iResolution.xy-.5)*6.28;
  m+=.5*vec2(cos(0.15*igt),cos(0.09*igt))+.3;      
  
    // camera

  vec3 ta = vec3(0.,.2*sin(0.12*igt),0.);
  vec3 ro = ta- kzoom*vec3( cos(m.x)*cos(m.y), sin(m.y), sin(m.x)*cos(m.y));
  
  vec3 cw = normalize(ta-ro);
  vec3 cp = vec3(0.,1.,0.0);
  vec3 cu = normalize(cross(cw,cp));
  vec3 cv = normalize(cross(cu,cw));
  vec3 rd = normalize( p.x*cu + p.y*cv + 2.0*cw );

  if (!setup_ray(eye, dir, ro, rd)) {  // boxplorify view
    return;
  }

  // trace  
  vec3 col = vec3(0.8,0.8,1.);
  bool hit=false;
  float t = trace( ro, rd, hit );
  if( t<=maxd ) {
    vec3 pos = ro + t*rd;
    vec3 nor = calcNormal( pos );
    
    // lighting
    vec3 light1 = vec3(  0.577, 0.577, -0.577 );
    vec3 light2 = vec3( -0.707, -0.707,0.0  );
    float key = clamp( dot( light1, nor ), 0.0, 1.0 );
    float bac = clamp( 0.2 + 0.8*dot( light2, nor ), 0.0, 1.0 );
    float amb = (0.7+0.3*nor.y);
    float ao = pow( clamp(ot.w*2.0,0.2,1.0), 1.2 );   
    vec3 brdf = vec3(ao)*(.4*amb+key+.2*bac);

    // material   
    vec3 rgb = vec3(1.0);
    
    rgb =(0.4*abs(sin(2.5+(vec3(.5*ot.w,ot.y*ot.y,2.-5.*ot.w))))+1.6*sin(vec3(-0.2,-0.6,0.8)+0.+ot.x*18.))*.85 + .15;
    rgb.gbr=mix(rgb,rgb.bgr+vec3(0.3,0.1,-.2),0.5+.5*sin(8.5*ot.w));

    // color
    col = mix(vec3(0.8,0.8,1.),rgb*brdf,exp(-0.08*t));
  }

  write_pixel(dir, t, col); if(!hit)outColor.a=-1.;  // boxplorify write
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();}
