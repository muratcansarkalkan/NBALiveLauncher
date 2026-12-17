#pragma once
// Included once by EnhancedAudio.cpp, inside its private namespace.
// v1.11: 07_TEAMCHANTS is the sole team control; auditions are disabled.
// v1.9.1: neutral team gain; the bank already multiplies native chant volume.
// v1.9: native home-bank lookup and game-owned automatic chant routing.
// F8/F9 remain optional auditions; no hotkey is needed for automatic playback.
// Both supplied Seattle files remain byte-for-byte unchanged.
namespace team_sound_test06 {
using BankLoadFn = int (__cdecl*)(void*, const char*, int, void*);
using BankUnloadFn = int (__cdecl*)(int);
void* unloadOriginal = nullptr;
void* resource = nullptr;
void* listener = nullptr;
void* handle = nullptr;
int bankId = -1;
int genericBankId = -1;
char genericStream[MAX_PATH] = {};
DWORD startedAt = 0;
bool enabled = false;
bool keyWasDown = false;
bool loading = false;
volatile LONG active = 0;
__declspec(thread) const void* expectedPayload = nullptr;

// 06's xaemsevt.csi does not define these four 07 control names. Register
// a separate controls-only CSI through the same native registry used at
// 0x442215. The base 06 CSI and all its event definitions remain untouched.
// Values/IDs below come from the supplied 07 CSI, not guessed bank samples.
struct TeamControl {
    AemsControlName06 name;
    int nativeDefault;
    AemsControlRef06 ref;
    int saved = 0;
    bool changed = false;
};
TeamControl controls[] = {
    {{"Kill_Chant_Fade", 0x177F2BBB}, 0},
    {{"send_TS_Chant_On", 0x542C2BBB}, 0},
    {{"send_TS_Chant_vol", 0x556C2BBB}, 32767},
    {{"send_TS_Chant_Duck", 0x3E0D2BBB}, 0}
};
alignas(4) uint8_t controlCsi[512] = {};
bool controlsRegistered = false;
using CsiFn = int (__cdecl*)(void*);
using EventMutexFn = int (__cdecl*)();

bool EnsureControls() {
    bool missing[_countof(controls)] = {};
    unsigned count = 0;
    const auto resolve = reinterpret_cast<AemsControlRegister06Fn>(kAemsControlRegister06);
    for (unsigned i = 0; i < _countof(controls); ++i) {
        missing[i] = resolve(&controls[i].ref, &controls[i].name) < 0;
        if (missing[i]) ++count;
    }
    if (!count) return true;
    if (controlsRegistered) {
        Log("[EnhancedAudio] TEAM TEST missing controls after supplement registration; request cancelled.\r\n");
        return false;
    }
    std::memset(controlCsi, 0, sizeof(controlCsi));
    // RIOM/MOIR header, 07 namespace 2BBB; zero functions/events and only
    // the missing scalar controls. The native registry fixes up its pointers.
    std::memcpy(controlCsi, "MOIR", 4);
    const uint32_t version = 0x00000300;
    const uint16_t count16 = static_cast<uint16_t>(count), project = 0x2BBB;
    std::memcpy(controlCsi + 4, &version, 4);
    // +0A/+0C are function/event counts; both remain zero.
    std::memcpy(controlCsi + 14, &count16, 2);
    std::memcpy(controlCsi + 16, &project, 2);
    size_t textAt = 40 + count * 16;
    unsigned row = 0;
    for (unsigned i = 0; i < _countof(controls); ++i) {
        if (!missing[i]) continue;
        const auto& control = controls[i];
        const size_t length = std::strlen(control.name.name) + 1;
        if (textAt + length > sizeof(controlCsi)) return false;
        const size_t record = 40 + row++ * 16;
        const uint32_t offset = static_cast<uint32_t>(textAt);
        const uint16_t id = static_cast<uint16_t>(control.name.hash >> 16);
        std::memcpy(controlCsi + record + 4, &control.nativeDefault, 4);
        std::memcpy(controlCsi + record + 8, &offset, 4);
        std::memcpy(controlCsi + record + 12, &id, 2);
        std::memcpy(controlCsi + textAt, control.name.name, length);
        textAt += length;
    }
    reinterpret_cast<EventMutexFn>(0x007219AD)();
    const int status = reinterpret_cast<CsiFn>(0x007219D0)(controlCsi);
    reinterpret_cast<EventMutexFn>(0x007219BE)();
    controlsRegistered = status >= 0;
    char line[160] = {};
    sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM TEST control supplement registered=%s added=%u status=%d.\r\n",
        controlsRegistered ? "yes" : "no", count, status);
    Log(line);
    if (!controlsRegistered) return false;
    for (auto& control : controls) {
        if (resolve(&control.ref, &control.name) < 0) {
            Log("[EnhancedAudio] TEAM TEST control resolution failed; audition cancelled.\r\n");
            return false;
        }
    }
    return true;
}

