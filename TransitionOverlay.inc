// Included within namespace transition in Transition.cpp. Win32/x86.
namespace {
volatile LONG playing = 0, started = 0, generation = 0;
DWORD startReturn = 0;
const Profile* hooked = nullptr;
unsigned char* imageBase = nullptr;
unsigned char calls[2][6] = {};
int span = 0;

// Only publish timing here. No allocations, game queries or device calls.
void __stdcall Observe(DWORD returnAddress, DWORD controller) noexcept {
    if (returnAddress == startReturn) {
        InterlockedExchange(&started,GetTickCount());
        InterlockedIncrement(&generation);
        InterlockedExchange(&playing,static_cast<LONG>(controller));
    } else {
        InterlockedCompareExchange(&playing,0,static_cast<LONG>(controller));
    }
}

// Both guarded sites have the same first instructions within each game.
// [esp+36] points at our CALL return after saving EFLAGS and all GPRs.
#define OBSERVE_NATIVE \
    __asm { pushfd } \
    __asm { pushad } \
    __asm { mov eax, [esp+36] } \
    __asm { push esi } \
    __asm { push eax } \
    __asm { call Observe } \
    __asm { popad } \
    __asm { popfd }
__declspec(naked) void ObserveLegacy() {
    OBSERVE_NATIVE
    __asm {
        mov eax,[esi+18h]
        test eax,eax
        ret
    }
}
__declspec(naked) void Observe07() {
    OBSERVE_NATIVE
    __asm {
        mov ecx,[esi+8F0h]
        ret
    }
}
__declspec(naked) void Observe08() {
    OBSERVE_NATIVE
    __asm {
        mov ecx,[esi+0B30h]
        ret
    }
}
#undef OBSERVE_NATIVE

bool ChangeObservers(bool install) {
    unsigned char* base=imageBase;
    const Profile* profile=install ? Detect(base) : hooked;
    if (!profile) return !install;
    if (install) {
        auto fn=profile==&kProfiles[3]?Observe08:profile==&kProfiles[2]?Observe07:ObserveLegacy;
        span=fn==ObserveLegacy ? 5 : 6;
        startReturn=reinterpret_cast<DWORD>(base+profile->guards[0].rva+5);
        for (int i=0;i<2;i++) {
            DWORD rel=reinterpret_cast<DWORD>(fn)-reinterpret_cast<DWORD>(base+profile->guards[i].rva+5);
            calls[i][0]=0xE8;
            std::memcpy(calls[i]+1,&rel,4);
            calls[i][5]=0x90;
        }
    }
    DWORD prev[2]={},dummy;
    for (int i=0;i<2;i++) {
        auto& g=profile->guards[i];
        if (std::memcmp(base+g.rva,install?g.bytes:calls[i],span) ||
            !VirtualProtect(base+g.rva,span,PAGE_EXECUTE_READWRITE,&prev[i])) {
            if (i) VirtualProtect(base+profile->guards[0].rva,span,prev[0],&dummy);
            return false;
        }
    }
    for (int i=1;i>=0;i--) {
        auto& g=profile->guards[i];
        std::memcpy(base+g.rva,install?calls[i]:g.bytes,span);
        if (!FlushInstructionCache(GetCurrentProcess(),base+g.rva,span))
            Log("[Transition] Instruction cache flush failed.\n");
        if (!VirtualProtect(base+g.rva,span,prev[i],&dummy))
            Log("[Transition] Page protection restore failed.\n");
    }
    hooked=install?profile:nullptr;
    imageBase=install?base:nullptr;
    return true;
}

struct Scene {
    wipe::Layout layers;
    IDirect3DTexture9* textures[64]={};
    void clear() {
        for (auto& t:textures) if (t) { t->Release(); t=nullptr; }
        layers.clear();
    }
};
Scene scenes[wipe::Count];
Scene* selected=nullptr;
LONG selectedGeneration=0;
DWORD endMs=0;
bool attempted=false;
IDirect3DDevice9* owner=nullptr;
ULONG_PTR token=0;

std::wstring wide(const std::string& s,UINT cp) {
    int n=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,s.c_str(),-1,nullptr,0);
    if (!n) throw std::invalid_argument("encoding");
    std::wstring result(n,L'\0');
    MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,s.c_str(),-1,&result[0],n);
    result.resize(n-1);
    return result;
}

