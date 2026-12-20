#pragma once
#include "scene.h"
#include <cstdio>
#include <array>
#include <vector>
#include <string>
#include <algorithm>
#include <map>
#include <fstream>
#include <sstream>
namespace HUD {
inline constexpr bool cancelMenu(int menu){return menu==1||menu==2||menu==3;}
inline constexpr int iterationDelta(bool a,bool b){return int(b)-int(a);}
inline constexpr int shaderDelta(bool x,bool y){return int(y)-int(x);}
inline float toastAlpha(double age){return age<0.?0.f:float(std::clamp((3.5-age)/1.5,0.,1.));}
static const unsigned short vrGlyphs[95][18]={
  {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,16,16,16,16,16,16,16,16,0,0,16,16,0,0,0,0},
  {0,0,72,72,72,72,0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,400,144,144,1022,200,72,72,511,100,36,38,0,0,0,0},
  {0,0,32,32,248,300,36,36,56,224,288,288,292,248,32,32,0,0},
  {0,0,14,17,17,17,142,96,24,230,272,272,272,224,0,0,0,0},
  {0,0,120,4,4,4,8,20,310,290,322,194,196,376,0,0,0,0},
  {0,0,16,16,16,16,0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,96,48,16,16,8,8,8,8,8,8,16,16,48,96,0,0},
  {0,0,12,24,16,16,32,32,32,32,32,32,16,16,24,12,0,0},
  {0,0,16,16,146,124,56,214,16,16,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,16,16,16,254,16,16,16,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0,48,48,48,24,8,0},
  {0,0,0,0,0,0,0,0,0,120,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0,48,48,0,0,0,0},
  {0,0,128,64,64,32,32,16,16,16,8,8,4,4,2,0,0,0},
  {0,0,120,132,132,258,258,306,306,258,258,132,132,120,0,0,0,0},
  {0,0,56,44,32,32,32,32,32,32,32,32,32,248,0,0,0,0},
  {0,0,124,134,258,256,256,128,64,32,16,8,12,510,0,0,0,0},
  {0,0,124,130,256,256,384,120,128,256,256,256,130,124,0,0,0,0},
  {0,0,96,112,80,88,72,68,68,66,510,64,64,64,0,0,0,0},
  {0,0,252,4,4,4,124,132,256,256,256,256,130,124,0,0,0,0},
  {0,0,120,140,4,2,122,134,258,258,258,258,132,120,0,0,0,0},
  {0,0,510,256,128,128,64,64,32,32,32,16,16,8,0,0,0,0},
  {0,0,120,390,258,258,390,120,388,258,258,258,132,120,0,0,0,0},
  {0,0,120,132,258,258,258,258,388,376,256,128,196,120,0,0,0,0},
  {0,0,0,0,0,0,48,48,0,0,0,0,48,48,0,0,0,0},
  {0,0,0,0,0,0,48,48,0,0,0,0,48,48,48,24,8,0},
  {0,0,0,0,0,256,480,56,14,14,56,480,256,0,0,0,0,0},
  {0,0,0,0,0,0,0,510,0,0,510,0,0,0,0,0,0,0},
  {0,0,0,0,0,2,30,112,448,448,112,30,2,0,0,0,0,0},
  {0,0,120,196,128,128,192,96,16,16,16,0,16,16,0,0,0,0},
  {0,0,0,240,392,260,484,434,274,274,274,274,434,484,4,8,240,0},
  {0,0,48,48,120,72,72,72,132,132,252,132,258,258,0,0,0,0},
  {0,0,126,386,258,258,386,126,386,258,258,258,386,126,0,0,0,0},
  {0,0,240,396,4,2,2,2,2,2,2,4,396,240,0,0,0,0},
  {0,0,62,194,130,258,258,258,258,258,258,130,194,62,0,0,0,0},
  {0,0,510,2,2,2,2,510,2,2,2,2,2,510,0,0,0,0},
  {0,0,510,2,2,2,2,254,2,2,2,2,2,2,0,0,0,0},
  {0,0,240,396,4,2,2,2,450,258,258,260,268,240,0,0,0,0},
  {0,0,258,258,258,258,258,510,258,258,258,258,258,258,0,0,0,0},
  {0,0,124,16,16,16,16,16,16,16,16,16,16,124,0,0,0,0},
  {0,0,240,128,128,128,128,128,128,128,128,128,70,60,0,0,0,0},
  {0,0,130,66,34,18,10,22,18,34,66,66,130,258,0,0,0,0},
  {0,0,2,2,2,2,2,2,2,2,2,2,2,510,0,0,0,0},
  {0,0,390,390,462,330,330,306,306,306,258,258,258,258,0,0,0,0},
  {0,0,262,262,266,266,274,274,290,290,322,322,386,386,0,0,0,0},
  {0,0,120,132,390,258,258,258,258,258,258,390,132,120,0,0,0,0},
  {0,0,126,130,258,258,258,130,126,2,2,2,2,2,0,0,0,0},
  {0,0,120,132,134,258,258,258,258,258,258,390,132,248,192,128,0,0},
  {0,0,126,130,258,258,258,386,126,130,258,258,258,514,0,0,0,0},
  {0,0,120,196,2,2,2,28,240,256,256,258,390,124,0,0,0,0},
  {0,0,511,16,16,16,16,16,16,16,16,16,16,16,0,0,0,0},
  {0,0,258,258,258,258,258,258,258,258,258,258,132,120,0,0,0,0},
  {0,0,258,258,132,132,132,132,72,72,72,120,48,48,0,0,0,0},
  {0,0,513,513,513,306,306,306,306,330,330,330,132,132,0,0,0,0},
  {0,0,258,132,132,72,72,48,48,72,72,132,132,258,0,0,0,0},
  {0,0,257,130,68,68,40,40,16,16,16,16,16,16,0,0,0,0},
  {0,0,510,256,128,64,96,32,16,24,8,4,2,510,0,0,0,0},
  {0,0,112,16,16,16,16,16,16,16,16,16,16,16,16,112,0,0},
  {0,0,2,4,4,8,8,16,16,16,32,32,64,64,128,0,0,0},
  {0,0,56,32,32,32,32,32,32,32,32,32,32,32,32,56,0,0},
  {0,0,112,216,396,774,0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1023},
  {0,12,24,48,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,248,388,256,504,262,258,386,454,380,0,0,0,0},
  {0,0,2,2,2,122,134,258,258,258,258,258,134,122,0,0,0,0},
  {0,0,0,0,0,120,132,2,2,2,2,2,132,120,0,0,0,0},
  {0,0,256,256,256,376,388,258,258,258,258,258,388,376,0,0,0,0},
  {0,0,0,0,0,120,132,258,258,510,2,2,260,248,0,0,0,0},
  {0,0,224,16,16,252,16,16,16,16,16,16,16,16,0,0,0,0},
  {0,0,0,0,0,376,388,258,258,258,258,258,388,376,256,132,120,0},
  {0,0,2,2,2,250,390,258,258,258,258,258,258,258,0,0,0,0},
  {0,0,16,16,0,28,16,16,16,16,16,16,16,254,0,0,0,0},
  {0,0,32,32,0,56,32,32,32,32,32,32,32,32,32,32,28,0},
  {0,0,2,2,2,66,34,18,10,22,34,66,130,258,0,0,0,0},
  {0,0,30,16,16,16,16,16,16,16,16,16,16,224,0,0,0,0},
  {0,0,0,0,0,126,146,146,146,146,146,146,146,146,0,0,0,0},
  {0,0,0,0,0,250,390,258,258,258,258,258,258,258,0,0,0,0},
  {0,0,0,0,0,120,132,258,258,258,258,258,132,120,0,0,0,0},
  {0,0,0,0,0,122,134,258,258,258,258,258,134,122,2,2,2,0},
  {0,0,0,0,0,376,388,258,258,258,258,258,388,376,256,256,256,0},
  {0,0,0,0,0,232,280,8,8,8,8,8,8,8,0,0,0,0},
  {0,0,0,0,0,248,262,2,6,252,384,256,386,124,0,0,0,0},
  {0,0,0,8,8,126,8,8,8,8,8,8,8,112,0,0,0,0},
  {0,0,0,0,0,258,258,258,258,258,258,258,390,380,0,0,0,0},
  {0,0,0,0,0,258,132,132,132,72,72,72,48,48,0,0,0,0},
  {0,0,0,0,0,513,513,306,306,298,330,330,132,132,0,0,0,0},
  {0,0,0,0,0,390,132,72,48,48,48,72,132,390,0,0,0,0},
  {0,0,0,0,0,258,132,132,132,72,72,80,48,48,32,16,28,0},
  {0,0,0,0,0,510,256,128,64,48,8,4,2,510,0,0,0,0},
  {0,0,96,16,16,16,16,16,16,12,16,16,16,16,16,16,96,0},
  {0,0,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16,16},
  {0,0,12,16,16,16,16,16,16,96,16,16,16,16,16,16,12,0},
  {0,0,0,0,0,0,0,0,284,226,0,0,0,0,0,0,0,0},
};
inline void putWord(Scene::U4* data,int i,uint32_t word) {
    auto &v=data[i/4]; switch(i%4){case 0:v.x=word;break;case 1:v.y=word;break;case 2:v.z=word;break;default:v.w=word;}
}
enum class Panel : int { Graphics=1, Controls=2, Parameters=3, Loading=4, Toast=5, Modal=6, Welcome=7 };
inline constexpr int columns=36, maxRows=24;
inline void fill(Scene::FrameUBO& u,const std::vector<std::string>& lines,int row,int component,Panel panel){
    const int count=std::min(maxRows,int(lines.size()));
    u.hudState={int(panel),count,row,component};
    // Physical dimensions in metres at 1.5 m. Larger than V7 to avoid subpixel glyphs.
    const bool small=panel==Panel::Parameters||panel==Panel::Loading||panel==Panel::Toast;
    const float width=panel==Panel::Parameters?.43f:panel==Panel::Loading?.585f:panel==Panel::Toast?.78f:.94f*.58f;
    const float height=width*float(count*18)/(columns*10);
    u.hudRect={panel==Panel::Parameters?-.58f:panel==Panel::Toast?-width*.5f:-width*.5f,panel==Panel::Parameters?.44f:panel==Panel::Toast?.72f:(panel==Panel::Graphics||panel==Panel::Controls)?.32f:height*.5f,width,height};
    for(auto &word:u.hudText)word={};
    for(int r=0;r<count;r++)for(int w=0;w<9;w++){
        uint32_t value=0;for(int j=0;j<4;j++){int pos=w*4+j;if((panel==Panel::Toast||panel==Panel::Welcome||(panel==Panel::Modal&&r==0))&&lines[r].size()<columns)pos-=(columns-int(lines[r].size()))/2;unsigned c=pos>=0&&pos<int(lines[r].size())?static_cast<unsigned char>(lines[r][pos]):32u;value|=(c>=32&&c<=126?c:63u)<<(8*j);}putWord(u.hudText,r*9+w,value);
    }
    for(int c=0;c<95;c++)for(int r=0;r<9;r++)putWord(u.hudFont,c*9+r,uint32_t(vrGlyphs[c][2*r])|(uint32_t(vrGlyphs[c][2*r+1])<<16));
}
// Stable action IDs, independent of the order shown in Graphics.
inline constexpr std::array<int,28> graphicsOrder={7,15,22,17,6,27,8,9,10,11,13,18,0,1,2,4,12,21,23,24,25,26,19,20,14,3,5,16};
inline std::string shaderDisplayName(const std::string& title,const std::string& key){return title.find_first_not_of(" \t\r\n")==std::string::npos?key:title;}
inline constexpr size_t graphicsValueColumn=18;
inline const char* graphicsHelp(int action){
    switch(action){
        case 0:return "Fractal detail / recursion depth";
        case 1:return "Max ray steps; quality vs GPU cost";
        case 2:return "Adapts scale near fractal surfaces";
        case 3:return "Prevents passing through surfaces";
        case 4:return "Adapts raymarch step size";
        case 5:return "Recalibrates the world scale";
        case 6:return "Internal rendering resolution";
        case 7:return "Selects the image upscaling method";
        case 8:return "Reduces detail outside the center";
        case 9:return "Size of the high-detail region";
        case 10:return "Resolution outside the center";
        case 11:return "Adapts resolution to GPU load";
        case 12:return "Maximum automatic resolution";
        case 13:return "Smooths jagged edges";
        case 14:return "Blurs distant out-of-focus areas";
        case 15:return "FSR quality vs performance preset";
        case 16:return "DLSS quality vs performance preset";
        case 18:return "Temporal anti-aliasing";
        case 19:return "Temporal AA in the foveal region";
        case 21:return "Delay between resolution updates";
        case 23:return "GPU load below which res can rise";
        case 24:return "GPU load above which res can drop";
        case 25:return "Automatic or manual target rate";
        case 26:return "Manual target refresh rate";
        case 27:return "Reprojects the alternate VR eye";
        case 28:return "Sets the depth-of-field focus";
        case 29:return "Adjusts stereo world scale";
        case 30:return "Reference for adaptive world scale";
        case 31:return "Crops horizontal VR field of view";
        case 32:return "Crops vertical VR field of view";
        case 33:return "Exits the application";
        default:return "";
    }
}
inline std::string graphicsOption(std::string label,const std::string& value){
    if(label.size()<graphicsValueColumn)label.resize(graphicsValueColumn,' ');
    else label+=' ';
    return label+value;
}
inline std::string graphicsTitle(const std::string& title,const std::string& key){return ("Graphics settings for "+shaderDisplayName(title,key)).substr(0,columns);}
inline std::string graphicsShaderLine(const std::string& title,const std::string& key){return ("SHADER: "+shaderDisplayName(title,key)).substr(0,columns);}
inline int graphicsAction(int row){return graphicsOrder.at(row);}
inline int graphicsRow(int action){return int(std::find(graphicsOrder.begin(),graphicsOrder.end(),action)-graphicsOrder.begin());}
inline int rowCount(int tab){return tab==0?int(graphicsOrder.size()):6;}
inline constexpr int graphicsHeader=3, graphicsVisible=15;
inline int graphicsFirstVisible(int row){return row<graphicsVisible?0:graphicsVisible;}
inline int graphicsPageCount(int row){return std::min(graphicsVisible,rowCount(0)-graphicsFirstVisible(row));}
static_assert(graphicsHeader+graphicsVisible+3+3==maxRows,"Graphics HUD must fit all rows");
// The visible action IDs are shared between the HUD and navigation.
inline std::vector<int> visibleGraphics(bool fsr,bool dlss,bool spatialSharp,bool foveal,bool taa,bool dof){
    std::vector<int> r{7};
    if(fsr)r.push_back(15);if(dlss)r.push_back(16);
    for(int a:{6,11,27,8})r.push_back(a);
    if(foveal){r.push_back(9);if(!dlss)r.push_back(10);}
    r.push_back(13);
    r.push_back(14);if(dof)r.push_back(28);
    for(int a:{0,1,29,2,30,31,32})r.push_back(a);return r;
}
inline int moveVisible(const std::vector<int>& rows,int current,int delta){
    if(rows.empty())return 7;auto it=std::find(rows.begin(),rows.end(),current);
    if(it==rows.end())return rows.front();int n=int(rows.size());return rows[(int(it-rows.begin())+delta+n)%n];
}
inline int navigationRepeatMs(double heldSeconds){return heldSeconds<.8?110:heldSeconds<1.6?75:45;}
inline double editRate(int scene,int row,int col){return 1.5*((scene==1&&row==0)?.04:(scene==1&&((row==8&&col==0)||(row==9&&col==2)))?2.:.12);}
// Axis sensitivity is a multiplier on movement before collision, not on IPD.
inline double moveSensitivity(double old,int dx){return VRMath::clamp(old+dx*.25,.25,5.);}
inline double rotationSensitivity(double old,int dx){return VRMath::clamp(old+dx*15.,15.,360.);}
// When entering Start with triggers already held, require release before switching tabs.
inline int tabInput(int tab,bool previousLeft,bool previousRight,bool left,bool right){
    if(left&&!previousLeft&&!(right&&!previousRight))return 0;
    if(right&&!previousRight&&!(left&&!previousLeft))return 1;
    return tab;
}
inline std::string parameterLine(int i,const Scene::V4& v){
    char buf[32];std::string line=std::to_string(i)+" ";for(float x:{v.x,v.y,v.z}){std::snprintf(buf,sizeof(buf),"%11.4f",x);if(std::string(buf).size()>11)std::snprintf(buf,sizeof(buf),"%11.4e",x);line+=buf;}return line;
}
inline std::map<int,std::array<std::string,30>> extraParams;
inline void loadExtraParams(const std::string& path,const std::vector<std::string>& keys){extraParams.clear();std::ifstream in(path);std::string l;while(std::getline(in,l)){std::istringstream s(l);std::string key,name;int row,col;if(!(s>>key>>row>>col))continue;std::getline(s,name);if(!name.empty()&&name[0]=='\t')name.erase(0,1);if(!name.empty()&&name.back()=='\r')name.pop_back();auto it=std::find(keys.begin(),keys.end(),key);if(it!=keys.end()&&row>=0&&row<10&&col>=0&&col<3)extraParams[int(it-keys.begin())][row*3+col]=name;}}
inline const char* paramName(int scene,int row,int col){
 if(scene<0||row<0||row>=10||col<0||col>=3)return nullptr;
 if(scene>=2){auto it=extraParams.find(scene);if(it==extraParams.end())return nullptr;auto& n=it->second[row*3+col];return n.empty()?nullptr:n.c_str();}
 static const char* const names[2][10][3]={
 {{"Minimum radius squared","Mandelbox scale","Julia coefficient"},{"Julia X","Julia Y","Julia Z"},{nullptr,nullptr,nullptr},{"Rotation axis X","Rotation axis Y","Rotation axis Z"},{"Rotation angle",nullptr,nullptr},{nullptr,nullptr,nullptr},{nullptr,nullptr,nullptr},{nullptr,nullptr,nullptr},{nullptr,nullptr,"DE multiplier"},{nullptr,nullptr,nullptr}},
 {{"Surface offset","Inversion size",nullptr},{"Box fold Y","Box fold X",nullptr},{"Julia X","Box fold Z",nullptr},{"Julia Z","Julia Y",nullptr},{"Offset Y","Offset X",nullptr},{"Thickness","Offset Z",nullptr},{"Green","Red",nullptr},{"Color blend","Blue",nullptr},{"Z folds","Z amplitude","Reflectivity"},{"DE multiplier","Shape radius","Reflection passes"}}};
 return names[scene][row][col];
}
inline const char* paramDescription(int scene,int row,int col){
 if(scene>=2)return paramName(scene,row,col)?"Legacy shader parameter (experimental)":"Not used in this shader";
 static const char* const desc[2][10][3]={
 {{"Minimum spherical folding radius","Scale at each fractal iteration","Julia mode only: seed weight"},{"Julia mode only: seed X","Julia mode only: seed Y","Julia mode only: seed Z"},{nullptr,nullptr,nullptr},{"Rotation axis; needs nonzero angle","Rotation axis; needs nonzero angle","Rotation axis; needs nonzero angle"},{"Rotation per iteration (radians)",nullptr,nullptr},{nullptr,nullptr,nullptr},{nullptr,nullptr,nullptr},{nullptr,nullptr,nullptr},{nullptr,nullptr,"Distance estimator safety factor"},{nullptr,nullptr,nullptr}},
 {{"Opens or closes surface passages","Inversion sphere size",nullptr},{"Folding cell width along Y","Folding cell width along X",nullptr},{"Seed offset along X","Folding cell width along Z",nullptr},{"Seed offset along Z","Seed offset along Y",nullptr},{"Basic shape offset along Y","Basic shape offset along X",nullptr},{"Changes basic shape thickness","Basic shape offset along Z",nullptr},{"Green color oscillation","Red color oscillation",nullptr},{"Mixes orbit-trap and color","Blue color oscillation",nullptr},{"Integer folding count","Z folding extent","Strength of reflected light"},{"Distance estimator safety factor","Signed radius of basic shape","Integer ray passes; GPU expensive"}}};
 auto p=desc[scene][row][col];return p?p:"Not used in this shader";
}
inline void navigateUsed(int scene,int& row,int& col,int dy,int dx,bool opening){
 if(opening&&paramName(scene,row,col))return;
 if(!dy&&!dx&&paramName(scene,row,col))return;
 // Toroidal navigation: continue past the far edge and skip unused cells.
 // Preserve the usual directional priority, then prefer the closest orthogonal cell.
 if(!opening&&(dy||dx)){
    const int extent=dy?10:3;
    const int direction=(dy?dy:dx)>0?1:-1;
    int best=10000,br=row,bc=col;
    for(int r=0;r<10;++r)for(int c=0;c<3;++c){
        if(!paramName(scene,r,c))continue;
        int primary=((dy?r-row:c-col)*direction)%extent;
        if(primary<0)primary+=extent;
        if(primary==0)continue;
        const int secondary=dy?std::abs(c-col):std::abs(r-row);
        const int score=primary*16+secondary;
        if(score<best){best=score;br=r;bc=c;}
    }
    if(best<10000){row=br;col=bc;return;}
 }
 if(paramName(scene,row,col))return;
 for(int i=0;i<10;i++)for(int j=0;j<3;j++)if(paramName(scene,i,j)){row=i;col=j;return;}
}
inline std::string parameterLineNamed(int scene,int i,const Scene::V4& v){
 (void)v;std::string line=std::to_string(i)+" ";for(int c=0;c<3;c++){auto n=paramName(scene,i,c);std::string label=n?std::string(n).substr(0,10):"--";line+=" "+label+std::string(10-label.size(),' ');}return line;
}
inline float barFraction(float value,float reference,double rate=.18){ // open-ended centered scale; no hidden clamping of edits
 // Rational compression about the preset, with at least four seconds of
 // full-trigger travel before reaching 75% of the visual bar.
 const double scale=std::max({.25,.5*std::abs(double(reference)),4.*std::abs(rate)});
 const double d=double(value)-double(reference);
 if(!std::isfinite(d))return .5f;
 return float(.5+.49*d/(scale+std::abs(d)));
}
inline void barData(Scene::FrameUBO& u,const Scene::Preset& p,const Scene::Preset& initial,int scene){for(int i=0;i<10;i++){float v[]={p.par[i].x,p.par[i].y,p.par[i].z},r[]={initial.par[i].x,initial.par[i].y,initial.par[i].z};for(int c=0;c<3;c++)putWord(u.preview,i*3+c,uint32_t(std::round(barFraction(v[c],r[c],editRate(scene,i,c))*65535.f)));}}
inline float& component(Scene::V4& v,int i){return i==0?v.x:i==1?v.y:v.z;}
inline double trigger(unsigned v){return v<=20?0.:std::pow((v-20)/235.,2.);}
inline float edit(float value,double amount,double rate,double dt){double n=double(value)+amount*rate*VRMath::clamp(dt,0.,.1);return std::isfinite(n)&&std::abs(n)<1e6?float(n):value;}
inline void navigate(int& row,int& col,int dy,int dx,bool opening){if(opening)return;row=(row+dy+10)%10;col=(col+dx+3)%3;}
}
