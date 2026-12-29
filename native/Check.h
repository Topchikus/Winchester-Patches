#pragma once
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#include <string>
#include <vector>

// Refuse the adapter after Steam replaces the game or the installed helper changes.
inline bool matchesFile(const std::wstring& path,const wchar_t* expected) {
    if(wcslen(expected)!=64)return false;
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
        OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
        BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    BYTE bytes[32768],digest[32];
    while(ok) {
        DWORD n=0;
        ok=ReadFile(f,bytes,sizeof(bytes),&n,nullptr)!=0;
        if(!n||!ok)break;
        ok=BCryptHashData(hash,bytes,n,0)>=0;
    }
    if(ok)ok=BCryptFinishHash(hash,digest,sizeof(digest),0)>=0;
    if(hash)BCryptDestroyHash(hash);
    if(alg)BCryptCloseAlgorithmProvider(alg,0);
    CloseHandle(f);
    if(!ok)return false;
    wchar_t result[65]={};
    for(int i=0;i<32;i++)swprintf_s(result+2*i,3,L"%02X",unsigned(digest[i]));
    return _wcsicmp(result,expected)==0;
}
inline bool compatible(const wchar_t* exe) {
    std::wstring root(exe);
    for(int i=0;i<3;i++){
        auto n=root.rfind(L'\\');if(n==std::wstring::npos)return false;
        root.resize(n);
    }
    auto ini=root+L"\\Winchester.ini";wchar_t key[72]={};
    GetPrivateProfileStringW(L"View",L"Exe",L"",key,72,ini.c_str());
    if(!matchesFile(exe,key))return false;
    GetPrivateProfileStringW(L"View",L"Host",L"",key,72,ini.c_str());
    return matchesFile(root+L"\\Winchester.Host.exe",key)&&
        matchesFile(root+L"\\LifeIsStrangeGame\\CookedPCConsoleFinal\\ExampleGame.upk",L"2694ccdd315cd8b9a9abff18b8038a7a658414ea59b3ef9992e4085120c2175c");
}
