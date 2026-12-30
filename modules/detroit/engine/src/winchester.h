#pragma once
#include <windows.h>
#include <cwchar>
#include "FrameStream.h"

// The Vulkan thread only records the current size and completed presentations.
// The existing configuration watcher applies two validated display switches.
namespace dbh_panel {
inline volatile LONG size=0;
inline volatile LONG* data=nullptr;
inline void Started(bool hud){
    wchar_t name[96]{};
    swprintf_s(name,L"Local\\Winchester_DBH_Display_1_%lu",GetCurrentProcessId());
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,128,name);
    if(!mapping)return;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);return;}
    data=static_cast<volatile LONG*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,128));
    if(!data){CloseHandle(mapping);return;}
    data[15]=hud?3:1;
    InterlockedExchange(data,0x57444231);
}
inline void Extent(unsigned w,unsigned h){InterlockedExchange(&size,LONG(w<<16|h));}
inline void Presented(){
    unsigned current=unsigned(size);
    WinchesterFrames::Present(current>>16,current&65535);
}
template<class Update>
inline void Poll(bool wide,bool hud,Update apply){
    if(!data)return;
    data[6]=size;
    const LONG seq=InterlockedCompareExchange(data+8,0,0);
    if(seq==0||seq==data[14])return;
    const LONG mask=data[12],aspect=data[16],layout=data[17];
    if(InterlockedCompareExchange(data+8,0,0)!=seq)return;
    LONG accepted=0;
    if((mask&~3)==0){
        if((mask&1)&&(aspect==0||aspect==1)){wide=aspect!=0;accepted|=1;}
        if((mask&2)&&(layout==0||layout==1)&&(data[15]&2)){hud=layout!=0;accepted|=2;}
        if(accepted)apply(wide,hud);
    }
    data[13]=accepted;
    InterlockedExchange(data+14,seq);
}
}
