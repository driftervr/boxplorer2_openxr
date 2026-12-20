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

// from shadertoy/ld2Gz3


vec2 iResolution = vec2(xres, yres);
vec3 iMouse = vec3(0., 0., 0.);
float iGlobalTime = time;

struct Ray {
	vec3 origin;
	vec3 direction;
};
	
struct Material {
	vec3 ambient;
	vec3 diffuse;
	vec3 specular;
	float shine;
	float reflectivity;
};
	
struct Sphere {
	vec3 origin;
	float radius;
};

struct Plane {
	vec3 direction;
	float dis;
};
	
struct PointLight {
	vec3 origin;
	vec3 color;
};

struct Output {
	vec3 origin;
	vec3 normal;
	float dis;
	Material material;
};

//const float PI = 3.1415926536;

#define planeCount 1
Plane plane[planeCount];

#define sphereCount 5
Sphere sphere[sphereCount];

#define lightCount 6
PointLight light[lightCount];

vec3 eyeP;

const int materialCount = 2;
Material material[2];

Sphere makeSphere(float offset) {
	float t = iGlobalTime + PI * 2.0 * offset;
	float x = cos(t) * 3.0;
	float z = sin(t * 2.0) * 1.5;
	return Sphere(vec3(x, 0.8, z), 0.8);
}

void makeScene() {
	{
		material[0] = Material(
			vec3(0.0, 0.0, 0.0),
			vec3(0.3, 0.3, 0.3),
			vec3(1.0, 1.0, 1.0),
			80.0,
			0.4
		);
		
		material[1] = Material(
			vec3(0.0, 0.0, 0.0),
			vec3(0.5, 0.5, 0.5),
			vec3(1.0, 1.0, 1.0),
			40.0,
			0.6
		);
	}
	
	{
		plane[0].direction = vec3(0.0, 1.0, 0.0);
		plane[0].dis = 0.0;

		sphere[0] = makeSphere(0.0 / 5.0);
		sphere[1] = makeSphere(1.0 / 5.0);
		sphere[2] = makeSphere(2.0 / 5.0);
		sphere[3] = makeSphere(3.0 / 5.0);
		sphere[4] = makeSphere(4.0 / 5.0);
	}

	{
		float r = 4.0;
		float y = 4.0;
		
		float t0 = -iGlobalTime + PI * 0.0;
		light[0].origin = vec3(cos(t0) * r, y, sin(t0) * r);
		light[0].color = vec3(0.5, 0.0, 0.0);

		float t1 = -iGlobalTime + PI * 0.333333;
		light[1].origin = vec3(cos(t1) * r, y, sin(t1) * r);
		light[1].color = vec3(0.4, 0.4, 0.0);

		float t2 = -iGlobalTime + PI * 0.666666;
		light[2].origin = vec3(cos(t2) * r, y, sin(t2) * r);
		light[2].color = vec3(0.0, 0.5, 0.0);

		float t3 = -iGlobalTime + PI * 1.0;
		light[3].origin = vec3(cos(t3) * r, y, sin(t3) * r);
		light[3].color = vec3(0.0, 0.4, 0.4);

		float t4 = -iGlobalTime + PI * 1.333333;
		light[4].origin = vec3(cos(t4) * r, y, sin(t4) * r);
		light[4].color = vec3(0.0, 0.0, 0.5);

		float t5 = -iGlobalTime + PI * 1.666666;
		light[5].origin = vec3(cos(t5) * r, y, sin(t5) * r);
		light[5].color = vec3(0.4, 0.0, 0.4);
	}
}

void intersectSphere(const Sphere sphere, const Ray ray, Material material, inout Output o) {
	vec3 d = ray.origin - sphere.origin;
	
	float a = dot(ray.direction, ray.direction);
	float b = dot(ray.direction, d);
	float c = dot(d, d) - sphere.radius * sphere.radius;
	
	float g = b*b - a*c;
	
	if(g > 0.0) {
		float dis = (-sqrt(g) - b) / a;
		if(dis > 0.0 && dis < o.dis) {
			o.dis = dis;
			o.origin = ray.origin + ray.direction * dis;
			o.normal = (o.origin - sphere.origin) / sphere.radius;
			o.material = material;
		}
	}
}

