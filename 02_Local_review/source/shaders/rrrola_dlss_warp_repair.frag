#version 450
#if !defined(AER_USE_CACHE) && !defined(AER_NO_CACHE)
#define AER_NO_CACHE 1
#endif
#define ST_OPENXR
#define ST_NONE
#define d de_mandelbox
#define c c_mandelbox
// Mandelbox shader by Rrrola
// Original formula by Tglad
// - http://www.fractalforums.com/3d-fractal-generation/amazing-fractal

#ifndef _FAKE_GLSL_

#define DECLARE_DE(x)
#define DECLARE_COLORING(x)
#define INOUT(a,b) inout a b

#ifdef d
#undef d
#define d de_combo
#endif

// distance estimator func
#ifndef d
#define d de_mandelbox // PKlein,combi,menger,mandelbox,ssponge
#endif

// surface coloring func
#ifndef c
#define c c_mandelbox  // PKlein,menger
#endif

// Boxplorer2 V6: explicit camera and std140 frame data, matching FrameUBO in scene.h.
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
const float PI=3.141592653589793;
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



// Colors. Can be negative or >1 for interestiong effects.
#endif  // _FAKE_GLSL_

#define JuliaVector par[1]

#define MB_SCALE par[0].y  // {min=-3 max=3 step=.001}
#define MB_MINRAD2 par[0].x  // {min=0 max=5 step=.001}




#define DIST_MULTIPLIER par[8].z  // {min=.01 max=2.0 step=.01}
#define MAX_DIST 10.0

// Interactive parameters.










vec3 backgroundColor = vec3(0.07, 0.06, 0.16),
#if 1
  surfaceColor1 = vec3(0.95, 0.64, 0.1),
  surfaceColor2 = vec3(0.89, 0.95, 0.75),
  surfaceColor3 = vec3(0.55, 0.06, 0.03),
#else
  surfaceColor1 = vec3(0.95, 0.04, 0.1),
  surfaceColor2 = vec3(0.09, 0.95, 0.75),
  surfaceColor3 = vec3(0.05, 0.06, 0.93),
#endif
  specularColor = vec3(1.0, 0.8, 0.4) * 4.0,
  glowColor = vec3(0.03, 0.4, 0.4),
  aoColor = vec3(0, 0, 0);

float minRad2;
vec4 scale;
float absScalem1;
float absScalePow1mIters;
mat3 rotationMatrix;

void init() {
#define rotationVector par[3]
#define rotationAngle par[4].x  // { min=-5 max=5 step=.01}

  // compute couple of constants.
  minRad2 = clamp(MB_MINRAD2, 1.0e-9, 1.0);
  scale = vec4(MB_SCALE, MB_SCALE, MB_SCALE, abs(MB_SCALE)) / minRad2;
  absScalem1 = abs(MB_SCALE - 1.0);
  absScalePow1mIters = pow(abs(MB_SCALE), float(1 - iters)); 
  
  float csat = cos(rotationAngle);
  float ssat = sin(rotationAngle);
  float usat = 1.0 - csat;
  vec3 u = normalize(rotationVector);
  rotationMatrix = mat3(
    u.x*u.x*usat + csat,     u.x*u.y*usat - u.z*ssat, u.x*u.z*usat + u.y*ssat,
    u.y*u.x*usat + u.z*ssat, u.y*u.y*usat + csat,     u.y*u.z*usat - u.x*ssat,
    u.z*u.x*usat - u.y*ssat, u.z*u.y*usat + u.x*ssat, u.z*u.z*usat + csat
    );
}

