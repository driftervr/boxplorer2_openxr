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

//Cubic Entanglement by eiffie
//Inspired by this little StructureSynth video http://www.youtube.com/watch?v=1uusQday0Z4
//I had to dumb this down to get it to compile but you get the point.

//Visually inspect the cubes for intersections then test yourself by undefining...

//#define SHOW_INTERSECTIONS
#define SHOW_MORE_CONFIGURATIONS
#ifdef SHOW_INTERSECTIONS
	int ints=0;
#endif


vec2 size = vec2(xres, yres);

//#define time iGlobalTime
//#define size iResolution
mat3 matPyr(vec3 rot){vec3 c=cos(rot),s=sin(rot);//orient the mat3 (pitch yaw roll)
	return mat3(c.z*c.y+s.z*s.x*s.y,s.z*c.x,-c.z*s.y+s.z*s.x*c.y,-s.z*c.y+c.z*s.x*s.y,c.z*c.x,s.z*s.y+c.z*s.x*c.y,c.x*s.y,-s.x,c.x*c.y);
}

struct configuration{mat3 rmx; vec3 offset;}cfg;

configuration config(float i){
	vec3 rot=vec3(0.0),offset=vec3(0.0,-1.0,-0.26);
   #ifdef SHOW_MORE_CONFIGURATIONS
    i=mod(i,10.0);
	if(i<1.0){rot.x=0.52;offset.y=-0.94;}
	else if(i<2.0){rot.xy=vec2(0.52,0.21);offset.xy=vec2(-0.04,-0.94);}
	else if(i<3.0){rot.xy=vec2(0.52,-0.44);offset.xz=vec2(-0.15,-0.31);}
	else if(i<4.0){rot.xy=vec2(0.58,0.7);offset.x=-0.15;}
	else if(i<5.0){rot=vec3(0.64,0.97,0.08);offset.x=0.06;}
	else if(i<6.0){rot.xy=vec2(0.64,-0.94);offset.x=0.06;}
	else if(i<7.0){rot.y=-0.63;offset=vec3(0.4,-0.36,0.05);}
	else if(i<8.0){rot.xy=vec2(0.61,0.85);offset.xy=vec2(0.09,-0.98);}
	else if(i<9.0){rot.xy=vec2(0.46,-0.47);offset=vec3(0.34,-0.34,0.03);}
	else{rot.xy=vec2(0.7,-0.63);offset.xy=vec2(-0.02,-0.72);}
   #else
    i=mod(i,4.0);
    if(i<2.0){rot.xy=vec2(0.58,0.7);offset.x=-0.15;}
    else{rot.xy=vec2(0.7,-0.63);offset.xy=vec2(-0.02,-0.72);}
    if(mod(i,2.0)<1.0){rot.y=-rot.y;offset.x-=offset.x;}
   #endif
	return configuration(matPyr(rot)*1.25,offset);
}

float cbox(vec3 p){
	p=abs(p);//there must be a more efficient way
	return max(max(p.x,max(p.y,p.z))-1.0,-min(max(p.x,p.y),min(max(p.y,p.z),max(p.z,p.x)))+0.9);
}
float id=0.0,lastConfig=-100.0;
float DE(in vec3 p){
	vec2 c=floor(p.xz*0.2);
	float fig=c.x+c.y*5.0;
	if(lastConfig!=fig){cfg=config(fig);lastConfig=fig;}
	p.xz=mod(p.xz,5.0)-2.5;
	c=abs(p.xz)-2.5;
	float b=min(p.y+1.0,max(p.y-2.0,0.5-max(c.x,c.y)));
	p.x+=cfg.rmx[2].x*0.5;
	float d=cbox(p),dr=1.0;
	for(int i=0;i<8;i++){
		p=p*cfg.rmx;
		p+=cfg.offset;
		dr*=0.8;
		float d2=cbox(p)*dr;
		#ifdef SHOW_INTERSECTIONS
			if(d2<0.0)ints++;
		#endif
		d=min(d,d2);
	}
	if(id<0.0){if(b<d)id=0.0;else id=1.0;}
	return min(b,d);
}

