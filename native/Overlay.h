#pragma once
// Single primary window. The game owns the mapped texture for the lifetime of
// its process. No polling of global input, external windows or game memory.
#include <algorithm>
#include <atomic>
#include <cstring>
struct Journal {
    static constexpr UINT width=1680,height=1092,offset=4096;
    static constexpr LONG magic=0x3745494c;
    HWND window=nullptr;
    WNDPROC previous=nullptr;
    volatile LONG* data=nullptr;
    HANDLE mapping=nullptr,worker=nullptr;
    wchar_t program[MAX_PATH]={},prefs[MAX_PATH]={};
    
    std::atomic<bool> open{false};
    std::atomic<int> cw{0},ch{0};
    int value[7]={1};
    bool initialized=false; int hotkey=VK_F2; bool enabled=true;
    inline static Journal* self=nullptr;

    static float scale(float w,float h){
        return (std::min)(w*.86f/1120,(std::min)(h*.72f/728,1.55f));
    }
    void position(HWND win,int px,int py){
        RECT r={};GetClientRect(win,&r);
        float w=(float)cw.load(),h=(float)ch.load(),s=scale(w,h);
        if(r.right<=0||r.bottom<=0)return;
        if(s<=0){w=float(r.right);h=float(r.bottom);s=scale(w,h);}
        data[5]=int(560+(px*w/r.right-w/2)/s);
        data[6]=int(364+(py*h/r.bottom-h/2)/s);
        data[7]=1;
    }
    void enqueue(int event){
        LONG write=data[8]&127;
        if(((write+1)&127)==(data[9]&127))return;
        data[64+write]=event;
        InterlockedExchange(data+8,(write+1)&127);
    }
    static LRESULT CALLBACK input(HWND win,UINT msg,WPARAM key,LPARAM param){
        Journal& j=*self;
        auto next=j.previous;
        if(msg==WM_KILLFOCUS || msg==WM_NCDESTROY)j.open=false;
        if(msg==WM_NCDESTROY)j.window=nullptr;
        if(msg==WM_KEYDOWN && j.enabled && key==j.hotkey){
            if(!(param&(1L<<30))){
                j.open=!j.open;
                if(j.open&&j.data){
                    POINT p={};
                    if(GetCursorPos(&p)&&ScreenToClient(win,&p))j.position(win,p.x,p.y);
                    SetCursor(nullptr);
                }else if(j.window)PostMessageW(win,WM_SETCURSOR,(WPARAM)win,MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
            }
            return 0;
        }
        if(j.open && j.data){
            if(msg==WM_SETCURSOR&&LOWORD(param)==HTCLIENT){SetCursor(nullptr);return TRUE;}
            if(msg==WM_CAPTURECHANGED||msg==WM_CANCELMODE)j.data[22]=0;
            if(msg==WM_KEYDOWN){
                if(key==VK_ESCAPE && !j.data[3])j.open=false;
                else if(!(param&(1L<<30)) || (key>=VK_LEFT && key<=VK_DOWN))j.enqueue(int(key));
                return 0;
            }
            if(msg==WM_CHAR || msg==WM_SYSCHAR)return 0;
            if(msg==WM_INPUT)return DefWindowProcW(win,msg,key,param);
            if(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST){
                if(msg==WM_MOUSEMOVE||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP){
                    SetCursor(nullptr);
                    j.data[22]=msg==WM_LBUTTONDOWN||(msg==WM_MOUSEMOVE&&(key&MK_LBUTTON))?1:0;
                    j.position(win,short(LOWORD(param)),short(HIWORD(param)));
                    int x=j.data[5],y=j.data[6];
                    if(msg==WM_LBUTTONDOWN&&x>=0&&x<1120&&y>=0&&y<728)
                        j.enqueue(0x10000000|(y<<12)|x);
                }else if(msg==WM_MOUSEWHEEL){
                    POINT p={short(LOWORD(param)),short(HIWORD(param))};
                    if(ScreenToClient(win,&p))j.position(win,p.x,p.y);
                    j.enqueue(short(HIWORD(key))>0?0x20000001:0x20000000);
                }
                else if(msg==WM_RBUTTONDOWN)j.enqueue(VK_ESCAPE);
                return 0;
            }
        }
        return CallWindowProcW(next,win,msg,key,param);
    }
    void init(IDirect3DDevice9* dev){
        if(initialized)return;
        D3DDEVICE_CREATION_PARAMETERS cp={};
        if(FAILED(dev->GetCreationParameters(&cp)))return;
        HWND win=cp.hFocusWindow;
        DWORD pid=0;GetWindowThreadProcessId(win,&pid);
        if(!win||pid!=GetCurrentProcessId())return;
        if(!data){
            wchar_t name[80]={};
            swprintf_s(name,L"Local\\Winchester01_%lu",pid);
            mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,offset+width*height*4,name);
            if(!mapping||GetLastError()==ERROR_ALREADY_EXISTS){if(mapping)CloseHandle(mapping);mapping=nullptr;initialized=true;return;}
            data=(volatile LONG*)MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,0);
            if(!data){initialized=true;return;}
            data[0]=magic;
            wchar_t root[MAX_PATH]={};
            DWORD size=GetModuleFileNameW(nullptr,root,MAX_PATH);
            if(!size||size>=MAX_PATH){initialized=true;return;}
            for(int i=0;i<3;i++){auto p=wcsrchr(root,L'\\');if(!p){initialized=true;return;}*p=0;}
            if(wcslen(root)+36>=MAX_PATH){initialized=true;return;}
            swprintf_s(program,L"%s\\Winchester.Host.exe",root);
            swprintf_s(prefs,L"%s\\Winchester.ini",root);
            enabled=GetPrivateProfileIntW(L"View",L"Enabled",1,prefs)!=0;
            hotkey=std::clamp(int(GetPrivateProfileIntW(L"View",L"Key",VK_F2,prefs)),int(VK_F1),int(VK_F12));
            if(hotkey==VK_F5||hotkey==VK_F6)hotkey=VK_F2;
            for(int i=0;i<7;i++){
                wchar_t k[]={L'V',wchar_t(L'0'+i),0};
                value[i]=std::clamp(int(GetPrivateProfileIntW(L"View",k,i==0,prefs)),-100,100);
                data[10+i]=value[i];
            }
        }
        if(!enabled){initialized=true;return;}
        if(window==nullptr){
            self=this;
            previous=(WNDPROC)GetWindowLongPtrW(win,GWLP_WNDPROC);
            if(!previous)return;
            auto prev=(WNDPROC)SetWindowLongPtrW(win,GWLP_WNDPROC,(LONG_PTR)&input);
            if(!prev)return;
            previous=prev;window=win;
        }
        initialized=true;
    }
    void update(IDirect3DDevice9* d){
        init(d);
        if(!data||!window)return;
        if(open&&GetForegroundWindow()!=window)open=false;
        if(data[17]){open=false;data[17]=0;}
        if(worker&&WaitForSingleObject(worker,0)==WAIT_OBJECT_0){
            CloseHandle(worker);worker=nullptr;open=false;data[3]=data[4]=0;
        }
        if(open&&!worker){
            wchar_t args[MAX_PATH+48];
            STARTUPINFOW si={sizeof(si)};PROCESS_INFORMATION pi={};
            swprintf_s(args,L"\"%s\" --overlay %lu",program,GetCurrentProcessId());
            data[2]=GetTickCount();
            data[9]=data[8];
            if(CreateProcessW(program,args,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
                CloseHandle(pi.hThread);worker=pi.hProcess;
            }else open=false;
        }
        if(open&&GetTickCount()-DWORD(data[2])>9000)open=false;
        if((bool)data[1]!=open.load()){
            data[22]=0;
            if(!open){
                data[7]=0;
                if(GetForegroundWindow()==window)PostMessageW(window,WM_SETCURSOR,(WPARAM)window,MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
            }
            InterlockedExchange(data+1,open?1:0);
        }
        for(int i=0;i<7;i++)value[i]=std::clamp(int(data[10+i]),-100,100);
    }
    bool filtered(){
        for(int i=1;i<7;i++)if(value[i])return true;
        return false;
    }
};
static Journal journal;
struct Screen {
    IDirect3DTexture9 *paper=nullptr,*scene=nullptr,*pointer=nullptr;
    IDirect3DPixelShader9* grade=nullptr;
    LONG seen=0,spread=-1;
    IDirect3DTexture9* previousPage=nullptr;
    bool visible=false;
    DWORD shownAt=0,flippedAt=0;
    static float ease(DWORD elapsed,float duration){
        float remaining=1.0f-(std::min)(float(elapsed)/duration,1.0f);
        return 1.0f-remaining*remaining*remaining;
    }
    template<class T> static void release(T*& p){if(p){p->Release();p=nullptr;}}
    void reset(){release(paper);release(scene);release(grade);release(previousPage);release(pointer);seen=0;spread=-1;visible=false;}
    // Supersampled white arrow with a charcoal outline. Keep the hotspot at the tip.
    bool cursor(IDirect3DDevice9* d){
        if(pointer)return true;
        if(FAILED(d->CreateTexture(64,64,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&pointer,nullptr)))return false;
        D3DLOCKED_RECT a={};
        if(FAILED(pointer->LockRect(0,&a,nullptr,D3DLOCK_DISCARD))){release(pointer);return false;}
        struct XY{float x,y;};
        constexpr XY border[]={{2,1},{22,16.5f},{13,17.4f},{17,26},{11.4f,28.5f},{7.4f,19.8f},{2,25}};
        constexpr XY fill[]={{3.5f,4.1f},{18,15.4f},{10.7f,16.1f},{15,25.3f},{12.1f,26.6f},{7.9f,17.3f},{3.5f,21.5f}};
        auto inside=[](const XY* poly,float x,float y){
            bool hit=false;
            for(int i=0,k=6;i<7;k=i++){
                XY p=poly[i],q=poly[k];
                if((p.y>y)!=(q.y>y)&&x<p.x+(q.x-p.x)*(y-p.y)/(q.y-p.y))hit=!hit;
            }
            return hit;
        };
        for(int y=0;y<64;y++)for(int x=0;x<64;x++){
            int luma=0,alpha=0;
            for(int j=0;j<4;j++)for(int i=0;i<4;i++){
                float u=(4*x+i+.5f)/8,v=(4*y+j+.5f)/8;
                if(inside(border,u,v)){luma+=inside(fill,u,v)?255:20;alpha+=255;}
                else if(inside(border,u-.5f,v-1.3f))alpha+=82;
            }
            ((DWORD*)((BYTE*)a.pBits+y*a.Pitch))[x]=(DWORD(alpha/16)<<24)|DWORD(luma/16)*0x10101;
        }
        pointer->UnlockRect(0);return true;
    }
    ~Screen(){reset();}
    void upload(IDirect3DDevice9* d){
        auto m=journal.data;
        LONG sequence=InterlockedCompareExchange(m+3,0,0);
        if(!sequence||sequence==seen)return;
        LONG next=m[21];
        if(spread!=next){
            if(paper&&spread>=0){
                release(previousPage);
                previousPage=paper;paper=nullptr;
                flippedAt=GetTickCount();
            }
            spread=next;
        }
        if(!paper&&FAILED(d->CreateTexture(Journal::width,Journal::height,1,D3DUSAGE_DYNAMIC,
            D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&paper,nullptr)))return;
        D3DLOCKED_RECT l={};
        if(FAILED(paper->LockRect(0,&l,nullptr,D3DLOCK_DISCARD)))return;
        const BYTE* src=(const BYTE*)m+Journal::offset;
        for(UINT y=0;y<Journal::height;y++)
            memcpy((BYTE*)l.pBits+y*l.Pitch,src+Journal::width*4*y,Journal::width*4);
        paper->UnlockRect(0);
        seen=sequence;
        InterlockedExchange(m+4,sequence);
    }
    struct V {float x,y,z,w; DWORD color; float u,v;};
    static void quad(IDirect3DDevice9* d,float x,float y,float w,float h,DWORD c,IDirect3DTexture9* tex=nullptr){
        x-=.5f;y-=.5f;
        V q[]={{x,y,0,1,c,0,0},{x+w,y,0,1,c,1,0},{x,y+h,0,1,c,0,1},{x+w,y+h,0,1,c,1,1}};
        d->SetTexture(0,tex);
        d->SetTextureStageState(0,D3DTSS_COLORARG1,tex?D3DTA_TEXTURE:D3DTA_DIFFUSE);
        d->SetTextureStageState(0,D3DTSS_ALPHAARG1,tex?D3DTA_TEXTURE:D3DTA_DIFFUSE);
        d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(V));
    }
    bool copyScene(IDirect3DDevice9* d,IDirect3DSurface9* back,const D3DSURFACE_DESC& desc){
        if(!journal.filtered())return false;
        if(!grade){
            auto mod=(HMODULE)&__ImageBase;
            auto res=FindResourceW(mod,MAKEINTRESOURCEW(103),MAKEINTRESOURCEW(10));
            auto ptr=res?(const DWORD*)LockResource(LoadResource(mod,res)):nullptr;
            if(!ptr||FAILED(d->CreatePixelShader(ptr,&grade)))return false;
        }
        if(!scene&&FAILED(d->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,
            desc.Format,D3DPOOL_DEFAULT,&scene,nullptr)))return false;
        IDirect3DSurface9* surface=nullptr;
        if(FAILED(scene->GetSurfaceLevel(0,&surface)))return false;
        auto hr=d->StretchRect(back,nullptr,surface,nullptr,D3DTEXF_NONE);
        release(surface);return SUCCEEDED(hr);
    }
    void draw(IDirect3DDevice9* d){
        journal.update(d);
        bool show=journal.open&&journal.data&&journal.data[3];
        DWORD now=GetTickCount();
        if(show!=visible){
            visible=show;shownAt=now;
            if(show){release(previousPage);spread=-1;}
        }
        bool leaving=!show&&paper&&now-shownAt<130;
        if(!show&&!leaving&&!journal.filtered())return;
        IDirect3DSurface9 *back=nullptr,*target=nullptr,*depth=nullptr;
        IDirect3DStateBlock9* state=nullptr;
        D3DSURFACE_DESC desc={}; D3DVIEWPORT9 before={};
        if(SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back))&&
           SUCCEEDED(back->GetDesc(&desc))&&SUCCEEDED(d->GetRenderTarget(0,&target))&&
           SUCCEEDED(d->GetViewport(&before))&&SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL,&state))){
            float w=(float)desc.Width,h=(float)desc.Height;
            journal.cw=desc.Width;journal.ch=desc.Height;
            if(show)upload(d);
            bool filter=copyScene(d,back,desc);
            d->GetDepthStencilSurface(&depth);
            d->SetDepthStencilSurface(nullptr);
            if(SUCCEEDED(d->SetRenderTarget(0,back))&&SUCCEEDED(d->BeginScene())){
                D3DVIEWPORT9 view={0,0,desc.Width,desc.Height,0,1};
                d->SetViewport(&view);
                d->SetVertexShader(nullptr);d->SetPixelShader(nullptr);
                d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
                d->SetStreamSourceFreq(0,1);
                for(auto k:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_STENCILENABLE,D3DRS_LIGHTING,D3DRS_FOGENABLE,
                    D3DRS_ALPHATESTENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_ALPHABLENDENABLE,
                    D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_CLIPPLANEENABLE})d->SetRenderState(k,FALSE);
                d->SetRenderState(D3DRS_COLORWRITEENABLE,15);
                d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
                d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
                d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
                d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
                d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
                d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
                d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
                d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
                d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
                d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
                d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
                d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
                d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
                d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);
                d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
                d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
                d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
                if(filter){
                    const auto v=journal.value;
                    float args[]={1/w,1/h,v[1]*.01f,v[2]*.0015f,1+v[3]*.005f,1+v[4]*.01f,v[5]*.001f,v[6]*.007f};
                    d->SetPixelShader(grade);d->SetPixelShaderConstantF(0,args,2);
                    quad(d,0,0,w,h,0xffffffff,scene);d->SetPixelShader(nullptr);
                }
                if((show||leaving)&&paper&&journal.data){
                    d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
                    float s=Journal::scale(w,h),x=w/2-560*s,y=h/2-364*s;
                    // Short, time-based page transition. Static frames need no new WPF bitmap.
                    float alpha=show?ease(now-shownAt,185):1-ease(now-shownAt,130);
                    float turn=previousPage?ease(GetTickCount()-flippedAt,185):1;
                    if(!journal.data[20])quad(d,0,0,w,h,DWORD(118*alpha)<<24);
                    y+=24*s*(1-alpha);
                    d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);
                    d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);
                    d->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
                    d->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
                    if(previousPage&&turn<1)
                        quad(d,x-19*s*turn,y,1120*s,728*s,0x01010101u*DWORD(255*alpha*(1-turn)),previousPage);
                    else release(previousPage);
                    quad(d,x+22*s*(1-turn),y,1120*s,728*s,0x01010101u*DWORD(255*alpha*turn),paper);
                    d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
                    d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
                    if(show&&journal.data[7]&&cursor(d)){
                        float radius=std::clamp(s,0.82f,1.40f);
                        quad(d,w/2+s*(journal.data[5]-560)-2*radius,h/2+s*(journal.data[6]-364)-radius,
                            32*radius,32*radius,0xffffffff,pointer);
                    }
                }
                d->EndScene();
            }
            d->SetRenderTarget(0,target);d->SetDepthStencilSurface(depth);
            state->Apply();d->SetViewport(&before);
        }
        release(state);release(depth);release(target);release(back);
    }
};



