// NBA Live 06/07/08 Win32 / MSVC x86. Jersey compatibility v0.5.6 + 06 per-jersey lower NOB.
// 06/07/08 legacy numbers and 07/08 lower surnames are independently enabled.
#include "JerseyConfig.h"
#include "JerseyNormal.h"
#include "JerseyNob.h"
#include "JerseyLegacy0708.h"
#include <Windows.h>
#include <intrin.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <mutex>
#include <map>
#include <string>
#include <set>
#include <vector>
#include <atomic>
#include <utility>
#if !defined(_M_IX86) || !defined(_MSC_VER)
#error Jersey.cpp requires MSVC Win32 (x86).
#endif
namespace {
constexpr uintptr_t kBase=0x400000, kTextureVtable=0xBE644C;
using LookupFn=void* (__thiscall*)(void*,const char*);
using StampFn=void (__thiscall*)(void*,void*,unsigned);
using DirtyFn=unsigned char (__thiscall*)(void*);
using CtorFn=void* (__thiscall*)(void*,unsigned,unsigned);
using HeaderFn=void* (__thiscall*)(void*);
const auto Shape=reinterpret_cast<LookupFn>(0x7442B0);
const auto Variable=reinterpret_cast<LookupFn>(0x744220);
const auto Stamp=reinterpret_cast<StampFn>(0x74D8D0);
const auto Dirty=reinterpret_cast<DirtyFn>(0x74E830);
const auto Ctor=reinterpret_cast<CtorFn>(0x7448D0);
const auto Header=reinterpret_cast<HeaderFn>(0x6E1E3D);
const auto Metadata=reinterpret_cast<HeaderFn>(0x6E1E58);
uintptr_t g_fileQuery=0x42A2B0;
template<class T> T Field(void* p,size_t off){return *reinterpret_cast<T*>(static_cast<unsigned char*>(p)+off);}
struct Asset { enum Kind { None, Size, Num, Nreg, Base } kind=None; char code[64]={}; };
struct TexturePair {void* back=nullptr; void* front=nullptr; Asset asset; bool logged=false;};
struct State {std::set<std::string> enabled, nobEnabled; std::map<void*,Asset> assets; std::map<void*,TexturePair> pairs; std::set<void*> unmatched; std::mutex mutex; std::wstring log, dumpDir; std::atomic<unsigned> dumpCount{0};};
State* g=nullptr;
std::atomic<bool> g_lowerRuntime06{false};
std::atomic<bool> g_lowerFilter06{false};
void Log(const char* fmt,...) noexcept {
    if(!g||g->log.empty())return;
    char msg[512]; va_list args; va_start(args,fmt); vsnprintf_s(msg,sizeof(msg),_TRUNCATE,fmt,args); va_end(args);
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f=CreateFileW(g->log.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f!=INVALID_HANDLE_VALUE){DWORD n;WriteFile(f,msg,(DWORD)strlen(msg),&n,nullptr);WriteFile(f,"\r\n",2,&n,nullptr);CloseHandle(f);}
}
// NBA Live 06's native name geometry filter (7478C0) takes its first argument
// in EAX and the geometry name on the stack. It does not recognize the added
// Lower shapes, so both would otherwise pass through unfiltered.
__declspec(naked) unsigned char __cdecl NativeNameFilter06(const char*,const char*) { __asm {
    mov eax,[esp+4]
    push dword ptr [esp+8]
    mov edx,0x7478C0
    call edx
    add esp,4
    ret
}}
// The scene writes UniformName from the team's TEAMABR4 and UniformType from
// teamgear's SHPNAME (gear field 6) before creating team actors (60D170).
// UniformVIVType uses the same gear field but may not exist at model load.
// The native geometry filter resolves namegeom from the actor prefix before
// Geode_LOD, but that value is not registered yet during model loading.
void* SceneValue06(const std::string& path) noexcept {
    auto scene=reinterpret_cast<void*(*)()>(0x756220)();
    if(!scene)return nullptr;
    auto vt=*reinterpret_cast<void***>(scene);
    if(!vt||!vt[4])return nullptr;
    auto lookup=reinterpret_cast<void* (__thiscall*)(void*,const char*)>(vt[4]);
    auto entry=lookup(scene,path.c_str());
    return entry ? Field<void*>(entry,0x14) : nullptr;
}
// This matches the team-side uniform code for both model and controller paths.
bool LowerEnabled06(const char* source) noexcept {
    if(!source||!g||g->nobEnabled.empty())return false;
    const char* side=nullptr;
    const char* home=strstr(source,"scene/homeTeam/");
    const char* away=strstr(source,"scene/awayTeam/");
    if(home)side="scene/homeTeam";
    else if(away)side="scene/awayTeam";
    else return false;
    const std::string sidePath(side);
    const char* prefix=static_cast<const char*>(SceneValue06(sidePath+"/UniformName"));
    const char* type=static_cast<const char*>(SceneValue06(sidePath+"/UniformType"));
    auto boundedLength=[](const char* s){size_t n=0;if(s)while(n<32&&s[n])++n;return n;};
    const size_t prefixLen=boundedLength(prefix),typeLen=boundedLength(type);
    if(!g->log.empty()) {
        static std::atomic<unsigned> sampledSides{0};
        unsigned sideBit=strcmp(side,"scene/homeTeam")==0 ? 1u : 2u;
        if(!(sampledSides.fetch_or(sideBit)&sideBit))
            Log("[Jersey] 06 lower lookup side=%s UniformName=%.*s len=%u UniformType=%.*s len=%u",
                side,static_cast<int>(prefixLen),prefix?prefix:"",static_cast<unsigned>(prefixLen),
                static_cast<int>(typeLen),type?type:"",static_cast<unsigned>(typeLen));
    }
    if(prefixLen!=4||typeLen!=4)return false;
    std::string code;
    return JerseyNob::Code(prefix,type,code)&&g->nobEnabled.count(code)!=0;
}
thread_local char cloneShape06[64]={};
thread_local char cloneActor06[160]={};
unsigned char __cdecl FilterLowerNames06(const char* source,const char* name) noexcept {
    cloneShape06[0]=0;cloneActor06[0]=0;
    const bool evenLower=strcmp(name,"zevenNamesStraightLowerShape")==0;
    const bool oddLower=strcmp(name,"zoddNamesStraightLowerShape")==0;
    const bool upper=strcmp(name,"zevenNamesStraightShape")==0 ||
                     strcmp(name,"zoddNamesStraightShape")==0 ||
                     strcmp(name,"zevenNamesCurvedShape")==0 ||
                     strcmp(name,"zoddNamesCurvedShape")==0;
    if(!evenLower&&!oddLower&&!upper)return NativeNameFilter06(source,name);
    const bool enabled=g_lowerRuntime06.load()&&source&&strstr(source,"/LOD_B/")&&LowerEnabled06(source);
    unsigned char result=enabled ? ((evenLower||oddLower)?1:0) : ((evenLower||oddLower)?0:NativeNameFilter06(source,name));
    if(g&&!g->log.empty()&&(evenLower||oddLower||!strcmp(name,"zevenNamesStraightShape")||!strcmp(name,"zoddNamesStraightShape"))){
        static std::atomic<unsigned> probes{0};
        if(probes.fetch_add(1)<1024)Log("[Jersey] NOBTRACE FILTER name=%s source=%.120s enabled=%d accepted=%d",name,source?source:"",enabled,result);
    }
    if(result&&g&&!g->log.empty()&&source&&strstr(source,"/LOD_B/")&&
        (evenLower||oddLower||!strcmp(name,"zevenNamesStraightShape")||!strcmp(name,"zoddNamesStraightShape"))){
        strncpy_s(cloneShape06,sizeof(cloneShape06),name,_TRUNCATE);
        strncpy_s(cloneActor06,sizeof(cloneActor06),source,_TRUNCATE);
    }
    return result;
}
// The caller pushed the name, calls 7478C0 and then pops that argument.
// On entry EAX is the native source string; after pushfd/pushad, its saved
// value is at +28, the return address at +36 and the name argument at +40.
__declspec(naked) void LowerNamesCall06() { __asm {
    pushfd
    pushad
    mov ecx,[esp+28]
    push dword ptr [esp+40]
    push ecx
    call FilterLowerNames06
    add esp,8
    mov [esp+28],eax
    popad
    popfd
    ret
}}
// The original straight lettering is updated by SceneEntityLetterMorph at
// 7D9FB0. It measures the same jerseyName string at 7DA070-8F, using its
// length's low bit to center an odd or even set of twelve letter targets.
// At 7DA122 it already has the matching geometry object (self+44 -> +2C)
// and is about to count its morphs. Select the added lower mesh at this point,
// without changing the native upper geometry controller or shorts selector.
// 7D9550 takes geometry at [EBP+8] and name at [EBP+C], and ends in RET.
// It is cdecl; passing geometry in ECX makes it read the name as geometry.
const auto FindGeometryIndex06=reinterpret_cast<int (__cdecl*)(void*,const char*)>(0x7D9550);
const auto ShowGeometry06=reinterpret_cast<void (__thiscall*)(void*,int)>(0x747C90);
const auto HideGeometry06=reinterpret_cast<void (__thiscall*)(void*,int)>(0x747CB0);
uintptr_t g_letterGeometryCount06=0x747AD0;
struct LowerShowOwner06 { void* entries; std::string source; int upper[4]; int lower[2]; int selectedParity=-1; };
std::mutex g_lowerShowMutex06;
std::map<void*,LowerShowOwner06> g_lowerShowOwners06;
void RegisterLowerShowOwner06(void* geometry,const char* source,bool enabled,int selectedParity=-1){
    std::lock_guard<std::mutex> lock(g_lowerShowMutex06);
    g_lowerShowOwners06.erase(geometry);
    LowerShowOwner06 owner{};
    owner.entries=Field<void*>(geometry,0x44);
    owner.source=source;
    owner.selectedParity=enabled?selectedParity:-1;
    const char* upper[]={"zevenNamesStraightShape","zoddNamesStraightShape",
        "zevenNamesCurvedShape","zoddNamesCurvedShape"};
    for(unsigned i=0;i<4;++i)owner.upper[i]=FindGeometryIndex06(geometry,upper[i]);
    owner.lower[0]=FindGeometryIndex06(geometry,"zevenNamesStraightLowerShape");
    owner.lower[1]=FindGeometryIndex06(geometry,"zoddNamesStraightLowerShape");
    if(owner.lower[0]<0&&owner.lower[1]<0)return;
    g_lowerShowOwners06.emplace(geometry,std::move(owner));
}
// Observe both additional native show sites without altering their behavior.
// Log only surname indices; correlate geometry pointers with BODYTRACE SELECT.
void TraceNativeSurnameShow06(void* geometry,int index,const char* site) noexcept {
    if(!g||g->log.empty()||!geometry||index<0)return;
    __try {
        const unsigned count=Field<unsigned>(geometry,0x40);
        if(!count||count>4096||static_cast<unsigned>(index)>=count)return;
        const char* names[]={"zevenNamesStraightShape","zoddNamesStraightShape",
            "zevenNamesCurvedShape","zoddNamesCurvedShape",
            "zevenNamesStraightLowerShape","zoddNamesStraightLowerShape"};
        for(const char* name:names)if(FindGeometryIndex06(geometry,name)==index){
            static std::atomic<unsigned> sampled{0};
            if(sampled.fetch_add(1)<2048)
                Log("[Jersey] NOBSHOW site=%s geometry=%p index=%d shape=%s",site,geometry,index,name);
            break;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        Log("[Jersey] NOBSHOW site=%s geometry=%p inspection failed",site,geometry);
    }
}
void __fastcall TraceNativeShowInit06(void* geometry,void*,int index){
    { std::lock_guard<std::mutex> lock(g_lowerShowMutex06); g_lowerShowOwners06.erase(geometry); }
    TraceNativeSurnameShow06(geometry,index,"7DEEA8");
    if(index>=0&&(index==FindGeometryIndex06(geometry,"zevenNamesStraightLowerShape")||
                  index==FindGeometryIndex06(geometry,"zoddNamesStraightLowerShape"))){
        HideGeometry06(geometry,index);return;
    }
    ShowGeometry06(geometry,index);
}
void __fastcall TraceNativeShowUpdate06(void* geometry,void*,int index){
    std::string source;
    bool upper=false,lower=false;
    int lowerParity=-1,selectedParity=-1;
    {
        std::lock_guard<std::mutex> lock(g_lowerShowMutex06);
        auto it=g_lowerShowOwners06.find(geometry);
        if(it!=g_lowerShowOwners06.end()&&it->second.entries==Field<void*>(geometry,0x44)){
            for(int candidate:it->second.upper)if(candidate>=0&&candidate==index)upper=true;
            for(int i=0;i<2;++i)if(it->second.lower[i]>=0&&it->second.lower[i]==index){lower=true;lowerParity=i;}
            if(upper||lower){source=it->second.source;selectedParity=it->second.selectedParity;}
        }
    }
    if(index>=0&&!upper&&!lower&&
       (index==FindGeometryIndex06(geometry,"zevenNamesStraightLowerShape")||
        index==FindGeometryIndex06(geometry,"zoddNamesStraightLowerShape"))){
        HideGeometry06(geometry,index);return;
    }
    if(upper&&LowerEnabled06(source.c_str())){
        HideGeometry06(geometry,index);
        static std::atomic<unsigned> suppressed{0};
        if(suppressed.fetch_add(1)<256)
            Log("[Jersey] NOBSUPPRESS site=7DED5C geometry=%p index=%d source=%.112s",geometry,index,source.c_str());
        return;
    }
    if(lower&&(!LowerEnabled06(source.c_str())||selectedParity<0||lowerParity!=selectedParity)){
        HideGeometry06(geometry,index);
        return;
    }
    TraceNativeSurnameShow06(geometry,index,"7DED5C");
    ShowGeometry06(geometry,index);
}
// Resolve the selected body asset through the same scene property written at 608367.
void TraceSelectedBody06(const char* source,const char* surname,void* geometry) noexcept {
    if(!g||g->log.empty()||!source||!geometry)return;
    const char* lod=strstr(source,"/LOD_B/");
    if(!lod)return;
    static std::atomic<unsigned> limit{0};
    if(limit.fetch_add(1)>=256)return;
    std::string path(source,static_cast<size_t>(lod-source));
    path+="/LOD_B/bodyName";
    const char* body=static_cast<const char*>(SceneValue06(path));
    if(!body && !path.empty() && path[0]=='/')body=static_cast<const char*>(SceneValue06(path.substr(1)));
    Log("[Jersey] BODYTRACE SELECT actor=%.120s surname=%.64s geometry=%p bodyName=%.64s",source,surname,geometry,body?body:"<unresolved>");
}
void EnforceSurnameVisibility06(void* self,bool traceBody) noexcept {
    if(!g_lowerRuntime06.load()||!g||!self)return;
    char source[128]={};
    char surname[65]={};
    void* geometry=nullptr;
    size_t length=0;
    // Copy borrowed scene strings before logging or inspecting them. Only POD
    // locals live across SEH; no C++ object needs stack unwinding here.
    __try {
        const char* model=Field<const char*>(self,0x40);
        const char* name=Field<const char*>(self,0x30);
        void* asset=Field<void*>(self,0x44);
        geometry=asset?Field<void*>(asset,0x2c):nullptr;
        if(model)for(size_t i=0;i+1<sizeof(source)&&model[i];++i)source[i]=model[i];
        if(name)while(length<sizeof(surname)-1&&name[length]){
            surname[length]=name[length];++length;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {return;}
    if(traceBody&&!g->log.empty()){
        static std::atomic<unsigned> probes{0};
        if(probes.fetch_add(1)<8)
            Log("[Jersey] 06 lower letter hook entered source=%.120s jerseyName=%.32s geometry=%p",
                source,surname,geometry);
    }
    if(traceBody)TraceSelectedBody06(source,surname,geometry);
    if(!source[0]||!geometry||!strstr(source,"/LOD_B/"))return;
    const unsigned count=Field<unsigned>(geometry,0x40);
    if(!count||count>4096||!Field<void*>(geometry,0x44))return;
    const bool lower=LowerEnabled06(source);
    const int even=FindGeometryIndex06(geometry,"zevenNamesStraightLowerShape");
    const int odd=FindGeometryIndex06(geometry,"zoddNamesStraightLowerShape");
    auto valid=[count](int i){return i>=0&&static_cast<unsigned>(i)<count;};
    const int selected=(length&1)?odd:even;
    // Preserve native upper selection on normal jerseys, and fail back to it
    // if a configured lower mesh is absent. Never show an invalid index.
    const bool useLower=lower&&length&&length<64&&valid(selected);
    RegisterLowerShowOwner06(geometry,source,useLower,useLower?int(length&1):-1);
    unsigned changes=0;
    auto setVisible=[&](int i,bool visible){
        if(!valid(i))return;
        auto entries=Field<unsigned char*>(geometry,0x44);
        if(entries[static_cast<size_t>(i)*0x18]==static_cast<unsigned char>(visible))return;
        if(visible)ShowGeometry06(geometry,i);else HideGeometry06(geometry,i);
        ++changes;
    };
    if(useLower){
        const char* upper[]={"zevenNamesStraightShape","zoddNamesStraightShape",
            "zevenNamesCurvedShape","zoddNamesCurvedShape"};
        for(const char* shape:upper)setVisible(FindGeometryIndex06(geometry,shape),false);
    }
    setVisible(even,useLower&&selected==even);
    setVisible(odd,useLower&&selected==odd);
    if(changes&&!g->log.empty()){
        static std::atomic<unsigned> sampled{0};
        if(sampled.fetch_add(1)<256)
            Log("[Jersey] NOBVIS phase=%s source=%.96s jerseyName=%.32s lower=%d selected=%d even=%d odd=%d changes=%u",
                traceBody?"inner":"post-update",source,surname,useLower,useLower?selected:-1,even,odd,changes);
    }
}

// Live 06 has a second, independent visibility owner for surname geometry.
// SceneEntityPlayerGeomMgr resolves shortgeom/namegeom/hand-pose indices and
// replays its hide-four/show-one namegeom selection during actor activation
// and later scene events (notably substitutions).  Its current namegeom value
// is at +0x48: 0/2 are even and 1/3 are odd.  Converge that native controller
// on the configured Lower pair after it has finished changing visibility.
void EnforcePlayerGeometryLower06(const char* source,void* geometry,int selector,const char* phase) noexcept {
    if(!source||!geometry||!strstr(source,"/LOD_B/"))return;
    const unsigned count=Field<unsigned>(geometry,0x40);
    auto entries=Field<unsigned char*>(geometry,0x44);
    if(!count||count>4096||!entries)return;
    const bool odd=(selector&1)!=0;
    const int lowerEven=FindGeometryIndex06(geometry,"zevenNamesStraightLowerShape");
    const int lowerOdd=FindGeometryIndex06(geometry,"zoddNamesStraightLowerShape");
    auto valid=[count](int i){return i>=0&&static_cast<unsigned>(i)<count;};
    const int selected=odd?lowerOdd:lowerEven;
    const bool useLower=LowerEnabled06(source)&&valid(selected);
    if(!useLower)RegisterLowerShowOwner06(geometry,source,false);
    unsigned changes=0;
    auto setVisible=[&](int i,bool visible){
        if(!valid(i))return;
        if(entries[static_cast<size_t>(i)*0x18]==static_cast<unsigned char>(visible))return;
        if(visible)ShowGeometry06(geometry,i);else HideGeometry06(geometry,i);
        ++changes;
    };
    if(useLower){
        const char* upper[]={"zevenNamesStraightShape","zoddNamesStraightShape",
            "zevenNamesCurvedShape","zoddNamesCurvedShape"};
        for(const char* shape:upper)setVisible(FindGeometryIndex06(geometry,shape),false);
    }
    setVisible(lowerEven,useLower&&!odd);
    setVisible(lowerOdd,useLower&&odd);
    if(changes&&!g->log.empty()){
        static std::atomic<unsigned> sampled{0};
        if(sampled.fetch_add(1)<512)
            Log("[Jersey] NOBGEOM phase=%s source=%.112s selector=%d lower=%d selected=%d even=%d odd=%d changes=%u",
                phase?phase:"unknown",source,selector,useLower,useLower?selected:-1,
                lowerEven,lowerOdd,changes);
    }
}
std::mutex g_geomNamesMutex06;
std::map<void*,std::vector<std::string>> g_geomNames06;
// Native resolution frees +0x30. Own copies before calling it; refresh on
// every resolve so an allocator-reused controller cannot inherit old names.
void __fastcall PlayerGeomMgrResolveLower06(void* self,void*,void* event){
    std::vector<std::string> owned;
    const unsigned count=Field<unsigned>(self,0x38);
    const auto names=Field<const char**>(self,0x30);
    if(names&&count<=64){
        owned.reserve(count);
        for(unsigned i=0;i<count;++i)owned.emplace_back(names[i]?names[i]:"");
    }
    {
        std::lock_guard<std::mutex> lock(g_geomNamesMutex06);
        g_geomNames06.erase(self);
        if(!owned.empty())g_geomNames06.emplace(self,std::move(owned));
    }
    Log("[Jersey] NOBGEOM v2 capture self=%p assets=%u names=%d",self,count,names?1:0);
    reinterpret_cast<void (__thiscall*)(void*,void*)>(0x7D8FD0)(self,event);
}
void EnforcePlayerGeomMgrLowerImpl06(void* self,const char* phase) {
    if(!g_lowerRuntime06.load()||!g||!self)return;
        const unsigned assetCount=Field<unsigned>(self,0x38);
        auto assets=Field<void**>(self,0x34);
        if(!assetCount||assetCount>64||!assets)return;
        std::vector<std::string> names;
        {
            std::lock_guard<std::mutex> lock(g_geomNamesMutex06);
            auto found=g_geomNames06.find(self);
            if(found!=g_geomNames06.end())names=found->second;
        }
        static std::atomic<unsigned> entries{0};
        if(entries.fetch_add(1)<128)
            Log("[Jersey] NOBGEOM v2 entered phase=%s self=%p assets=%u captured=%u",phase,self,assetCount,(unsigned)names.size());
        if(names.size()!=assetCount)return;
        int selector=Field<int>(self,0x48);
        if(selector<0||selector>3)selector=2;
        for(unsigned n=0;n<assetCount;++n){
            const char* source=names[n].c_str();
            void* asset=assets[n];
            void* geometry=asset?Field<void*>(asset,0x2c):nullptr;
            EnforcePlayerGeometryLower06(source,geometry,selector,phase);
        }
}
void EnforcePlayerGeomMgrLower06(void* self,const char* phase) noexcept {
    __try {
        EnforcePlayerGeomMgrLowerImpl06(self,phase);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        if(g&&!g->log.empty())Log("[Jersey] NOBGEOM phase=%s read failed self=%p",phase?phase:"unknown",self);
    }
}
using NativePlayerGeomMgrInitial06=void (__thiscall*)(void*,unsigned);
using NativePlayerGeomMgrEvent06=void (__thiscall*)(void*,void*);
const auto PlayerGeomMgrInitial06=reinterpret_cast<NativePlayerGeomMgrInitial06>(0x7D9220);
const auto PlayerGeomMgrEvent06=reinterpret_cast<NativePlayerGeomMgrEvent06>(0x7D9770);
void __fastcall PlayerGeomMgrInitialLower06(void* self,void*,unsigned force){
    PlayerGeomMgrInitial06(self,force);
    EnforcePlayerGeomMgrLower06(self,"initial");
}
void __fastcall PlayerGeomMgrEventLower06(void* self,void*,void* event){
    PlayerGeomMgrEvent06(self,event);
    EnforcePlayerGeomMgrLower06(self,"event");
}
void __cdecl ApplyLowerLetterParity06(void* self) noexcept {
    EnforceSurnameVisibility06(self,true);
}
// All three direct callers of the native update pass self in ECX and no
// stack arguments. Enforce again even when the cached surname matches.
const auto NativeLetterUpdate06=reinterpret_cast<void (__thiscall*)(void*)>(0x7D9FB0);
void __fastcall LetterUpdateVisibility06(void* self,void*) {
    NativeLetterUpdate06(self);
    EnforceSurnameVisibility06(self,false);
}
// This call is inside the *active* letter morph update. EBX holds its self,
// ECX the geometry object. Preserve the native count call and its return.
__declspec(naked) void LowerLetterGeometryCountCall06() { __asm {
    pushfd
    pushad
    push ebx
    call ApplyLowerLetterParity06
    add esp,4
    popad
    popfd
    jmp dword ptr [g_letterGeometryCount06]
}}
// Read-only Live 06 lower-name diagnostics. Exact names only: Lower1 excluded.
bool TraceName06(const char* name) noexcept {
    return name && (!strcmp(name,"zevenNamesStraightLowerShape") ||
        !strcmp(name,"zoddNamesStraightLowerShape") ||
        !strcmp(name,"zevenNamesStraightShape") || !strcmp(name,"zoddNamesStraightShape"));
}
const auto NativeMorphLookup06=reinterpret_cast<void* (__thiscall*)(void*,const char*)>(0x747BE0);
const auto NativeGeometryLookup06=reinterpret_cast<void* (__thiscall*)(void*,const char*)>(0x747B10);
void __cdecl TraceMorphTable06(void* c) noexcept {
    if(!g||g->log.empty()||!c)return;
    __try {
        const unsigned count=Field<unsigned>(c,0x4c);
        if(!count||count>4096||!Field<void*>(c,0x50))return;
        const char* names[]={"zevenNamesStraightLowerShape_morphs","zoddNamesStraightLowerShape_morphs",
            "zevenNamesStraightShape_morphs","zoddNamesStraightShape_morphs"};
        void* m[4]={};
        for(unsigned i=0;i<4;++i)m[i]=NativeMorphLookup06(c,names[i]);
        if(m[0]||m[1]||m[2]||m[3]) {
            static std::atomic<unsigned> limit{0};
            if(limit.fetch_add(1)<512)Log("[Jersey] NOBTRACE TABLE container=%p raw=%p count=%u lowerEven=%p lowerOdd=%p upperEven=%p upperOdd=%p",c,Field<void*>(c,0x1c),count,m[0],m[1],m[2],m[3]);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { }
}
// 748918: replay both MOV instructions (6 bytes), return via patched NOP.
__declspec(naked) void TraceMorphTableCall06(){ __asm {
    pushfd
    pushad
    mov ebx,esp
    sub esp,528
    and esp,0xfffffff0
    fxsave [esp]
    push esi
    call TraceMorphTable06
    add esp,4
    fxrstor [esp]
    mov esp,ebx
    popad
    popfd
    mov eax,[esi+0x4c]
    mov ecx,[esi+0x40]
    ret
}}
using AttachTraceFn06=int* (__thiscall*)(void*,int*,void*,void**);
const auto NativeAttachTrace06=reinterpret_cast<AttachTraceFn06>(0x6F7222);
int* __fastcall TraceAttach06(void* asset,void*,int* status,void* shape,void** slot){
    // At this exact caller, name buffer is status+8 bytes (verified stack layout).
    char name[64]={};
    bool trace=false;
    if(g&&!g->log.empty()&&status){
        __try {memcpy(name,reinterpret_cast<const char*>(status)+8,63);trace=TraceName06(name);}
        __except(EXCEPTION_EXECUTE_HANDLER) {trace=false;}
    }
    int* result=NativeAttachTrace06(asset,status,shape,slot);
    if(trace){
        static std::atomic<unsigned> limit{0};
        if(limit.fetch_add(1)<1024)Log("[Jersey] NOBTRACE ATTACH name=%s asset=%p shape=%p slot=%p association=%p status=%d",name,asset,shape,slot,slot?*slot:nullptr,status?*status:0);
    }
    return result;
}
// Generic dependent-morph controller, separate from the letter U/V controller.
using DependentUpdate06=void (__thiscall*)(void*,float*,unsigned);
const auto NativeDependentUpdate06=reinterpret_cast<DependentUpdate06>(0x73F4D0);
struct BodyTraceContext06 {void* controller;void* source;void* dest;const float* weights;unsigned weightCount;};
thread_local BodyTraceContext06* bodyContext06=nullptr;
thread_local char bodyShape06[64]={};
thread_local void* bodyDest06=nullptr;
void __cdecl LogBodyController06(BodyTraceContext06* ctx) noexcept {
    if(!g||g->log.empty()||!ctx||!ctx->controller)return;
    __try {
        auto self=ctx->controller;
        auto src=Field<void*>(self,0x4c);auto dst=Field<void*>(self,0x50);
        ctx->source=src?Field<void*>(src,0x2c):nullptr;
        ctx->dest=dst?Field<void*>(dst,0x2c):nullptr;
        ctx->weightCount=Field<unsigned>(self,0x30);
        if(!ctx->weights)ctx->weights=Field<const float*>(self,0x34);
        if(!ctx->source||!ctx->dest)return;
        const char* shapes[]={"zevenNamesStraightShape","zoddNamesStraightShape","zevenNamesStraightLowerShape","zoddNamesStraightLowerShape"};
        const char* morphs[]={"zevenNamesStraightShape_morphs","zoddNamesStraightShape_morphs","zevenNamesStraightLowerShape_morphs","zoddNamesStraightLowerShape_morphs"};
        void* dest[4]={};void* source[4]={};bool relevant=false;
        for(unsigned i=0;i<4;++i){dest[i]=NativeGeometryLookup06(ctx->dest,shapes[i]);source[i]=NativeMorphLookup06(ctx->source,morphs[i]);if(dest[i]||source[i])relevant=true;}
        if(!relevant)return;
        static std::atomic<unsigned> limit{0};if(limit.fetch_add(1)>=2048)return;
        const char* srcName=Field<const char*>(self,0x44);const char* dstName=Field<const char*>(self,0x48);
        Log("[Jersey] BODYTRACE CONTROLLER self=%p source=%p destination=%p sourceName=%.100s destName=%.100s morphCount=%u weights=%u",self,ctx->source,ctx->dest,srcName?srcName:"",dstName?dstName:"",Field<unsigned>(ctx->source,0x4c),ctx->weightCount);
        Log("[Jersey] BODYTRACE MAP self=%p srcUpperEven=%p srcUpperOdd=%p srcLowerEven=%p srcLowerOdd=%p dstUpperEven=%p dstUpperOdd=%p dstLowerEven=%p dstLowerOdd=%p",self,source[0],source[1],source[2],source[3],dest[0],dest[1],dest[2],dest[3]);
    } __except(EXCEPTION_EXECUTE_HANDLER) { }
}
void __fastcall TraceDependentUpdate06(void* self,void*,float* weights,unsigned reset){
    BodyTraceContext06 ctx={self,nullptr,nullptr,weights,0};
    auto previous=bodyContext06;bodyContext06=&ctx;
    LogBodyController06(&ctx);
    NativeDependentUpdate06(self,weights,reset);
    bodyContext06=previous;
    bodyDest06=nullptr;bodyShape06[0]=0;
}
void* __fastcall TraceBodyLookup06(void* c,void*,const char* name){
    void* result=NativeGeometryLookup06(c,name);
    bodyDest06=nullptr;bodyShape06[0]=0;
    if(g&&!g->log.empty()&&TraceName06(name)){
        bodyDest06=result;strcpy_s(bodyShape06,sizeof(bodyShape06),name);
        static std::atomic<unsigned> limit{0};
        if(limit.fetch_add(1)<4096)Log("[Jersey] BODYTRACE LOOKUP self=%p source=%p destination=%p name=%s mesh=%p",bodyContext06?bodyContext06->controller:nullptr,bodyContext06?bodyContext06->source:nullptr,c,name,result);
    }
    return result;
}
using BodyApplyFn06=int* (__thiscall*)(void*,int*,void*,void*,unsigned);
const auto NativeBodyApply06=reinterpret_cast<BodyApplyFn06>(0x701718);
int* __fastcall TraceBodyApply06(void* dest,void*,int* status,void* morph,void* weights,unsigned count){
    float sample[4]={};unsigned sampled=0;
    const bool trace=g&&!g->log.empty()&&dest&&dest==bodyDest06&&bodyShape06[0];
    if(trace&&weights&&bodyContext06){
        __try {unsigned n=count<4?count:4;if(n>bodyContext06->weightCount)n=bodyContext06->weightCount;for(;sampled<n;++sampled)sample[sampled]=static_cast<float*>(weights)[sampled];}
        __except(EXCEPTION_EXECUTE_HANDLER) {sampled=0;}
    }
    int* result=NativeBodyApply06(dest,status,morph,weights,count);
    if(trace){static std::atomic<unsigned> limit{0};if(limit.fetch_add(1)<4096)Log("[Jersey] BODYTRACE APPLY self=%p name=%s mesh=%p morph=%p count=%u weightsSampled=%u weights=%g,%g,%g,%g status=%d",bodyContext06?bodyContext06->controller:nullptr,bodyShape06,dest,morph,count,sampled,sample[0],sample[1],sample[2],sample[3],status?*status:0);}
    return result;
}

// 7009B9: thiscall(destination,status,attributeName,outIndex,outCount).
// It searches each vertex stream's linked list by exact attribute name.
using BodyAttributeLookupFn06=void (__thiscall*)(void*,int*,const char*,unsigned*,unsigned*);
const auto NativeBodyAttributeLookup06=reinterpret_cast<BodyAttributeLookupFn06>(0x7009B9);
void __fastcall TraceBodyAttributeLookup06(void* dest,void*,int* status,const char* attr,unsigned* index,unsigned* count){
    NativeBodyAttributeLookup06(dest,status,attr,index,count);
    if(!g||g->log.empty()||!bodyContext06||dest!=bodyDest06||!bodyShape06[0])return;
    static std::atomic<unsigned> limit{0};if(limit.fetch_add(1)>=4096)return;
    __try {
        Log("[Jersey] BODYTRACE ATTRIBUTE self=%p mesh=%p shape=%s requested=%.96s status=%d index=%u count=%u",bodyContext06->controller,dest,bodyShape06,attr?attr:"<null>",status?*status:0,index?*index:0,count?*count:0);
        // Enumerate native destination attribute names, bounded to avoid malformed assets.
        if(!status||*status>0)return;
        unsigned streams=Field<unsigned>(dest,0x14);
        auto base=Field<unsigned char*>(dest,0x18);
        if(!base)return;
        for(unsigned i=0;i<streams&&i<32;++i){
            auto stream=base+i*0x30;
            unsigned n=Field<unsigned>(stream,0x28);
            auto node=Field<void*>(stream,0x2c);
            for(unsigned j=0;node&&j<n&&j<64;++j){
                const char* name=Field<const char*>(node,0);
                Log("[Jersey] BODYTRACE AVAILABLE mesh=%p shape=%s stream=%u attribute=%.96s",dest,bodyShape06,i,name?name:"<null>");
                node=Field<void*>(node,4);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { }
}

void* __fastcall TraceLetterLookup06(void* c,void*,const char* name){
    void* result=NativeGeometryLookup06(c,name);
    if(g&&!g->log.empty()&&TraceName06(name)){
        static std::atomic<unsigned> limit{0};
        if(limit.fetch_add(1)<1024)Log("[Jersey] NOBTRACE LETTER_LOOKUP container=%p name=%s destination=%p",c,name,result);
    }
    return result;
}
// Native destination and source pointers plus the status returned by the real
// deformation call. Correlate destination with LETTER_LOOKUP (no extra lookup).
using LetterApplyTraceFn06=int* (__thiscall*)(void*,int*,void*,void*,unsigned);
const auto NativeLetterApplyTrace06=reinterpret_cast<LetterApplyTraceFn06>(0x701718);
// The lookup and application calls are synchronous on the same thread.
thread_local void* traceLetterDest06=nullptr;
thread_local bool traceLetterActive06=false;
thread_local char traceLetterName06[64]={};
void* __fastcall TraceLetterLookupRemember06(void* c,void* unused,const char* name){
    void* result=TraceLetterLookup06(c,unused,name);
    traceLetterDest06=result;
    traceLetterActive06=TraceName06(name);
    if(traceLetterActive06)strcpy_s(traceLetterName06,sizeof(traceLetterName06),name);
    return result;
}
int* __fastcall TraceLetterApply06(void* dest,void*,int* status,void* morph,void* weights,unsigned count){
    int* result=NativeLetterApplyTrace06(dest,status,morph,weights,count);
    if(g&&!g->log.empty()&&traceLetterActive06&&dest==traceLetterDest06){
        static std::atomic<unsigned> limit{0};
        if(limit.fetch_add(1)<4096)Log("[Jersey] NOBTRACE LETTER_APPLY name=%s destination=%p morph=%p count=%u status=%d",traceLetterName06,dest,morph,count,status?*status:0);
    }
    return result;
}

Asset GetAsset(void* p) noexcept {
    if(!g||!p)return {};
    try {std::lock_guard<std::mutex> lock(g->mutex); auto i=g->assets.find(p); if(i!=g->assets.end())return i->second;}catch(...){}
    return {};
}
void Erase(void* p) noexcept {try{std::lock_guard<std::mutex> lock(g->mutex);g->assets.erase(p);g->pairs.erase(p);}catch(...){}}
void __cdecl RecordAsset(void* p,const char* file) noexcept {
    if(!g||!p||Field<uintptr_t>(p,0)!=kTextureVtable)return;
    Erase(p); if(!file)return;
    try {
        std::string name(file); auto pos=name.find_last_of("\\/:"); if(pos!=std::string::npos)name.erase(0,pos+1);
        for(auto& c:name)c=JerseyConfig::Lower(c);
        Asset a;
        const struct {const char* suffix; Asset::Kind kind;} suffixes[]={{"_size.fsh",Asset::Size},{"_num.fsh",Asset::Num},{"_nreg.fsh",Asset::Nreg},{".fsh",Asset::Base}};
        for(const auto& s:suffixes){size_t n=strlen(s.suffix);if(name.size()>n&&name.compare(name.size()-n,n,s.suffix)==0){name.resize(name.size()-n);a.kind=s.kind;break;}}
        if(a.kind==Asset::None||name.size()>=sizeof(a.code)||!g->enabled.count(name))return;
        memcpy(a.code,name.c_str(),name.size()+1);
        {std::lock_guard<std::mutex> lock(g->mutex);g->assets[p]=a;}
        Log("[Jersey] asset %s kind=%u container=%p",a.code,(unsigned)a.kind,p);
    }catch(...){}
}
// At 746D70 the original call has ECX=file manager, EBX=resolved filename,
// ESI=texture asset container. Preserve original registers, flags and stack.
__declspec(naked) void FileQueryHook(){ __asm {
    pushfd
    pushad
    push ebx
    push esi
    call RecordAsset
    add esp,8
    popad
    popfd
    jmp dword ptr [g_fileQuery]
}}
void* __fastcall CtorHook(void* self,void*,unsigned a,unsigned b){Erase(self);return Ctor(self,a,b);}
// Runtime normal resource injection, restricted to the original FSH load path.
// 744AF6 allocates five arrays using container+44; 744AFE populates names
// (+4C) and CPU shapes (+58). The following native calls handle conversion,
// creation, registration and eventual release of the texture objects.
using NativeCountFn=unsigned (__thiscall*)(void*);
using AllocateTablesFn=void (__thiscall*)(void*);
using PopulateTablesFn=void (__thiscall*)(void*,void*);
const auto RawArchive=reinterpret_cast<HeaderFn>(0x7472B0);
const auto NativeCount=reinterpret_cast<NativeCountFn>(0x6E1428);
const auto AllocateTables=reinterpret_cast<AllocateTablesFn>(0x7436D0);
const auto PopulateTables=reinterpret_cast<PopulateTablesFn>(0x743860);
// The normal source is borrowed, just like names and shapes inside a loaded
// FSH when container+5C is zero. Conversion paths copy it to game-owned memory
// before setting +5C. No CRT allocation is passed to the game's free routine.
JerseyNormal::Shape* g_normalShape=nullptr;
char g_normalName[]="texture2:buninormal";
struct NormalPlan {void* container=nullptr;void* archive=nullptr;unsigned count=0;Asset asset;};
thread_local NormalPlan normalPlan;
JerseyNormal::Decision InspectNormal(void* archive,unsigned count) noexcept {
    if(!archive||!count||count>512)return JerseyNormal::Decision::Invalid;
    try {
        unsigned char header[16];SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),archive,header,sizeof(header),&got)||got!=sizeof(header)||memcmp(header,"ShpF",4)!=0)
            return JerseyNormal::Decision::Invalid;
        auto end=JerseyNormal::BE32(header+12);
        if(end<16||end>JerseyNormal::kMaxDirectory||end>JerseyNormal::LE32(header+4))return JerseyNormal::Decision::Invalid;
        std::vector<unsigned char> directory(end);
        if(!ReadProcessMemory(GetCurrentProcess(),archive,directory.data(),end,&got)||got!=end)return JerseyNormal::Decision::Invalid;
        return JerseyNormal::Inspect(directory.data(),directory.size(),count);
    }catch(...){return JerseyNormal::Decision::Invalid;}
}
void __fastcall NormalAllocateHook(void* c,void*) {
    NormalPlan pending;
    Asset a=GetAsset(c);
    if(a.kind==Asset::Base&&g_normalShape&&!Field<unsigned char>(c,0x5c)){
        auto count=Field<unsigned>(c,0x44);void* archive=RawArchive(c);
        auto decision=InspectNormal(archive,count);
        if(decision==JerseyNormal::Decision::Missing){
            pending.container=c;pending.archive=archive;pending.count=count;pending.asset=a;
            *reinterpret_cast<unsigned*>(static_cast<unsigned char*>(c)+0x44)=count+1;
        }else if(decision==JerseyNormal::Decision::Present){
            Log("[Jersey] %s NORMAL native resource present; unchanged",a.code);
        }else{
            Log("[Jersey] %s NORMAL skipped: unsupported or non-uniform FSH directory",a.code);
        }
    }
    AllocateTables(c);
    // Publish after native allocation returns, in case it reentered loading.
    normalPlan=pending;
}
void __fastcall NormalPopulateHook(void* c,void*,void* archive) {
    // Both calls are adjacent in 744AB0. Consume the plan before calling
    // native code so a nested load cannot inherit another container's plan.
    NormalPlan plan=normalPlan;normalPlan={};
    if(plan.container!=c){PopulateTables(c,archive);return;}
    auto& count=*reinterpret_cast<unsigned*>(static_cast<unsigned char*>(c)+0x44);
    // Arrays already have capacity for one extra entry. Populate only native
    // entries, then append both pointers, then publish the incremented count.
    count=plan.count;
    PopulateTables(c,archive);
    if(archive!=plan.archive||!archive||Field<unsigned char>(c,0x5c)||!g_normalShape||
       NativeCount(archive)!=plan.count){
        Log("[Jersey] %s NORMAL skipped: load state changed",plan.asset.code);return;
    }
    auto names=Field<char**>(c,0x4c);auto shapes=Field<void**>(c,0x58);
    if(!names||!shapes){Log("[Jersey] %s NORMAL skipped: tables unavailable",plan.asset.code);return;}
    names[plan.count]=g_normalName;shapes[plan.count]=g_normalShape;count=plan.count+1;
    Log("[Jersey] %s NORMAL injected: texture2:buninormal 256x256 BGRA gray=%u entries=%u->%u",plan.asset.code,JerseyNormal::kGray,plan.count,count);
}
// This native call follows conversion and creates the textures. Log whether
// the normal variable exists and has a native D3D texture, without changing it.
const auto CreateTextures=reinterpret_cast<AllocateTablesFn>(0x7438F0);
void __fastcall NormalCreateHook(void* c,void*) {
    CreateTextures(c);
    Asset a=GetAsset(c);if(a.kind!=Asset::Base)return;
    void* tex=Variable(c,JerseyNormal::kNormalName);
    Log("[Jersey] %s NORMAL native variable=%p d3d=%p",a.code,tex,tex?Field<void*>(tex,0x5c):nullptr);
}
bool Eq(const char* a,const char* b){return a&&b&&strcmp(a,b)==0;}
bool Same(const Asset& a,const Asset& b,Asset::Kind kind){return a.kind==kind&&Eq(a.code,b.code);}
void* Container(void* sceneAsset){return sceneAsset?Field<void*>(sceneAsset,0x2c):nullptr;}
bool ValidShape(void* p){if(!p)return false;void* h=Header(p);return h&&Field<unsigned>(h,0x18)>0&&Field<unsigned>(h,0x1c)>0;}
struct Frame {Frame* previous=nullptr; bool frontUploadOK=false,backUploadOK=false; unsigned dumpId=0; void* dest=nullptr; void* transforms[3]={}; void* sources[3]={}; Asset asset; bool front=false,backFound=false,frontVariable=false; unsigned frontHits=0;};
thread_local Frame* current=nullptr;
struct FrameGuard {Frame& frame; FrameGuard(Frame& f):frame(f){f.previous=current;current=&f;}~FrameGuard(){current=frame.previous;}};
bool Has(void* p,void* const* a){return p==a[0]||p==a[1]||p==a[2];}
bool FrontName(const char* name,char (&out)[64]){
    if(!name||strncmp(name,"nbk",3)!=0)return false;
    size_t n=0;while(n<64&&name[n])++n;if(n<4||n>=64)return false;
    memcpy(out,name,n+1);out[1]='f';out[2]='r';return true;
}
// Dedicated hooks avoid using return-address introspection or shared global team state.
void* __fastcall UVFront(void* c,void*,const char* name){
    Asset a=GetAsset(c); if(a.kind==Asset::Size&&Eq(name,"nfr0")){
        void* f=Shape(c,"texture1:frnt");void* b=Shape(c,"texture1:back");
        if(ValidShape(f)&&ValidShape(b)){Log("[Jersey] legacy UV %s: nfr0 -> texture1:frnt",a.code);return f;}
        Log("[Jersey] legacy UV %s: missing/invalid region; native fallback",a.code);
    }return Shape(c,name);
}
void* __fastcall UVBack(void* c,void*,const char* name){
    if(GetAsset(c).kind==Asset::Size&&Eq(name,"nbk0")){
        void* f=Shape(c,"texture1:frnt");void* b=Shape(c,"texture1:back");if(ValidShape(f)&&ValidShape(b))return b;
    }return Shape(c,name);
}
void* __fastcall DestHook(void* c,void*,const char* name){
    Frame* f=current;
    if(f&&c==f->dest&&Eq(name,"texture1:back")){
        if(f->front)return Shape(c,"texture1:frnt");
        void* p=Shape(c,name);f->backFound=p!=nullptr;return p;
    }return Shape(c,name);
}
void* __fastcall SourceHook(void* c,void*,const char* name){
    Frame* f=current;char front[64];
    if(f&&f->front&&Has(c,f->sources)&&FrontName(name,front)){
        void* p=Shape(c,front);if(p)++f->frontHits;
        Log("[Jersey] %s source %s -> %s (%s)",f->asset.code,name,front,p?"found":"absent");return p;
    }return Shape(c,name);
}
void* __fastcall VariableHook(void* c,void*,const char* name){
    Frame* f=current;if(f&&f->front&&c==f->dest&&Eq(name,"texture1:back")){
        void* p=Variable(c,"texture1:frnt");f->frontVariable=p!=nullptr;return p;
    }return Variable(c,name);
}
unsigned char __fastcall DirtyHook(void* t,void*){Frame* f=current;if(f&&f->front&&Has(t,f->transforms))return 1;return Dirty(t);}
bool Prepare(Frame& f,void* self,void* destAsset){
    f.dest=Container(destAsset);f.asset=GetAsset(f.dest);
    if(f.asset.kind!=Asset::Nreg||!self||Field<unsigned>(self,0x14)!=3||!Eq(Field<const char*>(self,0x48),"texture1:back")||Field<unsigned>(self,0x58)!=3||!Field<unsigned char>(self,0x64)||Field<unsigned>(self,0x54)!=0x3f800000)return false;
    auto list=Field<void**>(self,0x60);if(!list)return false;
    for(unsigned i=0;i<3;++i){void* t=list[i];if(!t||!Field<unsigned>(t,0xa4))return false;f.transforms[i]=t;f.sources[i]=Container(Field<void*>(t,0x10c));if(!Same(GetAsset(f.sources[i]),f.asset,Asset::Num))return false;}
    return true;
}
// 6F9255 is a thiscall returning the caller-provided status pointer (ret 8).
using UploadFn=int* (__thiscall*)(void*,int*,void*);
const auto Upload=reinterpret_cast<UploadFn>(0x6F9255);
using SetMaterialTextureFn=int* (__thiscall*)(void*,int*,void*);
const auto SetMaterialTexture=reinterpret_cast<SetMaterialTextureFn>(0x6FB58C);
uintptr_t g_releaseLookup=0x6F84D5;
// Shape data is the native post-stamp BGRA8 buffer. Only dump a bounded,
// recognized format; do not read the D3D texture or modify the shape.
void DumpShape(const Frame& f,void* shape,bool front) noexcept {
    if(!f.dumpId||!shape)return;
    try {
        auto h=static_cast<unsigned char*>(Header(shape));
        if(!h)return;
        unsigned d[8]={}; SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),h,d,sizeof(d),&got)||got!=sizeof(d))return;
        unsigned w=d[6],height=d[7],off=d[2],end=d[3];
        if((d[0]&0xff)!=0x7d||!w||!height||w>1024||height>1024||off<32||off>4096)return;
        size_t bytes=size_t(w)*height*4;
        // Header + 0x0c marks the next section when present.
        if(end&& (end<off||size_t(end-off)<bytes))return;
        std::vector<unsigned char> pixels(bytes);
        if(!ReadProcessMemory(GetCurrentProcess(),h+off,pixels.data(),bytes,&got)||got!=bytes)return;
        unsigned visible=0,blue=0,yellow=0;
        for(size_t i=0;i<bytes;i+=4){unsigned b=pixels[i],gr=pixels[i+1],r=pixels[i+2],a=pixels[i+3];if(a>127){++visible;if(b>r+20&&b>gr+20)++blue;if(r>b+40&&gr>b+30)++yellow;}}
        wchar_t name[180];swprintf_s(name,sizeof(name)/sizeof(name[0]),L"%hs_%02u_%ls.tga",f.asset.code,f.dumpId,front?L"front":L"back");
        std::wstring path=g->dumpDir+L"\\"+name;
        unsigned char tga[18]={};tga[2]=2;tga[12]=w&255;tga[13]=w>>8;tga[14]=height&255;tga[15]=height>>8;tga[16]=32;tga[17]=0x28;
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file!=INVALID_HANDLE_VALUE){DWORD n=0;BOOL a=WriteFile(file,tga,18,&n,nullptr);BOOL b=WriteFile(file,pixels.data(),(DWORD)bytes,&n,nullptr);CloseHandle(file);if(!a||!b)DeleteFileW(path.c_str());}
        Log("[Jersey] %s %s pixels %ux%u visible=%u blue=%u yellow=%u dump=%u",f.asset.code,front?"front":"back",w,height,visible,blue,yellow,f.dumpId);
    }catch(...){}
}
int* __fastcall UploadHook(void* texture,void*,int* status,void* shape){
    int* result=Upload(texture,status,shape);
    Frame* f=current;
    if(f&&texture&&status){
        bool ok=*status>0&&Field<void*>(texture,0x5c)!=nullptr;
        if(f->front)f->frontUploadOK=ok;else f->backUploadOK=ok;
        if(f->front||f->dumpId)Log("[Jersey] %s %s upload status=%d texture=%p d3d=%p",f->asset.code,f->front?"front":"back",*status,texture,Field<void*>(texture,0x5c));
        if(ok)DumpShape(*f,shape,f->front);
    }
    return result;
}
void ClearPair(void* c) noexcept {try{std::lock_guard<std::mutex> lock(g->mutex);g->pairs.erase(c);}catch(...){}}
void RegisterPair(Frame& f) noexcept {
    if(!f.frontUploadOK||!f.frontVariable||!f.frontHits)return;
    void* back=Variable(f.dest,"texture1:back");void* front=Variable(f.dest,"texture1:frnt");
    if(!back||!front||back==front||!Field<void*>(back,0x5c)||!Field<void*>(front,0x5c))return;
    try{std::lock_guard<std::mutex> lock(g->mutex);auto& p=g->pairs[f.dest];p.back=back;p.front=front;p.asset=f.asset;p.logged=false;}catch(...){return;}
    Log("[Jersey] %s paired container=%p back=%p front=%p",f.asset.code,f.dest,back,front);
}
// Called only from the front material renderer's texture1 setter, 9F9D20.
// Native function stores the EaglRend::Texture pointer at wrapper+4. Both
// shader branches later publish this wrapper's texture1 to the sampler array.
int* __fastcall FrontMaterialHook(void* wrapper,void*,int* status,void* texture){
    void* chosen=texture;
    try {
        std::lock_guard<std::mutex> lock(g->mutex);
        for(auto& kv:g->pairs){auto& p=kv.second;if(p.back!=texture)continue;
            chosen=p.front;
            if(!p.logged){Log("[Jersey] %s FRONT MATERIAL texture1 %p -> %p",p.asset.code,texture,chosen);p.logged=true;}
            break;
        }
        if(chosen==texture&&texture&&g->unmatched.size()<32&&g->unmatched.insert(texture).second)Log("[Jersey] FRONT MATERIAL native/unmatched texture1=%p",texture);
    }catch(...){}
    return SetMaterialTexture(wrapper,status,chosen);
}
// At 744CEF, the native texture-container unload path is about to release
// the texture passed as its second stack argument. Remove all paired aliases
// before releasing it. Tail jump preserves the original call and stack ABI.
void __cdecl ForgetTexture(void* texture) noexcept {
    if(!texture||!g)return;
    try{std::lock_guard<std::mutex> lock(g->mutex);for(auto it=g->pairs.begin();it!=g->pairs.end();){if(it->second.back==texture||it->second.front==texture)it=g->pairs.erase(it);else ++it;}}catch(...){}
}
__declspec(naked) void ReleaseLookupHook(){__asm {
    pushfd
    pushad
    mov eax,[esp+44]
    push eax
    call ForgetTexture
    add esp,4
    popad
    popfd
    jmp dword ptr [g_releaseLookup]
}}
void __fastcall StampHook(void* self,void*,void* destAsset,unsigned flag){
    Frame f; if(!Prepare(f,self,destAsset)){Stamp(self,destAsset,flag);return;}
    if(!g->dumpDir.empty()){unsigned dump=g->dumpCount.fetch_add(1);if(dump<12)f.dumpId=dump+1;}
    FrameGuard guard(f); Stamp(self,destAsset,flag); if(!f.backFound)return;
    ClearPair(f.dest);
    // The normal pass refreshed the digit names. A second pass uses the same
    // transforms/hotspots and scratch builder, without changing cached names.
    void* front=Shape(f.dest,"texture1:frnt");
    if(!ValidShape(front)||!Metadata(front)||!Variable(f.dest,"texture1:frnt")){
        Log("[Jersey] %s front pass skipped: missing destination shape/metadata/variable",f.asset.code);return;
    }
    for(void* t:f.transforms){char tmp[64];if(!FrontName(reinterpret_cast<const char*>(static_cast<unsigned char*>(t)+0xad),tmp)){Log("[Jersey] %s front pass skipped: unexpected digit name",f.asset.code);return;}}
    f.front=true;Stamp(self,destAsset,flag);RegisterPair(f);
    Log("[Jersey] %s front pass: sources=%u, front variable=%s",f.asset.code,f.frontHits,f.frontVariable?"resolved":"NOT resolved");
}
struct Patch {uintptr_t site,original,replacement;};
#define PATCH(site,orig,hook) {site,orig,reinterpret_cast<uintptr_t>(&hook)}
const Patch patches[]={
    PATCH(0x746D70,0x42A2B0,FileQueryHook),
    PATCH(0x73E7A6,0x7448D0,CtorHook),PATCH(0x73F1D8,0x7448D0,CtorHook),PATCH(0x74BA5A,0x7448D0,CtorHook),
    PATCH(0x7DA819,0x7442B0,UVFront),PATCH(0x7DA82E,0x7442B0,UVBack),
    PATCH(0x74D93F,0x7442B0,DestHook),PATCH(0x74F047,0x7442B0,SourceHook),
    PATCH(0x74DC71,0x744220,VariableHook),PATCH(0x74D916,0x74E830,DirtyHook),
    PATCH(0x74DCCD,0x74D8D0,StampHook),PATCH(0x74DD96,0x74D8D0,StampHook),
    PATCH(0x74DC82,0x6F9255,UploadHook),PATCH(0x9F9D20,0x6FB58C,FrontMaterialHook),
    PATCH(0x744CEF,0x6F84D5,ReleaseLookupHook),
    PATCH(0x744AF6,0x7436D0,NormalAllocateHook),PATCH(0x744AFE,0x743860,NormalPopulateHook),
    PATCH(0x744B6F,0x7438F0,NormalCreateHook)
};
#undef PATCH
bool Matches(const Patch& p){auto b=reinterpret_cast<const unsigned char*>(p.site);uint32_t d;memcpy(&d,b+1,4);return *b==0xe8&&uint32_t(p.site+5+d)==p.original;}
bool WriteCall(uintptr_t site,uintptr_t target){unsigned char code[5]={0xe8};uint32_t d=uint32_t(target-site-5);memcpy(code+1,&d,4);DWORD old;if(!VirtualProtect(reinterpret_cast<void*>(site),5,PAGE_EXECUTE_READWRITE,&old))return false;memcpy(reinterpret_cast<void*>(site),code,5);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),5);DWORD dummy;VirtualProtect(reinterpret_cast<void*>(site),5,old,&dummy);return true;}

