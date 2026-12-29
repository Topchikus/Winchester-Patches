#pragma once
// Configuration extension for Lyall's RE5Fix 1.0.5. No paths, commands or
// addresses cross this per-session channel. Only bounded display settings.
#include <windows.h>
#include <cwchar>
namespace WinchesterDisplay {
    constexpr LONG Magic=0x57524535;
    inline volatile LONG* data=nullptr;
    inline HANDLE mapping=nullptr;
    void InstallVideo();
    inline void Start(){
        wchar_t name[96]{};
        swprintf_s(name,L"Local\\Winchester_RE5_Display_2_%lu",GetCurrentProcessId());
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,128,name);
        if(!mapping)return;
        if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);mapping=nullptr;return;}
        data=static_cast<volatile LONG*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,128));
        if(!data){CloseHandle(mapping);mapping=nullptr;return;}
        InterlockedExchange(data,Magic);
    }
    inline float Fov(float value){
        if(!data)return value;
        LONG n=data[1];
        if(n<90||n>150||n%5!=0)return value;
        data[3]=n;return n/100.f;
    }
    inline float Fps(float value){
        if(!data)return value;
        LONG n=data[2];
        switch(n){
        case 60:case 75:case 90:case 100:case 120:case 144:case 165:case 180:case 240:
            data[4]=n;return float(n);
        default:return value;
        }
    }
}
