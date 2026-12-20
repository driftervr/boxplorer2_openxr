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

//Another Kaliset Mod (inspired by https://www.shadertoy.com/view/XtlGDH from bergi)


//#define time iGlobalTime
vec2 size = vec2(xres, yres);

vec3 mcol,ro;
float dL=100.0,mxscl=max(0.5,abs(sin(time*0.1))*2.5),ltpos=-1.5+sin(time*10.0);
float DE(vec3 z0)
{
	vec4 z = vec4(z0,1.0);
	float d=100.0;
	for (int n = 0; n < iters; n++) {//kaliset mod
		z.xyz=abs(z.yzx+vec3(-0.25,-0.75,-1.5)+ro*0.1);
		z/=min(dot(z.xyz,z.xyz),mxscl);
		d=min(d,(length(z.xy)+abs(z.z)*0.01)/z.w);
		if(n==2)dL=min(dL,(length(z.xy)+abs(z.z+ltpos)*0.1)/z.w);
		if(n==3)mcol=vec3(0.7,0.6,0.5)+sin(z.xyz)*0.1;
	}
	return d;
}



float rndStart(vec2 co){return 0.1+0.9*fract(sin(dot(co,vec2(123.42,117.853)))*412.453);}

mat3 lookat(vec3 fw,vec3 up){
	fw=normalize(fw);vec3 rt=normalize(cross(fw,up));return mat3(rt,cross(rt,fw),fw);
}

void legacyMain(){
	float pxl=2.0/size.y;//find the pixel size
	float tim=time*0.3;
	
	//position camera
	ro=vec3(cos(tim*1.1),-1.11,sin(tim*0.7))*(2.0+0.7*cos(tim*1.3))+vec3(1.0);
	vec3 rd=normalize(vec3((2.0*gl_FragCoord.xy-size.xy)/size.y,2.0));
	rd=lookat(vec3(1.0,0.0,0.0)-ro,vec3(0.0,1.0,0.0))*rd;
	if (!setup_ray(eye, dir, ro, rd)) return;
	//ro=eye;rd=normalize(dir);
	vec3 LDir=normalize(vec3(0.4,0.75,0.4));//direction to light
	vec3 bcol=vec3(0.0);
	//march
	
	float t=DE(ro)*rndStart(gl_FragCoord.xy),d,od=1.0;
	vec4 col=vec4(0.0);//color accumulator
	for(int i=0;i<99;i++){
		d=DE(ro+rd*t);
		float px=pxl*(1.0+t);
		if(d<px){
			vec3 scol=mcol;
			float d2=DE(ro+rd*t+LDir*px);
			float shad=abs(d2/d),shad2=max(0.0,1.0-d/od);
			scol=scol*shad+vec3(0.2,0.0,-0.2)*(shad-0.5)+vec3(0.1,0.15,0.2)*shad2;
			scol*=3.0*max(0.2,shad2);
			scol/=(1.0+t)*(0.2+10.0*dL*dL);
			
			float alpha=(1.0-col.w)*clamp(1.0-d/(px),0.0,1.0);
			col+=vec4(clamp(scol,0.0,1.0),1.0)*alpha;
			if(col.w>0.9)break;
		}
		col.rgb+=vec3(0.01,0.02,0.03)/(1.0+1000.0*dL*dL)*(1.0-col.w);
		od=d;
		t+=d*0.5;
		if(t>20.0)break;
	}
	col.rgb+=bcol*(1.0-clamp(col.w,0.0,1.0));

	write_pixel(dir, t, col.rgb);
} 

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();outColor.a=-1.;}