#define JL par[0].z // {min=0 max=1 step=1}
float de_mandelbox(vec3 pos) {
  vec4 p = vec4(pos,1.0);  // p.w is the distance estimate
  vec4 P0;
  if (julia) P0 = vec4(JuliaVector, JL); else P0 = p;
if (rotationAngle == 0.)
  for (int i=0; i<iters; i++) {
    p = vec4(clamp(p.xyz, -1.0, 1.0) * 2.0 - p.xyz, p.w);
    float r2 = dot(p.xyz, p.xyz);
    p *= clamp(max(minRad2/r2, minRad2), 0.0, 1.0);
    p = p*scale + P0;
    //if (r2 > 1000.0) break;
  }
else
  for (int i=0; i<iters; i++) {
    p = vec4(rotationMatrix * p.xyz, p.w);
    p = vec4(clamp(p.xyz, -1.0, 1.0) * 2.0 - p.xyz, p.w);
    float r2 = dot(p.xyz, p.xyz);
    p *= clamp(max(minRad2/r2, minRad2), 0.0, 1.0);
    p = p*scale + P0;
    //if (r2 > 1000.0) break;
  }
#if 1
  return ((length(p.xyz) - absScalem1) / p.w - absScalePow1mIters) * DIST_MULTIPLIER;
#else
  return length(p.xyz) / p.w;
#endif
}
DECLARE_DE(de_mandelbox)
#ifndef _FAKE_GLSL_
float de_for_host(vec3 pos) { init(); return abs(de_mandelbox(pos)); }
#endif

// arbitrary orientation cylinder
// p evaluation pos
// a center of one end
// b center of other end
// r radius
float sdCylinder(vec3 p, vec3 a, vec3 b, float r)
{
  vec3 pa = p - a;
  vec3 ba = b - a;
  float baba = dot(ba,ba);
  float paba = dot(pa,ba);

  float x = length(pa*baba-ba*paba) - r*baba;
  float y = abs(paba-baba*0.5)-baba*0.5;
  float x2 = x*x;
  float y2 = y*y*baba;
  float d = (max(x,y)<0.0)?-min(x2,y2):(((x>0.0)?x2:0.0)+((y>0.0)?y2:0.0));
  return sign(d)*sqrt(abs(d))/baba;
}

float sdSphere( vec3 p, float r )
{
  return length(p) - r;
}

float de_combo(vec3 pos) {
#if defined(ST_OPENXR) || defined(ST_COMPUTE_DE_ONLY)
  return de_mandelbox(pos); // no simulated hand/torch geometry in XR
#else
  float d_mbox = de_mandelbox(pos);
  float d_light = sdCylinder(
         pos,
         iLightPos - 2. * abs(speed)*iLightDir,
         iLightPos - .1 * abs(speed)*iLightDir,
         1.5 * abs(speed));
#if 0 // void sphere around center eye, clips nearby stuff.
  float d_near = sdSphere(pos - eye, 20.0 * abs(speed));
  return max(min(d_mbox, d_light), -d_near);
#else
  return min(d_mbox, d_light);
#endif
#endif // XR excludes torch mesh
}

// Compute the color at `pos`.
vec3 c_mandelbox(vec3 pos, float D) {
  vec3 p = pos;
  vec3 P0;
  if (julia) P0 = JuliaVector; else P0 = p;
  float trap = 1.0;
if (rotationAngle == 0.)
  for (int i=0; i<color_iters; i++) {
    p = clamp(p, -1.0, 1.0) * 2.0 - p;
    float r2 = dot(p, p);
    p *= clamp(max(minRad2/r2, minRad2), 0.0, 1.0);
    p = p*scale.xyz + P0;
    trap = min(trap, r2);
  }
else
  for (int i=0; i<color_iters; i++) {
    p = vec3(rotationMatrix * p.xyz);
    p = clamp(p, -1.0, 1.0) * 2.0 - p;
    float r2 = dot(p, p);
    p *= clamp(max(minRad2/r2, minRad2), 0.0, 1.0);
    p = p*scale.xyz + P0;
    trap = min(trap, r2);
  }
  // c.x: log final distance (fractional iteration count)
  // c.y: spherical orbit trap at (0,0,0)
  vec2 c = clamp(vec2( 0.33*log(dot(p,p))-1.0, sqrt(trap)), 0.0, 1.0);
  return mix(mix(surfaceColor1, surfaceColor2, c.y), surfaceColor3, c.x);
}
DECLARE_COLORING(c_mandelbox)

float normal_eps = 0.000001;

