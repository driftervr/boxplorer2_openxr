#version 450
#extension GL_GOOGLE_include_directive : require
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
layout(set=0,binding=1) uniform sampler2D inputImage;
layout(set=0,binding=3) uniform sampler2D centerImage;
layout(set=0,binding=4) uniform sampler2D depthImage;
layout(std430,set=0,binding=6) readonly buffer PreviewData { uint pixels[]; } previewHD;
vec3 previewPixel(ivec2 p){p=clamp(p,ivec2(0),ivec2(639,359));uint v=previewHD.pixels[p.y*640+p.x];return vec3(float(v&255u),float((v>>8)&255u),float((v>>16)&255u))/255.;}
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#define FSR_RCAS_F 1
AF4 FsrRcasLoadF(ASU2 p){return texelFetch(inputImage,clamp(p,ivec2(0),textureSize(inputImage,0)-1),0);}
void FsrRcasInputF(inout AF1 r,inout AF1 g,inout AF1 b){}
#include "ffx_fsr1.h"
vec3 srgbDecode(vec3 c) {
  c=clamp(c,0.0,1.0);
  return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),c));
}
float hudInk(vec2 g){
    ivec2 ip=ivec2(floor(g));
    if(any(lessThan(ip,ivec2(0)))||ip.x>=360||ip.y>=frame.hudState.y*18)return 0.0;
    ivec2 cell=ip/ivec2(10,18),pixel=ip%ivec2(10,18);
    int word=cell.y*9+cell.x/4;
    uint bits=frame.hudText[word/4][word%4];
    uint ch=(bits>>uint(8*(cell.x%4)))&255u;
    int fontWord=int(clamp(ch,32u,126u)-32u)*9+pixel.y/2;
    uint glyph=frame.hudFont[fontWord/4][fontWord%4];
    uint scan=(glyph>>uint((pixel.y%2)*16))&1023u;
    return float((scan>>uint(pixel.x))&1u);
}
float padLine(vec2 p,vec2 a,vec2 b){vec2 d=b-a;return length(p-a-d*clamp(dot(p-a,d)/max(dot(d,d),.0001),0.,1.));}
float padRing(vec2 p,vec2 c,float r){return abs(length(p-c)-r);}
float padDiagram(vec2 p){
    // Xbox-style asymmetric sticks and face buttons, no redundant button names.
    float d=1000.;
    const vec2 outline[25]=vec2[](vec2(31,20),vec2(43,13),vec2(57,14),vec2(73,24),vec2(107,24),vec2(123,14),vec2(137,13),vec2(149,20),vec2(157,34),vec2(170,76),vec2(174,100),vec2(170,110),vec2(161,113),vec2(150,104),vec2(132,82),vec2(111,76),vec2(69,76),vec2(48,82),vec2(30,104),vec2(19,113),vec2(10,110),vec2(6,100),vec2(10,76),vec2(23,34),vec2(31,20));
    for(int i=0;i<24;i++)d=min(d,padLine(p,outline[i],outline[i+1]));
    d=min(d,padRing(p,vec2(46,38),13.));d=min(d,padRing(p,vec2(46,38),8.));
    d=min(d,padRing(p,vec2(109,68),13.));d=min(d,padRing(p,vec2(109,68),8.));
    d=min(d,padRing(p,vec2(137,28),6.));d=min(d,padRing(p,vec2(150,41),6.));d=min(d,padRing(p,vec2(137,54),6.));d=min(d,padRing(p,vec2(124,41),6.));
    d=min(d,padRing(p,vec2(79,35),4.));d=min(d,padRing(p,vec2(101,35),4.));d=min(d,padRing(p,vec2(90,25),5.));
    const vec2 crossPts[13]=vec2[](vec2(63,55),vec2(73,55),vec2(73,63),vec2(81,63),vec2(81,73),vec2(73,73),vec2(73,81),vec2(63,81),vec2(63,73),vec2(55,73),vec2(55,63),vec2(63,63),vec2(63,55));
    for(int i=0;i<12;i++)d=min(d,padLine(p,crossPts[i],crossPts[i+1]));
    d=min(d,padLine(p,vec2(28,15),vec2(53,8)));d=min(d,padLine(p,vec2(127,8),vec2(152,15)));
    d=min(d,padLine(p,vec2(40,11),vec2(0,-27)));d=min(d,padLine(p,vec2(31,20),vec2(0,-9)));
    d=min(d,padLine(p,vec2(140,11),vec2(180,-27)));d=min(d,padLine(p,vec2(149,20),vec2(180,-9)));
    // Callouts terminate near the labels. Separate lines for move and boost.
    d=min(d,padLine(p,vec2(33,38),vec2(0,27)));d=min(d,padLine(p,vec2(43,51),vec2(0,45)));d=min(d,padLine(p,vec2(55,68),vec2(0,81)));
    d=min(d,padLine(p,vec2(143,28),vec2(180,27)));d=min(d,padLine(p,vec2(156,41),vec2(180,45)));d=min(d,padLine(p,vec2(143,54),vec2(180,63)));d=min(d,padLine(p,vec2(124,47),vec2(180,81)));d=min(d,padLine(p,vec2(122,68),vec2(180,99)));d=min(d,padLine(p,vec2(109,81),vec2(180,117)));
    d=min(d,padLine(p,vec2(79,31),vec2(55,-16)));d=min(d,padLine(p,vec2(101,31),vec2(125,-16)));
    return d;
}

