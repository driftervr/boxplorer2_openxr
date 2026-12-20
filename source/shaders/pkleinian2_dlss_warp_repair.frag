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




// "Pseudo Kleinian" shader by knighty. Based on mandelbox shader by Rrrola.
// Original formula by Theli-at. Actally "reverse ingeneered" from his MB3D param files. Thanks theli :)
// - http://www.fractalforums.com/mandelbulb-3d/mandelbulb-3d-parameters-list/msg28870/#msg28870

/* Controls: numbers are the keys. x <=> left/right arrows. y <=> up/down arrows.
		Size of the box folding cell:   vec3(par[1].y,par[1].x,par[2].y)
		Size of inversion sphere:       par[0].y //Well it is redundant with the previous but I think it's convenient
		Julia seed:                     vec3(par[2].x,par[3].y,par[3].x)
		Translation of the basic shape: vec3(par[4].y,par[4].x,par[5].y)
		Chage a little the basic shape: par[5].x
		A small value added to the DE:  par[0].x
		Color parameter:                vec3(par[6].y,par[6].x,par[7].y)
		Blend with 0 trap:              par[7].x
	Have fun!
*/

#define DIST_MULTIPLIER par[9].x // {min=.001 max=1 step=.001}
#define DE_EPS 0.0001 //par[9].y
#define MAX_DIST 10.0

// Camera position and direction.


// Interactive parameters.
                     

              
                                                              
                                                                                
                                                        
                                                                   
                      // How is background mixed with the surface color after max_steps.

                    

                                                       
                                                                    
                      // Maximum raymarching steps.

// Colors. Can be negative or >1 for interestiong effects.
vec3 backgroundColor = vec3(0.07, 0.06, 0.16),
  surfaceColor1 = vec3(0.95, 0.64, 0.1),
  surfaceColor2 = vec3(0.89, 0.95, 0.75),
  surfaceColor3 = vec3(0.55, 0.06, 0.03),
  specularColor = vec3(1.0, 0.8, 0.4),
  glowColor = vec3(0.03, 0.4, 0.4),
  aoColor = vec3(0, 0, 0);

//Fuctions to call.
#define d d_PKlein//d_PZshape //
#define color color_PKlein//color_0//

// Compute the distance from `pos` to the PKlein basic shape.
float d_PZshape(vec3 p) {
   float rxy=sign(par[9].y)*(length(p.xy)-abs(par[9].y));
#define TThickness par[5].x
#define Zmult par[8].y
#define Ziter int(par[8].x)
   for(int i=0; i<Ziter; i++) p.z=2.*clamp(p.z, -Zmult, Zmult)-p.z;
   return max(rxy,abs(length(p.xy)*p.z-TThickness) / sqrt(dot(p,p)+abs(TThickness)));
}

// Compute the distance from `pos` to the PKlein.
float d_PKlein(vec3 p) {
   //Just scale=1 Julia box
	float r2=dot(p,p);
	float DEfactor=1.;
#define CSize vec3(par[1].y,par[1].x,par[2].y)
#define Size par[0].y
#define C vec3(par[2].x,par[3].y,par[3].x)
#define Offset vec3(par[4].y,par[4].x,par[5].y)
#define DEoffset par[0].x
	for(int i=0;i<iters /*&& r2<1000000.0*/;i++){
		//Box folding
		p=2.*clamp(p, -CSize, CSize)-p;
		//Inversion
		r2=dot(p,p);
		float k=max(Size/r2,1.);
		p*=k;DEfactor*=k;
		//julia seed
		p+=C;
		//r2=dot(p,p);
	}
	//Call basic shape and scale its DE
	//Ok... not perfect because the inversion transformation is tricky
	//but works Ok with this shape (maybe because of the "tube" along Z-axis
	//You may need to adjust DIST_MULTIPLIER (par[9].x) especialy with non zero Julia seed
	return (DIST_MULTIPLIER*d_PZshape(p-Offset)/DEfactor-DEoffset);
}

