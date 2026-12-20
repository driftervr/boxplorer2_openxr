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


layout(set=0,binding=10) uniform sampler2D iChannel0;
#define texture2D texture
#define texture2DLod textureLod
#define PI 3.141592653589793
// Created by inigo quilez - iq/2013
// License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License.


vec2 iResolution = vec2(xres, yres);
float iGlobalTime = time;

// From http://blog.hvidtfeldts.net/
//#define PI 3.14159265358979323
vec3 equirectangularMap(sampler2D texSampler, vec3 dir) {
  vec3 d = normalize(dir);
  // Convert (normalized) dir to spherical coordinates. 
  vec2 longlat = vec2(atan(d.y,d.x),acos(d.z));
  // Normalize, and lookup in equirectangular map.
  vec2 uv = clamp(longlat / vec2(2.0*PI, PI), -1., 1.);
  //uv = uv * .5 + vec2(.5);
  return //pow(texture2D(texSampler,uv).rrr, vec3(1./2.2, 1./2.2, 1./2.2));
         vec3(texture2D(texSampler,uv).r);
}

vec3 hash3( float n )
{
  return fract(sin(vec3(n,n+1.0,n+2.0))*vec3(43758.5453123,22578.1459123,19642.3490423));
}

vec3 noise( in float x )
{
  float p = floor(x);
  float f = fract(x);
  f = f*f*(3.0-2.0*f);
  return mix( hash3(p+0.0), hash3(p+1.0),f);
}


mat4 rotationMat( in vec3 xyz )
{
  vec3 si = sin(xyz);
  vec3 co = cos(xyz);

  return mat4(
    co.y*co.z,                co.y*si.z,               -si.y,       0.0,
    si.x*si.y*co.z-co.x*si.z, si.x*si.y*si.z+co.x*co.z, si.x*co.y,  0.0,
    co.x*si.y*co.z+si.x*si.z, co.x*si.y*si.z-si.x*co.z, co.x*co.y,  0.0,
    0.0,                      0.0,                      0.0,        1.0 );
}

const float s = 1.1;

mat4 mm;

vec3 map( vec3 p )
{
//return vec3( length(p)-0.5, 1.0, 1.0 );

  float k = 1.0;
  float m = 1e10;
  for( int i=0; i<22; i++ ) 
  {
    m = min( m, dot(p,p)/(k*k) );
    p = (mm*vec4((abs(p)),1.0)).xyz;
    k*= s;
  }
  

  float d = (length(p)-0.25)/k;
  float h = p.z - 0.35*p.x;
  
  return vec3( d, m, h );
}

vec3 intersect( in vec3 ro, in vec3 rd )
{
  float maxd = 10.0;
  float precis = 0.0002;
  float h = 1.0;
  float t = 0.0;
  float d = 0.0;
  float m = 1.0;
  for( int i=0; i<128; i++ )
  {
#if 1
    if( h>precis && t<maxd )
    {
      t += h;
      vec3 res = map( ro+rd*t );
      h = res.x;
      d = res.y;
      m = res.z;
    }
#else
    if( h<precis||t>maxd ) break;
    t += h;
    vec3 res = map( ro+rd*t );
    h = res.x;
    d = res.y;
    m = res.z;
#endif    
    }

    if( t>maxd ) m=-1.0;
    return vec3( t, d, m );
}

vec3 calcNormal( in vec3 pos, float e )
{
  vec3 eps = vec3(e,0.0,0.0);

  return normalize( vec3(
           map(pos+eps.xyy).x - map(pos-eps.xyy).x,
           map(pos+eps.yxy).x - map(pos-eps.yxy).x,
           map(pos+eps.yyx).x - map(pos-eps.yyx).x ) );
}

float softshadow( in vec3 ro, in vec3 rd, float mint, float k )
{
  float res = 1.0;
  float t = mint;
  for( int i=0; i<32; i++ )
    {
    float h = map(ro + rd*t).x;
    h = max( h, 0.0 );
    res = min( res, k*h/t );
    t += clamp( h, 0.001, 0.1 );
    }
  return clamp(res,0.0,1.0);
}

float calcAO( in vec3 pos, in vec3 nor )
{
  float totao = 0.0;
  for( int aoi=0; aoi<16; aoi++ ) {
    vec3 aopos = -1.0+2.0*hash3(float(aoi)*213.47);
    aopos *= sign( dot(aopos,nor) );
    aopos = pos + nor*0.01 + aopos*0.04;
    float dd = clamp( map( aopos ).x*4.0, 0.0, 1.0 );
    totao += dd;
  }
  totao /= 16.0;
  
  return clamp( totao*totao*50.0, 0.0, 1.0 );
}

