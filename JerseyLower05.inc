// NBA Live 2005 retail (timestamp 41697929). Kept separate from the verified
// NBA Live 06 implementation: addresses and controller selectors differ.
std::atomic<bool> g_lowerRuntime05{false};
std::atomic<bool> g_lowerFilter05{false};
__declspec(naked) unsigned char __cdecl NativeNameFilter05(const char*,const char*) { __asm {
    mov eax,[esp+4]
    push dword ptr [esp+8]
    mov edx,0x7321C0
    call edx
    add esp,4
    ret
}}
void* SceneValue05(const std::string& path) noexcept {
    auto scene=reinterpret_cast<void*(*)()>(0x741A50)();
    if(!scene)return nullptr;
    auto vt=*reinterpret_cast<void***>(scene);
    if(!vt||!vt[4])return nullptr;
    auto lookup=reinterpret_cast<void* (__thiscall*)(void*,const char*)>(vt[4]);
    auto entry=lookup(scene,path.c_str());
    return entry?Field<void*>(entry,0x14):nullptr;
}
bool LowerEnabled05(const char* source) noexcept {
    if(!source||!g||g->nobEnabled.empty())return false;
    const char* side=strstr(source,"scene/homeTeam/")?"scene/homeTeam":
        (strstr(source,"scene/awayTeam/")?"scene/awayTeam":nullptr);
    if(!side)return false;
    const char* prefix=static_cast<const char*>(SceneValue05(std::string(side)+"/UniformName"));
    const char* type=static_cast<const char*>(SceneValue05(std::string(side)+"/UniformType"));
    if(!prefix||!type)return false;
    size_t a=0,b=0;
    while(a<32&&prefix[a])++a;
    while(b<32&&type[b])++b;
    static std::atomic<unsigned> sampled{0};
    unsigned bit=strcmp(side,"scene/homeTeam")?2u:1u;
    if(!(sampled.fetch_or(bit)&bit))Log("[Jersey] 05 lower lookup side=%s UniformName=%.*s UniformType=%.*s",side,int(a),prefix,int(b),type);
    // Code() validates the game's four-character TEAMABR4 and SHPNAME.
    if(a!=4||b!=4)return false;
    std::string code;
    return JerseyNob::Code(prefix,type,code)&&g->nobEnabled.count(code)!=0;
}
unsigned char __cdecl FilterLowerNames05(const char* source,const char* name) noexcept {
    if(!name)return 0;
    bool even=!strcmp(name,"zevenNamesStraightLowerShape");
    bool odd=!strcmp(name,"zoddNamesStraightLowerShape");
    bool upper=!strcmp(name,"zevenNamesStraightShape")||!strcmp(name,"zoddNamesStraightShape")||
        !strcmp(name,"zevenNamesCurvedShape")||!strcmp(name,"zoddNamesCurvedShape");
    if(!even&&!odd&&!upper)return NativeNameFilter05(source,name);
    bool enabled=g_lowerRuntime05.load()&&source&&strstr(source,"/LOD_B/")&&LowerEnabled05(source);
    if(enabled)return (even||odd)?1:0;
    return (even||odd)?0:NativeNameFilter05(source,name);
}
__declspec(naked) void LowerNamesCall05() { __asm {
    pushfd
    pushad
    mov ecx,[esp+28]
    push dword ptr [esp+40]
    push ecx
    call FilterLowerNames05
    add esp,8
    mov [esp+28],eax
    popad
    popfd
    ret
}}
const auto FindGeometryIndex05=reinterpret_cast<int (__cdecl*)(void*,const char*)>(0x7B9780);
const auto ShowGeometry05=reinterpret_cast<void (__thiscall*)(void*,int)>(0x732590);
const auto HideGeometry05=reinterpret_cast<void (__thiscall*)(void*,int)>(0x7325B0);
struct LowerOwner05 {void* entries;std::string source;int upper[4];int lower[2];int letterParity=-1;};
std::mutex g_ownerMutex05;
std::map<void*,LowerOwner05> g_owners05;
void RegisterOwner05(void* geometry,const char* source,bool enabled,int letterParity=-1){
    std::lock_guard<std::mutex> lock(g_ownerMutex05);
    g_owners05.erase(geometry);
    LowerOwner05 owner{};owner.entries=Field<void*>(geometry,0x44);owner.source=source;
    owner.letterParity=enabled?letterParity:-1;
    const char* names[]={"zevenNamesStraightShape","zoddNamesStraightShape",
        "zevenNamesCurvedShape","zoddNamesCurvedShape"};
    for(unsigned i=0;i<4;++i)owner.upper[i]=FindGeometryIndex05(geometry,names[i]);
    owner.lower[0]=FindGeometryIndex05(geometry,"zevenNamesStraightLowerShape");
    owner.lower[1]=FindGeometryIndex05(geometry,"zoddNamesStraightLowerShape");
    if(owner.lower[0]<0&&owner.lower[1]<0)return;
    g_owners05.emplace(geometry,std::move(owner));
}
void __fastcall ShowInit05(void* geometry,void*,int index){
    {std::lock_guard<std::mutex> lock(g_ownerMutex05);g_owners05.erase(geometry);}
    if(index>=0&&(index==FindGeometryIndex05(geometry,"zevenNamesStraightLowerShape")||
       index==FindGeometryIndex05(geometry,"zoddNamesStraightLowerShape"))){
        HideGeometry05(geometry,index);return;
    }
    ShowGeometry05(geometry,index);
}
void __fastcall ShowUpdate05(void* geometry,void*,int index){
    bool upper=false,lower=false;int lowerParity=-1,selectedParity=-1;std::string source;
    {
        std::lock_guard<std::mutex> lock(g_ownerMutex05);
        auto found=g_owners05.find(geometry);
        if(found!=g_owners05.end()&&found->second.entries==Field<void*>(geometry,0x44)){
            for(int i:found->second.upper)if(i>=0&&i==index)upper=true;
            for(int i=0;i<2;++i)if(found->second.lower[i]>=0&&found->second.lower[i]==index){lower=true;lowerParity=i;}
            if(upper||lower){source=found->second.source;selectedParity=found->second.letterParity;}
        }
    }
    if(index>=0&&!upper&&!lower&&(index==FindGeometryIndex05(geometry,"zevenNamesStraightLowerShape")||
                       index==FindGeometryIndex05(geometry,"zoddNamesStraightLowerShape"))){
        HideGeometry05(geometry,index);return;
    }
    if(upper&&LowerEnabled05(source.c_str())){HideGeometry05(geometry,index);return;}
    if(lower){
        const bool enabled=LowerEnabled05(source.c_str());
        if(!enabled||selectedParity<0||lowerParity!=selectedParity){HideGeometry05(geometry,index);return;}
    }
    ShowGeometry05(geometry,index);
}
void EnforceVisibilityImpl05(void* self) {
    if(!g_lowerRuntime05.load()||!self)return;
    char source[160]={},name[64]={};void* geometry=nullptr;size_t length=0;
    auto model=Field<const char*>(self,0x40);
    auto surname=Field<const char*>(self,0x30);
    auto asset=Field<void*>(self,0x44);
    geometry=asset?Field<void*>(asset,0x2c):nullptr;
    if(model)for(size_t i=0;i+1<sizeof(source)&&model[i];++i)source[i]=model[i];
    if(surname)while(length+1<sizeof(name)&&surname[length]){name[length]=surname[length];++length;}
    if(!source[0]||!geometry||!strstr(source,"/LOD_B/"))return;
        unsigned count=Field<unsigned>(geometry,0x40);
        auto entries=Field<unsigned char*>(geometry,0x44);
        if(!count||count>4096||!entries)return;
        int even=FindGeometryIndex05(geometry,"zevenNamesStraightLowerShape");
        int odd=FindGeometryIndex05(geometry,"zoddNamesStraightLowerShape");
        auto valid=[count](int i){return i>=0&&static_cast<unsigned>(i)<count;};
        int selected=(length&1)?odd:even;
        bool lower=length&&length<sizeof(name)-1&&valid(selected)&&LowerEnabled05(source);
        RegisterOwner05(geometry,source,lower,lower?int(length&1):-1);
        auto set=[&](int i,bool show){
            if(valid(i)&&entries[size_t(i)*0x18]!=static_cast<unsigned char>(show)){
                if(show)ShowGeometry05(geometry,i);else HideGeometry05(geometry,i);
            }
        };
        if(lower){
            const char* upper[]={"zevenNamesStraightShape","zoddNamesStraightShape",
                "zevenNamesCurvedShape","zoddNamesCurvedShape"};
            for(auto shape:upper)set(FindGeometryIndex05(geometry,shape),false);
        }
        set(even,lower&&selected==even);set(odd,lower&&selected==odd);
        if(!lower&&strstr(source,"scene/teamCZ/")&&g&&!g->log.empty()){
            static std::atomic<unsigned> sampledCZ{0};
            if(sampledCZ.fetch_add(1)<4)
                Log("[Jersey] 05 creation zone letter lower hidden source=%.100s even=%d odd=%d",
                    source,even,odd);
        }
        if(lower&&g&&!g->log.empty()){
            static std::atomic<unsigned> sampled{0};
            if(sampled.fetch_add(1)<128)
                Log("[Jersey] 05 letter parity source=%.100s surname=%.32s length=%u chosen=%s even=%d odd=%d",
                    source,name,unsigned(length),(length&1)?"odd":"even",even,odd);
        }
}
void EnforceVisibility05(void* self) noexcept {
    __try {EnforceVisibilityImpl05(self);}__except(EXCEPTION_EXECUTE_HANDLER){return;}
}
void __cdecl ApplyLowerParity05(void* self) noexcept {EnforceVisibility05(self);}
uintptr_t g_letterGeometryCount05=0x7323D0;
__declspec(naked) void LowerLetterGeometryCountCall05() { __asm {
    pushfd
    pushad
    push ebx
    call ApplyLowerParity05
    add esp,4
    popad
    popfd
    jmp dword ptr [g_letterGeometryCount05]
}}
const auto NativeLetterUpdate05=reinterpret_cast<void (__thiscall*)(void*)>(0x7BA1E0);
void __fastcall LetterUpdate05(void* self,void*){
    NativeLetterUpdate05(self);
    EnforceVisibility05(self);
}
std::mutex g_geomNamesMutex05;
std::map<void*,std::vector<std::string>> g_geomNames05;
void CaptureManagerNames05(void* self){
    std::vector<std::string> names;
    unsigned count=Field<unsigned>(self,0x38);
    auto sources=Field<const char**>(self,0x30);
    if(sources&&count<=64){names.reserve(count);for(unsigned i=0;i<count;++i)names.emplace_back(sources[i]?sources[i]:"");}
    {std::lock_guard<std::mutex> lock(g_geomNamesMutex05);g_geomNames05.erase(self);
     if(!names.empty())g_geomNames05.emplace(self,std::move(names));}
}
void __fastcall ResolveManager05(void* self,void*,void* event){
    __try {CaptureManagerNames05(self);}__except(EXCEPTION_EXECUTE_HANDLER){}
    reinterpret_cast<void (__thiscall*)(void*,void*)>(0x7B9200)(self,event);
}
void EnforceManagerImpl05(void* self){
    if(!g_lowerRuntime05.load()||!self)return;
    // The 2005 namegeom selector is +0x40 (0..3), unlike 06's +0x48.
        unsigned count=Field<unsigned>(self,0x38);
        auto assets=Field<void**>(self,0x34);
        if(!count||count>64||!assets)return;
        std::vector<std::string> names;
        {std::lock_guard<std::mutex> lock(g_geomNamesMutex05);
         auto it=g_geomNames05.find(self);if(it!=g_geomNames05.end())names=it->second;}
        if(names.size()!=count)return;
        int selector=Field<int>(self,0x40);
        for(unsigned n=0;n<count;++n){
            const auto& source=names[n];
            if(source.find("/LOD_B/")==std::string::npos)continue;
            void* asset=assets[n];void* geo=asset?Field<void*>(asset,0x2c):nullptr;
            if(!geo)continue;
            unsigned shapes=Field<unsigned>(geo,0x40);auto entries=Field<unsigned char*>(geo,0x44);
            if(!shapes||shapes>4096||!entries)continue;
            int even=FindGeometryIndex05(geo,"zevenNamesStraightLowerShape");
            int odd=FindGeometryIndex05(geo,"zoddNamesStraightLowerShape");
            auto valid=[shapes](int i){return i>=0&&unsigned(i)<shapes;};
            if(!LowerEnabled05(source.c_str())){
                if(valid(even)||valid(odd))RegisterOwner05(geo,source.c_str(),false);
                if(valid(even)&&entries[size_t(even)*0x18])HideGeometry05(geo,even);
                if(valid(odd)&&entries[size_t(odd)*0x18])HideGeometry05(geo,odd);
                if(source.find("scene/teamCZ/")!=std::string::npos&&g&&!g->log.empty()){
                    static std::atomic<unsigned> sampledCZ{0};
                    if(sampledCZ.fetch_add(1)<4)
                        Log("[Jersey] 05 creation zone lower hidden source=%.100s even=%d odd=%d",
                            source.c_str(),even,odd);
                }
                continue;
            }
            if(selector<0||selector>3)continue;
            int letterParity=-1;
            {std::lock_guard<std::mutex> lock(g_ownerMutex05);
             auto it=g_owners05.find(geo);
             if(it!=g_owners05.end()&&it->second.entries==entries)
                 letterParity=it->second.letterParity;}
            // The 2005 manager's namegeom index may still be its default
            // even slot. The letter controller observed the actual surname.
            bool useOdd=letterParity>=0?letterParity!=0:(selector&1)!=0;
            int selected=useOdd?odd:even;
            if(!valid(selected))continue;
            RegisterOwner05(geo,source.c_str(),true,letterParity);
            const char* upper[]={"zevenNamesStraightShape","zoddNamesStraightShape",
                "zevenNamesCurvedShape","zoddNamesCurvedShape"};
            for(auto name:upper){int i=FindGeometryIndex05(geo,name);if(valid(i)&&entries[size_t(i)*0x18])HideGeometry05(geo,i);}
            if(valid(even)&&entries[size_t(even)*0x18]!=static_cast<unsigned char>(selected==even))
                (selected==even?ShowGeometry05:HideGeometry05)(geo,even);
            if(valid(odd)&&entries[size_t(odd)*0x18]!=static_cast<unsigned char>(selected==odd))
                (selected==odd?ShowGeometry05:HideGeometry05)(geo,odd);
            if(g&&!g->log.empty()){
                static std::atomic<unsigned> sampled{0};
                if(sampled.fetch_add(1)<128)
                    Log("[Jersey] 05 manager parity source=%.100s selector=%d observed=%d chosen=%s even=%d odd=%d",
                        source.c_str(),selector,letterParity,useOdd?"odd":"even",even,odd);
            }
        }
}
void EnforceManager05(void* self) noexcept {
    __try {EnforceManagerImpl05(self);}__except(EXCEPTION_EXECUTE_HANDLER){return;}
}
void __fastcall InitialManager05(void* self,void*,unsigned force){
    reinterpret_cast<void (__thiscall*)(void*,unsigned)>(0x7B9450)(self,force);
    EnforceManager05(self);
}
void __fastcall EventManager05(void* self,void*,void* event){
    reinterpret_cast<void (__thiscall*)(void*,void*)>(0x7B99A0)(self,event);
    EnforceManager05(self);
}
bool InstallLowerNames05(){
    const Patch p={0x733127,0x7321C0,reinterpret_cast<uintptr_t>(&LowerNamesCall05)};
    if(!Matches(p))return false;
    if(!WriteCall(p.site,p.replacement))return false;
    g_lowerFilter05.store(true);
    return true;
}
bool InstallLowerRuntime05(){
    if(!g_lowerFilter05.load())return false;
    const Patch calls[]={
        {0x7BA36E,0x7323D0,reinterpret_cast<uintptr_t>(&LowerLetterGeometryCountCall05)},
        {0x7BF0A8,0x732590,reinterpret_cast<uintptr_t>(&ShowInit05)},
        {0x7BEF5C,0x732590,reinterpret_cast<uintptr_t>(&ShowUpdate05)},
        {0x7B9D74,0x7B9200,reinterpret_cast<uintptr_t>(&ResolveManager05)},
        {0x7B9D08,0x7B9450,reinterpret_cast<uintptr_t>(&InitialManager05)},
        {0x7B9D4C,0x7B99A0,reinterpret_cast<uintptr_t>(&EventManager05)},
        {0x7BA5A6,0x7BA1E0,reinterpret_cast<uintptr_t>(&LetterUpdate05)},
        {0x7BA6FE,0x7BA1E0,reinterpret_cast<uintptr_t>(&LetterUpdate05)},
        {0x7BA75E,0x7BA1E0,reinterpret_cast<uintptr_t>(&LetterUpdate05)}
    };
    for(auto& p:calls)if(!Matches(p)){Log("[Jersey] 05 lower runtime mismatch at %p",reinterpret_cast<void*>(p.site));return false;}
    size_t n=0;
    for(;n<sizeof(calls)/sizeof(*calls);++n)if(!WriteCall(calls[n].site,calls[n].replacement))break;
    if(n==sizeof(calls)/sizeof(*calls))return true;
    while(n){--n;WriteCall(calls[n].site,calls[n].original);}
    return false;
}
