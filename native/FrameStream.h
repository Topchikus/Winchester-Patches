#pragma once
#include <windows.h>
#include <cwchar>

// Single-process, read-only consumer. One aligned QPC timestamp per successful
// presentation. The game never waits for the launcher or reads its data.
namespace WinchesterFrames {
struct Ring {
    LONG magic;
    LONG sequence;
    LONG size;
    LONG reserved;
    LONG64 ticks[4096];
};
inline Ring* Open(){
    wchar_t name[96]{};
    swprintf_s(name,L"Local\\Winchester_Frames_1_%lu",GetCurrentProcessId());
    HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Ring),name);
    if(!mapping)return nullptr;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mapping);return nullptr;}
    auto* ring=static_cast<Ring*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(Ring)));
    // Keep the handle for the lifetime of the publisher, so a client can
    // open the named section after rendering has already started.
    if(!ring)CloseHandle(mapping);
    if(ring)InterlockedExchange(&ring->magic,0x57465231);
    return ring;
}
inline void Present(unsigned width=0,unsigned height=0){
    static Ring* ring=Open();
    static SRWLOCK lock=SRWLOCK_INIT;
    static unsigned head=0;
    if(!ring||!TryAcquireSRWLockExclusive(&lock))return;
    LARGE_INTEGER qpc{};QueryPerformanceCounter(&qpc);
    if(width&&height)ring->size=LONG((width<<16)|height);
    InterlockedExchange64(&ring->ticks[head&4095],qpc.QuadPart);
    InterlockedExchange(&ring->sequence,LONG(++head));
    ReleaseSRWLockExclusive(&lock);
}
}
