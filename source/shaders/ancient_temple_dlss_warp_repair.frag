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
// "Ancient Temple" by Kali

// Made in "messy coder" mode, sorry! :D
// I will clean up and comment later...

// @var title Ancient Temple
// @var author Kali
// @var license CC BY-NC-SA 3.0
// @var url https://www.shadertoy.com/view/XslGWf

// @var headSize 0.008
// @var eyePos -0.0011595160 1.5994246 -5.0102816
// @var vec3 lightdir 0 -0.3 -1
// @var vec3 colamb .9 .85 1 color
// @var vec3 coldiff 1. .9 .9 color
// @var vec3 colspec 1 .9 .5 color
// @var vec3 ptx 0.5 1. 0.5 dir


vec2 iResolution = vec2(xres, yres);
vec3 iMouse = vec3(0.);
float iGlobalTime = time;



const float ddetail=.00002;
const float Scale=2.;

#define lightdirVector par[1]
#define colambColor par[2]
#define coldiffColor par[3]
#define colspecColor par[4]
#define ptxVector par[5]

float ot=0.;
float det=0.;

float hitfloor=0.;
float surfaceT=-1.;

float de(vec3 pos) {
	hitfloor=0.;
	vec3 p=pos;
	p.xz=abs(.5-mod(pos.xz,1.))+.01;
	float DEfactor=1.;
	ot=1000.;
	for (int i=0; i<iters; i++) {
		p = abs(p)-vec3(0.,2.,0.);  
		float r2 = dot(p, p);
		ot = min(ot,abs(length(p)));
		float sc=Scale/clamp(r2,0.4,1.);
		p*=sc; 
		DEfactor*=sc;
		p = p - ptxVector;
	}
	float fl=pos.y-3.013;
	float d=min(fl,length(p)/DEfactor-.0005);
	d=min(d,-pos.y+3.9);
	if (abs(d-fl)<.0001) hitfloor=1.;
	return d;
}

vec3 normal(vec3 p) {
	vec3 e = vec3(0.0,det,0.0);
	
	return normalize(vec3(
			de(p+e.yxx)-de(p-e.yxx),
			de(p+e.xyx)-de(p-e.xyx),
			de(p+e.xxy)-de(p-e.xxy)
			)
		);	
}

float shadow(vec3 pos, vec3 sdir) {
		float totalDist =2.0*det, sh=1.;
 		for (int steps=0; steps<30; steps++) {
			if (totalDist<1.) {
				vec3 p = pos - totalDist * sdir;
				float dist = de(p)*1.5;
				if (dist < ddetail)  sh=0.;
				totalDist += max(0.05,dist);
			}
		}
		return max(0.,sh);	
}

float calcAO( const vec3 pos, const vec3 nor ) {
	float aodet=ddetail*80.;
	float totao = 0.0;
    float sca = 10.0;
    for( int aoi=0; aoi<5; aoi++ ) {
        float hr = aodet + aodet*float(aoi*aoi);
        vec3 aopos =  nor * hr + pos;
        float dd = de( aopos );
        totao += -(dd-hr)*sca;
        sca *= 0.75;
    }
    return clamp( 1.0 - 5.0*totao, 0.0, 1.0 );
}

float kset(vec3 p) {
	p=abs(.5-fract(p*20.));
	float es, l=es=0.;
	for (int i=0;i<13;i++) {
		float pl=l;
		l=length(p);
		p=abs(p)/dot(p,p)-.5;
		es+=exp(-1./abs(l-pl));
	}
	return es;	
}

vec3 light(in vec3 p, in vec3 dir) {
	float hf=hitfloor;
	vec3 n=normal(p);
	float sh=min(1.,shadow(p, lightdirVector)+hf);
	//float sh=1.;
	float ao=calcAO(p,n);
	float diff=max(0.,dot(lightdirVector,-n))*sh*1.3;
	float amb=max(0.2,dot(dir,-n))*.4;
	vec3 r = reflect(lightdirVector,n);
	float spec=pow(max(0.,dot(dir,-r))*sh,10.)*(.5+ao*.5);
	float k=kset(p)*.18; 
	vec3 col=mix(vec3(k*1.1,k*k*1.3,k*k*k),vec3(k),.45)*2.;
	col=col*ao*(amb*colambColor+diff*coldiffColor)+spec*colspecColor*.7;	
	return col;
}


vec3 raymarch(in vec3 ro, in vec3 rd, out float total) {
	float t=iGlobalTime;
	float fog,glow,d=1., totdist=glow=fog=0.;
	vec3 p, col=vec3(0.);
	float ref=0.;
	float steps=0.;
	for (int i=0; i<min(max_steps,130); i++) {
		if (d>det && totdist<3.5) {
			p=ro+totdist*rd;
			d=de(p);
			det=ddetail*(1.+totdist*55.);
			totdist+=d; 
			glow+=max(0.,.02-d)*exp(-totdist);
			steps++;
		}
	}
	//glow/=steps;
	float l=pow(max(0.,dot(normalize(-rd),normalize(lightdirVector))),10.);
	vec3 backg=vec3(.8,.85,1.)*.25*(2.-l)+vec3(1.,.9,.65)*l*.4;
	float hf=hitfloor;
	if (d<det) {
        if(totdist>=0. && totdist<3.5)surfaceT=length(p-ro);
		col=light(p-det*rd*1.5, rd); 
		if (hf>0.5) col*=vec3(1.,.85,.8)*.6;
		col*=min(1.2,.5+totdist*totdist*1.5);
		col = mix(col, backg, 1.0-exp(-1.3*pow(totdist,1.3)));
	} else { 
		col=backg;
	}
	col+=glow*vec3(1.,.9,.8)*.34;
	col+=vec3(1,.8,.6)*pow(l,3.)*.5;
  total = totdist;
	return col; 
}

vec3 getSceneColor( in vec3 ro, in vec3 rd ) {
	vec3 eyeoff = vec3(0.0, 3.21-1.78, 0.0);
  float total;
	vec3 color=raymarch(ro+eyeoff,rd, total);
	
	//col*=length(clamp((.6-pow(abs(uv2),vec2(3.))),vec2(0.),vec2(1.)));
	color*=vec3(1.,.94,.87);
	color=pow(max(color,vec3(0.)),vec3(1.2));
	color=mix(vec3(length(color)),color,.85)*.95;
	
	return color;
}

void legacyMain(void) {
  vec3 ro, rd;
  float total;
  if (!setup_ray(eye, dir, ro, rd)) return;
	vec3 color=raymarch(ro, rd, total); 
	color*=vec3(1.,.94,.87);
	color=pow(max(color,vec3(0.)),vec3(1.2));
	color=mix(vec3(length(color)),color,.85)*.95;
  write_pixel(dir, surfaceT, color); if(surfaceT<0.)outColor.a=-1.;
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