// Compute the normal at `pos`.
// `d_pos` is the previously computed distance at `pos` (for forward differences).
vec3 normal(vec3 pos, float d_pos, float side) {
  vec2 Eps = vec2(0, max(normal_eps, abs(d_pos)));
#if 0
  return normalize(vec3(
    -side*d(pos-Eps.yxx)+side*d(pos+Eps.yxx),
    -side*d(pos-Eps.xyx)+side*d(pos+Eps.xyx),
    -side*d(pos-Eps.xxy)+side*d(pos+Eps.xxy)
  ));
#else
  // Eiffie's denormal
  vec3 dn = vec3(side*d(pos-Eps.yxx),side*d(pos-Eps.xyx),side*d(pos-Eps.xxy));
  vec3 dp = vec3(side*d(pos+Eps.yxx),side*d(pos+Eps.xyx),side*d(pos+Eps.xxy));
  return (dp-dn)/max(1e-20,length(dp-vec3(d_pos))+length(vec3(d_pos)-dn));
#endif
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
float ambient_occlusion(vec3 p, vec3 n, float DistAtp, float side, float m_dist) {
  float ao_ed=ao_eps;
  float ao = 1.0, w = ao_strength/ao_ed;
  float dist = 2.0 * ao_ed;

  for (int i=0; i<5; i++) {
    float D = side * d(p + n*dist);
    ao -= (dist-abs(D)) * w;
    w *= 0.5;
    dist = dist*2.0 - ao_ed;  // 2,3,5,9,17
  }
  return clamp(ao, 0.0, 1.0);
}

float hash( float n ) {
    return fract(sin(n)*5345.8621276);
}

float noise( in vec2 x ) {
    vec2 p = floor(x);
    vec2 f = fract(x);

    f = f*f*(3.0-2.0*f);

    float n = p.x + p.y*61.0;

    float res = mix(mix( hash(n+  0.0), hash(n+  1.0),f.x),
                    mix( hash(n+ 57.0), hash(n+ 58.0),f.x),f.y);

    return fract(res);
}

// from http://lolengine.net/blog/2013/07/27/rgb-to-hsv-in-glsl
vec3 rgb2hsv(vec3 c) {
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));

    float d = q.x - min(q.w, q.y);
    float e = 1.0e-10;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

vec3 hsv2rgb(vec3 c) {
    vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
    return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
}

// BOXPLORER_OPENXR_V2
#if defined(ST_OPENXR)


