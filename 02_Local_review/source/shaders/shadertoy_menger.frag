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




// from: https://www.shadertoy.com/view/Mdf3z7
// by syntopia



vec2 iResolution = vec2(xres, yres);
float iGlobalTime = time;

#define MaxSteps 30
#define MinimumDistance 0.0009
#define normalDistance 0.0002

#define Iterations 9
#define PI 3.141592
#define Scale 3.0
#define FieldOfView 0.3 //1.0
#define Jitter 0.05
#define FudgeFactor 0.7
#define NonLinearPerspective 2.0
#define DebugNonlinearPerspective false

#define Ambient 0.32184
#define Diffuse 0.5
#define LightDir vec3(1.0)
#define LightColor vec3(1.0,1.0,0.858824)
#define LightDir2 vec3(1.0,-1.0,1.0)
#define LightColor2 vec3(0.0,0.333333,1.0)
#define Offset vec3(0.92858,0.92858,0.32858)

vec2 rotate(vec2 v, float a) {
  return vec2(cos(a)*v.x + sin(a)*v.y, -sin(a)*v.x + cos(a)*v.y);
}

// Two light sources. No specular 
vec3 getLight(in vec3 color, in vec3 normal, in vec3 dir) {
  vec3 lightDir = normalize(LightDir);
  float diffuse = max(0.0,dot(-normal, lightDir)); // Lambertian
  
  vec3 lightDir2 = normalize(LightDir2);
  float diffuse2 = max(0.0,dot(-normal, lightDir2)); // Lambertian
  
  return
  (diffuse*Diffuse)*(LightColor*color) +
  (diffuse2*Diffuse)*(LightColor2*color);
}


// DE: Infinitely tiled Menger IFS.
//
// For more info on KIFS, see:
// http://www.fractalforums.com/3d-fractal-generation/kaleidoscopic-%28escape-time-ifs%29/
float DE(in vec3 z)
{
  // enable this to debug the non-linear perspective
  if (DebugNonlinearPerspective) {
    z = fract(z);
    float d=length(z.xy-vec2(0.5));
    d = min(d, length(z.xz-vec2(0.5)));
    d = min(d, length(z.yz-vec2(0.5)));
    return d-0.01;
  }
  // Folding 'tiling' of 3D space;
  z  = abs(1.0-mod(z,2.0));

  float d = 1000.0;
  for (int n = 0; n < Iterations; n++) {
    z.xy = rotate(z.xy,4.0+2.0*cos(iGlobalTime/8.0));   
    z = abs(z);
    if (z.x<z.y){ z.xy = z.yx;}
    if (z.x< z.z){ z.xz = z.zx;}
    if (z.y<z.z){ z.yz = z.zy;}
    z = Scale*z-Offset*(Scale-1.0);
    if( z.z<-0.5*Offset.z*(Scale-1.0))  z.z+=Offset.z*(Scale-1.0);
    d = min(d, length(z) * pow(Scale, float(-n)-1.0));
  }
  
  return d-0.001;
}

// Finite difference normal
vec3 getNormal(in vec3 pos) {
  vec3 e = vec3(0.0,normalDistance,0.0);
  
  return normalize(vec3(
      DE(pos+e.yxx)-DE(pos-e.yxx),
      DE(pos+e.xyx)-DE(pos-e.xyx),
      DE(pos+e.xxy)-DE(pos-e.xxy)
      )
    );
}

// Solid color 
vec3 getColor(vec3 normal, vec3 pos) {
  return vec3(1.0);
}


// Pseudo-random number
// From: lumina.sourceforge.net/Tutorials/Noise.html
float rand(vec2 co){
  return fract(cos(dot(co,vec2(4.898,7.23))) * 23421.631);
}

vec4 rayMarch(in vec3 from, in vec3 dir) {
  // Add some noise to prevent banding
  float totalDistance = Jitter*0.5;
  vec3 dir2 = dir;
  float distance;
  int steps = 0;
  vec3 pos;
  for (int i=0; i < MaxSteps; i++) {
    // Non-linear perspective applied here.
    dir.zy = rotate(dir2.zy,totalDistance*cos( iGlobalTime/4.0)*NonLinearPerspective);
    
    pos = from + totalDistance * dir;
    distance = DE(pos)*FudgeFactor;
    totalDistance += distance;
    if (distance < MinimumDistance) break;
    steps = i;
  }
  
  // 'AO' is based on number of steps.
  // Try to smooth the count, to combat banding.
  float smoothStep =   float(steps) + distance/MinimumDistance;
  float ao = 1.1-smoothStep/float(MaxSteps);
  
  // Since our distance field is not signed,
  // backstep when calc'ing normal
  vec3 normal = getNormal(pos-dir*normalDistance*3.0);
  
  vec3 color = getColor(normal, pos);
  vec3 light = getLight(color, normal, dir);
  color = (color*Ambient+light)*ao;
  return vec4(color,totalDistance);
}

void legacyMain(void)
{
  // Camera position (eye), and camera target
  vec3 camPos = 0.5*iGlobalTime*vec3(1.0,0.0,0.0);
  vec3 target = camPos + vec3(1.0,0.0*cos(iGlobalTime),0.0*sin(0.4*iGlobalTime));
  vec3 camUp  = vec3(0.0,1.0,0.0);
  
  // Calculate orthonormal camera reference system
  vec3 camDir   = normalize(target-camPos); // direction for center ray
  camUp = normalize(camUp-dot(camDir,camUp)*camDir); // orthogonalize
  vec3 camRight = normalize(cross(camDir,camUp));
  
  vec2 coord =-1.0+2.0*gl_FragCoord.xy/iResolution.xy;
  coord.x *= iResolution.x/iResolution.y;
  
  vec3 rd;
  if (!setup_ray(eye, dir, camPos, rd)) {  // boxplorify view
    return;
  }
  vec4 col = rayMarch(camPos, rd);
  write_pixel(dir, col.w, col.xyz);  // boxplorify write
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();}
