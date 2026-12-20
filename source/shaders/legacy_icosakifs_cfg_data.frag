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
float speed = frame.viewportData.z;
float time = frame.viewportData.w;
float xres = frame.viewportData.x;
float yres = frame.viewportData.y;
vec3 iLightPos = frame.lightPositionPower.xyz;
float iLightPower = frame.lightPositionPower.w;
vec3 iLightDir = frame.lightDirection.xyz;
float min_dist = frame.controls0.x;
float ao_eps = frame.controls0.y;
float ao_strength = frame.controls0.z;
float glow_strength = frame.controls0.w;
float dist_to_color = frame.controls1.x;
float vr_pixel_angle = frame.controls1.y;
float vr_min_epsilon = frame.controls1.z;
int iters = frame.counts.x;
int color_iters = frame.counts.y;
int max_steps = frame.counts.z;
bool julia = (frame.counts.w!=0);
int vr_adaptive = frame.flags.x;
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
void write_pixel(vec3 ray,float distance,vec3 col) {emitColor(col);outColor.a=-1.;}





void write_pixel(vec3 ray,float distance,vec4 col){write_pixel(ray,distance,col.rgb);}

#define PI 3.141592653589793

// Mandelbox shader by Rrrola
// Original formula by Tglad
// - http://www.fractalforums.com/3d-fractal-generation/amazing-fractal
//bermarte:k-icosa,octa,dodeca formulas by knighty
#define d de_icosa

#define P0 p0                    // standard Mandelbox
//#define P0 vec4(par[1].x,par[1].y,par[2].y,1)  // Mandelbox Julia

#define SCALE par[0].y// {min=-3 max=3 step=.001}
#define MINRAD2 par[0].x// {min=0 max=3 step=.001}

#define CX par[6].x// {min=-3 max=3 step=.001}
#define CY par[7].x// {min=-3 max=3 step=.001}
//#define CZ par[8].x// {min=-3 max=3 step=.001}

#define prefolds par[5].x// {min=0 max=5 step=1}

#define Angle par[3].x// {min=-3 max=6 step=.001}
#define scale par[4].x// {min=0 max=9 step=.001}

#define _PHI_  (0.5*(1.+sqrt(5.)))//GOLDEN RATIO
#define ftris normalize(vec3(_PHI_,1.,0.))//VERTEX> ftris[3]
#define ftria normalize(vec3(_PHI_,0.,0.))//middle of edge> ftria[3]
#define ftric normalize(vec3( 1./3.*(1.+2.*_PHI_),0.,_PHI_/3.))//center icosa ftric[3]

#define IN3  (1./sqrt(14.+6.*sqrt(5.)))
#define n3 normalize(vec3(IN3*_PHI_,-IN3*(pow(_PHI_,2.)),-IN3*(2.*_PHI_+1.)))

#define DIST_MULTIPLIER 1.0
#define MAX_DIST 4.0

// Camera position and direction.




// Interactive parameters.


      // How is background mixed with the surface color after max_steps.



// Colors. Can be negative or >1 for interestiong effects.
vec3 backgroundColor = vec3(.07, 0.06, 0.16),
  surfaceColor1 = vec3(0.95, 0.64, 0.1),
  surfaceColor2 = vec3(0.89, 0.95, 0.75),
  surfaceColor3 = vec3(0.55, 0.06, 0.03),
  specularColor = vec3(1.0, 0.8, 0.4),
  glowColor = vec3(0.03, 0.09, 0.4),
  aoColor = vec3(0, 0, 0);

// precomputed constants
float minRad2 = clamp(MINRAD2, 1.0e-9, 1.0);
vec4 scale2 = vec4(SCALE, SCALE, SCALE, abs(SCALE)) / minRad2;
float absScalem1 = abs(SCALE - 1.0);
float AbsScaleRaisedTo1mIters = pow(abs(SCALE), float(1-iters));

// rotations
//float Angle = par[3].x;
float csat = cos(Angle);
float ssat = sin(Angle);
float usat = 1.-cos(Angle);
vec3 z0 = normalize(vec3(par[2].x, par[2].y, par[3].y));
mat3 RotationMatrix = mat3(
z0.x*z0.x*usat + csat, z0.x*z0.y*usat + z0.z*ssat, z0.x*z0.z*usat - z0.y*ssat,
z0.y*z0.x*usat - z0.z*ssat, z0.y*z0.y*usat + csat, z0.y*z0.z*usat + z0.x*ssat,
z0.z*z0.x*usat + z0.y*ssat, z0.z*z0.y*usat - z0.x*ssat, z0.z*z0.z*usat + csat);