void RestoreControls() {
    const auto set = reinterpret_cast<AemsControlSet06Fn>(kAemsControlSet06);
    for (auto& control : controls) {
        if (control.changed) {
            set(&control.ref, &control.saved);
            control.changed = false;
        }
    }
}

bool BeginControls() {
    if (!EnsureControls()) return false;
    // Stock Seattle's product node (ABK+3A0, opcode 21) combines
    // send_chant_volume * fade * send_TS_Chant_vol / 32767^2.
    // The ordinary chant input already carries the user's volume setting.
    // Keep the separate team gain at unity (its native 07 CSI default),
    // rather than applying 848*setting a second time inside this product.
    const int targets[] = {0, 1, 32767, 0};
    const auto set = reinterpret_cast<AemsControlSet06Fn>(kAemsControlSet06);
    for (unsigned i = 0; i < _countof(controls); ++i) {
        auto& control = controls[i];
        if (!ReadRouteField06(control.ref.object, 4, control.saved) ||
            set(&control.ref, &targets[i]) < 0) {
            RestoreControls();
            Log("[EnhancedAudio] TEAM TEST control setup failed; saved values restored.\r\n");
            return false;
        }
        control.changed = true;
    }
    for (unsigned i = 0; i < _countof(controls); ++i) {
        int actual = -1;
        if (!ReadRouteField06(controls[i].ref.object, 4, actual) || actual != targets[i]) {
            char failure[200] = {};
            sprintf_s(failure, sizeof(failure), "[EnhancedAudio] TEAM TEST control readback mismatch name=%s target=%d actual=%d; audition cancelled.\r\n",
                controls[i].name.name, targets[i], actual);
            RestoreControls();
            Log(failure);
            return false;
        }
    }
    char line[160] = {};
    sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM TEST controls: enable=1 teamGain=%d (unity) duck=0 fade=0; native chant-volume input retained.\r\n", targets[2]);
    Log(line);
    return true;
}

void ReleaseControlDefinitions() {
    RestoreControls();
    if (!controlsRegistered) return;
    reinterpret_cast<EventMutexFn>(0x007219AD)();
    const int status = reinterpret_cast<CsiFn>(0x00721A8D)(controlCsi);
    reinterpret_cast<EventMutexFn>(0x007219BE)();
    if (status >= 0) {
        controlsRegistered = false;
        for (auto& control : controls) control.ref = AemsControlRef06{};
        Log("[EnhancedAudio] TEAM TEST control supplement unregistered at audio-registry shutdown.\r\n");
    }
}

bool automaticEnabled = false;
bool auditionEnabled = false;
char loadedStem[16] = {};
void* genericListeners[16] = {};
unsigned genericListenerCount = 0;
int selectedHomeId = -1;
char selectedHomeStem[16] = {};
int homeBankStatus = 0; // 0=untried, 1=available, -1=missing/unsupported
unsigned automaticRequests = 0;
unsigned autoEpoch = 0;
bool autoControlsActive = false;
void* autoNativeEvent = nullptr; // identity only; never dereference/free it
__declspec(thread) bool expectedAutomatic = false;
__declspec(thread) unsigned expectedAutoEpoch = 0;

bool SafeStem(const char* stem) {
    if (!stem || !*stem) return false;
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned char c = static_cast<unsigned char>(stem[i]);
        if (!c) return i != 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return false;
}

void InitializeTeamPools() {
    gMusicTeamB = gMusicB;
    gMusicTeamHigh = gMusicHigh;
    gMusicTeamB.ids.insert(gMusicTeamB.ids.begin(), {2, 5});
    gMusicTeamHigh.ids.insert(gMusicTeamHigh.ids.begin(), {0, 3});
    gMusicTeamB.cursor = gMusicTeamB.ids.size();
    gMusicTeamHigh.cursor = gMusicTeamHigh.ids.size();
    gDefenseTeamLow.ids = {1, 4, 11};
    gDefenseTeamLowExpanded.ids = {1, 4, 11, 14, 15, 16, 17};
    gDefenseTeamLow.cursor = gDefenseTeamLow.ids.size();
    gDefenseTeamLowExpanded.cursor = gDefenseTeamLowExpanded.ids.size();
}

bool EligibleGameplayRequest(uintptr_t caller) {
    return caller == kDefenseChantDispatchCall06 ||
        caller == kMusicAChantCall06 || caller == kMusicBChantCall06;
}

void ResetHomeSelection() {
    selectedHomeId = -1;
    selectedHomeStem[0] = '\0';
    homeBankStatus = 0;
}