void drawHUD(){
    if(frame.hudState.x==0)return;
    float tx=mix(frame.frustum.x,frame.frustum.y,uv.x),ty=mix(frame.frustum.w,frame.frustum.z,uv.y);
    vec3 ray=frame.hudR.xyz*tx+frame.hudU.xyz*ty+frame.hudF.xyz;
    // Evaluate derivatives before the panel clip, so quads on its boundary agree.
    vec2 p=frame.hudEye.xy+ray.xy*((-1.5-frame.hudEye.z)/min(ray.z,-0.001));
    bool desktop=(frame.unusedMask.w&1u)!=0u;
    vec2 coord=desktop?(uv-frame.hudRect.xy)/frame.hudRect.zw:vec2((p.x-frame.hudRect.x)/frame.hudRect.z,(frame.hudRect.y-p.y)/frame.hudRect.w);
    vec2 dims=vec2(360.,float(frame.hudState.y*18));
    vec2 canvas=coord*(dims+vec2(16.,12.));
    vec2 g=canvas-vec2(8.,6.);
    vec2 gx=dFdx(g),gy=dFdy(g);
    if((!desktop&&ray.z>=-0.001)||any(lessThan(coord,vec2(0)))||any(greaterThanEqual(coord,vec2(1))))return;
    // Rounded frame, interior margins, header, tab bar, selection and footer.
    vec2 halfSize=(dims+vec2(16.,12.))*.5;
    vec2 boxD=abs(canvas-halfSize)-halfSize+vec2(5.);
    float edgeDist=length(max(boxD,vec2(0)))+min(max(boxD.x,boxD.y),0.)-5.;
    float edgeAA=max(.5,.5*(length(gx)+length(gy)));
    float panelAlpha=1.-smoothstep(-edgeAA,edgeAA,edgeDist);
    if(panelAlpha<=0.)return;
    int row=int(floor(g.y/18.)),col=int(floor(g.x/10.));
    int kind=frame.hudState.x;
    bool inside=g.x>=0.&&g.x<dims.x&&g.y>=0.&&g.y<dims.y;
    bool tabs=kind==1||kind==2||kind==4;
    bool activeTab=tabs&&row==1&&((kind==1&&g.x<180.)||(kind==2&&g.x>=180.)||(kind==4&&int(g.x/180.)==frame.hudState.w));
    int comp=frame.hudState.w;
    bool selected=inside&&row==frame.hudState.z&&(kind==4||comp<0||(col>=2+11*comp&&col<13+11*comp));
    bool title=row==0;
    bool footer=row>=frame.hudState.y-2;
    vec3 bg=vec3(.025,.045,.075),fg=vec3(.92,.97,1.);
    float opacity=.69;
    if(inside&&row%2==1)bg=vec3(.041,.065,.105);
    if(title){bg=vec3(.055,.15,.25);fg=vec3(.62,.86,1.);opacity=.82;}
    if(tabs&&row==1){bg=activeTab?vec3(.12,.35,.54):vec3(.06,.09,.15);fg=activeTab?vec3(.80,.96,1.):vec3(.58,.68,.78);opacity=.82;}
    if(footer){fg=vec3(.65,.78,.88);}
    if(selected){bg=vec3(.12,.35,.55);fg=vec3(.85,.98,1.);opacity=.84;}
    if(edgeDist>-1.6){bg=vec3(.27,.53,.74);opacity=.88;}
    // A one-glyph-pixel font cannot survive point sampling on a small HUD.
    // Integrate 16 stratified samples over the actual projected pixel footprint.
    float ink=0.;
    if(inside||g.x>=-2.&&g.x<dims.x+2.&&g.y>=-2.&&g.y<dims.y+2.){
        for(int j=0;j<4;j++)for(int i=0;i<4;i++){
            vec2 samplePos=g+gx*((float(i)+.5)/4.-.5)+gy*((float(j)+.5)/4.-.5);
            ink+=hudInk(samplePos);
        }
        ink=clamp(ink/16.*1.22,0.,1.);
    }
    if(kind==3&&inside&&row>=2&&row<12&&col>=2&&col<35){int cellIndex=(row-2)*3+clamp((col-2)/11,0,2);bool disabled=(frame.unusedMask.x&(1u<<uint(cellIndex)))!=0u;
      if(disabled)fg=vec3(.35,.43,.50);else{float x=mod(g.x-20.,110.);float y=mod(g.y,18.);float v=float(frame.preview[cellIndex/4][cellIndex%4])/65535.;if(x>2.&&x<108.&&y>2.&&y<16.){bg=mix(bg,vec3(.12,.22,.33),.7);if(x<2.+106.*v)bg=selected?vec3(.16,.50,.66):vec3(.11,.31,.43);if(abs(x-55.)<.6)bg=mix(bg,vec3(.45,.55,.65),.5);opacity=.88;}}}
    if(kind==2&&((frame.unusedMask.w&4u)==0u)&&row>=10&&row<=18&&g.x>=105.&&g.x<245.){
        float shape=1.-smoothstep(.65,.65+max(.7,edgeAA),padDiagram(vec2((g.x-105.)*180./140.,g.y-216.)));
        if(shape>ink){ink=shape;fg=vec3(.78,.76,.58);}
    }
    if(kind==7){bg=vec3(.025,.045,.075);fg=vec3(.92,.97,1.);opacity=.7;}
    if(kind==5||kind==7)panelAlpha*=clamp(frame.post.z,0.,1.);
    if(kind==1&&inside&&frame.unusedMask.x!=0u){
        int quitRow=int(frame.unusedMask.x)-1;
        if(row==quitRow-2){fg=vec3(.55,.70,.82);bg=vec3(.025,.045,.075);}
        if(row==quitRow-1){fg=vec3(.78,.89,.97);bg=vec3(.025,.045,.075);}
    }
    if(kind==1&&row>=0&&row<24&&(frame.unusedMask.y&(1u<<uint(row)))!=0u)fg=vec3(.42,.50,.58);
    if(kind==1&&inside&&frame.unusedMask.x!=0u&&row==int(frame.unusedMask.x)-1)fg=vec3(.55,1.,.60);
    if((kind==1||kind==2)&&row==2&&col<18&&frame.unusedMask.z!=0u)fg=frame.unusedMask.z==2u?vec3(1.,.35,.32):vec3(.39,.91,.53);
    if(frame.flags.y!=0){bg=srgbDecode(bg);fg=srgbDecode(fg);}
    outColor.rgb=mix(outColor.rgb,bg,opacity*panelAlpha);
    outColor.rgb=mix(outColor.rgb,fg,ink*panelAlpha);
    if(kind==4 && frame.postFlags.w!=0 && g.x>=84. && g.x<276. && g.y>=288. && g.y<396.){
        vec2 p=(g-vec2(84.,288.))*vec2(640./192.,360./108.)-.5;
        ivec2 i=ivec2(floor(p));vec2 f=fract(p);
        vec3 pic=mix(mix(previewPixel(i),previewPixel(i+ivec2(1,0)),f.x),mix(previewPixel(i+ivec2(0,1)),previewPixel(i+ivec2(1,1)),f.x),f.y);
        outColor.rgb=mix(outColor.rgb,frame.flags.y!=0?srgbDecode(pic):pic,panelAlpha);
    }
    // Draw the same panel-local cursor in both eyes, on top of text and preview.
    if(!desktop&&(frame.unusedMask.w&8u)!=0u&&kind!=5){
        vec2 cursor=vec2(float((frame.unusedMask.w>>8)&4095u),float((frame.unusedMask.w>>20)&4095u))/4095.;
        vec2 d=(coord-cursor)*(dims+vec2(16.,12.));
        // Arrow with its tip at the actual hit-test position, dark outline for contrast.
        float arrow=max(max(-d.x,-d.y),max(d.x-d.y*.72,d.y+d.x*.42-19.));
        float aa=max(.65,edgeAA*.65);
        float outline=1.-smoothstep(1.-aa,1.+aa,arrow);
        float fill=1.-smoothstep(-aa,aa,arrow);
        outColor.rgb=mix(outColor.rgb,vec3(.015),outline);
        outColor.rgb=mix(outColor.rgb,vec3(1.),fill);
    }
}

