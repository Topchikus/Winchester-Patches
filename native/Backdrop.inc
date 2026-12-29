// Included in Device. Cache each painting for the lifetime of this device.
IDirect3DTexture9 *art[2]={};
bool attempted[2]={};
void clearArt(){
    for(int i=0;i<2;i++){
        if(art[i]) art[i]->Release();
        art[i]=nullptr;
        attempted[i]=false;
    }
}
~Device() override {clearArt();}

IDirect3DTexture9* painting(int slot){
    if(attempted[slot]) return art[slot];
    HMODULE lib=GetModuleHandleW(L"d3dx9_43.dll");
    if(!lib) return nullptr;
    attempted[slot]=true;
    using Decode=HRESULT(WINAPI*)(IDirect3DDevice9*,const void*,UINT,UINT,UINT,UINT,DWORD,
                    D3DFORMAT,D3DPOOL,DWORD,DWORD,D3DCOLOR,void*,PALETTEENTRY*,IDirect3DTexture9**);
    auto decode=reinterpret_cast<Decode>(GetProcAddress(lib,"D3DXCreateTextureFromFileInMemoryEx"));
    auto mod=reinterpret_cast<HMODULE>(&__ImageBase);
    auto id=FindResourceW(mod,MAKEINTRESOURCEW(101+slot),MAKEINTRESOURCEW(10));
    if(!decode||!id) return nullptr;
    auto data=LoadResource(mod,id);
    if(!data) return nullptr;
    const UINT nativeSize=0xfffffffd; // D3DX_DEFAULT_NONPOW2
    if(FAILED(decode(inner,LockResource(data),SizeofResource(mod,id),nativeSize,nativeSize,
                     1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,1,1,0,nullptr,nullptr,&art[slot])))return nullptr;
    return art[slot];
}
struct Corner { float x,y,z,rhw; DWORD tint; float u,v; };
bool paint(bool desk){
    auto image=painting(desk?1:0);
    D3DSURFACE_DESC desc={};
    if(!image||FAILED(image->GetLevelDesc(0,&desc)))return false;
    IDirect3DStateBlock9* saved=nullptr;
    if(FAILED(inner->CreateStateBlock(D3DSBT_ALL,&saved)))return false;
    D3DVIEWPORT9 full={0,0,rt.Width,rt.Height,0.f,1.f};
    bool ok=SUCCEEDED(inner->SetViewport(&full));
    ok&=SUCCEEDED(inner->SetVertexShader(nullptr));
    ok&=SUCCEEDED(inner->SetPixelShader(nullptr));
    ok&=SUCCEEDED(inner->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1));
    ok&=SUCCEEDED(inner->SetTexture(0,image));
    const D3DRENDERSTATETYPE off[]={D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ALPHABLENDENABLE,
        D3DRS_ALPHATESTENABLE,D3DRS_SCISSORTESTENABLE,D3DRS_LIGHTING,D3DRS_STENCILENABLE,
        D3DRS_FOGENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE,D3DRS_SEPARATEALPHABLENDENABLE};
    for(auto state:off)inner->SetRenderState(state,FALSE);
    inner->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
    inner->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
    inner->SetRenderState(D3DRS_COLORWRITEENABLE,15);
    inner->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
    inner->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
    inner->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
    inner->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
    inner->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
    inner->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    inner->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
    inner->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);
    inner->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    inner->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    inner->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    inner->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    inner->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    inner->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
    const float w=float(rt.Width),h=float(rt.Height);
    const float ratio=(w/h)*desc.Height/desc.Width;
    const float top=ratio>1.f?(1.f-1.f/ratio)*.5f:0.f;
    const float left=ratio<1.f?(1.f-ratio)*.5f:0.f;
    auto strip=[&](float a,float b,DWORD l,DWORD r){
        float u=left+(1-2*left)*a/w,v=left+(1-2*left)*b/w;
        Corner quad[]={{a-.5f,-.5f,0,1,l,u,top},{b-.5f,-.5f,0,1,r,v,top},
            {a-.5f,h-.5f,0,1,l,u,1-top},{b-.5f,h-.5f,0,1,r,v,1-top}};
        return SUCCEEDED(inner->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(Corner)));
    };
    if(ok && desk){
        // Leave the entire journal, including animated page turns, to Scaleform.
        float x=float(vp.X), right=x+vp.Width;
        ok=strip(0,x,~0u,~0u) && strip(right,w,~0u,~0u);
        inner->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE);
        inner->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
        inner->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
        inner->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
        inner->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
        inner->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
        float shade=h*.024f;
        strip(x-shade,x,0,0x820f0501);strip(right,right+shade,0x820f0501,0);
    }else if(ok) ok=strip(0,w,~0u,~0u);
    saved->Apply();
    saved->Release();
    inner->SetViewport(&vp);
    return ok;
}
template<class F> HRESULT draw(int t,UINT n,F send){
    if(!journal.value[0])return send();
    if(t!=D3DPT_TRIANGLELIST||n!=10||tex.Format!=D3DFMT_DXT1||vp.Height<450||
       vp.X<=15||rt.Width<=vp.Width||abs(int(vp.Width)*9-int(vp.Height)*16)>=35||
       abs(int(rt.Height)-int(vp.Height))>16||abs(int(rt.Width)-int(vp.Width+2*vp.X))>3)
        return send();
    if(tex.Width==1920 && tex.Height==1080) paint(true);
    if(tex.Width==2048 && tex.Height==2048 && paint(false)){
        // Match the stream/index side effects of DrawIndexedPrimitiveUP.
        inner->SetStreamSource(0,nullptr,0,0);
        inner->SetIndices(nullptr);
        return S_OK;
    }
    return send();
}