float de_icosa(vec3 z0) {
  int i; float t=0.0; float r=0.0;
    
  for(i=0;i<int(prefolds);i++) { //Pre-fold maxFoldIterations
    z0.yz = abs(z0.yz);

    t = dot(z0, n3);
    if(t<0.0){z0.x-=2.*t*n3[0];z0.y-=2.*t*n3[1];z0.z-=2.*t*n3[2];}
  }
  for (i=0;i<iters && r<20.0;i++) {
    z0 = z0*RotationMatrix;

    z0 = abs(z0);
    
    t = dot(z0, n3);
    if(t<0.){z0.x-=2.*t*n3[0];z0.y-=2.*t*n3[1];z0.z-=2.*t*n3[2];}

    z0.yz = abs(z0.yz);

    t = dot(z0, n3);
    if(t<0.){z0.x-=2.*t*n3[0];z0.y-=2.*t*n3[1];z0.z-=2.*t*n3[2];}

    z0.yz = abs(z0.yz);

    t = dot(z0, n3);
    if(t<0.){z0.x-=2.*t*n3[0];z0.y-=2.*t*n3[1];z0.z-=2.*t*n3[2];}

    // Stretching:
    // for an icosahedron: stc[]=ftris[];
    // for a dodecahedron: stc[]=ftric[];
    // In general you can choose: stc[]=a*ftris[]+b*ftria[]+c*ftric[]; where: a+b+c=1;
    z0.x=scale*z0.x-ftris[0]*(scale-CX);
    z0.y=scale*z0.y-ftris[1]*(scale-CY);
    z0.z=scale*z0.z-ftris[2]*(scale);

    r = dot(z0, z0);
  }

  float k= (sqrt(r)-2.0)*pow(scale,float(-i));
  return k;
}

// Compute the color at `pos`.
vec3 color(vec3 pos) {
  vec3 p = pos, p0 = p;
  float trap = 1.0;

  for (int i=0; i<color_iters; i++) {
    p.xyz = clamp(p.xyz, -1.0, 1.0) * 2.0 - p.xyz;
    float r2 = dot(p.xyz, p.xyz);
    p *= clamp(max(minRad2/r2, minRad2), 0.0, 1.0);
    p = p*scale2.xyz + P0.xyz;
    trap = min(trap, r2);
  }
  // c.x: log final distance (fractional iteration count)
  // c.y: spherical orbit trap at (0,0,0)
  vec2 c = clamp(vec2( 0.33*log(dot(p,p))-1.0, sqrt(trap) ), 0.0, 1.0);

  return mix(mix(surfaceColor1, surfaceColor2, c.y), surfaceColor3, c.x);
}


float normal_eps = 0.0001;

// Compute the normal at `pos`.
// `d_pos` is the previously computed distance at `pos` (for forward differences).
vec3 normal(vec3 pos, float d_pos) {
  vec2 Eps = vec2(0, d_pos);
  return normalize(vec3(
  // 3-tap central differences, error = O(eps^2)
    -d(pos-Eps.yxx)+d(pos+Eps.yxx),
    -d(pos-Eps.xyx)+d(pos+Eps.xyx),
    -d(pos-Eps.xxy)+d(pos+Eps.xxy)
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


// Ambient occlusion approximation.
float ambient_occlusion(vec3 p, vec3 n) {
  float ao = 1.0, w = ao_strength/ao_eps;
  float dist = 2.0 * ao_eps;

  for (int i=0; i<5; i++) {
    float D = d(p + n*dist);
    ao -= (dist-abs(D)) * w;
    w *= 0.5;
    dist = dist*2.0 - ao_eps;  // 2,3,5,9,17
  }
  return clamp(ao, 0.0, 1.0);
}

// ytalinflusa's noise [0..1>
float pnoise(vec2 pt){return mod(pt.x*(pt.x+0.15731)*0.7892+pt.y*(pt.y+0.13763)*0.8547,1.0); }

  // {min=-10 max=30 step=.1} Focal plane devation from 30x speed.
void setup_stereo(inout vec3 eye_in,inout vec3 dp){eye_in=eye;dp=normalize(dir);}

void legacyMain() {
  vec3 eye_in, dp; setup_stereo(eye_in, dp);
  float m_zoom = zoom * 0.5 / xres;
  vec3 p = eye_in;

  float noise = pnoise(gl_FragCoord.xy);
  float D = d(p);
  float side = 1.0; //sign(D); interior not good w/ this DE..
  float totalD = side * D * noise;
  float m_dist = m_zoom * totalD;

  // Intersect the view ray with the fractal using raymarching.
  int steps;
  for (steps=0; steps<max_steps; steps++) {
    D = side * d(p + totalD * dp);

    if (D < m_dist) break;
    totalD += D;
    if (totalD > MAX_DIST) break;

    m_dist = m_zoom * totalD;
  }

  p += totalD * dp;

  // Color the surface with Blinn-Phong shading, ambient occlusion and glow.
  vec3 col = backgroundColor;

  // We've got a hit or we're not sure.
  if (D < MAX_DIST) {
    vec3 n = normal(p, m_dist);
    col = color(p);
    col = blinn_phong(n, -dp, normalize(eye_in+vec3(0,1,0)+dp), col);
    col = mix(aoColor, col, ambient_occlusion(p, n));

    // We've gone through all steps, but we haven't hit anything.
    // Mix in the background color.
    if (D > m_dist) {
      col = mix(col, backgroundColor,
                clamp(log(D/m_dist) * dist_to_color, 0.0, 1.0));
    }
  }

  // Glow is based on the number of steps.
  col = mix(col, glowColor, float(steps)/float(max_steps) * glow_strength);

  float zNear = abs(speed);
  float zFar = 65535.0 * zNear;
  float a = zFar / (zFar - zNear);
  float b = zFar * zNear / (zNear - zFar);
  float depth = (a + b / clamp(totalD/length(dir), zNear, zFar));
  
  outColor = vec4(col, -1.);
  outColor.a=((steps<max_steps && totalD<MAX_DIST && D<m_dist) && totalD>0. && !isnan(totalD) && !isinf(totalD))?log2(1.+totalD/max(frame.post.x,1e-10)):-1.;
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();}