float centerWeight(vec2 p){if(frame.postFlags.x==0)return 0.;vec2 q=(p-frame.fovea.xy)/frame.fovea.zw;return 1.-smoothstep(.76,1.,length(q*2.-1.));}
vec3 spatialSample(sampler2D im,vec2 p,vec2 target){vec2 sz=vec2(textureSize(im,0));vec2 ratio=sz/max(target,vec2(1));if(max(ratio.x,ratio.y)<=1.001)return texture(im,p).rgb;vec2 d=.25/max(target,vec2(1));return .25*(texture(im,p+vec2(-d.x,-d.y)).rgb+texture(im,p+vec2(d.x,-d.y)).rgb+texture(im,p+vec2(-d.x,d.y)).rgb+texture(im,p+d).rgb);}
vec3 sampleScene(vec2 p){vec2 target=vec2(frame.hudEye.w,frame.hudR.w);vec3 a=spatialSample(inputImage,p,target);if(frame.postFlags.x==0)return a;vec2 q=(p-frame.fovea.xy)/frame.fovea.zw;return mix(a,spatialSample(centerImage,clamp(q,0.,1.),target*frame.fovea.zw),centerWeight(p));}
float nearestDepth(sampler2D image,vec2 p){ivec2 sz=textureSize(image,0);return texelFetch(image,clamp(ivec2(p*vec2(sz)),ivec2(0),sz-1),0).a;}
float depthAt(vec2 p){if(centerWeight(p)>.5)return nearestDepth(centerImage,(p-frame.fovea.xy)/frame.fovea.zw);return nearestDepth(depthImage,p);}
float luma(vec3 x){return dot(x,vec3(.299,.587,.114));}
void main(){
 vec2 px=1./vec2(frame.hudEye.w,frame.hudR.w);vec3 c=sampleScene(uv);
 if(frame.flags.z==1&&frame.post.w>0.){vec3 a;uvec4 con;FsrRcasCon(con,-log2(max(.001,frame.post.w)));FsrRcasF(a.r,a.g,a.b,uvec2(gl_FragCoord.xy),con);c=mix(a,c,centerWeight(uv));}
 if(frame.postFlags.y!=0){ // FXAA directional contrast filter
  float nw=luma(sampleScene(uv+px*vec2(-1,-1))),ne=luma(sampleScene(uv+px*vec2(1,-1))),sw=luma(sampleScene(uv+px*vec2(-1,1))),se=luma(sampleScene(uv+px));float m=luma(c);
  float lo=min(m,min(min(nw,ne),min(sw,se))),hi=max(m,max(max(nw,ne),max(sw,se)));
  if(hi-lo>max(.04,hi*.125)){vec2 dir=vec2(-((nw+ne)-(sw+se)),(nw+sw)-(ne+se));dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+max((nw+ne+sw+se)*.03125,.0078)),vec2(-8),vec2(8))*px;
  vec3 a=.5*(sampleScene(uv-dir/6.)+sampleScene(uv+dir/6.));vec3 b=.5*a+.25*(sampleScene(uv-dir*.5)+sampleScene(uv+dir*.5));c=(luma(b)<lo||luma(b)>hi)?a:b;}
 }
 if(frame.postFlags.z!=0){float d=depthAt(uv);float blur=d<0.?3.:clamp(max(0.,d-frame.post.y)*1.6,0.,4.);if(blur>.35){vec3 sum=c;float weights=1.;for(int i=0;i<8;i++){float a=float(i)*.785398;vec2 q=uv+vec2(cos(a),sin(a))*px*blur;float ds=depthAt(q);float w=(d<0.&&ds<0.)?1.:(d<0.||ds<0.)?0.:exp(-abs(ds-d)*3.);sum+=sampleScene(q)*w;weights+=w;}c=sum/weights;}}
 // Independent final reconstruction sharpness; conservative local-range clamp.
 if(frame.controls1.w>0.){
  vec3 n=sampleScene(uv-vec2(0.,px.y)),s=sampleScene(uv+vec2(0.,px.y)),e=sampleScene(uv+vec2(px.x,0.)),w=sampleScene(uv-vec2(px.x,0.));
  vec3 base=sampleScene(uv),lo=min(base,min(min(n,s),min(e,w))),hi=max(base,max(max(n,s),max(e,w)));
  c=clamp(c+frame.controls1.w*.65*(base-.25*(n+s+e+w)),min(lo,c),max(hi,c));
 }
 c=clamp(c,0.,1.);
 // FSR3 output is already linear. Other existing reconstructions are display-encoded.
 if(frame.flags.w!=0)outColor=vec4(frame.flags.y!=0?c:mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,step(vec3(.0031308),c)),1.);
 else outColor=vec4(frame.flags.y!=0?srgbDecode(c):c,1.);
 drawHUD();
}
