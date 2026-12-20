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




//"Glass Field" by Kali
// From https://www.shadertoy.com/view/4ssGWr



// Map to shadertoy expected vars
float iGlobalTime = time;
vec2 iResolution = vec2(xres, yres);

#define lightcol1 vec3(1.,.295,.285)
#define lightcol2 vec3(.285,.295,1.)

//Rotation matrix by Syntopia
mat3 rotmat(vec3 v, float angle)
{
	float c = cos(angle);
	float s = sin(angle);
	
	return mat3(c + (1.0 - c) * v.x * v.x, (1.0 - c) * v.x * v.y - s * v.z, (1.0 - c) * v.x * v.z + s * v.y,
		(1.0 - c) * v.x * v.y + s * v.z, c + (1.0 - c) * v.y * v.y, (1.0 - c) * v.y * v.z - s * v.x,
		(1.0 - c) * v.x * v.z - s * v.y, (1.0 - c) * v.y * v.z + s * v.x, c + (1.0 - c) * v.z * v.z
		);
}

//Smooth min by IQ
float smin( float a, float b )
{
  float k = 0.5;
	float h = clamp( 0.5 + 0.5*(b-a)/k, 0.0, 1.0 );
	return mix( b, a, h ) - k*h*(1.0-h);
}


//Distance Field
float de(vec3 pos) {
	vec3 A=vec3(5.);
	vec3 p = abs(A-mod(pos,2.0*A)); //tiling fold by Syntopia
	float sph=length(p)-2.5;
	float cyl=length(p.xy)-.4;
	cyl=min(cyl,length(p.xz))-.4;
	cyl=min(cyl,length(p.yz))-.4;
	//cyl=min(cyl,length(p.yz-(cyl*.5)))-.4;
  return smin(cyl,sph);
}

// finite difference normal
vec3 normal(vec3 pos) {
	vec3 e = vec3(0.0,0.001,0.0);
	
	return normalize(vec3(
			de(pos+e.yxx)-de(pos-e.yxx),
			de(pos+e.xyx)-de(pos-e.xyx),
			de(pos+e.xxy)-de(pos-e.xxy)
			)
		);	
}


void legacyMain(void) {
	float localTime = iGlobalTime*.6; 

	//camera
	mat3 rotview=rotmat(normalize(vec3(1.)),sin(localTime*.6));
	vec2 coord = gl_FragCoord.xy / iResolution.xy *2. - vec2(1.);
	coord.y *= iResolution.y / iResolution.x;
	float fov=min((localTime*.2+.05),0.8); //animate fov at start
	vec3 from = vec3(cos(localTime)*2.,sin(localTime*.5)*10.,localTime*5.);

	//raymarch
	float totdist=0.;
	float distfade=1.;
	float glassfade=1.;
	float intens=1.;
	float maxdist=80.;
	float vol=0.;
	vec3 spec=vec3(0.);
	vec3 raydir=normalize(vec3(coord.xy*fov,1.))*rotview; 
	float ref=0.;
	vec3 light1=normalize(vec3(cos(localTime),sin(localTime*3.)*.5,sin(localTime)));
	vec3 light2=normalize(vec3(cos(localTime),sin(localTime*3.)*.5,-sin(localTime)));

  if (!setup_ray( eye, dir, from, raydir )) return;  // boxplorify view

	for (int r=0; r<80; r++) {
		vec3 p=from+totdist*raydir;
		float d=de(p);
		float distfade=exp(-1.5*pow(totdist/maxdist,1.5));
		intens=min(distfade,glassfade);

		// refraction
		if (d>0.0 && ref>.5) {
			ref=0.;
			vec3 n=normal(p);
			if (dot(raydir,n)<-.5) raydir=normalize(refract(raydir,n,1./.87));
			vec3 refl=reflect(raydir,n);
			spec+=lightcol1*pow(max(dot(refl,light1),0.0),40.)*intens*.7;
			spec+=lightcol2*pow(max(dot(refl,light2),0.0),40.)*intens*.7;

		}
		if (d<0.0 && ref<.05) {
			ref=1.;
			vec3 n=normal(p);
			if (dot(raydir,n)<-.05) raydir=normalize(refract(raydir,n,.87));
			vec3 refl=reflect(raydir,n);
			glassfade*=.75;
			spec+=lightcol1*pow(max(dot(refl,light1),0.0),40.)*intens;
			spec+=lightcol2*pow(max(dot(refl,light2),0.0),40.)*intens;
		}
		
		totdist+=max(0.005,abs(d)); //advance ray 
		if (totdist>maxdist) break; 

		vol+=intens; //accumulate current intensity
	}
	
	vol=pow(vol,1.5)*.0005;
	vec3 col=vec3(vol)+vec3(spec)*.4+vec3(.05);

	//lights
	col+=1.5*lightcol1*pow(max(0.,max(0.,dot(raydir,light1))),10.)*glassfade; 
	col+=1.5*lightcol2*pow(max(0.,max(0.,dot(raydir,light2))),10.)*glassfade; 
	//col+=vec3(sin(localTime*10.)+1.,0.,0.)*.8*pow(max(0.,max(0.,dot(raydir,vec3(0.,0.,1.)))),5.)*glassfade; 

	//col*=min(1.,localTime); //fade in

  write_pixel(dir, totdist, col);  // boxplorify write
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();}