void intersectPlane(const Plane plane, const Ray ray, Material material, inout Output o) {
	float dis = plane.dis - dot(plane.direction, ray.origin) / dot(plane.direction, ray.direction);
	
	bool hit = false;
	if(dis > 0.0 && dis < o.dis) {
		o.dis = dis;
		o.origin = ray.origin + ray.direction * dis;
		o.normal = faceforward(plane.direction, plane.direction, ray.direction);
		o.material = material;
		
		// checkerboard hack
		vec2 cb = floor(o.origin.xz);
		float cb2 = mod(cb.x + cb.y, 2.0);
		o.material.ambient *= cb2 + 1.2;
		o.material.diffuse *= cb2 + 1.2;
		o.material.specular *= cb2 + 1.2;
	}
}


vec3 illuminatePointLight(PointLight light, Output o) {
	vec3 v = normalize(light.origin - o.origin);
	
	float d = clamp(dot(o.normal, v), 0.0, 1.0);
	float s = 0.0;
	if(d > 0.0) {
		vec3 eyeV = normalize(eyeP - o.origin);
		vec3 h = normalize(v + eyeV);
		s = pow(clamp(dot(o.normal, h), 0.0, 1.0), o.material.shine);
	}
	
	vec3 diffuse  = o.material.diffuse  * light.color * d;
	vec3 specular = o.material.specular * light.color * s;
	return diffuse + specular;
}

vec3 illumiate(Output o) {
	vec3 color = o.material.ambient;
	
	for(int i = 0; i < lightCount; ++i) {
		color += illuminatePointLight(light[i], o);
	}
	
	float dis = length(eyeP - o.origin);
	
	dis -= 4.0;
	dis *= 0.07;
	dis = clamp(dis, 0.0, 1.0);
	
	return color * (1.0 - dis);
}

Output raytraceIteration(Ray ray) {
	Output o;
	o.origin = vec3(0.0, 0.0, 0.0);
	o.normal = vec3(0.0, 0.0, 1.0); 
	o.dis = 1.0e4;
	o.material = Material(
		vec3(0.0, 0.0, 0.0),
		vec3(0.0, 0.0, 0.0),
		vec3(0.0, 0.0, 0.0),
		0.0,
		0.0
	);

	for(int i = 0; i < planeCount; ++i) {
		intersectPlane(plane[i], ray, material[0], o);
	}
	for(int i = 0; i < sphereCount; ++i) {
		intersectSphere(sphere[i], ray, material[1], o);
	}

	return o;
}

vec3 raytrace(Ray ray) {
	vec3 color = vec3(0.0, 0.0, 0.0);
	
	float reflectivity = 1.0;
	
	for(int i = 0; i < 4; ++i) {
		Output o = raytraceIteration(ray);
		
		if(o.dis >= 1.0e3) {
			break;
		}
		
		color += illumiate(o) * reflectivity;
		
		float l = length(ray.origin - o.origin) + 0.0001;
		color -= 0.02 / l;

		reflectivity *= o.material.reflectivity;
		if(reflectivity < 0.05) {
			break;
		}
		
		ray = Ray(o.origin + o.normal * 0.0001, reflect(normalize(o.origin - ray.origin), o.normal));
	}
	
	return color;
}

Ray getPrimaryRay(vec3 origin, vec3 lookat) {
	vec2 uv = (gl_FragCoord.xy * 2.0 - iResolution.xy) / iResolution.xx;

	vec3 forward = normalize(lookat - origin);
	vec3 up = vec3(0.0, 1.0, 0.0);
	
	vec3 right = cross(up, forward);
	up = cross(forward, right);
	
	Ray ray;
	
	ray.origin = origin;
	ray.direction = normalize(right * uv.x + up * uv.y + forward);
	
	eyeP = ray.origin;
	
	return ray;
}

void legacyMain() {
	makeScene();
	
	float xo = (iMouse.x * 2.0 / iResolution.x - 1.0) * PI;
	float yo = (0.5 - (iMouse.y / iResolution.y)) * 4.0 + 2.01;
	
	eyeP = vec3(cos(iGlobalTime * 0.1 + xo) * 5.0, yo, sin(iGlobalTime * 0.1 + xo) * 5.0);
	
	vec3 lookat = vec3(0.0, 0.0, 0.0);

  if (!setup_ray(eye, dir, eyeP, lookat)) return;
	
	//Ray ray = getPrimaryRay(eyeP, lookat);
  Ray ray;
  ray.origin = eyeP;
  ray.direction = lookat;
	
	vec3 color = raytrace(ray);
	
	//outColor = vec4(color, 1.0);
  write_pixel(dir, 0., color);
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();outColor.a=-1.;}