bool prepare(IDirect3DDevice9* d,Scene& scene,unsigned& pixels) {
    using namespace Gdiplus;
    for (size_t i=0;i<scene.layers.size();++i) {
        const auto& l=scene.layers[i];
        if (l.type=="rect") continue;
        if (!token) {
            GdiplusStartupInput input;
            if (GdiplusStartup(&token,&input,nullptr)!=Ok) return false;
        }
        int w=(std::min)(l.w,2048),h=(std::min)(l.h,2048);
        pixels+=w*h;
        if (pixels>16777216) return false;
        Bitmap b(w,h,PixelFormat32bppARGB);
        if (b.GetLastStatus()!=Ok) return false;
        {
            Graphics g(&b);
            if (g.Clear(Color(0,0,0,0))!=Ok) return false;
            if (l.type=="image") {
                auto path=wide(gDirectory,CP_ACP)+L"\\"+wide(l.image,CP_UTF8);
                Bitmap source(path.c_str());
                if (source.GetLastStatus()!=Ok || !source.GetWidth() || !source.GetHeight() ||
                    source.GetWidth()>8192 || source.GetHeight()>8192) return false;
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                if (g.DrawImage(&source,0,0,w,h)!=Ok) return false;
            } else {
                g.ScaleTransform(float(w)/l.w,float(h)/l.h);
                g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                Font font(L"Arial",float(l.fontSize),FontStyleBold,UnitPixel);
                SolidBrush white(Color(255,255,255,255));
                StringFormat fmt;
                fmt.SetAlignment(StringAlignmentCenter);
                fmt.SetLineAlignment(StringAlignmentCenter);
                fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                if (font.GetLastStatus()!=Ok ||
                    g.DrawString(wide(l.text,CP_UTF8).c_str(),-1,&font,
                        RectF(0,0,float(l.w),float(l.h)),&fmt,&white)!=Ok) return false;
            }
        }
        auto& tex=scene.textures[i];
        if (FAILED(d->CreateTexture(w,h,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&tex,nullptr))) return false;
        BitmapData data={};
        Rect area(0,0,w,h);
        if (b.LockBits(&area,ImageLockModeRead,PixelFormat32bppARGB,&data)!=Ok) return false;
        D3DLOCKED_RECT dest={};
        bool ok=SUCCEEDED(tex->LockRect(0,&dest,nullptr,0));
        if (ok) {
            for (int y=0;y<h;y++)
                std::memcpy(static_cast<BYTE*>(dest.pBits)+y*dest.Pitch,
                    static_cast<BYTE*>(data.Scan0)+y*data.Stride,w*4);
            ok=SUCCEEDED(tex->UnlockRect(0));
        }
        b.UnlockBits(&data);
        if (!ok) return false;
    }
    return !scene.layers.empty();
}

bool ReleaseOverlay() {
    if (hooked && (!ChangeObservers(false) || !SetNativeSuppressed(false))) return false;
    InterlockedExchange(&playing,0);
    for (auto& scene:scenes) scene.clear();
    selected=nullptr;
    owner=nullptr;
    attempted=false;
    if (token) { Gdiplus::GdiplusShutdown(token); token=0; }
    return true;
}

bool arm(IDirect3DDevice9* d) {
    if (!wipe::load(std::string(gDirectory)+"\\transition.json",scenes)) return false;
    unsigned pixels=0;
    if (!prepare(d,scenes[wipe::Regular],pixels)) return false;
    for (int i=1;i<wipe::Count;i++) {
        auto& scene=scenes[i];
        if (scene.layers.empty()) continue;
        unsigned used=pixels;
        try {
            if (prepare(d,scene,used)) { pixels=used; continue; }
        } catch (...) {}
        scene.clear();
        Log("[Transition] Cannot prepare optional layout. Using fallback.\n");
    }
    if (!SetNativeSuppressed(true) || !ChangeObservers(true)) {
        SetNativeSuppressed(false);
        return false;
    }
    owner=d;
    Log("[Transition] Animated wipe armed.\n");
    return true;
}

