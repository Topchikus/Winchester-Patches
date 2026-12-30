#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define CINTERFACE
#include <windows.h>
#include <d3d9.h>
#include <cstddef>
#include <utility>
#include <safetyhook.hpp>
#include "Live.h"
#include "FrameStream.h"
#include "screen.h"

// Only the windowed primary D3D9 device. No desktop display change, external
// Reset, or game memory offsets. The application owns the complete lost-device
// cycle, including all default-pool resources and its own render targets.
namespace WinchesterDisplay {
namespace {
SafetyHookInline createDevice;
SafetyHookVmt deviceTable;
SafetyHookVm present, reset, cooperative;
const IDirect3DDevice9Vtbl* originalTable=nullptr;
const IDirect3DDevice9Vtbl* activeTable=nullptr;
HWND window=nullptr;
DWORD owner=0;
LONG seen=0, target=0;
RECT original{};
ULONGLONG started=0;
bool moved=false, notified=false, changed=false, windowed=false;
unsigned confirmed=0;

bool Allowed(unsigned w,unsigned h){
    for(auto size:{12800720,16000900,19201080,19201200,25601080,25601440,34401440,38401080,38401600,38402160,51201440})
        if(w==size/10000&&h==size%10000)return true;
    return false;
}
LONG Measure(IDirect3DDevice9* device){
    IDirect3DSurface9* buffer=nullptr;
    if(FAILED(device->lpVtbl->GetBackBuffer(device,0,0,D3DBACKBUFFER_TYPE_MONO,&buffer)))return 0;
    D3DSURFACE_DESC d{};
    auto hr=buffer->lpVtbl->GetDesc(buffer,&d);
    buffer->lpVtbl->Release(buffer);
    if(FAILED(hr)||!d.Width||!d.Height)return 0;
    const LONG frame=LONG((d.Width<<16)|d.Height);
    data[6]=frame;
    if(!data[15])data[15]=frame;
    return frame;
}
constexpr UINT moveFlags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS;
void Finish(LONG result){
    target=0;
    if(result<0&&moved&&IsWindow(window)){
        SetWindowPos(window,nullptr,original.left,original.top,original.right-original.left,original.bottom-original.top,moveFlags);
    }
    moved=false;
    data[9]=result;InterlockedExchange(data+10,seen);
}
void Begin(IDirect3DDevice9* device,LONG seq,LONG requested){
    seen=seq;
    if(!requested)return;
    target=requested;confirmed=0;notified=changed=moved=false;
    LONG actual=Measure(device);
    if(target==actual){Finish(2);return;}
    const int w=unsigned(target)>>16,h=target&65535;
    MONITORINFO info{sizeof(info)};RECT client{};
    if(!actual||!windowed||(!Allowed(w,h)&&target!=data[15])||w<640||h<480||w>8192||h>4320||!GetWindowRect(window,&original)||!GetClientRect(window,&client)
        ||!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info)){Finish(-1);return;}
    RECT m=info.rcMonitor;
    int width=w+(original.right-original.left)-client.right;
    int height=h+(original.bottom-original.top)-client.bottom;
    if(w>m.right-m.left||h>m.bottom-m.top||width<w||height<h){Finish(-1);return;}
    started=GetTickCount64();data[9]=1;
    moved=SetWindowPos(window,nullptr,(m.left+m.right-width)/2,(m.top+m.bottom-height)/2,width,height,moveFlags)!=0;
    if(!moved)Finish(-1);
}
HRESULT WINAPI OnReset(IDirect3DDevice9* device,D3DPRESENT_PARAMETERS* p){
    if(!p||GetCurrentThreadId()!=owner||device->lpVtbl!=activeTable)return reset.stdcall<HRESULT>(device,p);
    // Windows compatibility wrappers can rely on their own COM dispatch table
    // during Reset. Give the device back for the entire native reset cycle.
    deviceTable.remove(device);
    if(device->lpVtbl!=originalTable){
        windowed=false;data[11]=0;if(target)Finish(-1);
        return reset.stdcall<HRESULT>(device,p);
    }
    const bool resizing=target&&windowed&&p->Windowed&&!changed;
    auto before=*p;
    if(resizing){
        p->BackBufferWidth=unsigned(target)>>16;
        p->BackBufferHeight=target&65535;
        changed=true;
    }
    HRESULT hr=device->lpVtbl->Reset(device,p);
    if(FAILED(hr)&&resizing){
        *p=before;Finish(-2);
        // A rejected size must not turn a recoverable mode change into a fatal
        // game error. Retry the original request once if the device is ready.
        HRESULT state=device->lpVtbl->TestCooperativeLevel(device);
        if(state==D3D_OK||state==D3DERR_DEVICENOTRESET)hr=device->lpVtbl->Reset(device,p);
    }
    if(device->lpVtbl!=originalTable){
        windowed=false;data[11]=0;if(target)Finish(-1);
        return hr;
    }
    deviceTable.apply(device);
    if(SUCCEEDED(hr)){
        windowed=!!p->Windowed;data[11]=windowed;
        LONG size=Measure(device);
        if(size&&windowed)Screen::CalculateAspectRatio(unsigned(size)>>16,size&65535,false);
        if(!windowed&&target){moved=false;Finish(-1);}
    }
    return hr;
}
HRESULT WINAPI OnCooperative(IDirect3DDevice9* device){
    auto hr=cooperative.stdcall<HRESULT>(device);
    if(hr==D3D_OK&&GetCurrentThreadId()==owner&&target&&notified&&!changed){
        if(GetTickCount64()-started<5000)return D3DERR_DEVICENOTRESET;
        Finish(-2);
    }
    return hr;
}
HRESULT WINAPI OnPresent(IDirect3DDevice9* device,const RECT* from,const RECT* to,HWND overrideWindow,const RGNDATA* dirty){
    auto hr=present.stdcall<HRESULT>(device,from,to,overrideWindow,dirty);
    if(hr==D3D_OK&&GetCurrentThreadId()==owner)WinchesterFrames::Present(unsigned(data[6])>>16,unsigned(data[6])&65535);
    if(hr!=D3D_OK||GetCurrentThreadId()!=owner||!windowed||IsIconic(window))return hr;
    if(!data[11]&&Measure(device))data[11]=1;
    if(!target){
        LONG seq=InterlockedCompareExchange(data+8,0,0);
        if(seq&&seq!=seen){
            LONG request=data[7];
            if(InterlockedCompareExchange(data+8,0,0)==seq)Begin(device,seq,request);
        }
        return hr;
    }
    if(Measure(device)==target){
        if(++confirmed>=3)Finish(2);
        return hr;
    }
    confirmed=0;
    auto elapsed=GetTickCount64()-started;
    if(elapsed>=5000){Finish(-2);return hr;}
    // WM_SIZE first. For fixed-size windows, request one pass through the
    // application's own cooperative-level / Reset path after a successful frame.
    if(!notified&&!changed&&elapsed>=300){
        notified=true;
        return D3DERR_DEVICELOST;
    }
    return hr;
}
HRESULT WINAPI OnCreate(IDirect3D9* api,UINT adapter,D3DDEVTYPE type,HWND focus,DWORD flags,D3DPRESENT_PARAMETERS* p,IDirect3DDevice9** device){
    auto hr=createDevice.stdcall<HRESULT>(api,adapter,type,focus,flags,p,device);
    if(FAILED(hr)||!device||!*device||!p||!p->Windowed||type!=D3DDEVTYPE_HAL||window)return hr;
    HWND hwnd=p->hDeviceWindow?p->hDeviceWindow:focus;
    DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
    RECT client{};
    if(pid!=GetCurrentProcessId()||GetAncestor(hwnd,GA_ROOT)!=hwnd||!GetClientRect(hwnd,&client)||client.right<640||client.bottom<480)return hr;
    originalTable=(*device)->lpVtbl;
    auto table=SafetyHookVmt::create(*device);
    if(!table)return hr;
    auto a=table->hook_method(offsetof(IDirect3DDevice9Vtbl,Present)/sizeof(void*),OnPresent);
    auto b=table->hook_method(offsetof(IDirect3DDevice9Vtbl,Reset)/sizeof(void*),OnReset);
    auto c=table->hook_method(offsetof(IDirect3DDevice9Vtbl,TestCooperativeLevel)/sizeof(void*),OnCooperative);
    if(!a||!b||!c)return hr;
    deviceTable=std::move(*table);
    activeTable=(*device)->lpVtbl;
    present=std::move(*a);reset=std::move(*b);cooperative=std::move(*c);
    window=hwnd;owner=GetCurrentThreadId();windowed=true;
    return hr;
}
}
void InstallVideo(){
    if(!data)return;
    auto* api=Direct3DCreate9(D3D_SDK_VERSION);
    if(!api)return;
    createDevice=safetyhook::create_inline(api->lpVtbl->CreateDevice,OnCreate);
    api->lpVtbl->Release(api);
}
}
