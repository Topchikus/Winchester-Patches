// Stand-in for the game thread, settings store and video device only.
// Compile the shipped adapter against the pinned DS2Fix headers.
#include "WinchesterDS.cpp"
namespace {
int calls=0,ticks=0,held=0,writes=0;
unsigned width=1920,height=1080;
void (*callback)()=nullptr;
}
namespace fixes::framelimiter {
bool Loading(){return ticks<18;}
bool LoadActive(){return false;}
void AddTickListener(void(*fn)(),std::source_location){callback=fn;}
}
namespace d3d9hook {
bool BackBufferSize(unsigned& w,unsigned& h){w=width;h=height;return true;}
}
namespace fixes::resolution {
LiveInfo GetLiveInfo(){LiveInfo i{};i.available=true;return i;}
bool ProbeSetResolution(int w,int h,double){
    if(framelimiter::Loading()||w!=3440||h!=1440)return false;
    calls++;held=12;return true;
}
}
namespace settings {
static Setting item{};
static Value current{};
const Setting* Find(const wchar_t* section,const wchar_t* key){
    item.section=section;item.key=key;item.apply=[](){};
    item.kind=Kind::Float;item.min=0;item.max=360;
    if(!_wcsicmp(key,L"HideAll"))item.kind=Kind::Bool;
    return &item;
}
bool WriteMemory(const Setting& entry,const Value& v){
    if(fixes::framelimiter::Loading())return true;
    if(!_wcsicmp(entry.key,L"Scale")&&std::abs(v.f-1.3f)>.001f)return true;
    if(!_wcsicmp(entry.key,L"RenderScale")&&v.f!=75)return true;
    if(!_wcsicmp(entry.key,L"MaxFps")&&v.f!=90)return true;
    if(!_wcsicmp(entry.key,L"HideAll")&&v.f!=1)return true;
    current=v;writes++;return false;
}
Value Read(const Setting&){return current;}
}
int main(){
    using namespace WinchesterDS;
    Install();
    if(!callback||!bus)return 2;
    for(;ticks<1000;ticks++){
        callback();
        if(held>0){
            if(bus[9]!=1||bus[10]==bus[8])return 3;
            if(!--held){width=3440;height=1440;}
        }
        if(bus[5])return writes==11&&calls==1&&width==3440?0:4;
        Sleep(10);
    }
    return 5;
}
