#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <vector>
#include <windows.h>
#include <d3d9.h>
#define LOG_INFO(...)
#define LOG_WARN(...)
#define LOG_ERROR(...)
#include "config.h"
namespace Screen {void CalculateAspectRatio(int,int,bool){}}
int main(int argc,char** argv){
    using namespace WinchesterDisplay;
    Start(); InstallVideo();
    if(!data||Config::GameplayFOVMult!=1.f||Config::FPSCap!=120.f)return 2;
    HWND wnd=CreateWindowW(L"STATIC",L"Winchester D3D9 test",WS_POPUP,0,0,960,540,nullptr,nullptr,nullptr,nullptr);
    auto* api=Direct3DCreate9(D3D_SDK_VERSION);
    if(!wnd||!api)return 3;
    D3DPRESENT_PARAMETERS p{};
    p.Windowed=TRUE;p.hDeviceWindow=wnd;p.SwapEffect=D3DSWAPEFFECT_DISCARD;
    p.BackBufferWidth=960;p.BackBufferHeight=540;p.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
    IDirect3DDevice9* d=nullptr;
    if(FAILED(api->CreateDevice(0,D3DDEVTYPE_HAL,wnd,D3DCREATE_HARDWARE_VERTEXPROCESSING,&p,&d)))return 4;
    const bool repeat=argc==2&&std::string(argv[1])=="--repeat";
    int changes=0,passed=0;
    for(int i=0;i<1800;i++){
        MSG msg{};
        while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE))DispatchMessage(&msg);
        if(repeat&&data[11]&&data[8]==data[10]){
            if(data[9]<0)return 10;
            if(changes==5){passed=1;break;}
            data[7]=changes%2?(1600<<16)|900:(1280<<16)|720;
            InterlockedIncrement(data+8);
        }
        d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff161616,1,0);
        auto hr=d->Present(nullptr,nullptr,nullptr,nullptr);
        if(hr==D3DERR_DEVICELOST){
            if(!repeat&&changes==2)continue; // Ignore the third request. Expect window rollback.
            if(d->TestCooperativeLevel()!=D3DERR_DEVICENOTRESET||FAILED(d->Reset(&p)))return 5;
            IDirect3DSurface9* bb=nullptr;
            if(FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&bb)))return 6;
            D3DSURFACE_DESC actual{};bb->GetDesc(&actual);bb->Release();
            if(actual.Width!=(unsigned(data[7])>>16)||actual.Height!=(data[7]&65535))return 7;
            changes++;
        }else if(FAILED(hr))return 8;
        if(Config::GameplayFOVMult==1.15f&&Config::FPSCap==144.f&&data[5]==1){passed=1;break;}
        Sleep(8);
    }
    RECT rect{};GetClientRect(wnd,&rect);
    d->Release();api->Release();DestroyWindow(wnd);
    if(repeat)return passed&&changes==5?0:11;
    return passed&&changes==2&&rect.right==1600&&rect.bottom==900?0:9;
}
