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




// Mandelbox shader by Rrrola
// Original formula by Tglad
//mandelbulb mod.by visual/bermarte>thanx 2 Xyrus and 2 subblue
// - http://www.fractalforums.com/3d-fractal-generation/amazing-fractal



#define DE de_bulb
#define COLOR color_bulb

#define INOUT(a,b) inout a b

#define Power par[0].x  // {min=0 max=15 step=.5}
#define Bailout par[0].y  // {min=0 max=100 step=1}

#define MAX_DIST 4.0

#define DIST_MULTIPLIER par[8].z // {min=0.001 max=1 step=.001}

#define JuliaVector par[1]

// Camera position and direction.
//
//varying float zoom;

// Interactive parameters.
                     
                   

                         // Distance at which raymarching stops. {min=1e-08 max=1e-03 step=1e-08}
                       // Base distance at which ambient occlusion is estimated. {min=0 max=.001 step=.000001}
                            // Strength of ambient occlusion. {min=0 max=.01 step=.0001}
                              // How much glow is applied after max_steps. {min=0 max=10 step=.05}
                              // How is background mixed with the surface color after max_steps. {min=0 max=10 step=.05}

//uniform float xres, yres, time, speed;

                    // Number of fractal iterations. {min=1 max=100}
                          // Number of fractal iterations for coloring. {min=1 max=100}
                        // Maximum raymarching steps. {min=1 max=200}

// Colors. Can be negative or >1 for interestiong effects.
#define backgroundColor par[3]
#define surfaceColor1 par[4]
#define surfaceColor2 par[5]
#define surfaceColor3 par[6]
#define specularColor par[7]
#define glowColor par[3]
#define lightVector par[9]

vec3  aoColor = vec3(.1, .1, .1);

// Compute the distance from `pos` to the Mandelbulb.
float de_bulb(vec3 z0) {
	vec3 c;
  if (julia) c = JuliaVector; else c = z0;
	vec3 z = z0;

 	float pd = Power - 1.0;		

	float r	 = length(z);
	float th = atan(z.x, z.y);
	float ph = asin(z.z / r);

	vec3 dz = vec3(0,0,0);
	float ph_dz = 0.0;
	float th_dz = 0.0;
	float r_dz = 1.0;
	float powR, powRsin;

	for (int n = 0; n < iters; n++) {
		powR = Power * pow(r, pd);
		powRsin = powR * r_dz * sin(ph_dz + pd*ph);
		dz.x = powRsin * cos(th_dz + pd*th) + 1.0;
		dz.y = powRsin * sin(th_dz + pd*th);
		dz.z = powR * r_dz * cos(ph_dz + pd*ph);

		r_dz  = length(dz);
		th_dz = atan(dz.x, dz.y);
		ph_dz = acos(dz.z / r_dz);
		powR = pow(r, Power);
		powRsin = sin(Power*ph);
		z.x = powR * powRsin * cos(Power*th);
		z.y = powR * powRsin * sin(Power*th);
		z.z = powR * cos(Power*ph);
		z += c;

		r  = length(z);
		if (r > Bailout) break;

		th = atan(z.x, z.y)+10.0;
		ph = acos(z.z / r)+10.0;
	}

	float bulb=(0.5 * r * log(r)/r_dz);
	return bulb * DIST_MULTIPLIER;
}

vec3 color_bulb(vec3 z0) {
	vec3 c;
  if (julia) c = JuliaVector; else c = z0;
	vec3 z = z0;

 	float pd = Power - 1.0;		

	float r	 = length(z);
	float th = atan(z.x, z.y);
	float ph = asin(z.z / r);

	vec3 dz = vec3(0,0,0);
	float ph_dz = 0.0;
	float th_dz = 0.0;
	float r_dz = 1.0;
	float powR, powRsin;
	float trap = 1.0;

	for (int n = 0; n < color_iters; n++) {
		powR = Power * pow(r, pd);
		powRsin = powR * r_dz * sin(ph_dz + pd*ph);
		dz.x = powRsin * cos(th_dz + pd*th) + 1.0;
		dz.y = powRsin * sin(th_dz + pd*th);
		dz.z = powR * r_dz * cos(ph_dz + pd*ph);

		r_dz  = length(dz);
		th_dz = atan(dz.x, dz.y);
		ph_dz = acos(dz.z / r_dz);
		powR = pow(r, Power);
		powRsin = sin(Power*ph);
		z.x = powR * powRsin * cos(Power*th);
		z.y = powR * powRsin * sin(Power*th);
		z.z = powR * cos(Power*ph);
		z += c;

		r  = length(z);

		th = atan(z.x, z.y)+10.0;
		ph = acos(z.z / r)+10.0;
		trap = min(trap, r);
	}

	vec2 cl = clamp(vec2( .33*log(r)-1.0, trap), 0.0, 1.0);
	return mix(mix(surfaceColor1, surfaceColor2, cl.y), surfaceColor3, cl.x);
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
    -DE(pos-Eps.yxx)+DE(pos+Eps.yxx),
    -DE(pos-Eps.xyx)+DE(pos+Eps.xyx),
    -DE(pos-Eps.xxy)+DE(pos+Eps.xxy)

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


// Ambient occlusion approximation.
float ambient_occlusion(vec3 p, vec3 n) {
  float ao = 1.0, w = ao_strength/ao_eps;
  float dist = 2.0 * ao_eps;

  for (int i=0; i<5; i++) {
    float D = DE(p + n*dist);
    ao -= (dist-D) * w;
    w *= 0.5;
    dist = dist*2.0 - ao_eps;  // 2,3,5,9,17
  }
  return clamp(ao, 0.0, 1.0);
}

// ytalinflusa's noise [0..1>
float pnoise(vec2 pt){ return mod(pt.x*(pt.x+0.15731)*0.7892+pt.y*(pt.y+0.13763)*0.8547,1.0); }

void legacyMain() {
  vec3 eye_in, dp;

  if (!setup_ray(eye, dir, eye_in, dp)) {
    outColor = vec4(0.);
    
    return;
  }
  
  float m_zoom = zoom * .5 / xres;  // screen error at dist 1.
  float noise = 0.5;

  vec3 p = eye_in;

  float totalD = 0.0, D = 0.0;

  // Intersect the view ray with the Mandelbox using raymarching.

  int steps;
  float m_dist = min_dist;

  for (steps = 0; steps < max_steps; steps++) {
    D = DE(p + totalD * dp);
    if (D < m_dist) break;
    totalD += D;
    if (D > MAX_DIST) break;
    m_dist = max(min_dist, m_zoom * totalD);
  }

  p += totalD * dp;

  // Color the surface with Blinn-Phong shading, ambient occlusion and glow.
  vec3 col = backgroundColor;

  // We've got a hit or we're not sure.
  if (D < MAX_DIST) {
    vec3 n = normal(p, D);
    col = COLOR(p);
    col = blinn_phong(n, -dp, normalize(eye_in+lightVector+dp), col);
    col = mix(aoColor, col, ambient_occlusion(p, n));

    // We've gone through all steps, but we haven't hit anything.
    // Mix in the background color.
    if (D > min_dist) {
      col = mix(col, backgroundColor, clamp(log(D/min_dist) * dist_to_color, 0.0, 1.0));
    }
  }

  // Glow is based on the number of steps.
  col = mix(col, glowColor, float(steps)/float(max_steps) * glow_strength);

  write_pixel(dir, totalD, col);
  if(totalD<=0.||totalD>=MAX_DIST||D>=MAX_DIST||isnan(totalD)||isinf(totalD))outColor.a=-1.;
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();}