float vrHitThreshold(float travel) {
  float floorEps=max(1e-8,min(min_dist,vr_min_epsilon));
  return vr_adaptive!=0?max(floorEps,max(0.0,travel)*vr_pixel_angle*0.9):max(floorEps,min_dist);
}
#endif
void legacyMain() {
  vec3 eye_in, dp; 

  if (!setup_ray(eye, dir, eye_in, dp)) return;

  init();

  float m_zoom = zoom * 0.5 / (xres * detail * detail);
  #if defined(ST_OPENXR)
  float noise = 0.0; // stable, matching stereo samples (no temporal eye-specific jitter)
#else
  float noise = noise(gl_FragCoord.xy * time);
#endif

  vec3 p = eye_in;
  float D = d(p);
  float side = D < 0.0 ? -1.0 : 1.0;
  //float totalD = side * noise * D;   // Randomize first step.
  float totalD = side * noise * D;

  // Intersect the view ray with the Mandelbox using raymarching.
#if defined(ST_OPENXR)
  float m_dist = vrHitThreshold(totalD);
#else
  float m_dist = m_zoom * totalD * 4.0;
#endif
  int steps = 0;
  for (; steps < max_steps; steps++) {
    D = side * d(p + totalD * dp);
#if 0
    if (D < 0) {
#if 1
      write_pixel(dir, 10.0, vec3(1.0));
      return;
#endif
    }
#endif
#if defined(ST_OPENXR)
    if (D < m_dist || totalD > MAX_DIST) break;
    totalD += max(D,0.0);
#else
    totalD += D;
#endif
#if defined(ST_OPENXR)
    m_dist = vrHitThreshold(totalD);
#else
    m_dist = m_zoom * totalD * 4.0;
#endif

    if (D < m_dist) break;

    if (totalD > MAX_DIST) break;
    //m_dist = m_zoom * pow(1.0 + totalD, 2);
  }

#if 1
  // If we got a hit, find desired distance to surface.
  // Likely our hit was lot closer than m_dist; make it approx. m_dist.
  // (reduces banding on smooth surfaces)
  if (D < m_dist) {
    for (int i = 0; i < 3; ++i) {
#if defined(ST_OPENXR)
      totalD = max(0.0,totalD + D - m_dist);
#else
      totalD += D - m_dist;
#endif
#if defined(ST_OPENXR)
      m_dist = vrHitThreshold(totalD);
#else
      m_dist =  m_zoom * totalD * 4.0;
#endif
      //m_dist = m_zoom * pow(1.0 + totalD, 2);
      D = side * d(p + totalD * dp);
    }
  }
#endif

  p += totalD * dp;

  // Color the surface with Blinn-Phong shading, ambient occlusion and glow.
  vec3 col = backgroundColor;

  // We've got a hit or we're not sure.
  bool missed=totalD>=MAX_DIST;
  if (!missed) {
    vec3 n = normal(p, D, side);
    // get material color at estimated surface location, thus add m_dist * dp
    col = c(p + m_dist * dp, totalD);

    if (iLightPower < 0.1) {
      col = blinn_phong(n, -dp,
                        //normalize(eye_in+vec3(0,1,0)+dp),
                        normalize(iLightPos - p),
                        col);

      col = mix(aoColor, col, ambient_occlusion(p, n, abs(D), side, m_dist));

#if 1
      // drop off intesity per distance
      vec3 hsv = rgb2hsv(col);
      hsv.z /= clamp(pow(1.0 + totalD, 3.0), 1.0, 8.0);
      col = hsv2rgb(hsv);
#endif

    } else {
      // light things up
      // carry a headlamp, up a bit from eyes, proportional to speed (i.e. ipd).
#if 0
      vec4 light_offset = gl_ModelViewMatrix * vec4(0, abs(speed) * 4.0, 0, 0);
      vec3 light_pos = eye + light_offset;
#else
      vec3 light_pos = iLightPos;
#endif
      // trace back from p to light to determine shadow.
      vec3 tolight = normalize(light_pos - p);
      // angle of light cone
      float angle = acos(clamp(dot(iLightDir, -tolight), 0., 1.));
      float lightDist = length(light_pos - p);
      float shadow = iLightPower;
#if 0
      // drop off light
      float ld = lightDist / abs(speed);  // scaled distance to light
      shadow *= clamp(10.0 / ld, 0.2, 1.0);
#endif

      if (angle < .5) {  // about 60 degree light cone from flashlight
        float t = m_dist;
        float ph = 1e20;
        for (int i = 0; i < max_steps; ++i) {
          float h = max(side*d(p + t * tolight), 0.0);
          if (h < .5 * m_dist) { // hit something
            shadow = .1;
            break;
          }

#if 0
          // soft shadow (lots of banding with our fractal sdf..)
          const float w = .01;
          float y = h*h/(2.0*ph);
          float d = sqrt(h*h-y*y);
          shadow = min(shadow, d/(w*max(0.0,t-y)));

          if (shadow < .1) {
            // dark enough
            break;
          }

          ph = h;
#endif

          t += h;
          if (t > lightDist - 2.0 * m_dist) {
            // reached light
            break;
          }
        }
      } else {
        shadow = .1;
      }

      col = shadow * blinn_phong(n, -dp, tolight, col);
      col = mix(aoColor, col, ambient_occlusion(p, n, abs(D), side, m_dist));
    }

    // We've gone through all steps, but we haven't hit anything.
    // Mix in the background color.
    if (D > m_dist) {
      col = mix(col,
                backgroundColor,
                clamp(log(D/m_dist) * dist_to_color, 0.0, 1.0));
    }
  } else {
    // Record a miss as zFar; might be interpreted by effect shaders.
    totalD = 65535.0*abs(speed);
  }

  // Glow is based on the number of steps.
  col = mix(col,
            glowColor,
            (float(steps)+noise)/float(max_steps) * glow_strength);

  write_pixel(dir, totalD, sqrt(detail) * col);
  if(missed) outColor.a=-1.;
}


// Head-locked physical panel, per-eye ray/plane intersection at 1.5 m.
// Font sampling in glyph pixel space, integrated across each screen pixel.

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
        if(strictMode){
            // Optional direct Mandelbox distance check. It cannot prove nearest visibility.
            init();
            float worldTravel=travel*oldScale;
            float estimate=de_combo(eye+currentRay*worldTravel);
            if(isnan(estimate)||isinf(estimate)||abs(estimate)>3.*vrHitThreshold(worldTravel))return false;
        }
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
    outColor=vec4(0,0,0,1);
    legacyMain();
}

