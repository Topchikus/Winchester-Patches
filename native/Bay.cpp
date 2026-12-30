// Graphics adapter for Life Is Strange (Steam, Windows, D3D9).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include "FrameStream.h"
#include <new>
#include <cmath>
extern "C" IMAGE_DOS_HEADER __ImageBase;
#include <cwchar>
#include <cstdint>

static HMODULE graphics() {
    static HMODULE module=[]() -> HMODULE {
        wchar_t path[MAX_PATH]={};
        UINT n=GetSystemDirectoryW(path,MAX_PATH);
        if(!n||n>MAX_PATH-12)return nullptr;
        wcscat_s(path,L"\\d3d9.dll");
        return LoadLibraryW(path);
    }();
    return module;
}
template<typename T> static T api(const char* name){
    auto mod=graphics();
    return mod ? reinterpret_cast<T>(GetProcAddress(mod,name)) : nullptr;
}
template<class T> struct Wrapper : T {
    T* inner;
    LONG count=1;
    explicit Wrapper(T* original) : inner(original) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override{
        if(!out)return E_POINTER;
        if(id==__uuidof(T)||id==__uuidof(IUnknown)){ *out=static_cast<T*>(this);AddRef();return S_OK; }
        return inner->QueryInterface(id,out);
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&count);}
    ULONG STDMETHODCALLTYPE Release() override{
        LONG refs=InterlockedDecrement(&count);
        if(!refs){ auto target=inner; delete this; target->Release(); }
        return refs;
    }
    virtual ~Wrapper()=default;
};
#include "Check.h"
#include "Overlay.h"
struct Device final: Wrapper<IDirect3DDevice9> {
    using Wrapper::Wrapper;
    #include "IDirect3DDevice9.inc"
    HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE t,const D3DMATRIX* m) override{return inner->MultiplyTransform(t,m);}
    HRESULT STDMETHODCALLTYPE SetLight(DWORD i,const D3DLIGHT9* l) override{return inner->SetLight(i,l);}
    HRESULT STDMETHODCALLTYPE GetLight(DWORD i,D3DLIGHT9* l) override{return inner->GetLight(i,l);}
    Screen screen;
    D3DVIEWPORT9 vp={};
    D3DSURFACE_DESC tex={},rt={};
    void refreshTarget(IDirect3DSurface9* s){
        rt={}; vp={};
        if(s && SUCCEEDED(s->GetDesc(&rt))){vp.Width=rt.Width;vp.Height=rt.Height;vp.MaxZ=1;}
    }
    HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD i,IDirect3DSurface9* s) override{
        auto hr=inner->SetRenderTarget(i,s);
        if(!i && SUCCEEDED(hr))refreshTarget(s);
        return hr;
    }
    HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9* v) override {
        auto hr=inner->SetViewport(v);
        if(SUCCEEDED(hr)&&v)vp=*v;
        return hr;
    }
    HRESULT STDMETHODCALLTYPE SetTexture(DWORD i,IDirect3DBaseTexture9* t) override{
        auto hr=inner->SetTexture(i,t);
        if(!i&&SUCCEEDED(hr)){
            tex={};
            if(t && t->GetType()==D3DRTYPE_TEXTURE)static_cast<IDirect3DTexture9*>(t)->GetLevelDesc(0,&tex);
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* p) override{
        screen.reset(); clearArt(); vp={};rt={};tex={};
        return inner->Reset(p);
    }
    #include "Backdrop.inc"
    HRESULT STDMETHODCALLTYPE Present(const RECT* a,const RECT* b,HWND w,const RGNDATA* r) override{
        screen.draw(inner);
        auto hr=inner->Present(a,b,w,r);
        if(hr==D3D_OK)WinchesterFrames::Present();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE t,UINT v,UINT n) override{
        return inner->DrawPrimitive(t,v,n);
    }
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE t,INT base,UINT mv,UINT cnt,UINT i,UINT n) override{
        return inner->DrawIndexedPrimitive(t,base,mv,cnt,i,n);
    }
    HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE t,UINT n,const void* v,UINT s) override{
        return inner->DrawPrimitiveUP(t,n,v,s);
    }
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE t,UINT mv,UINT cnt,UINT n,const void* i,D3DFORMAT f,const void* v,UINT s) override{
        return draw(t,n,[&](){return inner->DrawIndexedPrimitiveUP(t,mv,cnt,n,i,f,v,s);});
    }
};
struct Factory final:Wrapper<IDirect3D9>{
    using Wrapper::Wrapper;
    #include "IDirect3D9.inc"
    HRESULT STDMETHODCALLTYPE CreateDevice(UINT a,D3DDEVTYPE t,HWND w,DWORD flags,D3DPRESENT_PARAMETERS* pp,IDirect3DDevice9** out) override{
        auto hr=inner->CreateDevice(a,t,w,flags,pp,out);
        if(SUCCEEDED(hr)&&out&&*out){
            auto adapter=new(std::nothrow) Device(*out);
            if(adapter)*out=adapter;
        }
        return hr;
    }
};
extern "C" IDirect3D9* WINAPI BayCreate(UINT version){
    auto create=api<decltype(&Direct3DCreate9)>("Direct3DCreate9");
    auto raw=create?create(version):nullptr;
    if(!raw)return nullptr;
    wchar_t name[MAX_PATH]={};
    DWORD n=GetModuleFileNameW(nullptr,name,MAX_PATH);
    if(!n||n>=MAX_PATH)return raw;
    const wchar_t* file=wcsrchr(name,L'\\');
    if(!file||_wcsicmp(file+1,L"LifeIsStrange.exe"))return raw;
    if(!compatible(name))return raw;
    auto adapter=new(std::nothrow) Factory(raw);
    return adapter?adapter:raw;
}
extern "C" int WINAPI BayBegin(D3DCOLOR c,LPCWSTR name){static auto f=api<decltype(&D3DPERF_BeginEvent)>("D3DPERF_BeginEvent");return f?f(c,name):-1;}
extern "C" int WINAPI BayEnd(){static auto f=api<decltype(&D3DPERF_EndEvent)>("D3DPERF_EndEvent");return f?f():-1;}
extern "C" void WINAPI BayOptions(DWORD v){static auto f=api<decltype(&D3DPERF_SetOptions)>("D3DPERF_SetOptions");if(f)f(v);}


