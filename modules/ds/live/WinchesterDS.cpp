// Winchester's display-only adapter for DS2Fix 1.1.0. All writes use the
// original settings registry and the original game-thread resize request.
#include <windows.h>
#include <cwchar>
#include <cmath>
#include "settings.h"
#include "fixes/framelimiter.h"
#include "fixes/resolution.h"
#include "d3d9hook.h"
namespace WinchesterDS {
namespace {
struct Key { const wchar_t* section; const wchar_t* name; };
constexpr Key keys[]={
    {L"FOV",L"Scale"},{L"Camera",L"Distance"},{L"Camera",L"Shake"},
    {L"Camera",L"NoLockOnBars"},{L"Camera",L"NoCutsceneBars"},
    {L"FrameLimiter",L"MaxFps"},{L"Lighting",L"StableLights"},
    {L"Subtitles",L"Size"},{L"Subtitles",L"Background"},{L"HUD",L"HideAll"},
    {L"Graphics",L"RenderScale"}
};
volatile LONG* bus=nullptr;
LONG last=0,want=0;
ULONGLONG since=0;
bool Allowed(int w,int h){
    for(auto size:{12800720,16000900,19201080,19201200,25601080,25601440,34401440,38401080,38401600,38402160,51201440})
        if(w==size/10000&&h==size%10000)return true;
    return false;
}
void Complete(LONG result){
    want=0;bus[9]=result;InterlockedExchange(bus+10,last);
}
bool Apply(unsigned i,LONG units){
    auto* entry=settings::Find(keys[i].section,keys[i].name);
    if(!entry||entry->restart||!entry->apply||(entry->enabled&&!entry->enabled()))return false;
    settings::Value v{};v.f=units/100.0f;
    if(entry->kind==settings::Kind::Bool){
        if(units!=0&&units!=100)return false;
    }else if(entry->kind==settings::Kind::Float||entry->kind==settings::Kind::Int){
        if(v.f<entry->min||v.f>entry->max)return false;
    }else return false;
    if(settings::WriteMemory(*entry,v))return false;
    return std::abs(settings::Read(*entry).f-v.f)<0.006f;
}
void Tick(){
    unsigned w=0,h=0;
    if(!bus||!d3d9hook::BackBufferSize(w,h)||!w||!h)return;
    const LONG frame=LONG((w<<16)|h);
    if(!bus[15])bus[15]=frame;
    bus[6]=frame;
    bus[11]=fixes::resolution::GetLiveInfo().available?1:0;
    if(fixes::framelimiter::Loading()||fixes::framelimiter::LoadActive()){
        if(want)since=GetTickCount64();
        return;
    }
    const LONG seq=InterlockedCompareExchange(bus+8,0,0);
    if(!want&&seq&&seq!=last){
        LONG request=bus[7],mask=bus[12],raw[11]{};
        for(unsigned i=0;i<11;i++)raw[i]=bus[16+i];
        if(InterlockedCompareExchange(bus+8,0,0)!=seq)return;
        last=seq;
        LONG accepted=0;
        for(unsigned i=0;i<11;i++)if((mask&(1<<i))&&Apply(i,raw[i]))accepted|=1<<i;
        bus[13]=accepted;
        InterlockedExchange(bus+14,seq);
        if(!request)return;
        want=request;since=GetTickCount64();
        int width=unsigned(want)>>16,height=want&65535;
        if((!Allowed(width,height)&&want!=bus[15])||width<640||width>8192||height<480||height>4320||!bus[11]){Complete(-1);return;}
        if(want==frame){Complete(2);return;}
        if(!fixes::resolution::ProbeSetResolution(width,height)){Complete(-1);return;}
        bus[9]=1;
    }
    if(want&&!bus[11])Complete(-1);
    else if(want&&frame==want)Complete(2);
    else if(want&&GetTickCount64()-since>27000)Complete(-2);
}
}
void Install(){
    wchar_t name[96]{};
    swprintf_s(name,L"Local\\Winchester_DS2_Display_1_%lu",GetCurrentProcessId());
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,128,name);
    if(!mapping)return;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);return;}
    bus=static_cast<volatile LONG*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,128));
    if(!bus){CloseHandle(mapping);return;}
    InterlockedExchange(bus,0x57445332);
    fixes::framelimiter::AddTickListener(&Tick);
}
}