// Compute the color.
vec3 color_PKlein(vec3 p) {
   //Just scale=1 Julia box
	float r2=dot(p,p);
	float DEfactor=1.;
	vec4  col=vec4(0.0);
	float rmin=r2;
/*#define CSize vec3(par[1].y,par[1].x,par[2].y)
#define Size par[0].y
#define C vec3(par[2].x,par[3].y,par[3].x)
#define Offset vec3(par[4].y,par[4].x,par[5].y)
#define DEoffset par[0].x*/
	for(int i=0;i<iters /*&& r2<1000000.0*/;i++){
		//Box folding
		vec3 p1=2.*clamp(p, -CSize, CSize)-p;
		col.xyz+=abs(p-p1);//vec3(notEqual(p,p1));
		p=p1;
		//Inversion
		r2=dot(p,p);
		float k=max(Size/r2,1.);col.w+=abs(k-1.);
		p*=k;DEfactor*=k;
		//julia seed
		p+=C;
		r2=dot(p,p);
		rmin=min(rmin,r2);
	}
	//rmin=min(1.,r2);
	return mix(vec3(sqrt(rmin)),(0.5+0.5*sin(col.z*vec3(par[6].y,par[6].x,par[7].y))),par[7].x);//vec3(sqrt(rmin));//*col.xyz/(iters+1.);
}
// Compute the color at `pos`. I'm too lazy to do a good one!
vec3 color_0(vec3 pos) {
	return vec3(0.7,0.6,0.4);
}

float normal_eps = 0.00001;

// Compute the normal at `pos`.
// `d_pos` is the previously computed distance at `pos` (for forward differences).
vec3 normal(vec3 pos, float d_pos) {
  vec4 Eps = vec4(0, normal_eps, 2.0*normal_eps, 3.0*normal_eps);
  return normalize(vec3(
  // 2-tap forward differences, error = O(eps)
//    -d_pos+d(pos+Eps.yxx),
//    -d_pos+d(pos+Eps.xyx),
//    -d_pos+d(pos+Eps.xxy)

  // 3-tap central differences, error = O(eps^2)
    -d(pos-Eps.yxx)+d(pos+Eps.yxx),
    -d(pos-Eps.xyx)+d(pos+Eps.xyx),
    -d(pos-Eps.xxy)+d(pos+Eps.xxy)

  // 4-tap forward differences, error = O(eps^3)
//    -2.0*d(pos-Eps.yxx)-3.0*d_pos+6.0*d(pos+Eps.yxx)-d(pos+Eps.zxx),
//    -2.0*d(pos-Eps.xyx)-3.0*d_pos+6.0*d(pos+Eps.xyx)-d(pos+Eps.xzx),
//    -2.0*d(pos-Eps.xxy)-3.0*d_pos+6.0*d(pos+Eps.xxy)-d(pos+Eps.xxz)

  // 5-tap central differences, error = O(eps^4)
//    d(pos-Eps.zxx)-8.0*d(pos-Eps.yxx)+8.0*d(pos+Eps.yxx)-d(pos+Eps.zxx),
//    d(pos-Eps.xzx)-8.0*d(pos-Eps.xyx)+8.0*d(pos+Eps.xyx)-d(pos+Eps.xzx),
//    d(pos-Eps.xxz)-8.0*d(pos-Eps.xxy)+8.0*d(pos+Eps.xxy)-d(pos+Eps.xxz)
  ));
}


// Blinn-Phong shading model with rim lighting (diffuse light bleeding to the other side).
// `normal`, `view` and `light` should be normalized.
vec3 blinn_phong(vec3 normal, vec3 view, vec3 light, vec3 diffuseColor) {
  vec3 halfLV = normalize(light + view);
  float spe = pow(max( dot(normal, halfLV), 0.0 ), 32.0);
  float dif = dot(normal, light) * 0.5 + 0.75;
  return dif*diffuseColor + spe*specularColor;
}