void legacyMain(void)
{
  vec2 q = gl_FragCoord.xy / iResolution.xy;
  vec2 p = -1.0 + 2.0 * q;
  p.x *= iResolution.x/iResolution.y;
  vec2 m = vec2(0.5);

  //if( iMouse.z>0.0 ) m = iMouse.xy/iResolution.xy;

    // animation  
  float time = iGlobalTime;
  time += 15.0*smoothstep(  15.0, 25.0, iGlobalTime );
  time += 20.0*smoothstep(  65.0, 80.0, iGlobalTime );
  time += 35.0*smoothstep( 105.0, 135.0, iGlobalTime );
  time += 20.0*smoothstep( 165.0, 180.0, iGlobalTime );
  time += 40.0*smoothstep( 220.0, 290.0, iGlobalTime );
  time +=  5.0*smoothstep( 320.0, 330.0, iGlobalTime );
  float time1 = (time-10.0)*1.5 - 167.0;
  float time2 = time;
  
  mm = rotationMat( vec3(0.4,0.1,3.4) + 
                    0.15*sin(0.1*vec3(0.40,0.30,0.61)*time1) + 
                    0.15*sin(0.1*vec3(0.11,0.53,0.48)*time1));
  mm[0].xyz *= s; 
  mm[1].xyz *= s;
  mm[2].xyz *= s; 
  mm[3].xyz = vec3( 0.15, 0.05, -0.07 ) + 0.05*sin(vec3(0.0,1.0,2.0) + 0.2*vec3(0.31,0.24,0.42)*time1);
  
#if 0
  // camera
  float an = 1.0 + 0.1*time2 - 6.2*m.x;
  float cr = 0.15*sin(0.2*time2);
  vec3 ro = (2.4 + 0.6*smoothstep(10.0,20.0,time2))*vec3(sin(an),0.25,cos(an));
  vec3 ta = vec3( 0.0, 0.0 + 0.13*cos(0.3*time2), 0.0 );
  ta += 0.05*noise(  0.0 + 1.0*time );
  ro += 0.05*noise( 11.3 + 1.0*time );
  vec3 ww = normalize( ta - ro );
  vec3 uu = normalize( cross(ww,vec3(sin(cr),cos(cr),0.0) ) );
  vec3 vv = normalize( cross(uu,ww));
  vec3 rd = normalize( p.x*uu + p.y*vv + 3.0*ww );
#else
  vec3 ro, rd;
  if (!setup_ray(eye, dir, ro, rd)) {  // boxplorify view
    return;
  }
#endif

  // raymarch
  vec3 tmat = intersect(ro,rd);
  
  // shade
  vec3 col = vec3(0.0);
  if( tmat.z>-0.5 ) {
    // geometry
    vec3 pos = ro + tmat.x*rd;
    vec3 nor = calcNormal(pos, 0.005);
    vec3 sor = calcNormal(pos, 0.010);

      // material
    vec3 mate = vec3(1.0);
    mate = mix( vec3(0.5,0.5,0.2), vec3(0.5,0.3,0.0), 0.5 + 0.5*sin(4.0+8000.0*tmat.y)  );
    mate = mix( vec3(1.0,0.9,0.8), mate, 0.5 + 0.5*sin(4.0+20.0*tmat.z) );
  
    // lighting
    float occ = 1.1*calcAO( pos, nor );
    occ *= 0.75 + 0.25*clamp(tmat.y*400.0,0.0,1.0);
  
    // diffuse
    col = vec3(0.0);
    for( int i=0; i<32; i++ ) {
      //vec3 rr = normalize(-1.0 + 2.0*texture2D( iChannel2, vec2((0.5+float(i)),0.5)/256.0,-100.0).xyz);
      vec3 rr = normalize(-1.0 + 2.0*hash3(float(i)*123.5463));
      rr = normalize( nor + 7.0*rr );
      rr = rr * sign(dot(nor,rr));                
      float ds = occ;//softshadow( pos, rr, 0.01, 32.0 );
      col += pow( equirectangularMap( iChannel0, rr ).xyz, vec3(2.2) ) * dot(rr,nor) * ds;
    }
    col /= 32.0;                    

    col *= 1.6;

      // subsurface   
    col *= 1.0 + 1.0*vec3(1.0,0.6,0.1)*pow(clamp(1.0+dot(rd,sor),0.0,1.0),2.0)*vec3(1.0);
  
      // specular   
    float fre = pow( clamp(1.0+dot(rd,nor),0.0,1.0), 5.0 );
    vec3 ref = reflect( rd, nor );
    float rs = softshadow( pos, ref, 0.01, 32.0 );
    col += 1.5 * (0.04 + 12.0*fre) * occ * pow( equirectangularMap( iChannel0, ref ).xyz, vec3(2.0) ) * rs;

    col *= mate;
  } else {
    // background   
    col = pow( equirectangularMap( iChannel0, rd ).xyz, vec3(2.2) );
    tmat.x = 0.;
  }

  // gamma
  col = pow( clamp( col, 0.0, 1.0 ), vec3(0.45) );

  // vigneting
  col *= 0.5 + 0.5*pow( 16.0*q.x*q.y*(1.0-q.x)*(1.0-q.y), 0.1 );
  
  write_pixel(dir, tmat.x, col);  // boxplorify write
}

void main(){initRay();outColor=vec4(0,0,0,-1);legacyMain();outColor.a=-1.;}
