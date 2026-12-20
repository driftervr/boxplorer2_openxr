#version 450
#if !defined(AER_USE_CACHE) && !defined(AER_NO_CACHE)
#define AER_NO_CACHE 1
#endif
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


layout(set=0,binding=1) uniform sampler2D warpSourceColor;
vec2 oldProject(vec3 v){
    float z=dot(v,frame.prevF.xyz);
    if(z<=1e-6)return vec2(-2.);
    vec2 tangent=vec2(dot(v,frame.prevR.xyz),dot(v,frame.prevU.xyz))/z;
    return vec2((tangent.x-frame.prevFrustum.x)/(frame.prevFrustum.y-frame.prevFrustum.x),
        (frame.prevFrustum.w-tangent.y)/(frame.prevFrustum.w-frame.prevFrustum.z))-frame.fovea.xy;
}
vec3 oldRay(vec2 p){
    p+=frame.fovea.xy; // previous fresh ray jitter in UV units
    return normalize(frame.prevF.xyz+frame.prevR.xyz*mix(frame.prevFrustum.x,frame.prevFrustum.y,p.x)
        +frame.prevU.xyz*mix(frame.prevFrustum.w,frame.prevFrustum.z,p.y));
}
float decodeRadius(float encoded){
    // Avoid cancellation near zero and reject invalid depths in the caller.
    float xx=encoded*.69314718056;
    return encoded<.001?xx*(1.+.5*xx):exp2(encoded)-1.;
}
bool validDepth(float encoded){return encoded>=0.&&encoded<32.;}
// Filter only coherent depths: do not interpolate across silhouettes or misses.
// A full 2x2 footprint must be inside the actual source image.
// Cache only within this fragment, for the immutable source texture.
struct AerDepthFootprint { bool valid; ivec2 cell; vec4 radii; };
bool coherentRadius(vec2 p,float tolerance,out float radial,out bool sky,inout AerDepthFootprint cached){
    ivec2 dims=textureSize(warpSourceColor,0);
    vec2 samplePos=p*vec2(dims)-.5;
    ivec2 ip=ivec2(floor(samplePos));
    radial=0.; sky=false;
    if(any(lessThan(ip,ivec2(0)))||any(greaterThanEqual(ip+1,dims)))return false;
    vec4 rad;
#if !defined(AER_LEGACY_FETCH) && !defined(AER_NO_CACHE)
    if(cached.valid&&all(equal(cached.cell,ip))) rad=cached.radii;
    else
#endif
    {
    vec4 enc=vec4(texelFetch(warpSourceColor,ip,0).a,texelFetch(warpSourceColor,ip+ivec2(1,0),0).a,
        texelFetch(warpSourceColor,ip+ivec2(0,1),0).a,texelFetch(warpSourceColor,ip+ivec2(1,1),0).a);
    if(all(lessThan(enc,vec4(0.)))){sky=true;return true;}
    if(!validDepth(enc.x)||!validDepth(enc.y)||!validDepth(enc.z)||!validDepth(enc.w))return false;
    rad=vec4(decodeRadius(enc.x),decodeRadius(enc.y),decodeRadius(enc.z),decodeRadius(enc.w));
#if !defined(AER_LEGACY_FETCH) && !defined(AER_NO_CACHE)
        cached.valid=true; cached.cell=ip; cached.radii=rad;
#endif
    }
    float low=min(min(rad.x,rad.y),min(rad.z,rad.w)),high=max(max(rad.x,rad.y),max(rad.z,rad.w));
    if(low<=.000001||high-low>max(.00002,tolerance*low))return false;
    vec2 fracPos=fract(samplePos);
    radial=mix(mix(rad.x,rad.y,fracPos.x),mix(rad.z,rad.w,fracPos.x),fracPos.y);
    return true;
}
bool reproject(out vec4 rgba){
    bool strictMode=frame.temporal.z>1.5;
    vec3 currentRay=normalize(dir);
    vec3 delta=frame.prevOrigin.xyz; // in previous VR-scale units
    float displacement=length(delta);
    float oldScale=frame.prevOrigin.w;
    float tolerance=strictMode?.025:.06;
    float maxParallax=strictMode?.025:.075;
    vec2 dims=vec2(textureSize(warpSourceColor,0));
    vec2 rotUV=oldProject(currentRay),p=rotUV;
    float radial=0.,initialRadius=0.;bool sky=false;
    AerDepthFootprint cached=AerDepthFootprint(false,ivec2(0),vec4(0.));
    if(!coherentRadius(p,tolerance,radial,sky,cached))return false;
    // No reliable geometry in a miss. Only trust it if translation is negligible.
    if(sky){
        if(sky)return false;
        rgba=vec4(texture(warpSourceColor,p).rgb,-1.);return true;
    }
    initialRadius=radial;
    if(displacement>maxParallax*radial)return false;
    float travel=radial;
    // Rotation is exact for static, view-independent radiance; translation needs a depth solve.
    if(displacement>1e-6){
        for(int iter=0;iter<3;iter++){
#ifdef AER_LEGACY_FETCH
            if(!coherentRadius(p,tolerance,radial,sky,cached)||sky)return false;
#else
            // Iteration zero already has the validated rotUV footprint above.
            if(iter!=0&&(!coherentRadius(p,tolerance,radial,sky,cached)||sky))return false;
#endif
            if(abs(radial-initialRadius)>max(.00002,tolerance*initialRadius))return false;
            float bdot=dot(delta,currentRay);
            float discriminant=bdot*bdot+radial*radial-dot(delta,delta);
            if(discriminant<=0.)return false;
            travel=-bdot+sqrt(discriminant);
            if(travel<=0.)return false;
            vec2 nextUV=oldProject(delta+travel*currentRay);
            if(length(nextUV-rotUV)>.08)return false;
            p=nextUV;
        }
        // Test the final candidate in current view instead of accepting an unconverged warp.
        if(!coherentRadius(p,tolerance,radial,sky,cached)||sky)return false;
        if(abs(radial-initialRadius)>max(.00002,tolerance*initialRadius))return false;
        vec3 fromCurrent=oldRay(p)*radial-delta;
        float forward=dot(fromCurrent,currentRay);
        if(forward<=0.)return false;
        float zNow=dot(fromCurrent,frame.basisF.xyz);
        if(zNow<=1e-6)return false;
        vec2 tangent=vec2(dot(fromCurrent,frame.basisR.xyz),dot(fromCurrent,frame.basisU.xyz))/zNow;
        vec2 currentUV=vec2((tangent.x-frame.frustum.x)/(frame.frustum.y-frame.frustum.x),
            (frame.frustum.w-tangent.y)/(frame.frustum.w-frame.frustum.z));
        if(length((currentUV-uv)*dims-frame.temporal.xy)>(strictMode?.55:1.0))return false;
        travel=forward;

    }
    rgba=vec4(texture(warpSourceColor,p).rgb,log2(1.+travel*oldScale/max(frame.post.x,1e-10)));
    return true;
}
#ifdef AER_PIXEL_STATS
layout(set=0,binding=9,std430) buffer AerPixelStats { uint counts[2]; } aerStats;
void countAerPixel(bool repair){
    // Deterministic spatial hash, approximately 1/64 of fragment invocations.
    uvec2 p=uvec2(gl_FragCoord.xy);
    uint h=p.x*0x9e3779b9u+p.y*0x85ebca6bu;
    h=(h^(h>>16))*0x7feb352du;h=(h^(h>>15))*0x846ca68bu;h^=h>>16;
    if((h&63u)==0u){if(repair)atomicAdd(aerStats.counts[1],1u);else atomicAdd(aerStats.counts[0],1u);}
}
#endif
void main(){
    initRay();
    vec4 rgba;
    bool accepted=reproject(rgba);
#ifdef AER_PIXEL_STATS
    countAerPixel(!accepted);
#endif
    if(accepted){outColor=rgba;return;}
    // No old-image clamping and no rotation-only fallback for rejected translation.
    outColor=vec4(0,0,0,-1);
    legacyMain();
}