// Trace the source and destination of the three native geometry clone callsites.
// Do not modify source data or manufacture attribute descriptors.
void LogCloneStreams06(const char* stage,const char* path,void* mesh) noexcept {
    if(!mesh||!cloneShape06[0]||!g||g->log.empty())return;
    __try {
        unsigned n=Field<unsigned>(mesh,0x14);
        auto base=Field<unsigned char*>(mesh,0x18);
        Log("[Jersey] CLONETRACE %s path=%s actor=%s shape=%s mesh=%p streams=%u streamArray=%p field44=%p flags34=%u",stage,path,cloneActor06,cloneShape06,mesh,n,base,Field<void*>(mesh,0x44),unsigned(Field<unsigned char>(mesh,0x34)));
        if(!base||n>32)return;
        for(unsigned i=0;i<n;++i){
            auto stream=base+i*0x30;
            unsigned count=Field<unsigned>(stream,0x28);
            auto node=Field<void*>(stream,0x2c);
            Log("[Jersey] CLONETRACE STREAM stage=%s shape=%s mesh=%p stream=%u type=%p data=%p attributes=%u head=%p",stage,cloneShape06,mesh,i,Field<void*>(stream,0),Field<void*>(stream,8),count,node);
            for(unsigned j=0;node&&j<count&&j<32;++j){
                const char* name=Field<const char*>(node,0);
                Log("[Jersey] CLONETRACE ATTRIBUTE stage=%s shape=%s mesh=%p stream=%u name=%.64s index=%u count=%u",stage,cloneShape06,mesh,i,name?name:"<null>",Field<unsigned>(node,8),Field<unsigned>(node,0x1c));
                node=Field<void*>(node,4);
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { }
}
using CloneStandard06=int* (__thiscall*)(void*,int*,void*,void**);
using CloneAlternate06=int* (__thiscall*)(void*,int*,void*,void**,unsigned);
const auto NativeCloneStandard06=reinterpret_cast<CloneStandard06>(0x6F827D);
const auto NativeCloneAlternate06=reinterpret_cast<CloneAlternate06>(0x6F82BE);
int* TraceCloneStandardCommon06(const char* path,void* factory,int* status,void* source,void** output){
    bool trace=cloneShape06[0]!=0;
    if(trace)LogCloneStreams06("BEFORE",path,source);
    int* result=NativeCloneStandard06(factory,status,source,output);
    if(trace&&output&&status&&*status>0)LogCloneStreams06("AFTER",path,*output);
    cloneShape06[0]=0;cloneActor06[0]=0;
    return result;
}
int* __fastcall TraceCloneStandardA06(void* factory,void*,int* status,void* source,void** output){
    return TraceCloneStandardCommon06("748867",factory,status,source,output);
}
int* __fastcall TraceCloneStandardB06(void* factory,void*,int* status,void* source,void** output){
    return TraceCloneStandardCommon06("7488A7",factory,status,source,output);
}
int* __fastcall TraceCloneAlternate06(void* factory,void*,int* status,void* source,void** output,unsigned option){
    bool trace=cloneShape06[0]!=0;
    if(trace)LogCloneStreams06("BEFORE","74888B",source);
    int* result=NativeCloneAlternate06(factory,status,source,output,option);
    if(trace&&output&&status&&*status>0)LogCloneStreams06("AFTER","74888B",*output);
    cloneShape06[0]=0;cloneActor06[0]=0;
    return result;
}


// Known base_lodB builds only: original modified VIV and previous coord test.
// Read-only snapshots around native EBO initialization; no pointer writes.
void TraceEboSnapshot06(const char* stage,void* image) noexcept {
    if(!image||!g||g->log.empty())return;
    __try {
        if(Field<unsigned>(image,0)!=0x004F4245 || Field<unsigned>(image,4)!=0x11)return;
        unsigned size=Field<unsigned>(image,8);
        const bool test=size==0x33716;
        if(!test&&size!=0x33546)return;
        const unsigned delta=test?0x1D0:0;
        const char* names[]={"zevenNamesStraightShape","zoddNamesStraightShape","zevenNamesStraightLowerShape","zoddNamesStraightLowerShape"};
        const unsigned nameOffsets[]={0x3337A,0x333A8,0x334A2,0x3350E};
        const unsigned records[]={0x2F740,0x30E7C,0x3195C,0x324D0};
        auto b=static_cast<unsigned char*>(image);
        for(unsigned i=0;i<4;++i)if(memcmp(b+nameOffsets[i]+delta,names[i],strlen(names[i])+1))return;
        Log("[Jersey] EBOTRACE SNAPSHOT stage=%s image=%p size=%X build=%s",stage,image,size,test?"coord-test":"original-modified");
        for(unsigned i=0;i<4;++i){
            auto r=b+records[i];
            unsigned head=Field<unsigned>(r,0x90), count=Field<unsigned>(r,0x8c);
            Log("[Jersey] EBOTRACE RECORD stage=%s shape=%s record=%p candidateMesh=%p streams=%u streamRef=%08X attributes=%u head=%08X field9C=%08X fieldC4=%08X header=%08X bytes=%u stride=%u data=%08X",stage,names[i],r,r-12,Field<unsigned>(r,8),Field<unsigned>(r,12),count,head,Field<unsigned>(r,0x9c),Field<unsigned>(r,0xc4),Field<unsigned>(r,0xd0),Field<unsigned>(r,0xd8),Field<unsigned>(r,0xdc),Field<unsigned>(r,0xe0));
            // The two known descriptors remain at these offsets even when native references are relocated.
            const unsigned descriptors[]={0x2FC14,0x31300,0x31BD4,0x32728};
            for(unsigned j=0;j<2;++j){
                auto d=b+descriptors[i]+j*0x34;
                unsigned nr=Field<unsigned>(d,0), next=Field<unsigned>(d,4);
                const char* n="<unresolved>";
                unsigned strtab=Field<unsigned>(image,0x20);
                if(strtab<size&&nr<size-strtab)n=reinterpret_cast<const char*>(b+strtab+nr);
                else if(nr>=reinterpret_cast<uintptr_t>(b)&&nr-reinterpret_cast<uintptr_t>(b)<size)n=reinterpret_cast<const char*>(nr);
                Log("[Jersey] EBOTRACE DESCRIPTOR stage=%s shape=%s slot=%u descriptor=%p name=%.24s nameRef=%08X next=%08X index=%u count=%u dataRef=%08X",stage,names[i],j,d,n,nr,next,Field<unsigned>(d,8),Field<unsigned>(d,0x1c),Field<unsigned>(d,0x30));
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) { Log("[Jersey] EBOTRACE snapshot read failed stage=%s image=%p",stage,image); }
}

// Experimental lower-name coordinate activation, original modified base_lodB only.
// No new serialized objects, strings, pointers or relocation records are created.
// The two existing descriptors have independently allocated data and index arrays.
// Do not infer unknown renderer/serialization flags from the upper meshes.
bool g_lowerCoordFix06=true;
void ActivateLowerCoord06(void* image) noexcept {
    if(!g_lowerCoordFix06||!image)return;
    __try {
        auto b=static_cast<unsigned char*>(image);
        if(Field<unsigned>(b,0)!=0x004F4245 || Field<unsigned>(b,4)!=0x11 ||
           Field<unsigned>(b,8)!=0x33546)return;
        const unsigned records[]={0x3195C,0x324D0};
        const unsigned descs[]={0x31BD4,0x32728};
        const unsigned names[]={0x334A2,0x3350E};
        const unsigned counts[]={48,44};
        const unsigned coordBuffers[]={0x31D9C,0x328E4};
        const unsigned uvBuffers[]={0x31A34,0x325A8};
        const unsigned coordIndices[]={0x32380,0x32E54};
        const unsigned uvIndices[]={0x32320,0x32DFC};
        const char* shapeNames[]={"zevenNamesStraightLowerShape","zoddNamesStraightLowerShape"};
        // Validate BOTH shapes fully before changing either count.
        for(unsigned i=0;i<2;++i){
            auto r=b+records[i];auto uv=b+descs[i];auto coord=uv+0x34;
            if(memcmp(b+names[i],shapeNames[i],strlen(shapeNames[i])+1)||
               Field<unsigned>(r,8)!=1||Field<unsigned>(r,12)!=records[i]+0x64||
               Field<unsigned>(r,0x8c)!=1||Field<unsigned>(r,0x90)!=descs[i]||
               Field<unsigned>(r,0xa4)!=coordBuffers[i]||Field<unsigned>(r,0xb0)!=uvBuffers[i]||
               Field<unsigned>(uv,0)!=0x316||Field<unsigned>(uv,4)!=descs[i]+0x34||
               Field<unsigned>(coord,0)!=0x2ec||Field<unsigned>(coord,4)!=0){
                Log("[Jersey] COORDFIX skipped: unexpected lower record %u",i);return;
            }
            for(unsigned j=0;j<2;++j){
                auto d=j?coord:uv;unsigned stride=j?12:8;
                unsigned buf=j?coordBuffers[i]:uvBuffers[i];
                unsigned idx=j?coordIndices[i]:uvIndices[i];
                if(Field<unsigned>(d,8)!=stride||Field<unsigned>(d,0xc)!=stride||
                   Field<unsigned>(d,0x10)!=stride||Field<unsigned>(d,0x14)!=0||
                   Field<unsigned>(d,0x1c)!=counts[i]||Field<unsigned>(d,0x20)!=1||
                   Field<unsigned>(d,0x24)!=counts[i]||Field<unsigned>(d,0x28)!=buf+0x1c||
                   Field<unsigned>(d,0x2c)!=idx||Field<unsigned>(d,0x30)!=buf||
                   Field<unsigned>(b,buf)!=stride*counts[i]){
                    Log("[Jersey] COORDFIX skipped: unexpected descriptor %u/%u",i,j);return;
                }
                for(unsigned k=0;k<counts[i];++k)if(Field<unsigned short>(b,idx+2*k)>=counts[i]){
                    Log("[Jersey] COORDFIX skipped: out-of-range index %u/%u",i,j);return;
                }
            }
        }
        // Activate existing UV -> coord linked list, before native relocation.
        // Keep UV-first ordering and all original buffer references/metadata.
        for(unsigned i=0;i<2;++i){
            auto r=b+records[i];
            *reinterpret_cast<unsigned*>(r+0x8c)=2;
            Log("[Jersey] COORDFIX activated shape=%s record=%p attributes=1->2 vertices=%u",shapeNames[i],r,counts[i]);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {Log("[Jersey] COORDFIX memory access failed image=%p",image);}
}

using EboPass06=unsigned char (__thiscall*)(void*,void*,void*);
unsigned char TraceEboPass06(void* loader,void* types,void* image,uintptr_t target,const char* before,const char* after){
    TraceEboSnapshot06(before,image);
    if(target==0x6E9C1A||target==0x6E9C9F){
        ActivateLowerCoord06(image);
        TraceEboSnapshot06("POST_COORDFIX_PRE_NATIVE",image);
    }
    unsigned char result=reinterpret_cast<EboPass06>(target)(loader,types,image);
    TraceEboSnapshot06(after,image);
    return result;
}
unsigned char __fastcall TraceEboFull06(void* loader,void*,void* types,void* image){return TraceEboPass06(loader,types,image,0x6E9C1A,"PRE_FULL","POST_FULL");}
unsigned char __fastcall TraceEboSelective06(void* loader,void*,void* types,void* image){return TraceEboPass06(loader,types,image,0x6E9C9F,"PRE_SELECTIVE","POST_SELECTIVE");}
unsigned char __fastcall TraceEboFinal06(void* loader,void*,void* types,void* image){return TraceEboPass06(loader,types,image,0x6E9E4A,"PRE_FINAL","POST_FINAL");}
bool InstallEboTrace06(){
    const Patch calls[]={
        {0x6EAB2B,0x6E9C1A,reinterpret_cast<uintptr_t>(&TraceEboFull06)},
        {0x6EAB32,0x6E9C9F,reinterpret_cast<uintptr_t>(&TraceEboSelective06)},
        {0x6EAB47,0x6E9E4A,reinterpret_cast<uintptr_t>(&TraceEboFinal06)}
    };
    for(const auto& p:calls)if(!Matches(p)){Log("[Jersey] EBOTRACE mismatch at %p",reinterpret_cast<void*>(p.site));return false;}
    size_t done=0;
    for(;done<sizeof(calls)/sizeof(*calls);++done)if(!WriteCall(calls[done].site,calls[done].replacement))break;
    if(done==sizeof(calls)/sizeof(*calls))return true;
    while(done){--done;WriteCall(calls[done].site,calls[done].original);}
    return false;
}

bool InstallLowerDiagnostics06(){
    const Patch calls[]={
        {0x748867,0x6F827D,reinterpret_cast<uintptr_t>(&TraceCloneStandardA06)},
        {0x74888B,0x6F82BE,reinterpret_cast<uintptr_t>(&TraceCloneAlternate06)},
        {0x7488A7,0x6F827D,reinterpret_cast<uintptr_t>(&TraceCloneStandardB06)},
        {0x740C51,0x73F4D0,reinterpret_cast<uintptr_t>(&TraceDependentUpdate06)},
        {0x74C001,0x73F4D0,reinterpret_cast<uintptr_t>(&TraceDependentUpdate06)},
        {0x73F5AD,0x747B10,reinterpret_cast<uintptr_t>(&TraceBodyLookup06)},
        {0x73F5D1,0x701718,reinterpret_cast<uintptr_t>(&TraceBodyApply06)},
        {0x701217,0x7009B9,reinterpret_cast<uintptr_t>(&TraceBodyAttributeLookup06)}
    };
    for(const auto& p:calls)if(!Matches(p)){Log("[Jersey] BODYTRACE mismatch at %p",reinterpret_cast<void*>(p.site));return false;}
    size_t done=0;
    for(;done<sizeof(calls)/sizeof(*calls);++done)if(!WriteCall(calls[done].site,calls[done].replacement))break;
    if(done==sizeof(calls)/sizeof(*calls))return true;
    while(done){--done;WriteCall(calls[done].site,calls[done].original);}
    return false;
}
bool InstallLowerNames06(){
    const Patch filter={0x748827,0x7478C0,reinterpret_cast<uintptr_t>(&LowerNamesCall06)};
    if(!Matches(filter)){Log("[Jersey] 06 lower name filter callsite mismatch");return false;}
    return WriteCall(filter.site,filter.replacement);
}
bool InstallLowerRuntime06(){
    const Patch calls[]={
        {0x7DA122,0x747AD0,reinterpret_cast<uintptr_t>(&LowerLetterGeometryCountCall06)},
        {0x7DEEA8,0x747C90,reinterpret_cast<uintptr_t>(&TraceNativeShowInit06)},
        {0x7DED5C,0x747C90,reinterpret_cast<uintptr_t>(&TraceNativeShowUpdate06)},
        {0x7D9B44,0x7D8FD0,reinterpret_cast<uintptr_t>(&PlayerGeomMgrResolveLower06)},
        {0x7DA356,0x7D9FB0,reinterpret_cast<uintptr_t>(&LetterUpdateVisibility06)},
        {0x7DA4AE,0x7D9FB0,reinterpret_cast<uintptr_t>(&LetterUpdateVisibility06)},
        {0x7DA50E,0x7D9FB0,reinterpret_cast<uintptr_t>(&LetterUpdateVisibility06)},
        {0x7D9AD8,0x7D9220,reinterpret_cast<uintptr_t>(&PlayerGeomMgrInitialLower06)},
        {0x7D9B1C,0x7D9770,reinterpret_cast<uintptr_t>(&PlayerGeomMgrEventLower06)}
    };
    for(const auto& p:calls)if(!Matches(p))return false;
    size_t done=0;
    for(;done<sizeof(calls)/sizeof(*calls);++done)if(!WriteCall(calls[done].site,calls[done].replacement))break;
    if(done==sizeof(calls)/sizeof(*calls))return true;
    while(done){--done;WriteCall(calls[done].site,calls[done].original);}
    return false;
}
#include "JerseyLower05.inc"
// v0.5.6: route both native jersey archive mount paths through an automatic
// immutable, per-process cache. Never change an original VIV or native buffer.
struct Legacy0708State {
    std::wstring root,dir;
    std::string relativeDir;
    std::map<std::string,std::string> redirects;
    struct NativePair{void* back;void* front;bool logged;};
    std::map<void*,NativePair> pairs;
    std::mutex files, textures;
};
Legacy0708State* legacy=nullptr;
using PrintPathFn=int (__cdecl*)(char*,const char*,...);
PrintPathFn nativePath=nullptr;
uintptr_t nativeFinalize=0,cleanupResume=0,frontResume=0,frontCache=0,uvResume=0,uvMetadata=0;
std::wstring WideAscii(const std::string& s){return std::wstring(s.begin(),s.end());}
JerseyLegacy0708::Bytes ReadLegacyFile(const std::wstring& path){
    using namespace JerseyLegacy0708;
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    Check(f!=INVALID_HANDLE_VALUE,"source VIV not found");
    struct Close{HANDLE h;~Close(){CloseHandle(h);}} closer{f};
    LARGE_INTEGER n;Check(GetFileSizeEx(f,&n)&&n.QuadPart>0&&n.QuadPart<=Limit,"source VIV size");
    Bytes data(static_cast<size_t>(n.QuadPart));DWORD got=0;Check(ReadFile(f,data.data(),static_cast<DWORD>(data.size()),&got,nullptr)&&got==data.size(),"source VIV read");return data;
}
void WriteLegacyFile(const std::wstring& path,const JerseyLegacy0708::Bytes& data){
    using namespace JerseyLegacy0708;
    auto temp=path+L".tmp";HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);Check(f!=INVALID_HANDLE_VALUE,"cache create failed");DWORD wrote=0;bool ok=WriteFile(f,data.data(),static_cast<DWORD>(data.size()),&wrote,nullptr)&&wrote==data.size();CloseHandle(f);
    if(!ok||!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH)){DeleteFileW(temp.c_str());throw std::runtime_error("cache publish failed");}
}
int __cdecl LegacyPath(char* out,const char* fmt,const char* team,const char* suffix) noexcept {
    const int original=nativePath(out,fmt,team,suffix);
    if(!legacy||!g||!team||!suffix||original<=0||original>=64)return original;
    try{
        bool half=Eq(fmt,"sgsm/uniforms/unihalf/%s%s.viv");if(!half&&!Eq(fmt,"sgsm/uniforms/%s%s.viv"))return original;
        std::string code=JerseyLegacy0708::Lower(std::string(team)+suffix);if(code.size()!=8||!g->enabled.count(code))return original;
        for(char c:code)if(!JerseyConfig::KeyChar(c))return original;
        std::string source(out);std::lock_guard<std::mutex> lock(legacy->files);
        auto it=legacy->redirects.find(source);
        if(it==legacy->redirects.end()){
            std::string redirected;
            try{
                JerseyLegacy0708::Bytes data;
                std::string actualSource=source;
                try{data=ReadLegacyFile(legacy->root+WideAscii(actualSource));}
                catch(...){if(!half)throw;actualSource="sgsm/uniforms/"+code+".viv";data=ReadLegacyFile(legacy->root+WideAscii(actualSource));}
                Log("[Jersey] 07/08 legacy %s: source=%s bytes=%u",code.c_str(),actualSource.c_str(),(unsigned)data.size());
                JerseyLegacy0708::Bytes converted;
                if(JerseyLegacy0708::Convert(data,code,converted)){
                    redirected=legacy->relativeDir+"/"+code+(half?"_h.viv":"_f.viv");
                    JerseyLegacy0708::Check(redirected.size()<64,"cache path too long");
                    WriteLegacyFile(legacy->root+WideAscii(redirected),converted);
                    Log("[Jersey] 07/08 legacy %s: generated 104 FSH files, %u bytes -> %s",code.c_str(),(unsigned)converted.size(),redirected.c_str());
                }else Log("[Jersey] 07/08 %s: native/nonlegacy VIV; unchanged",code.c_str());
            }catch(const std::exception& e){redirected.clear();Log("[Jersey] 07/08 legacy %s: conversion declined: %s",code.c_str(),e.what());}
            it=legacy->redirects.emplace(source,std::move(redirected)).first;
        }
        if(!it->second.empty()){memcpy(out,it->second.c_str(),it->second.size()+1);return static_cast<int>(it->second.size());}
    }catch(...){Log("[Jersey] 07/08 legacy path hook failed; original path retained");}
    return original;
}
// Only the uniquely named generated front shape is paired. A native 0x94-byte
// texture handle is created by EA, not by the ASI. Do not change the back pass.
void __cdecl ForgetLegacyPair(void* asset) noexcept {if(!legacy)return;try{std::lock_guard<std::mutex> lock(legacy->textures);legacy->pairs.erase(asset);}catch(...){}}
void __fastcall LegacyFinalize(void* asset,void*) {
    ForgetLegacyPair(asset);
    reinterpret_cast<void (__thiscall*)(void*)>(nativeFinalize)(asset);
    if(!legacy||!asset)return;
    try{
        if(!Field<unsigned char>(asset,0x68)||Field<unsigned>(asset,0x6c)!=2)return;
        auto names=Field<const char**>(asset,0x74);auto handles=Field<void**>(asset,0x70);if(!names||!handles)return;
        void* back=nullptr;void* front=nullptr;
        for(unsigned i=0;i<2;++i){if(Eq(names[i],"texture1:back"))back=handles[i];else if(Eq(names[i],"texture1:j05front"))front=handles[i];}
        if(!back||!front||back==front)return;
        {std::lock_guard<std::mutex> lock(legacy->textures);legacy->pairs[asset]={back,front,false};}
        Log("[Jersey] 07/08 legacy native pair asset=%p back=%p front=%p",asset,back,front);
    }catch(...){}
}
void* __cdecl SubstituteLegacyFront(void* back) noexcept {
    if(!legacy||!back)return back;
    try{std::lock_guard<std::mutex> lock(legacy->textures);for(auto& p:legacy->pairs)if(p.second.back==back){if(!p.second.logged){p.second.logged=true;Log("[Jersey] 07/08 legacy FRONT bind %p -> %p",back,p.second.front);}return p.second.front;}}catch(...){}
    return back;
}
// Common native cleanup prologue: push ecx; push ebx; push esi; mov esi,ecx.
__declspec(naked) void LegacyCleanup(){__asm {
    pushfd
    pushad
    push ecx
    call ForgetLegacyPair
    add esp,4
    popad
    popfd
    push ecx
    push ebx
    push esi
    mov esi,ecx
    jmp dword ptr [cleanupResume]
}}
// The front-only material path compares EDI with a native texture cache. Keep
// all registers/flags and floating-point/SSE state except the selected EDI.
// Replay the native comparison; use a scratch register only while saved.
__declspec(naked) void LegacyFront(){__asm {
    pushfd
    pushad
    mov ebx,esp
    sub esp,528
    and esp,0xfffffff0
    fxsave [esp]
    push edi
    call SubstituteLegacyFront
    add esp,4
    fxrstor [esp]
    mov esp,ebx
    mov [esp],eax
    popad
    popfd
    push eax
    mov eax,dword ptr [frontCache]
    cmp dword ptr [eax],edi
    pop eax
    jmp dword ptr [frontResume]
}}
// Native UV function epilogue: EBP = uniform object, ESI = base shape.
// Marker is present only in an expanded-atlas cache generated by our converter.
void __cdecl AdjustLegacyUV(void* uniform,void* shape) noexcept {
    if(!uniform||!shape)return;
    auto meta=reinterpret_cast<const unsigned char* (__thiscall*)(void*)>(uvMetadata)(shape);
    if(!meta)return;
    unsigned char data[208];SIZE_T got=0;
    if(!ReadProcessMemory(GetCurrentProcess(),meta,data,sizeof(data),&got)||got!=sizeof(data))return;
    auto word=[&](unsigned p){uint32_t v;memcpy(&v,data+p,4);return v;};
    if(word(0)!=0x17c||word(4)!=144||word(8)!=32||word(24)!=2||word(144)!=0x16f||word(156)!=36||word(196)!=JerseyLegacy0708::AtlasMagic)return;
    JerseyLegacy0708::Atlas a{word(200),word(204)};
    if(a.w<128||a.h<64||a.w>512||a.h>512||(a.w&(a.w-1))||(a.h&(a.h-1))||(a.w==128&&a.h==64))return;
    auto p=[&](size_t n){return reinterpret_cast<float*>(static_cast<unsigned char*>(uniform)+n);};
    JerseyLegacy0708::AdjustUV(p(0x1c0),p(0x1e0),p(0x200),a);
    JerseyLegacy0708::AdjustUV(p(0x250),p(0x270),p(0x290),a);
    Log("[Jersey] 07/08 legacy UV atlas=%ux%u front=%g,%g back=%g,%g",a.w,a.h,p(0x250)[0],p(0x250)[1],p(0x1c0)[0],p(0x1c0)[1]);
}
__declspec(naked) void LegacyUV(){__asm {
    pushfd
    pushad
    mov ebx,esp
    sub esp,528
    and esp,0xfffffff0
    fxsave [esp]
    push esi
    push ebp
    call AdjustLegacyUV
    add esp,8
    fxrstor [esp]
    mov esp,ebx
    popad
    popfd
    mov ecx,[ebp+0x1e4]
    mov [ebx+0x3c],edi
    pop edi
    pop esi
    jmp dword ptr [uvResume]
}}
struct InlinePatch {uintptr_t site,target;size_t count;unsigned char expected[6];};
bool WriteInline(const InlinePatch& p,bool restore){unsigned char b[6]={0xe9,0,0,0,0,0x90};uint32_t rel=uint32_t(p.target-p.site-5);memcpy(b+1,&rel,4);DWORD old;if(!VirtualProtect(reinterpret_cast<void*>(p.site),p.count,PAGE_EXECUTE_READWRITE,&old))return false;memcpy(reinterpret_cast<void*>(p.site),restore?p.expected:b,p.count);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(p.site),p.count);DWORD dummy;VirtualProtect(reinterpret_cast<void*>(p.site),p.count,old,&dummy);return true;}
bool InstallLegacy0708(int version,const std::wstring& root){
    const bool seven=version==7;
    nativePath=reinterpret_cast<PrintPathFn>(seven?0x420d55:0x422679);nativeFinalize=seven?0x9d32b0:0xa0c6f0;
    uintptr_t cleanup=seven?0x9d6860:0xa0fd60,front=seven?0xa1aac1:0xa54261;cleanupResume=cleanup+5;frontResume=front+6;frontCache=seven?0xcb1450:0xd6d0e0;
    uintptr_t uv=seven?0x687a39:0x6abcb9;uvResume=uv+5;uvMetadata=seven?0x80492d:0x833a8b;
    const Patch calls[]={
        {seven?0x68fc3au:0x6b4d4au,reinterpret_cast<uintptr_t>(nativePath),reinterpret_cast<uintptr_t>(&LegacyPath)},
        {seven?0x69009eu:0x6b520eu,reinterpret_cast<uintptr_t>(nativePath),reinterpret_cast<uintptr_t>(&LegacyPath)},
        {seven?0x9d334bu:0xa0c78bu,nativeFinalize,reinterpret_cast<uintptr_t>(&LegacyFinalize)},
        {seven?0x9d6835u:0xa0fd34u,nativeFinalize,reinterpret_cast<uintptr_t>(&LegacyFinalize)}
    };
    InlinePatch inlines[]={{cleanup,reinterpret_cast<uintptr_t>(&LegacyCleanup),5,{0x51,0x53,0x56,0x8b,0xf1,0}}, {front,reinterpret_cast<uintptr_t>(&LegacyFront),6,{0x39,0x3d,0,0,0,0}}, {uv,reinterpret_cast<uintptr_t>(&LegacyUV),5,{0x89,0x7b,0x3c,0x5f,0x5e,0}}};
    uint32_t cache=static_cast<uint32_t>(frontCache);memcpy(inlines[1].expected+2,&cache,4);
    for(auto& p:calls)if(!Matches(p)){Log("[Jersey] 07/08 legacy callsite mismatch at %p",reinterpret_cast<void*>(p.site));return false;}
    for(auto& p:inlines)if(memcmp(reinterpret_cast<const void*>(p.site),p.expected,p.count)){Log("[Jersey] 07/08 legacy inline mismatch at %p",reinterpret_cast<void*>(p.site));return false;}
    auto s=new Legacy0708State;s->root=root;
    CreateDirectoryW((root+L"assets\\JerseyCache").c_str(),nullptr);
    // Unique, immutable session directory. No stale cache is reused after restart.
    char session[64];sprintf_s(session,sizeof(session),"assets/JerseyCache/%08lx%08lx",GetCurrentProcessId(),GetTickCount());s->relativeDir=session;s->dir=root+WideAscii(s->relativeDir);
    if(!CreateDirectoryW(s->dir.c_str(),nullptr)){delete s;Log("[Jersey] 07/08 legacy cache directory unavailable");return false;}
    legacy=s;size_t done=0,inlineDone=0;
    for(;done<sizeof(calls)/sizeof(*calls);++done)if(!WriteCall(calls[done].site,calls[done].replacement))break;
    if(done==sizeof(calls)/sizeof(*calls))for(;inlineDone<sizeof(inlines)/sizeof(*inlines);++inlineDone)if(!WriteInline(inlines[inlineDone],false))break;
    if(done!=sizeof(calls)/sizeof(*calls)||inlineDone!=sizeof(inlines)/sizeof(*inlines)){
        while(inlineDone)WriteInline(inlines[--inlineDone],true);while(done){--done;WriteCall(calls[done].site,calls[done].original);}Log("[Jersey] 07/08 legacy install failed; attempted rollback");return false;
    }
    return true;
}

int Version(){auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));if(reinterpret_cast<uintptr_t>(base)!=kBase)return 0;auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);if(dos->e_magic!=IMAGE_DOS_SIGNATURE)return 0;auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386)return 0;
    auto stamp=nt->FileHeader.TimeDateStamp, size=nt->OptionalHeader.SizeOfImage;
    if(nt->OptionalHeader.AddressOfEntryPoint==0x8D8005&&stamp==0x4169BF90&&size==0x8DF000)return 5;
    if(nt->OptionalHeader.AddressOfEntryPoint!=0x109f)return 0;
    if(stamp==0x4301389f&&size==0x946000)return 6;
    if(stamp==0x562b029a&&size==0x959000)return 7;
    if(stamp==0x46c628fe&&size==0xa48000)return 8;
    return 0;
}
// The native jersey exception code calls gear->vtable[7](out,6), returning
// a one-pointer refcounted string. Read it before releasing the temporary
// with the very same native destructor. No CRT memory crosses the game ABI.
using GearStringFn=void* (__thiscall*)(void*,void*,int);
using StringDestroyFn=void (__thiscall*)(void*);
int g_nobVersion=0;
struct NativeString {
    const char* text=nullptr;
    StringDestroyFn destroy;
    explicit NativeString(StringDestroyFn d):destroy(d){}
    ~NativeString(){if(text)destroy(this);}
};
void __cdecl ApplyNob(void* player,void* gear) noexcept {
    if(!g||!player||!gear)return;
    try {
        unsigned selectorOffset=g_nobVersion==7?0xc10:0xc24;
        unsigned teamOffset=g_nobVersion==7?0xc18:0xc2c;
        unsigned native=Field<unsigned>(player,selectorOffset);
        if(native>7)return;
        void* team=Field<void*>(player,teamOffset);if(!team)return;
        const char* prefix=static_cast<const char*>(team)+0x384;
        // Skip the native getter entirely when no configured jersey shares the prefix.
        std::string keyPrefix;
        for(unsigned i=0;i<4;++i){char c=JerseyConfig::Lower(prefix[i]);if(!JerseyConfig::KeyChar(c))return;keyPrefix+=c;}
        if(prefix[4])return;
        auto candidate=g->nobEnabled.lower_bound(keyPrefix);
        if(candidate==g->nobEnabled.end()||candidate->compare(0,4,keyPrefix)!=0)return;
        NativeString temp(reinterpret_cast<StringDestroyFn>(g_nobVersion==7?0x415030:0x414c00));
        auto getter=reinterpret_cast<GearStringFn>((*reinterpret_cast<void***>(gear))[7]);
        if(!getter)return;
        // Native getter writes its result into the supplied 4-byte string slot.
        void* returned=getter(gear,&temp.text,6);
        if(returned!=&temp.text||!temp.text)return;
        std::string code;if(!JerseyNob::Code(prefix,temp.text,code)||!g->nobEnabled.count(code))return;
        unsigned selected=JerseyNob::Select(native,true);
        *reinterpret_cast<unsigned*>(static_cast<unsigned char*>(player)+selectorOffset)=selected;
        Log("[Jersey] 0%d NOBonlower %s player=%p native=%u selected=%u",g_nobVersion,code.c_str(),player,native,selected);
    }catch(...){}
}
// All native branches converge here. EBX=player, EBP=gear object.
// Preserve registers and flags, replay the exact overwritten MOV EBP,[ESP+...].
uintptr_t g_nobReturn07=0x69B105,g_nobReturn08=0x6C188D;
__declspec(naked) void Nob07(){__asm {
    pushfd
    pushad
    push ebp
    push ebx
    call ApplyNob
    add esp,8
    popad
    popfd
    mov ebp,[esp+0xc8]
    jmp dword ptr [g_nobReturn07]
}}
__declspec(naked) void Nob08(){__asm {
    pushfd
    pushad
    push ebp
    push ebx
    call ApplyNob
    add esp,8
    popad
    popfd
    mov ebp,[esp+0xd4]
    jmp dword ptr [g_nobReturn08]
}}
bool InstallNob(int version){
    const uintptr_t site=version==7?0x69B0FE:0x6C1886;
    const uintptr_t target=version==7?reinterpret_cast<uintptr_t>(&Nob07):reinterpret_cast<uintptr_t>(&Nob08);
    unsigned char expected[7]={0x8b,0xac,0x24,static_cast<unsigned char>(version==7?0xc8:0xd4),0,0,0};
    if(memcmp(reinterpret_cast<const void*>(site),expected,7)!=0){Log("[Jersey] NOB callsite mismatch; no hook installed");return false;}
    unsigned char code[7]={0xe9,0,0,0,0,0x90,0x90};uint32_t rel=uint32_t(target-site-5);memcpy(code+1,&rel,4);
    DWORD old;if(!VirtualProtect(reinterpret_cast<void*>(site),7,PAGE_EXECUTE_READWRITE,&old))return false;
    g_nobVersion=version;
    memcpy(reinterpret_cast<void*>(site),code,7);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),7);DWORD dummy;VirtualProtect(reinterpret_cast<void*>(site),7,old,&dummy);
    return true;
}
}
// Live 2005 has the same actor type-6 quality branch and B model slot as 06,
// but passes the requested LOD in EAX at 5FB0B3. Preserve its exact register
// and flag state while changing only type-6 actors that have a B model.
uintptr_t g_benchLodResume05=0x5FB0BF;
std::mutex g_benchModelMutex05;
std::set<void*> g_benchModels05;
bool ReadBenchActor05(void* actor,int* actorType,bool* hasB) noexcept {
    __try {
        if(!actor)return false;
        *actorType=Field<int>(actor,0x14);
        *hasB=Field<void*>(actor,0x4f0+0x150)!=nullptr;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
int __cdecl ChooseBenchActorLodB05(void* actor,int nativeLod) noexcept {
    int actorType=-1;
    bool hasB=false;
    if(!ReadBenchActor05(actor,&actorType,&hasB))return nativeLod;
    if(actorType==6&&hasB){
        std::lock_guard<std::mutex> lock(g_benchModelMutex05);
        g_benchModels05.insert(static_cast<unsigned char*>(actor)+0x4f0);
    }
    const int chosen=(actorType==6&&hasB)?1:nativeLod;
    if(g&&!g->log.empty()) {
        static std::atomic<unsigned> benchSamples{0},otherSamples{0};
        const bool trace=actorType==6 ? benchSamples.fetch_add(1)<48
                                      : otherSamples.fetch_add(1)<8;
        if(trace) Log("[Jersey] 05 bench actor LOD actor=%p type=%d native=%d Bavailable=%d chosen=%d",
                      actor,actorType,nativeLod,int(hasB),chosen);
    }
    return chosen;
}
__declspec(naked) void BenchActorLodCall05() { __asm {
    pushfd
    pushad
    push eax
    push esi
    call ChooseBenchActorLodB05
    add esp,8
    // PUSHAD saves EAX at ESP+28, EDI at ESP+0.
    mov [esp+28],eax
    popad
    popfd
    push ebx
    mov ebx,[esp+0x10]
    push edi
    mov edi,[esi+0x4f0]
    jmp dword ptr [g_benchLodResume05]
}}
bool InstallBenchLodB05() noexcept {
    auto site=reinterpret_cast<unsigned char*>(0x5FB0B3);
    const unsigned char expected[]={0x53,0x8b,0x5c,0x24,0x10,0x57,0x8b,0xbe,0xf0,0x04,0x00,0x00};
    if(memcmp(site,expected,sizeof(expected))!=0)return false;
    unsigned char replacement[]={0xe9,0,0,0,0,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    uint32_t rel=uint32_t(reinterpret_cast<uintptr_t>(&BenchActorLodCall05)-0x5FB0B3-5);
    memcpy(replacement+1,&rel,4);
    DWORD old=0;
    if(!VirtualProtect(site,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(site,replacement,sizeof(replacement));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(replacement));
    DWORD ignored=0;VirtualProtect(site,sizeof(replacement),old,&ignored);
    return true;
}
// The actor's initial request can already be B while a later player-model
// event selects C or D. Intercept the actual geode selector after validation.
uintptr_t g_playerLodResume05=0x5F4755;
bool ReadBenchModelB05(void* model) noexcept {
    __try {return model&&Field<void*>(model,0x150)!=nullptr;}
    __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
int __cdecl ChooseBenchPlayerLodB05(void* model,int nativeLod) noexcept {
    if(nativeLod!=2&&nativeLod!=3)return nativeLod;
    bool registered=false,hasB=false;
    {
        std::lock_guard<std::mutex> lock(g_benchModelMutex05);
        registered=g_benchModels05.count(model)!=0;
    }
    if(!registered){
        if(g&&!g->log.empty()){
            static std::atomic<unsigned> unmatched{0};
            if(unmatched.fetch_add(1)<24)
                Log("[Jersey] 05 model LOD unregistered model=%p native=%d",model,nativeLod);
        }
        return nativeLod;
    }
    hasB=ReadBenchModelB05(model);
    const int chosen=hasB?1:nativeLod;
    if(g&&!g->log.empty()){
        static std::atomic<unsigned> sampled{0};
        if(sampled.fetch_add(1)<96)
            Log("[Jersey] 05 bench model LOD model=%p native=%d Bavailable=%d chosen=%d",
                model,nativeLod,int(hasB),chosen);
    }
    return chosen;
}
__declspec(naked) void BenchPlayerLodCall05() { __asm {
    pushfd
    pushad
    push edi
    push esi
    call ChooseBenchPlayerLodB05
    add esp,8
    mov [esp],eax
    popad
    popfd
    mov al,[esp+0x20]
    test al,al
    jmp dword ptr [g_playerLodResume05]
}}
bool InstallBenchPlayerLodB05() noexcept {
    auto site=reinterpret_cast<unsigned char*>(0x5F474F);
    const unsigned char expected[]={0x8a,0x44,0x24,0x20,0x84,0xc0};
    if(memcmp(site,expected,sizeof(expected))!=0)return false;
    unsigned char code[]={0xe9,0,0,0,0x90,0x90};
    uint32_t rel=uint32_t(reinterpret_cast<uintptr_t>(&BenchPlayerLodCall05)-0x5F474F-5);
    memcpy(code+1,&rel,4);
    DWORD old=0;
    if(!VirtualProtect(site,sizeof(expected),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(site,code,sizeof(code));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(code));
    DWORD ignored=0;VirtualProtect(site,sizeof(expected),old,&ignored);
    return true;
}
// The 06 actor update (609950) treats actor type 6 specially when deciding
// its requested LOD. Intercept that request before the virtual model update.
// Retain the older event-type-0 override below as a fallback for that path.
uintptr_t g_benchLodResume06=0x6099EE;
int __cdecl ChooseBenchActorLodB06(void* actor,int nativeLod) noexcept {
    int actorType=-1;
    bool hasB=false;
    __try {
        if(actor) {
            actorType=Field<int>(actor,0x14);
            hasB=Field<void*>(actor,0x4f0+0x150)!=nullptr;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {return nativeLod;}
    const int chosen=(actorType==6&&hasB)?1:nativeLod;
    if(g&&!g->log.empty()) {
        static std::atomic<unsigned> benchSamples{0},otherSamples{0};
        const bool trace=actorType==6 ? benchSamples.fetch_add(1)<48
                                      : otherSamples.fetch_add(1)<8;
        if(trace) Log("[Jersey] 06 bench actor LOD actor=%p type=%d native=%d Bavailable=%d chosen=%d",
                      actor,actorType,nativeLod,int(hasB),chosen);
    }
    return chosen;
}
__declspec(naked) void BenchActorLodCall06() { __asm {
    pushfd
    pushad
    push edi
    push esi
    call ChooseBenchActorLodB06
    add esp,8
    // PUSHAD saves EDI at ESP+0.
    mov [esp],eax
    popad
    popfd
    mov ebx,[esp+0x14]
    mov edx,[esi+0x4f0]
    jmp dword ptr [g_benchLodResume06]
}}
bool InstallBenchLodB06() noexcept {
    auto site=reinterpret_cast<unsigned char*>(0x6099E4);
    const unsigned char expected[]={0x8b,0x5c,0x24,0x14,0x8b,0x96,0xf0,0x04,0x00,0x00};
    if(memcmp(site,expected,sizeof(expected))!=0)return false;
    unsigned char replacement[]={0xe9,0,0,0,0,0x90,0x90,0x90,0x90,0x90};
    uint32_t rel=uint32_t(reinterpret_cast<uintptr_t>(&BenchActorLodCall06)-0x6099E4-5);
    memcpy(replacement+1,&rel,4);
    DWORD old=0;
    if(!VirtualProtect(site,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(site,replacement,sizeof(replacement));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(replacement));
    DWORD ignored=0;VirtualProtect(site,sizeof(replacement),old,&ignored);
    return true;
}
// Player LOD events that reach 602D60 can request C/D even when B is loaded.
// The scene bench actors may use another selector; keep this option separate.
uintptr_t g_playerLodResume06=0x602D66;
int __cdecl ChoosePlayerLodB06(void* playerModel,int nativeLod,void* event) noexcept {
    bool hasB=false;
    int eventType=-1;
    __try {
        if(playerModel)hasB=Field<void*>(playerModel,0x150)!=nullptr;
        if(event)eventType=Field<int>(event,0x8);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return nativeLod;}
    const int chosen=(hasB&&(nativeLod==2||nativeLod==3))?1:nativeLod;
    if(g&&!g->log.empty()){
        static std::atomic<unsigned> unchanged{0},changed{0};
        // Avoid exhausting the trace on repeated native-B court updates.
        const bool trace=chosen!=nativeLod ? changed.fetch_add(1)<128
                                         : unchanged.fetch_add(1)<16;
        if(trace)
            Log("[Jersey] 06 player LOD actor=%p eventType=%d native=%d Bavailable=%d chosen=%d",
                playerModel,eventType,nativeLod,int(hasB),chosen);
    }
    return chosen;
}
__declspec(naked) void PlayerLodSelectCall06() { __asm {
    pushfd
    pushad
    push edi
    push ebx
    push esi
    call ChoosePlayerLodB06
    add esp,12
    // PUSHAD saves EBX at ESP+16; ESP+12 is the ignored saved-ESP slot.
    mov [esp+16],eax
    popad
    popfd
    mov [esp+0x18],ebx
    test ebx,ebx
    jmp dword ptr [g_playerLodResume06]
}}
bool InstallPlayerLodB06() noexcept {
    auto site=reinterpret_cast<unsigned char*>(0x602D60);
    const unsigned char expected[]={0x89,0x5c,0x24,0x18,0x85,0xdb};
    if(memcmp(site,expected,sizeof(expected))!=0)return false;
    unsigned char code[]={0xe9,0,0,0,0x90};
    uint32_t rel=uint32_t(reinterpret_cast<uintptr_t>(&PlayerLodSelectCall06)-0x602D60-5);
    memcpy(code+1,&rel,4);
    DWORD old=0;
    if(!VirtualProtect(site,sizeof(code),PAGE_EXECUTE_READWRITE,&old))return false;
    memcpy(site,code,sizeof(code));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(code));
    DWORD ignored=0;VirtualProtect(site,sizeof(code),old,&ignored);
    return true;
}
// Call once during launcher initialization, before scene/texture loading.
void InitializeJerseys(){
    static bool attempted=false;if(attempted)return;attempted=true;
    int version=Version();if(!version)return;
    try {
        wchar_t path[32768];DWORD n=GetModuleFileNameW(nullptr,path,32768);if(!n||n>=32768)return;
        std::wstring root(path,n);auto slash=root.find_last_of(L"\\/");if(slash==std::wstring::npos)return;root.resize(slash+1);
        const bool logging=GetPrivateProfileIntW(L"JERSEY",L"JERSEY_LOG",0,(root+L"main.ini").c_str())==1;
        auto configureDiagnostics=[&](bool dumpTextures){
            if(!logging)return;
            const std::wstring dir=root+L"logs";
            if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return;
            const DWORD attr=GetFileAttributesW(dir.c_str());
            if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY))return;
            g->log=dir+L"\\jersey.log";
            if(dumpTextures){
                const std::wstring dumps=dir+L"\\JerseyDiagnostics";
                if(CreateDirectoryW(dumps.c_str(),nullptr)||GetLastError()==ERROR_ALREADY_EXISTS){
                    const DWORD da=GetFileAttributesW(dumps.c_str());
                    if(da!=INVALID_FILE_ATTRIBUTES&&(da&FILE_ATTRIBUTE_DIRECTORY))g->dumpDir=dumps;
                }
            }
        };
        if(version==5){
            g=new State;configureDiagnostics(false);
            if(GetPrivateProfileIntW(L"DISPLAY",L"FORCE_BENCH_LOD_B",0,(root+L"main.ini").c_str())==1){
                const bool actor=InstallBenchLodB05();
                const bool model=actor&&InstallBenchPlayerLodB05();
                Log("[Jersey] 05 force bench LOD B actor=%s model=%s",
                    actor?"installed":"failed",model?"installed":"failed");
            }
            if(InstallLowerNames05())Log("[Jersey] 05 lower name filter installed; jerseys.json controls selection");
            else Log("[Jersey] 05 lower name filter installation failed");
        }
        if(version==6){
            // Added Lower geometry must be hidden by default, including when
            // no jersey configuration or legacy-number entries are present.
            g=new State;configureDiagnostics(false);
            if(GetPrivateProfileIntW(L"DISPLAY",L"FORCE_BENCH_LOD_B",0,(root+L"main.ini").c_str())==1)
                Log("[Jersey] 06 force bench LOD B %s",InstallBenchLodB06()?"installed":"failed: executable bytes mismatch or write error");
            if(GetPrivateProfileIntW(L"DISPLAY",L"FORCE_PLAYER_LOD_B_FROM_C_D",0,(root+L"main.ini").c_str())==1)
                Log("[Jersey] 06 force loaded player B from C/D %s",InstallPlayerLodB06()?"installed":"failed: executable bytes mismatch or write error");
            if(logging)Log("[Jersey] BODYTRACE diagnostics %s",InstallLowerDiagnostics06()?"installed":"installation failed");
            g_lowerCoordFix06=GetPrivateProfileIntW(L"JERSEY",L"JERSEY_LOWER_COORD_FIX",1,(root+L"main.ini").c_str())==1;
            if(logging||g_lowerCoordFix06){
                const bool installed=InstallEboTrace06();
                Log("[Jersey] EBOTRACE hooks %s; COORDFIX enabled=%u",installed?"installed":"installation failed",unsigned(g_lowerCoordFix06));
            }
            if(InstallLowerNames06()){
                g_lowerFilter06.store(true);
                Log("[Jersey] 06 lower name filter installed; jerseys.json controls selection");
            }else Log("[Jersey] 06 lower name filter was not installed");
        }
        FILE* file=nullptr;if(_wfopen_s(&file,(root+L"assets\\jerseys.json").c_str(),L"rb")||!file)return;
        std::string json;char buf[4096];bool ok=true;
        while(size_t count=fread(buf,1,sizeof(buf),file)){if(json.size()+count>1024*1024){ok=false;break;}try{json.append(buf,count);}catch(...){ok=false;break;}}
        if(ferror(file))ok=false;fclose(file);JerseyConfig::Config config;
        if(!ok||!JerseyConfig::Parse(json,config)){
            OutputDebugStringA(version==6 ? "[Jersey] Invalid jerseys.json; jersey configuration hooks skipped.\n" :
                                          "[Jersey] Invalid jerseys.json; no hooks installed.\n");return;
        }
        if(version==7||version==8){
            if(config.nobOnLower.empty()&&config.numbers2005.empty())return;
            g=new State;g->nobEnabled.swap(config.nobOnLower);g->enabled.swap(config.numbers2005);configureDiagnostics(false);
            if(!g->nobEnabled.empty()){if(InstallNob(version))Log("[Jersey] v0.5.6 NBA Live 0%d NOBonlower installed; enabled=%u",version,(unsigned)g->nobEnabled.size());else Log("[Jersey] NOBonlower install failed");}
            if(!g->enabled.empty()){if(InstallLegacy0708(version,root))Log("[Jersey] v0.5.6 NBA Live 0%d legacy numbers installed; enabled=%u",version,(unsigned)g->enabled.size());else Log("[Jersey] 07/08 legacy numbers install failed");}
            return;
        }
        if(version==5){
            g->nobEnabled.swap(config.nobOnLower);
            if(!g->nobEnabled.empty()){
                if(InstallLowerRuntime05()){
                    g_lowerRuntime05.store(true);
                    Log("[Jersey] 05 lower controller, parity and upper suppression installed; enabled=%u LOD=B",(unsigned)g->nobEnabled.size());
                }else Log("[Jersey] 05 lower runtime mismatch; native upper names retained");
            }
            return;
        }
        // Select lower odd/even when Live 06 processes the player's own
        // jerseyName and letter morphs. Keep native namegeom unchanged.
        g->nobEnabled.swap(config.nobOnLower);
        if(g_lowerFilter06.load()&&!g->nobEnabled.empty()){
            if(InstallLowerRuntime06()){
                g_lowerRuntime06.store(true);
                Log("[Jersey] 06 lower geometry-manager v2 owned-name capture installed; parity and letter hooks enabled=%u LOD=B",(unsigned)g->nobEnabled.size());
            }else Log("[Jersey] 06 lower letter parity hook mismatch; native upper names retained");
        }
        if(config.numbers2005.empty())return;
        for(const auto& p:patches)if(!Matches(p)){OutputDebugStringA("[Jersey] Legacy-number callsite mismatch; legacy hooks skipped.\n");return;}
        static JerseyNormal::Shape normalStorage;
        g_normalShape=&normalStorage; // aligned, process-lifetime borrowed source
        g->enabled.swap(config.numbers2005);configureDiagnostics(true);
        size_t count=0;for(const auto& p:patches){if(!WriteCall(p.site,p.replacement)){while(count){--count;WriteCall(patches[count].site,patches[count].original);}Log("[Jersey] Patch write failed; attempted rollback.");return;}++count;}
        Log("[Jersey] v0.5.6 legacy UV/stamping/front material/runtime normal installed; enabled=%u",(unsigned)g->enabled.size());
    }catch(...){OutputDebugStringA("[Jersey] Initialization failed.\n");}
}