// GetTeamFromSide(0) -> native in-game TeamInfo service -> string field 5.
// This follows the same service/field used by 07 at 0x4796F0..0x479706.
// The returned BBallString is constructed by 06's getter and destroyed here.
bool ReadHomeIdentity(int& id) {
    void* teamService = nullptr;
    void* manager = nullptr;
    uint8_t ready = 0;
    if (!ReadRouteField06(reinterpret_cast<void*>(kGlobalTeamService06), 0, teamService) || !teamService ||
        !ReadRouteField06(reinterpret_cast<void*>(0x00CB1D30), 0, manager) ||
        !ReadRouteField06(manager, 4, ready) || !ready) return false;
    __try {
        id = 0;
        reinterpret_cast<GetTeamFromSide06Fn>(kGetTeamFromSide06)(&id, 0);
        return id > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool ReadHomeStem(int id, char* output, size_t capacity) {
    struct NativeString { char* text; } text = {};
    using ResolveTeamFn = void* (__cdecl*)(const int*, int);
    using TeamStringFn = NativeString* (__thiscall*)(void*, NativeString*, int);
    using DestroyStringFn = void (__thiscall*)(NativeString*);
    bool valid = false;
    __try {
        void* service = reinterpret_cast<ResolveTeamFn>(0x004B2140)(&id, 0);
        if (!service) return false;
        reinterpret_cast<TeamStringFn>(0x004B18A0)(service, &text, 5);
        if (text.text && SafeStem(text.text)) {
            const size_t length = std::strlen(text.text);
            if (length + 1 <= capacity) {
                for (size_t i = 0; i <= length; ++i) {
                    const char c = text.text[i];
                    output[i] = c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
                }
                valid = true;
            }
        }
        reinterpret_cast<DestroyStringFn>(0x00415430)(&text);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return valid;
}

bool ReadBankWord(const void* data, size_t size, size_t offset, uint32_t& value) {
    if (offset > size || size - offset < 4) return false;
    std::memcpy(&value, static_cast<const uint8_t*>(data) + offset, 4);
    return true;
}

bool CompatibleTeamSampleTable(const void* data, size_t size) {
    // Native fixup loop 0x728A73..0x728A93: header+34 points to a list of
    // locations holding bank-relative sample-table pointers. Team requests
    // 0..5 are restored only for a single six-entry, one-shot player table.
    if (!data || size < 0x38) return false;
    uint32_t fixups = 0, count = 0, location = 0, table = 0, samples = 0;
    if (!ReadBankWord(data, size, 0x34, fixups) ||
        !ReadBankWord(data, size, fixups, count) || count != 1 ||
        fixups > size - 8 || !ReadBankWord(data, size, fixups + 4, location) ||
        !ReadBankWord(data, size, location, table) ||
        !ReadBankWord(data, size, table, samples) || samples != 6 ||
        table > size - 4 || size - table - 4 < 12 * samples) return false;
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (uint32_t i = 0; i < samples; ++i)
        if (bytes[table + 4 + 12 * i] != 1) return false;
    return true;
}

bool ContainsName(const void* data, size_t size, const char* name) {
    const size_t length = std::strlen(name) + 1;
    if (length > size) return false;
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i <= size - length; ++i)
        if (std::memcmp(bytes + i, name, length) == 0) return true;
    return false;
}

bool GetListeners(void** descriptions, unsigned& count) {
    count = 0;
    void* definition = nullptr;
    void* node = nullptr;
    if (!ReadRouteField06(reinterpret_cast<void*>(0x00CAFA0C), 0, definition) ||
        !ReadRouteField06(definition, 0, node)) return false;
    for (unsigned i = 0; node && i < 16; ++i) {
        void* next = nullptr;
        void* description = nullptr;
        uintptr_t callback = 0;
        if (!ReadRouteField06(node, 0, next) ||
            !ReadRouteField06(node, 8, callback) ||
            !ReadRouteField06(node, 12, description)) return false;
        if (callback != kModuleEventStart06 && callback !=
            reinterpret_cast<uintptr_t>(&TimeoutModuleEventStart06)) return false;
        descriptions[count++] = description;
        if (next == node) return false;
        node = next;
    }
    return !node;
}

void StopAutomatic() {
    ++autoEpoch; // invalidate callbacks from a reentrant in-flight dispatch
    const bool wasActive = autoControlsActive;
    autoControlsActive = false;
    autoNativeEvent = nullptr;
    if (wasActive) {
        // Retire only this bank's graph. The native caller still owns its
        // wrapper/event handles; neither is freed or dereferenced here.
        if (listener) RetireOccupiedChantGraph06(listener, nullptr);
        RestoreControls();
    }
}

bool AutoGraphRunning() {
    if (!listener || !autoNativeEvent) return false;
    using SoundMutexFn = void (__cdecl*)();
    reinterpret_cast<SoundMutexFn>(0x00726EDE)();
    uint32_t size = 0, bookkeeping = 0;
    void* graph = nullptr;
    bool running = false;
    if (ReadRouteField06(listener, 0x30, size) && size >= 16 && size <= 16 * 1024 * 1024 &&
        ReadRouteField06(listener, 0x34, bookkeeping) && bookkeeping <= size - 16 &&
        ReadRouteField06(listener, 0x38, graph)) {
        for (unsigned i = 0; graph && i < 16; ++i) {
            void* next = nullptr; void* owner = nullptr; void* allocation = nullptr;
            void* event = nullptr;
            if (!ReadRouteField06(graph, 0, next)) break;
            if (ReadRouteField06(graph, bookkeeping, owner) && owner == listener &&
                ReadRouteField06(graph, bookkeeping + 4, allocation) && allocation == graph &&
                ReadRouteField06(graph, bookkeeping + 8, event) && event == autoNativeEvent) {
                running = true; break;
            }
            if (next == graph) break;
            graph = next;
        }
    }
    reinterpret_cast<SoundMutexFn>(0x00726EEC)();
    return running;
}

void Stop() {
    StopAutomatic();
    void* previous = handle;
    handle = nullptr;
    InterlockedExchange(&active, 0);
    CleanupTimeoutHandle(previous);
    RestoreControls();
}

bool Unload() {
    Stop();
    if (bankId < 0) return true;
    const int status = reinterpret_cast<BankUnloadFn>(unloadOriginal)(bankId);
    if (status < 0) {
        Log("[EnhancedAudio] TEAM TEST unload failed; bank memory retained for native ownership.\r\n");
        return false;
    }
    listener = nullptr;
    loadedStem[0] = '\0';
    genericListenerCount = 0;
    bankId = -1;
    genericBankId = -1;
    using FreeResourceFn = void (__thiscall*)(void*, void**);
    reinterpret_cast<FreeResourceFn>(0x004340B0)(nullptr, &resource);
    Log("[EnhancedAudio] TEAM TEST bank unloaded.\r\n");
    return true;
}

int __cdecl UnloadBank(int id) {
    if (id == genericBankId) {
        if (bankId >= 0 && !Unload())
            Log("[EnhancedAudio] TEAM native generic-bank unload continuing after team cleanup failure.\r\n");
        ResetHomeSelection();
    }
    // Engine cleanup can also enumerate the separately registered team bank.
    if (id == bankId && bankId >= 0) {
        Stop();
        const int status = reinterpret_cast<BankUnloadFn>(unloadOriginal)(id);
        if (status >= 0) {
            listener = nullptr; loadedStem[0] = '\0'; genericListenerCount = 0; bankId = genericBankId = -1;
            ResetHomeSelection();
            using FreeResourceFn = void (__thiscall*)(void*, void**);
            reinterpret_cast<FreeResourceFn>(0x004340B0)(nullptr, &resource);
        }
        return status;
    }
    return reinterpret_cast<BankUnloadFn>(unloadOriginal)(id);
}

int __cdecl ReleaseBaseCsi(void* data) {
    if (bankId >= 0) Unload();
    ReleaseControlDefinitions();
    ResetHomeSelection();
    return reinterpret_cast<CsiFn>(0x00721A8D)(data);
}

bool Load(const char* stem = "seat") {
    if (!SafeStem(stem) || loading || !unloadOriginal) return false;
    if (bankId >= 0) {
        if (_stricmp(stem, loadedStem) == 0) return listener != nullptr;
        if (!Unload()) return false;
    }
    void* manager = nullptr;
    int generic = -1;
    if (!ReadRouteField06(reinterpret_cast<void*>(kNativeDittyManager06), 0, manager) ||
        !ReadRouteField06(manager, 0x64, generic) || generic < 0) return false;
    char bankName[32] = {}, streamName[32] = {};
    char abkPath[MAX_PATH] = {}, astPath[MAX_PATH] = {};
    sprintf_s(bankName, sizeof(bankName), "%s.abk", stem);
    sprintf_s(streamName, sizeof(streamName), "%s.ast", stem);
    sprintf_s(abkPath, sizeof(abkPath), ".\\audio\\aems\\%s", bankName);
    sprintf_s(astPath, sizeof(astPath), ".\\audio\\aems\\%s", streamName);
    WIN32_FILE_ATTRIBUTE_DATA abk = {}, ast = {};
    if (!GetFileAttributesExA(abkPath, GetFileExInfoStandard, &abk) ||
        !GetFileAttributesExA(astPath, GetFileExInfoStandard, &ast) ||
        (abk.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (ast.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        abk.nFileSizeHigh || abk.nFileSizeLow < 92 || abk.nFileSizeLow > 4 * 1024 * 1024 ||
        (!ast.nFileSizeHigh && !ast.nFileSizeLow)) {
        char line[200] = {};
        sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM bank pair missing/invalid: %s + %s; generic requests retained.\r\n", bankName, streamName);
        Log(line);
        return false;
    }
    // C_Chant_Music is lazily resolved by the same native registration API
    // as 0x42F40E. No new CSI event, hash or renamed interface is introduced.
    const auto* chantName = reinterpret_cast<const AemsControlName06*>(0x00C3CB28);
    using RegisterEventFn = int (__thiscall*)(void*, const AemsControlName06*);
    if (reinterpret_cast<RegisterEventFn>(0x0072230F)(
            reinterpret_cast<void*>(0x00CAFA0C), chantName) < 0) return false;
    void* before[16] = {};
    unsigned beforeCount = 0;
    if (!GetListeners(before, beforeCount) || beforeCount == 0) return false;
    if (!EnsureControls()) return false;
    loading = true;
    using ReadResourceFn = void* (__thiscall*)(void*, const char*);
    resource = reinterpret_cast<ReadResourceFn>(0x00433FE0)(nullptr, bankName);
    uint16_t modules = 0;
    const bool readable = resource && IsReadable(resource, abk.nFileSizeLow);
    if (readable) std::memcpy(&modules, static_cast<uint8_t*>(resource) + 10, 2);
    bool namesMatch = readable && ContainsName(resource, abk.nFileSizeLow, "C_Chant_Music");
    for (const auto& control : controls)
        namesMatch = namesMatch && ContainsName(resource, abk.nFileSizeLow, control.name.name);
    if (!readable || modules != 1 || !namesMatch || !CompatibleTeamSampleTable(resource, abk.nFileSizeLow) ||
        std::memcmp(resource, "ABKC\x01\x01\x01\0", 8) != 0) {
        if (resource) {
            using FreeResourceFn = void (__thiscall*)(void*, void**);
            reinterpret_cast<FreeResourceFn>(0x004340B0)(nullptr, &resource);
        }
        loading = false;
        return false;
    }
    char stream[MAX_PATH] = {};
    const char* separator = std::strrchr(genericStream, '\\');
    if (!separator) separator = std::strrchr(genericStream, '/');
    const size_t prefix = separator ? static_cast<size_t>(separator - genericStream + 1) : 0;
    if (!genericStream[0] || prefix + std::strlen(streamName) + 1 > sizeof(stream)) {
        using FreeResourceFn = void (__thiscall*)(void*, void**);
        reinterpret_cast<FreeResourceFn>(0x004340B0)(nullptr, &resource);
        loading = false; return false;
    }
    std::memcpy(stream, genericStream, prefix);
    std::memcpy(stream + prefix, streamName, std::strlen(streamName) + 1);
    bankId = reinterpret_cast<BankLoadFn>(0x00727464)(resource,
        stream, 0, reinterpret_cast<void*>(0x00441FA0));
    if (bankId < 0) {
        using FreeResourceFn = void (__thiscall*)(void*, void**);
        reinterpret_cast<FreeResourceFn>(0x004340B0)(nullptr, &resource);
        loading = false;
        Log("[EnhancedAudio] TEAM TEST native bank registration failed.\r\n");
        return false;
    }
    genericBankId = generic;
    void* after[16] = {};
    unsigned afterCount = 0, added = 0;
    if (GetListeners(after, afterCount)) {
        for (unsigned i = 0; i < afterCount; ++i) {
            bool existed = false;
            for (unsigned j = 0; j < beforeCount; ++j)
                if (after[i] == before[j]) existed = true;
            if (!existed) { listener = after[i]; ++added; }
        }
    }
    if (added != 1) {
        Unload(); loading = false;
        Log("[EnhancedAudio] TEAM TEST could not isolate exactly one new chant listener; audition disabled.\r\n");
        return false;
    }
    int16_t limit = -1;
    if (!ReadRouteField06(listener, 0x1E, limit) || limit != 1) {
        Unload(); loading = false;
        Log("[EnhancedAudio] TEAM bank uses an unsupported instance limit; generic requests retained.\r\n");
        return false;
    }
    for (unsigned i = 0; i < beforeCount; ++i) {
        int16_t oldLimit = -1;
        if (!ReadRouteField06(before[i], 0x1E, oldLimit) || oldLimit != 1) {
            Unload(); loading = false;
            Log("[EnhancedAudio] TEAM unsupported generic chant instance limit; generic requests retained.\r\n");
            return false;
        }
        genericListeners[i] = before[i];
    }
    genericListenerCount = beforeCount;
    std::memcpy(loadedStem, stem, std::strlen(stem) + 1);
    // Wrap all listeners, but route selected requests only to this newly registered
    // description. All normal requests bypass this team listener.
    BindTimeoutRouteObserver06(reinterpret_cast<void*>(0x00CAFA0C));
    loading = false;
    char line[180] = {};
    sprintf_s(line, sizeof(line),
        "[EnhancedAudio] TEAM loaded %s: bank=%d listener=%p genericBank=%d; exclusive request routing ready.\r\n",
        loadedStem, bankId, listener, genericBankId);
    Log(line);
    return true;
}

int __cdecl ObserveGenericLoad(void* data, const char* stream, int flags, void* callback) {
    const int result = reinterpret_cast<BankLoadFn>(0x00727464)(data, stream, flags, callback);
    if (stream && IsReadable(stream, 1)) {
        const size_t length = strnlen_s(stream, sizeof(genericStream));
        if (length < sizeof(genericStream)) {
            std::memcpy(genericStream, stream, length + 1);
            genericBankId = result;
        }
    }
    return result;
}

unsigned callbackCount = 0;
int16_t callbackInstancesBefore = -1;
int submitStatus = kUnknownDispatchStatus;

bool PrepareControls() {
    // End existing C_Chant_Music graphs through native teardown, preserving
    // game-owned handles (which may already refer to the incoming request).
    for (unsigned i = 0; i < genericListenerCount; ++i)
        RetireOccupiedChantGraph06(genericListeners[i], nullptr);
    if (listener) RetireOccupiedChantGraph06(listener, nullptr);
    return BeginControls();
}

bool EnsureHomeBank() {
    int home = -1;
    if (!ReadHomeIdentity(home)) return false;
    if (home != selectedHomeId) {
        if (!Unload()) return false;
        ResetHomeSelection();
        selectedHomeId = home;
        if (!ReadHomeStem(home, selectedHomeStem, sizeof(selectedHomeStem))) {
            homeBankStatus = -1;
            Log("[EnhancedAudio] TEAM AUTO native home-team bank name unavailable/unsafe; generic requests retained.\r\n");
            return false;
        }
        char line[160] = {};
        sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM AUTO homeNativeId=%d bankName=%s source=native-team-string-5.\r\n",
            home, selectedHomeStem);
        Log(line);
    }
    if (homeBankStatus < 0) return false;
    const bool available = Load(selectedHomeStem);
    homeBankStatus = available ? 1 : -1;
    return available;
}

void* DispatchGameplay(void* eventData, int request, uintptr_t caller) {
    const auto native = reinterpret_cast<ChantWrapperFn>(kChantWrapper06);
    if (!automaticEnabled || !enabled || handle || !eventData) return native(eventData, request);
    // Native intro/outro/timeout submissions use separate direct paths, and
    // their existing lifecycle callbacks stop this bank before dispatch.
    StopAutomatic();
    const bool teamRequest = EligibleGameplayRequest(caller) && request >= 0 && request <= 5 &&
        (caller != kDefenseChantDispatchCall06 || (gDefenseMode != 0 && (request == 1 || request == 4)));
    if (!teamRequest) return native(eventData, request);
    if (gPregameHandle || gOutro06.open ||
        InterlockedCompareExchange(&gTimeoutPhase, 0, 0) != 0 ||
        !EnsureHomeBank() || !PrepareControls()) {
        const int fallback = GenericTeamFallback06(caller, request);
        return native(eventData, fallback);
    }

    autoControlsActive = true;
    const unsigned epoch = autoEpoch;
    void* const selectedListener = listener;
    const int selectedBank = bankId;
    const void* previousPayload = expectedPayload;
    const bool previousAutomatic = expectedAutomatic;
    const unsigned previousEpoch = expectedAutoEpoch;
    expectedPayload = static_cast<uint8_t*>(eventData) + 4;
    expectedAutomatic = true;
    expectedAutoEpoch = epoch;
    callbackCount = 0;
    submitStatus = kUnknownDispatchStatus;
    // The native game owns eventData and the returned handle, as it does
    // for a generic chant. There is no second event or independent timer.
    void* result = native(eventData, request);
    expectedPayload = previousPayload;
    expectedAutomatic = previousAutomatic;
    expectedAutoEpoch = previousEpoch;
    if (epoch != autoEpoch && listener == selectedListener && bankId == selectedBank) {
        // A callback cancelled this start. Preserve a newer in-flight owner's
        // graph if reentrancy has already replaced it.
        RetireOccupiedChantGraph06(selectedListener, autoNativeEvent);
    }
    if (epoch == autoEpoch && !autoNativeEvent) {
        autoControlsActive = false;
        RestoreControls();
    }
    const unsigned sequence = ++automaticRequests;
    if (sequence <= 64) {
        char line[240] = {};
        sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM AUTO request=%u bankName=%s bank=%d caller=%08lX request07=%d status=%d callbacks=%u owner=native (not audibility proof).\r\n",
            sequence, loadedStem, bankId, static_cast<unsigned long>(caller), request, submitStatus, callbackCount);
        Log(line);
    }
    return result;
}

void Tick() {
    if (!enabled || loading || expectedPayload) return;
    if (autoControlsActive && !AutoGraphRunning()) {
        autoControlsActive = false;
        autoNativeEvent = nullptr;
        RestoreControls();
    }
    DWORD foregroundProcess = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
    const bool foreground = foregroundProcess == GetCurrentProcessId();
    const bool keyDown = auditionEnabled && foreground && (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    const bool pressed = keyDown && !keyWasDown;
    keyWasDown = keyDown;
    if (handle && ((foreground && (GetAsyncKeyState(VK_F9) & 0x8000)) ||
        GetTickCount() - startedAt >= 20000 ||
        InterlockedCompareExchange(&gTimeoutPhase, 0, 0) != 0)) Stop();
    if (!pressed || InterlockedCompareExchange(&gTimeoutPhase, 0, 0) != 0 ||
        gPregameHandle || gOutro06.open) return;
    Stop();
    if (!Load()) return;
    void* manager = nullptr;
    if (ReadRouteField06(reinterpret_cast<void*>(kNativeDittyManager06), 0, manager) && manager) {
        reinterpret_cast<StopGameManaged06Fn>(kStopGameMusic06)(manager);
        reinterpret_cast<StopGameManaged06Fn>(kStopGameExtra06)(manager);
    }
    ResetTimeoutFade06();
    Refresh07DittyVolumes06();
    if (!PrepareControls()) return;
    handle = reinterpret_cast<EventAllocate06Fn>(kEventAllocate06)(8);
    if (!handle) { RestoreControls(); return; }
    startedAt = GetTickCount();
    callbackCount = 0;
    submitStatus = kUnknownDispatchStatus;
    expectedPayload = static_cast<uint8_t*>(handle) + 4;
    InterlockedExchange(&active, 1);
    // This request is interpreted by Seattle's own module graph. It is not
    // a claim that request 0 addresses physical sample 0.
    reinterpret_cast<void* (__thiscall*)(void*, int)>(kChantWrapper06)(handle, 0);
    expectedPayload = nullptr;
    char line[200] = {};
    sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM TEST Seattle request: status=%d rootCallbacks=%u (sample playback still unconfirmed).\r\n",
        submitStatus, callbackCount);
    Log(line);
}
} // namespace team_sound_test06

bool FilterTeamSoundTest06(void* payload, void* description) {
    using namespace team_sound_test06;
    if (!listener) return false;
    const bool audition = expectedPayload && expectedPayload == payload;
    if (description == listener) {
        if (!audition) return true;
        ++callbackCount;
        ReadRouteField06(description, 0x1C, callbackInstancesBefore);
        return false;
    }
    return audition || InterlockedCompareExchange(&active, 0, 0) != 0;
}
void NoteTeamSoundSubmit06(void* payload, int status) {
    if (team_sound_test06::expectedPayload && payload == team_sound_test06::expectedPayload)
        team_sound_test06::submitStatus = status;
}
void NoteTeamSoundGraph06(void* event, void* payload, void* description) {
    using namespace team_sound_test06;
    if (!expectedPayload || payload != expectedPayload || description != listener) return;
    if (expectedAutomatic && expectedAutoEpoch == autoEpoch) autoNativeEvent = event;
    int16_t instances = -1, limit = -1;
    ReadRouteField06(description, 0x1C, instances);
    ReadRouteField06(description, 0x1E, limit);
    char line[160] = {};
    sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM TEST root callback: before=%d after=%d limit=%d.\r\n", callbackInstancesBefore, instances, limit);
    Log(line);
}
bool PrepareAutomaticTeamBank06() {
    using namespace team_sound_test06;
    return automaticEnabled && enabled && !handle && !loading && !expectedPayload &&
        !gPregameHandle && !gOutro06.open &&
        InterlockedCompareExchange(&gTimeoutPhase, 0, 0) == 0 && EnsureHomeBank();
}

void* DispatchTeamGameplay06(void* eventData, int request, uintptr_t caller) {
    return team_sound_test06::DispatchGameplay(eventData, request, caller);
}
void TickTeamSoundTest06() { team_sound_test06::Tick(); }
void StopTeamSoundTest06() { team_sound_test06::Stop(); }

void TraceTeamSoundSample06(int bank, int sample) {
    if (team_sound_test06::bankId < 0 || bank != team_sound_test06::bankId) return;
    char line[160] = {};
    sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM TEST physical sample submitted bank=%d sample=%d (not audibility proof).\r\n", bank, sample);
    Log(line);
}

void InstallTeamSoundTest06() {
    using namespace team_sound_test06;
    automaticEnabled = live07features06::Read().teamChants;
    auditionEnabled = false;
    if (!automaticEnabled && !auditionEnabled) return;
    constexpr uint8_t teamString[] = {0x56,0x57,0x8B,0xF1,0x8B,0x0E,0x6A,0x01};
    if (automaticEnabled &&
        (!IsReadable(reinterpret_cast<void*>(0x004B18A0), sizeof(teamString)) ||
         std::memcmp(reinterpret_cast<void*>(0x004B18A0), teamString, sizeof(teamString)) ||
         !CheckCallsiteTarget(0x0058A4A6, kGetTeamFromSide06) ||
         !CheckCallsiteTarget(0x0058A4AC, 0x004B2140) ||
         !CheckCallsiteTarget(0x0058A4BD, 0x004B18A0) ||
         !CheckCallsiteTarget(0x004B18BC, 0x004896B0) ||
         !CheckCallsiteTarget(0x0048974A, 0x00415430))) {
        Log("[EnhancedAudio] TEAM AUTO home-team lookup signatures unverified; automatic routing disabled.\r\n");
        automaticEnabled = false;
        if (!auditionEnabled) return;
    }
    if (!gTimeoutInstanceReleaseReady06) ValidateTimeoutInstanceRelease06();
    if (!gTimeoutInstanceReleaseReady06) {
        Log("[EnhancedAudio] TEAM native graph release unavailable; disabled.\r\n"); return;
    }
    // Complete independent instruction boundaries: PUSH EBP; MOV EBP,ESP;
    // PUSH ECX; CMP byte ptr [CDF6B0],0. No relative address relocation.
    constexpr uint8_t unload[] = {0x55,0x8B,0xEC,0x51,0x80,0x3D,0xB0,0xF6,0xCD,0x00,0x00};
    constexpr uint8_t readResource[] = {0x81,0xEC,0x10,0x01,0x00,0x00,0x56};
    constexpr uint8_t releaseResource[] = {0x56,0x8B,0x74,0x24,0x08,0x8B,0x06,0x50};
    if (!IsReadable(reinterpret_cast<void*>(0x00433FE0), sizeof(readResource)) ||
        std::memcmp(reinterpret_cast<void*>(0x00433FE0), readResource, sizeof(readResource)) ||
        !IsReadable(reinterpret_cast<void*>(0x004340B0), sizeof(releaseResource)) ||
        std::memcmp(reinterpret_cast<void*>(0x004340B0), releaseResource, sizeof(releaseResource))) return;
    constexpr uint8_t registry[] = {0x53,0x56,0x8B,0x74,0x24,0x0C,0x0F,0xB7,0x46,0x0A};
    if (!CheckCallsiteTarget(0x00442215, 0x007219D0) ||
        !CheckCallsiteTarget(0x00442757, 0x00721A8D) ||
        !IsReadable(reinterpret_cast<void*>(0x007219D0), sizeof(registry)) ||
        std::memcmp(reinterpret_cast<void*>(0x007219D0), registry, sizeof(registry))) {
        Log("[EnhancedAudio] TEAM TEST control registry signatures unverified; disabled.\r\n");
        return;
    }
    constexpr uintptr_t loads[] = {0x004423A9, 0x004424BD, 0x0044B0EA, 0x0044B3F2};
    for (const auto call : loads) {
        if (!CheckCallsiteTarget(call, 0x00727464)) {
            Log("[EnhancedAudio] TEAM TEST generic bank-load CALL unverified; disabled.\r\n");
            return;
        }
    }
    if (!InstallTimeoutDispatchHooks() ||
        !InstallAudioNativeEntry06({0x007288DA, unload, sizeof(unload),
            reinterpret_cast<void*>(&team_sound_test06::UnloadBank), &team_sound_test06::unloadOriginal})) {
        Log("[EnhancedAudio] TEAM TEST native lifecycle verification failed; disabled.\r\n");
        return;
    }
    constexpr uint8_t clock[] = {0xA1,0x6C,0x2C,0xCB,0x00};
    if (!gAudioClockTrampoline && !InstallAudioNativeEntry06({kGameClock06,
        clock, sizeof(clock), reinterpret_cast<void*>(&AudioClock06Thunk), &gAudioClockTrampoline})) return;
    unsigned patched = 0;
    for (const auto call : loads) {
        if (!RedirectChantCall(call, reinterpret_cast<uintptr_t>(&team_sound_test06::ObserveGenericLoad))) {
            for (unsigned i = 0; i < patched; ++i) RedirectChantCall(loads[i], 0x00727464);
            return;
        }
        ++patched;
    }
    if (!RedirectChantCall(0x00442757, reinterpret_cast<uintptr_t>(&team_sound_test06::ReleaseBaseCsi))) {
        for (const auto call : loads) RedirectChantCall(call, 0x00727464);
        return;
    }
    // Share the existing sample callback wrapper rather than overwrite it.
    if (!gTimeoutVolumeHookReady && CheckCallsiteTarget(kBankSamplePlayCall06, kBankSamplePlay06))
        RedirectChantCall(kBankSamplePlayCall06, reinterpret_cast<uintptr_t>(&TimeoutBankSamplePlay06));
    InitializeTeamPools();
    team_sound_test06::enabled = true;
    char line[240] = {};
    sprintf_s(line, sizeof(line), "[EnhancedAudio] TEAM v1.9.1 ready: automatic=%s home=native-team-string-5 native07MusicB=%u HIGH=%u lowDefense=1/4 ownership=native auditions=%s.\r\n",
        automaticEnabled ? "yes" : "no", static_cast<unsigned>(gMusicTeamB.ids.size()),
        static_cast<unsigned>(gMusicTeamHigh.ids.size()), auditionEnabled ? "F8/F9" : "off");
    Log(line);
}