// FAKE Ambient occlusion approximation.
// uses current distance estimate as first dist. the size of AO is independent from distance from eye
float ambient_occlusion(vec3 p, vec3 n, float DistAtp, float side) {
  float ao_ed=DistAtp*ao_eps/min_dist;//Dividing by min_dist makes the AO effect independent from changing min_dist
  float ao = 1.0, w = ao_strength/ao_ed;//ps;
  float dist = 2.0 * ao_ed;//ps;

  for (int i=0; i<5; i++) {
    float D = side * d(p + n*dist);
    ao -= (dist-D) * w;
    w *= 1.0/2.0;
    dist = dist*2.0 - ao_ed;//ps;  // 2,3,5,9,17
  }
  return clamp(ao, 0.0, 1.0);
}

#define ONE_PLUS_ULP 1.000000059604644775390625 //1.00000011920928955078125 // 
#define ONE_MINUS_ULP 0.999999940395355224609375 //0.99999988079071044921875 // 
#define ULP 0.000000059604644775390625 //0.00000011920928955078125 // 
void legacyMain() {
  // Interlaced stereoscopic eye fiddling
  vec3 eye_in = eye;
  
  vec3 p = eye_in, dp = normalize(dir);

  float totalD = 0.0, D = 1000.0, extraD = 0.0, lastD;
  D = d(p + totalD * dp);
  float side = sign(D);
  D = abs(D); 
  float MINDIST_MULT=1.0/(1.0+min_dist);
  totalD = D *0.5* MINDIST_MULT;

  // Intersect the view ray with the Mandelbox using raymarching.
  // The distance field actually marched is the "calculated DE" minus (totalD * min_dist)
  // A perfect distance field have a gradient magnitude = 1. Assuming d() gives a perfect DE, 
  //we have to multiply D with MINDIST_MULT in order to restore a gradient magnitude of 1
  int steps;

  for (steps=0; steps<max_steps && abs(D) > min_dist*totalD*1.0/8.0 && abs(D)>256.0*ULP && totalD < MAX_DIST; steps++) {
    D = (side * d(p + totalD * dp) - totalD * min_dist) * MINDIST_MULT;
    totalD+=D;
  }
  p += totalD * dp;
  //normal_eps = max(normal_eps,1.0*D);
  // Color the surface with Blinn-Phong shading, ambient occlusion and glow.
  vec3 col = backgroundColor;

  // We've got a hit or we're not sure.
  if (D < MAX_DIST) {
    //D = max(D, max(DE_EPS*totalD,0.0000152587890625));
	float D1 = min_dist*1.0/32.0*totalD;
	vec3 n = side * normal(p, D1);
    col = color(p);
    col = blinn_phong(n, -dp, normalize(/*eye_in+*/vec3(1.0,0.5,0.7)/*+dp*/), col);
    col = mix(aoColor, col, ambient_occlusion(p, n, D1, side));

    // We've gone through all steps, but we haven't hit anything.
    // Mix in the background color.
    if (D > min_dist) {
      col = mix(col, backgroundColor, clamp(log(D/min_dist) * dist_to_color, 0.0, 1.0));
    }
  }

  // Glow is based on the number of steps.
  col = mix(col, glowColor, float(steps)/float(max_steps) * glow_strength);

  float zFar = 5.0;
  float zNear = 0.0001;
  float a = zFar / (zFar - zNear);
  float b = zFar * zNear / (zNear - zFar);
  float depth = (a + b / clamp(totalD/length(dir), zNear, zFar));
  
  write_pixel(dir,totalD,col);
  if(totalD<=0.||totalD>=MAX_DIST||D>=MAX_DIST||isnan(totalD)||isinf(totalD))outColor.a=-1.;
}

// V13.1: inverse warp with conservative depth confidence and real raymarch repair.
// Output is display-encoded RGBA16F at the ordinary internal render resolution.
// Source is always the last fully raymarched eye, never a repaired image.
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
        if(displacement>1e-5)return false;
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


