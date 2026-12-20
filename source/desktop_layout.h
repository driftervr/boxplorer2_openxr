#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <vector>
namespace Desktop {
inline std::array<float,4> tangents(uint32_t w,uint32_t h){const float y=float(std::max(1u,h))/float(std::max(1u,w));return {-1.f,1.f,-y,y};}
inline double displayHz(unsigned hz){return hz>=30&&hz<=360?double(hz):60.;}
struct Rect {float x=0,y=0,w=0,h=0;};
struct Hit {int row=-1,column=-1;};
inline constexpr float panelScale=.50f; // 2/3 of V13.26's .75
inline constexpr int modalPanel=6, welcomePanel=7;
inline float welcomeAlpha(double age){
    if(age<0.||age>=5.)return 0.f;
    float t=float(std::clamp(5.-age,0.,1.));return t*t*(3.f-2.f*t);
}
// On AZERTY, Z is also the physical forward key. In Parameters it edits only.
inline bool parameterIncrease(int menu,bool forwardW,bool forwardZ,bool w,bool z){
    return (menu==2&&(w||z))||(menu==0&&((w&&!forwardW)||(z&&!forwardZ)));
}
inline constexpr float canvasWidth=376.f;
inline constexpr float canvasHeight(int rows){return float(rows*18+12);}
// Normalized window coordinates, with identical pixel aspect and padding to composite.frag.
inline Rect panelRect(uint32_t w,uint32_t h,int rows,int kind){
    if(!w||!h||rows<=0)return {};
    const float aspect=float(w)/float(h), ratio=canvasHeight(rows)/canvasWidth;
    const float fitRatio=(kind==1||kind==2)?canvasHeight(24)/canvasWidth:ratio;
    const float width=panelScale*std::min(kind==3?.48f:kind==5?.5f:.58f,.90f/(aspect*fitRatio));
    const float height=width*aspect*ratio;
    return {kind==3?.035f:(1.f-width)*.5f, (kind==1||kind==2||kind==4||kind==modalPanel||kind==welcomePanel)?(1.f-height)*.5f:.045f,width,height};
}
// Both the desktop and VR pointer hit the same 36-column, padded HUD canvas.
inline Hit canvasHit(int rows,float x,float y){
    if(rows<=0)return {};
    const float gx=x*canvasWidth-8.f,gy=y*canvasHeight(rows)-6.f;
    if(gx<0||gx>=360||gy<0||gy>=rows*18)return {};
    return {int(gy/18.f),int(gx/10.f)};
}
inline Hit hit(Rect rect,int rows,int x,int y,int w,int h){
    if(w<=0||h<=0||rows<=0||rect.w<=0||rect.h<=0)return {};
    return canvasHit(rows,(float(x)/w-rect.x)/rect.w,(float(y)/h-rect.y)/rect.h);
}
enum class MouseMode { Free, Idle, Look, Menu };
inline MouseMode mouseMode(bool desktop,bool focused,bool menu,bool rightDown){
    if(!focused)return MouseMode::Free;
    if(menu)return desktop?MouseMode::Free:MouseMode::Menu;
    if(rightDown)return MouseMode::Look;
    return desktop?MouseMode::Free:MouseMode::Idle;
}
// VR pointer lives in panel space, independent of headset pose, eye, resolution, and FOV.
// Packed into unusedMask.w, preserving bits 0..2 (desktop, pad, keyboard).
inline constexpr uint32_t cursorFlag=8u;
struct Cursor {
    float x=.5f,y=.5f;
    void center(){x=y=.5f;}
    void move(double dx,double dy,int rows){
        x=float(std::clamp(double(x)+dx/500.,.008,.992));
        y=float(std::clamp(double(y)+dy/(500.*canvasHeight(std::max(1,rows))/canvasWidth),.008,.992));
    }
    uint32_t packed()const{
        auto q=[](float v){return uint32_t(std::lround(std::clamp(v,0.f,1.f)*4095.f));};
        return cursorFlag|(q(x)<<8)|(q(y)<<20);
    }
    Hit hit(int rows)const{auto p=packed();return canvasHit(rows,float((p>>8)&4095u)/4095.f,float((p>>20)&4095u)/4095.f);}
};
inline bool previewHit(Hit h,int firstPreviewRow){return h.row>=firstPreviewRow&&h.row<firstPreviewRow+6&&h.column>=8&&h.column<28;}
// Reserve two non-interactive rows for the separator and contextual help.
inline constexpr int graphicsSlots=15;
inline constexpr int graphicsSeparator=-2, graphicsHelpRow=-3;
inline std::vector<int> graphicsPage(const std::vector<int>& all,int active){
    std::vector<int> ordinary;for(int a:all)if(a!=33)ordinary.push_back(a);
    const int n=int(ordinary.size()),pos=int(std::find(ordinary.begin(),ordinary.end(),active)-ordinary.begin());
    const int first=std::clamp(pos-graphicsSlots+1,0,std::max(0,n-graphicsSlots));
    std::vector<int> page(ordinary.begin()+first,ordinary.begin()+std::min(n,first+graphicsSlots));
    page.push_back(graphicsSeparator);page.push_back(graphicsHelpRow);page.push_back(33);return page;
}
inline int graphicsHitAction(const std::vector<int>& page,int row){return row>=3&&row-3<int(page.size())?std::max(-1,page[row-3]):-1;}
inline bool cursorHidden(bool desktop,bool focused,bool locked,bool menu,bool pad){return focused&&(locked||(desktop&&(!menu||pad)));}

inline bool fullscreenDoubleClick(bool desktop,int menu,bool doubleClick){return desktop&&menu==0&&doubleClick;}
inline double wheelSpeed(double speed,int detents){return std::clamp(speed*std::pow(1.15,double(detents)),.02,50.);}
}