float rnd(vec2 c){return fract(sin(dot(vec2(1.317,19.753),c))*413.7972);}
float rndStart(){
	return 0.5+0.5*rnd(gl_FragCoord.xy+vec2(time*217.0));
}
float shadao(vec3 ro, vec3 rd, float px){//pretty much IQ's SoftShadow
	float res=1.0,d,t=2.0*px*rndStart();
	for(int i=0;i<12;i++){
		d=max(px,DE(ro+rd*t)*1.5);
		t+=d;
		res=min(res,d/t+t*0.1);
	}
	return res;
}
vec3 Sky(vec3 rd){//what sky??
	return vec3(max(0.0,rd.y)*(0.5+0.5*abs(sin(rd.x*10.0))));
}
vec3 L;
vec3 Color(vec3 ro, vec3 rd, float t, float px, vec3 col, bool bFill){
	ro+=rd*t;
	id=-1.0;
	float d=DE(ro);
	vec2 e=vec2(px*t,0.0);
	vec3 dn=vec3(DE(ro-e.xyy),DE(ro-e.yxy),DE(ro-e.yyx));
	vec3 dp=vec3(DE(ro+e.xyy),DE(ro+e.yxy),DE(ro+e.yyx));
	vec3 N=(dp-dn)/(length(dp-vec3(d))+length(vec3(d)-dn));
	vec3 R=reflect(rd,N);
	vec3 lc=vec3(1.0,0.9,0.8),sc,rc=Sky(R);
	if(id==0.0){//floor
		sc=vec3(0.5)-abs(fract(ro*0.7)-vec3(0.5));
		sc=vec3(mix(0.3,0.5+0.05*sin((sc.x+sc.z)*50.0),smoothstep(0.0,1.6*px*t,min(sc.x,sc.z))));
	}else{//box
		sc=vec3(0.9,0.5,0.4);
	}
	float sh=clamp(shadao(ro,L,px*t)+0.2,0.0,1.0);
	sh=sh*(0.5+0.5*dot(N,L))*exp(-t*0.125);
	vec3 scol=sh*lc*(sc+rc*pow(max(0.0,dot(R,L)),4.0));
	if(bFill)d*=0.1;
	col=mix(scol,col,clamp(d/(px*t),0.0,1.0));
	return col;
}
mat3 lookat(vec3 fw){
	fw=normalize(fw);vec3 rt=normalize(cross(fw,vec3(0.0,1.0,0.0)));return mat3(rt,cross(rt,fw),fw);
}
float saw(float t){
	float d=abs(fract(t)-0.5);
	if(mod(t,4.0)>3.0)d=1.0-d;
	return d;
}
vec3 path(float t){
	float tx=100.0+abs(mod(t,12.0)-6.0)-3.0;
	return vec3(2.5+tx+saw(tx),0.5,t+saw(t+0.5))*5.0;
}
void legacyMain() {
	float px=0.5/size.y;
	L=normalize(vec3(0.4,0.8,-0.6));
	float tim=time*0.1;
	vec3 ro=(path(tim)+path(tim+0.1)+path(tim+0.3))/3.0;
	vec3 ta=(ro+path(tim+0.66)+path(tim+0.84))/3.0-ro;ta.y-=dot(ta,ta)*0.13;
	
	vec3 rd=lookat(ta)*normalize(vec3((2.0*gl_FragCoord.xy-size.xy)/size.y,3.0));
	//ro=eye*10.0;rd=normalize(dir);

  if (!setup_ray(eye, dir, ro, rd)) return;

	float t=DE(ro)*rndStart(),d=0.0,od=10.0;
	vec3 edge=vec3(-1.0);
	bool bGrab=false;
	vec3 col=Sky(rd);
	for(int i=0;i<64;i++){
		t+=d;
		d=DE(ro+rd*t);
		if(d>od){
			if(bGrab && od<px*t && edge.x<0.0){
				edge=vec3(edge.yz,t-od);
				bGrab=false;
			}
		}else bGrab=true;
		od=d;
		#ifdef SHOW_INTERSECTIONS
			d=max(d,0.01);
			if(ints>1){outColor = vec4(1.0,0.0,0.0,1.0);return;}
			ints=0;
		#endif
		if(t>1000.0 || d<0.00001)break;
	}
	bool bFill=false;
	d*=0.1;
	if(d<px*t && t<1000.0){
		if(edge.x>0.0)edge=edge.zxy;
		edge=vec3(edge.yz,t);
		bFill=true;
	}
	for(int i=0;i<3;i++){
		if(edge.z>0.0)col=Color(ro,rd,edge.z,px,col,bFill);
		edge=edge.zxy;
		bFill=false;
	}
	//outColor = vec4(4.0*col,1.0);
  write_pixel(dir, t, 4. * col);
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();outColor.a=-1.;}