struct Vertex { float x,y,z,rhw; DWORD color; float u,v; };
void draw(IDirect3DDevice9* d,Scene& s,DWORD elapsed,const D3DVIEWPORT9& vp) {
    d->SetVertexShader(nullptr);
    d->SetPixelShader(nullptr);
    d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
    d->SetStreamSourceFreq(0,1);
    for (auto state:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_LIGHTING,D3DRS_FOGENABLE,
        D3DRS_ALPHATESTENABLE,D3DRS_STENCILENABLE,D3DRS_SCISSORTESTENABLE,
        D3DRS_SEPARATEALPHABLENDENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_CLIPPLANEENABLE})
        d->SetRenderState(state,FALSE);
    d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
    d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
    d->SetRenderState(D3DRS_COLORWRITEENABLE,15);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
    d->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
    d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
    d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
    d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);
    d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
    d->SetTextureStageState(0,D3DTSS_RESULTARG,D3DTA_CURRENT);
    for (auto a:{D3DTSS_COLORARG1,D3DTSS_ALPHAARG1}) d->SetTextureStageState(0,a,D3DTA_DIFFUSE);
    for (auto a:{D3DTSS_COLORARG2,D3DTSS_ALPHAARG2}) d->SetTextureStageState(0,a,D3DTA_TEXTURE);
    d->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
    d->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
    d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
    d->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
    d->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE);
    for (size_t i=0;i<s.layers.size();++i) {
        const auto& l=s.layers[i];
        wipe::Frame f;
        if (!wipe::sample(l,elapsed,f)) continue;
        auto tex=s.textures[i];
        d->SetTexture(0,tex);
        for (auto a:{D3DTSS_COLOROP,D3DTSS_ALPHAOP})
            d->SetTextureStageState(0,a,tex?D3DTOP_MODULATE:D3DTOP_SELECTARG1);
        DWORD color=(DWORD(f.alpha*255+.5f)<<24) | (tex && l.type=="image"?0xffffff:l.rgb);
        auto map=wipe::transform(l.scale,float(vp.Width),float(vp.Height));
        Vertex q[4];
        for (int k=0;k<4;k++) {
            float u=float(k%2),v=float(k/2),dy=(v-.5f)*f.h;
            q[k]={vp.X+map.left+(f.x+(u-.5f)*f.w+f.shear*dy)*map.sx-.5f,
                  vp.Y+map.top+(f.y+dy)*map.sy-.5f,0,1,color,u,v};
        }
        d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,q,sizeof(Vertex));
    }
}
} // anonymous

void Render(IDirect3DDevice9* device) noexcept {
    if (!gInitialized || !gDirectory[0] || !device) return;
    if (owner && owner!=device && !ReleaseOverlay()) return;
    if (attempted && !hooked) return;
    if (hooked && !playing) return;
    const LONG current=generation;
    DWORD elapsed=0;
    if (hooked) {
        if (!selected || selectedGeneration!=current) {
            GameSetupPostseasonPresentation info={};
            const bool active=GetGameSetupPostseasonPresentation(&info) && info.active;
            auto variant=wipe::choose(scenes,active,info.stage);
            selected=&scenes[variant];
            selectedGeneration=current;
            endMs=0;
            for (const auto& l:selected->layers)
                endMs=(std::max)(endMs,DWORD(l.delay+l.in+l.hold+l.out));
            char message[96];
            std::snprintf(message,sizeof(message),"[Transition] Wipe layout %s (stage %d).\n",
                          wipe::keys[variant],info.stage);
            Log(message);
        }
        elapsed=GetTickCount()-DWORD(started);
        if (elapsed>=endMs) return;
    }
    D3DVIEWPORT9 vp={};
    if (FAILED(device->GetViewport(&vp)) || !vp.Width || !vp.Height) return;
    IDirect3DStateBlock9* state=nullptr;
    if (FAILED(device->CreateStateBlock(D3DSBT_ALL,&state))) return;
    if (!attempted) {
        attempted=true;
        bool ready=false;
        try { ready=arm(device); } catch (...) {}
        if (!ready) {
            for (auto& scene:scenes) scene.clear();
            Log("[Transition] No usable animated layout. Retaining native visuals.\n");
        }
    } else if (playing && generation==current && selected) {
        draw(device,*selected,elapsed,vp);
    }
    state->Apply();
    state->Release();
}
