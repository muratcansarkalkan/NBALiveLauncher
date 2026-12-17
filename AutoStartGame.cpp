#include "plugin-std.h"
#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <string>
#include <fstream>
#include <sstream>
#include <intrin.h>
#include <vector>
#include <algorithm>
#include <cstdarg>
#include "AutoStartGame.h"
#include "AutoStartInternal.h"

using namespace plugin;
namespace autostartdetail {
bool g_enabled = false;

bool g_pending = false;

bool g_consumed = false;

DWORD g_feRunSeenAt = 0;

DWORD g_autoStartDelayMs = 750;

DWORD g_autoStartInitializedAt = 0;

DWORD g_titleStartupCallbackAt = 0;

TitleBranchPatch g_titleBranchPatches[8] = {};

size_t g_titleBranchPatchCount = 0;

volatile LONG g_bootAssetOverridesActive = 0;

const char* g_splashOverridePath = nullptr;

const char* g_healthOverridePath = nullptr;

volatile LONG g_splashOverrideRequests = 0;

volatile LONG g_healthOverrideRequests = 0;

bool g_bootSelectorTrace = false;

#if defined(_M_IX86)
uintptr_t g_bootOpenResolvedContinuation = 0;

bool g_bootOpenResolvedHookInstalled = false;

#endif
std::string GetMainIniPath()
    {
        char exePath[MAX_PATH] = {};

        const DWORD len =
            GetModuleFileNameA(
                nullptr,
                exePath,
                static_cast<DWORD>(sizeof(exePath)));

        if (len == 0 || len >= sizeof(exePath))
            return ".\\main.ini";

        char* lastSlash = strrchr(exePath, '\\');
        char* lastForwardSlash = strrchr(exePath, '/');

        char* cut = lastSlash;
        if (!cut || (lastForwardSlash && lastForwardSlash > cut))
            cut = lastForwardSlash;

        if (cut)
            *(cut + 1) = '\0';
        else
            exePath[0] = '\0';

        return std::string(exePath) + "main.ini";
    }

bool AssetFileExists06(const char* relativePath)
    {
        // OpenResolved accepts game-root-relative paths. Verify that these
        // files live next to the actual EXE, not an arbitrary current CWD.
        if (!relativePath)
            return false;
        const std::string iniPath = GetMainIniPath();
        const size_t suffix = sizeof("main.ini") - 1;
        if (iniPath.size() < suffix)
            return false;
        const std::string fullPath =
            iniPath.substr(0, iniPath.size() - suffix) + relativePath;
        const DWORD attributes = GetFileAttributesA(fullPath.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES &&
               (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    }

const char* ChooseBootOverride06(
        const char* nativeName,
        const char* shortName)
    {
        if (AssetFileExists06(nativeName))
            return nativeName;
        if (AssetFileExists06(shortName))
            return shortName;
        return nullptr;
    }

bool IsLive06()
    {
        return FM::GetEntryPoint() == kLive06EntryPoint &&
               patch::GetFloat(kLive06AspectMarker) == kStockAspectMarker;
    }

int ReadFEState(void* feSystem)
    {
        if (!feSystem)
            return -1;

        return *reinterpret_cast<int*>(
            static_cast<std::uint8_t*>(feSystem) + 0x0C);
    }

int ReadGDState(void* feSystem)
    {
        if (!feSystem)
            return -1;

        return *reinterpret_cast<int*>(
            static_cast<std::uint8_t*>(feSystem) + 0x10);
    }

const char* BaseNameOfPath(const char* path)
    {
        if (!path)
            return "";

        const char* base = path;

        for (const char* p = path; *p; ++p)
        {
            if (*p == '\\' || *p == '/')
                base = p + 1;
        }

        return base;
    }

#if defined(_M_IX86)
void __cdecl RedirectBootPackageAtOpen(uintptr_t* entryStack)
    {
        if (!entryStack)
            return;

        // Optional legacy boot selector tracer. Do not change its results:
        // these refer to the original filename before any substitution.
        __try
        {
            TraceBootSelectorRequest(
                reinterpret_cast<const char*>(entryStack[2]),
                entryStack);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }

        if (InterlockedCompareExchange(&g_bootAssetOverridesActive, 0, 0) == 0)
            return;

        // Live 06 OpenResolved entry stack:
        // [0] return address; [1] internal type; [2] filename;
        // [3] flags; [4] context.
        // Never mutate filename storage: only replace the stack argument with
        // a pointer to a permanent, read-only relative path string.
        __try
        {
            const char* requestedPath =
                reinterpret_cast<const char*>(entryStack[2]);
            if (!requestedPath)
                return;

            const char* baseName = BaseNameOfPath(requestedPath);
            const char* overridePath = nullptr;
            volatile LONG* count = nullptr;

            if (_stricmp(baseName, kBootSplashPackage) == 0)
            {
                overridePath = g_splashOverridePath;
                count = &g_splashOverrideRequests;
            }
            else if (_stricmp(baseName, kBootHealthPackage) == 0)
            {
                overridePath = g_healthOverridePath;
                count = &g_healthOverrideRequests;
            }

            if (!overridePath)
                return; // Missing override = original game file.

            entryStack[2] = reinterpret_cast<uintptr_t>(overridePath);
            const LONG requestNumber = InterlockedIncrement(count);
            if (requestNumber <= 4)
            {
                Log("[AutoStart06] Boot asset override #%ld: '%s' -> '%s'\n",
                    requestNumber, requestedPath, overridePath);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            // Invalid pointers should never prevent normal file loading.
        }
    }

__declspec(naked) void BootOpenResolvedHook06()
    {
        __asm
        {
            pushfd
            pushad

            // Entry ESP before pushfd/pushad is 36 bytes above us.
            lea     eax, [esp + 36]
            push    eax
            call    RedirectBootPackageAtOpen
            add     esp, 4

            popad
            popfd
            jmp     dword ptr [g_bootOpenResolvedContinuation]
        }
    }

bool InstallBootOpenResolvedHook06()
    {
        if (g_bootOpenResolvedHookInstalled)
            return true;

        constexpr size_t patchLength = 9;

        unsigned char* target =
            reinterpret_cast<unsigned char*>(
                kOpenResolved06);

        __try
        {
            // If CustomPaths/DebugConsole already owns the entry, chain to it.
            if (target[0] == 0xE9)
            {
                const int32_t displacement =
                    *reinterpret_cast<const int32_t*>(
                        target + 1);

                g_bootOpenResolvedContinuation =
                    kOpenResolved06 +
                    5 +
                    displacement;

                Log(
                    "[AutoStart06] Boot OpenResolved hook chaining "
                    "existing JMP destination=%08X.\\n",
                    static_cast<unsigned int>(
                        g_bootOpenResolvedContinuation));
            }
            else
            {
                // Stock NBA Live 06 prologue:
                //
                // 006DC8F9  55
                // 006DC8FA  8B EC
                // 006DC8FC  81 EC 08 01 00 00
                const unsigned char expected[patchLength] =
                {
                    0x55,
                    0x8B, 0xEC,
                    0x81, 0xEC, 0x08, 0x01, 0x00, 0x00
                };

                if (std::memcmp(
                        target,
                        expected,
                        patchLength) != 0)
                {
                    Log(
                        "[AutoStart06] Boot OpenResolved hook validation "
                        "failed at %08X.\\n",
                        kOpenResolved06);
                    return false;
                }

                unsigned char* trampoline =
                    reinterpret_cast<unsigned char*>(
                        VirtualAlloc(
                            nullptr,
                            32,
                            MEM_COMMIT | MEM_RESERVE,
                            PAGE_EXECUTE_READWRITE));

                if (!trampoline)
                    return false;

                std::memcpy(
                    trampoline,
                    target,
                    patchLength);

                trampoline[patchLength] = 0xE9;

                *reinterpret_cast<int32_t*>(
                    trampoline +
                    patchLength +
                    1) =
                    static_cast<int32_t>(
                        (kOpenResolved06 + patchLength) -
                        reinterpret_cast<uintptr_t>(
                            trampoline +
                            patchLength +
                            5));

                g_bootOpenResolvedContinuation =
                    reinterpret_cast<uintptr_t>(
                        trampoline);
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }

        DWORD oldProtect = 0;

        if (!VirtualProtect(
                target,
                patchLength,
                PAGE_EXECUTE_READWRITE,
                &oldProtect))
        {
            return false;
        }

        target[0] = 0xE9;

        *reinterpret_cast<int32_t*>(
            target + 1) =
            static_cast<int32_t>(
                reinterpret_cast<uintptr_t>(
                    &BootOpenResolvedHook06) -
                (kOpenResolved06 + 5));

        for (size_t i = 5; i < patchLength; ++i)
            target[i] = 0x90;

        DWORD ignored = 0;

        VirtualProtect(
            target,
            patchLength,
            oldProtect,
            &ignored);

        FlushInstructionCache(
            GetCurrentProcess(),
            target,
            patchLength);

        g_bootOpenResolvedHookInstalled = true;

        Log(
            "[AutoStart06] Selective autostart asset override hook "
            "installed at %08X.\n",
            kOpenResolved06);

        return true;
    }

#endif
#if defined(_M_IX86)
#else
bool InstallBootOpenResolvedHook06()
    {
        return false;
    }

#endif
bool IsReadableCommittedProtection(DWORD protect)
    {
        if (protect & (PAGE_GUARD | PAGE_NOACCESS))
            return false;

        const DWORD baseProtect = protect & 0xFF;

        return baseProtect == PAGE_READONLY ||
               baseProtect == PAGE_READWRITE ||
               baseProtect == PAGE_WRITECOPY ||
               baseProtect == PAGE_EXECUTE ||
               baseProtect == PAGE_EXECUTE_READ ||
               baseProtect == PAGE_EXECUTE_READWRITE ||
               baseProtect == PAGE_EXECUTE_WRITECOPY;
    }

bool ReadRuntimeByte(
        const unsigned char* address,
        unsigned char& value)
    {
        if (!address)
            return false;

        SIZE_T bytesRead = 0;

        return ReadProcessMemory(
                   GetCurrentProcess(),
                   address,
                   &value,
                   sizeof(value),
                   &bytesRead) != FALSE &&
               bytesRead == sizeof(value);
    }

bool WriteRuntimeByte(
        unsigned char* address,
        unsigned char value)
    {
        if (!address)
            return false;

        MEMORY_BASIC_INFORMATION mbi = {};

        if (!VirtualQuery(address, &mbi, sizeof(mbi)) ||
            mbi.State != MEM_COMMIT ||
            !IsReadableCommittedProtection(mbi.Protect))
        {
            return false;
        }

        DWORD oldProtect = 0;

        if (!VirtualProtect(
                address,
                sizeof(value),
                PAGE_EXECUTE_READWRITE,
                &oldProtect))
        {
            return false;
        }

        SIZE_T bytesWritten = 0;

        const BOOL writeOk =
            WriteProcessMemory(
                GetCurrentProcess(),
                address,
                &value,
                sizeof(value),
                &bytesWritten);

        if (writeOk && bytesWritten == sizeof(value))
        {
            FlushInstructionCache(
                GetCurrentProcess(),
                address,
                sizeof(value));
        }

        DWORD ignored = 0;

        // If the allocation changed underneath us, restoring protection can
        // legitimately fail. Do not dereference the address in that case.
        VirtualProtect(
            address,
            sizeof(value),
            oldProtect,
            &ignored);

        return writeOk != FALSE &&
               bytesWritten == sizeof(value);
    }

void RestoreTitleMainMenuBranch()
    {
        if (!g_titleBranchPatchCount)
            return;

        size_t restored = 0;

        for (size_t i = 0; i < g_titleBranchPatchCount; ++i)
        {
            TitleBranchPatch& patchInfo = g_titleBranchPatches[i];

            if (!patchInfo.operand)
                continue;

            unsigned char current = 0;

            if (ReadRuntimeByte(
                    patchInfo.operand,
                    current) &&
                current == kTitleBranchSkipMainMenuOffset &&
                WriteRuntimeByte(
                    patchInfo.operand,
                    patchInfo.original))
            {
                ++restored;
            }

            patchInfo.operand = nullptr;
            patchInfo.original = 0;
        }

        Log(
            "[AutoStart06] Restored title MAIN_MENU branch patch: "
            "%u location(s).\n",
            static_cast<unsigned>(restored));

        g_titleBranchPatchCount = 0;
    }

bool PatchLiveTitleMainMenuBranch()
    {
        if (g_titleBranchPatchCount)
            return true;

        SYSTEM_INFO systemInfo = {};
        GetSystemInfo(&systemInfo);

        const uintptr_t minimum =
            reinterpret_cast<uintptr_t>(
                systemInfo.lpMinimumApplicationAddress);

        const uintptr_t maximum =
            reinterpret_cast<uintptr_t>(
                systemInfo.lpMaximumApplicationAddress);

        constexpr SIZE_T kScanChunk = 64 * 1024;
        constexpr SIZE_T kPatternSize =
            sizeof(kTitleStartupBranchPattern);
        constexpr SIZE_T kOverlap =
            kPatternSize > 0 ? kPatternSize - 1 : 0;

        std::vector<unsigned char> snapshot(
            kScanChunk + kOverlap);

        HANDLE process = GetCurrentProcess();
        uintptr_t cursor = minimum;
        size_t matches = 0;
        size_t skippedChangingRegions = 0;
        SIZE_T snapshotBytesRead = 0;
        const DWORD scanStartedAt = GetTickCount();

        while (cursor < maximum)
        {
            MEMORY_BASIC_INFORMATION mbi = {};

            if (!VirtualQuery(
                    reinterpret_cast<const void*>(cursor),
                    &mbi,
                    sizeof(mbi)))
            {
                break;
            }

            const uintptr_t regionStart =
                reinterpret_cast<uintptr_t>(mbi.BaseAddress);

            const SIZE_T regionSize =
                static_cast<SIZE_T>(mbi.RegionSize);

            uintptr_t regionEnd = regionStart;

            if (regionSize >
                static_cast<SIZE_T>(
                    static_cast<uintptr_t>(-1) - regionStart))
            {
                regionEnd = maximum;
            }
            else
            {
                regionEnd =
                    regionStart +
                    static_cast<uintptr_t>(regionSize);
            }

            if (regionEnd <= cursor)
                break;

            // IMPORTANT:
            //
            // Never compare directly against live heap memory here.
            // title.apt lives in MEM_PRIVATE storage, but unrelated private
            // allocations can be committed/freed by other game threads while
            // this callback runs.  v6 used std::memcmp(candidate, ...) on the
            // live region and could cross into a page that disappeared after
            // VirtualQuery.
            //
            // v7 snapshots each chunk through ReadProcessMemory first. If a
            // page changes, ReadProcessMemory simply fails/returns a partial
            // copy instead of raising an access violation in our ASI.
            if (mbi.State == MEM_COMMIT &&
                mbi.Type == MEM_PRIVATE &&
                IsReadableCommittedProtection(mbi.Protect) &&
                regionSize >= kPatternSize)
            {
                SIZE_T regionOffset = 0;

                while (regionOffset < regionSize)
                {
                    const SIZE_T remaining =
                        regionSize - regionOffset;

                    const SIZE_T wanted =
                        std::min<SIZE_T>(
                            remaining,
                            kScanChunk + kOverlap);

                    SIZE_T bytesRead = 0;

                    const uintptr_t readAddress =
                        regionStart +
                        static_cast<uintptr_t>(regionOffset);

                    const BOOL readOk =
                        ReadProcessMemory(
                            process,
                            reinterpret_cast<const void*>(
                                readAddress),
                            snapshot.data(),
                            wanted,
                            &bytesRead);

                    snapshotBytesRead += bytesRead;

                    // ERROR_PARTIAL_COPY is possible if another thread
                    // changes a page between VirtualQuery and this read.
                    // A returned partial prefix is still safe to inspect.
                    if (bytesRead >= kPatternSize)
                    {
                        const SIZE_T scanLimit =
                            bytesRead - kPatternSize;

                        // Fast byte prefilter: avoid calling memcmp() for
                        // every individual byte across the process heap.
                        // memchr() uses the local ReadProcessMemory snapshot,
                        // never a live (potentially changing) game pointer.
                        for (SIZE_T offset = 0; offset <= scanLimit; )
                        {
                            const unsigned char* hit =
                                static_cast<const unsigned char*>(
                                    std::memchr(
                                        snapshot.data() + offset,
                                        kTitleStartupBranchPattern[0],
                                        scanLimit + 1 - offset));

                            if (!hit)
                                break;

                            const SIZE_T candidateOffset =
                                static_cast<SIZE_T>(hit - snapshot.data());
                            offset = candidateOffset + 1;

                            if (std::memcmp(
                                    hit,
                                    kTitleStartupBranchPattern,
                                    kPatternSize) != 0)
                            {
                                continue;
                            }

                            const uintptr_t candidateAddress =
                                readAddress +
                                static_cast<uintptr_t>(candidateOffset);

                            unsigned char* operand =
                                reinterpret_cast<unsigned char*>(
                                    candidateAddress +
                                    kTitleBranchOperandOffset);

                            unsigned char currentOperand = 0;

                            if (!ReadRuntimeByte(
                                    operand,
                                    currentOperand) ||
                                currentOperand !=
                                    kTitleBranchStockOffset)
                            {
                                continue;
                            }

                            if (g_titleBranchPatchCount >=
                                (sizeof(g_titleBranchPatches) /
                                 sizeof(g_titleBranchPatches[0])))
                            {
                                break;
                            }

                            TitleBranchPatch& patchInfo =
                                g_titleBranchPatches[
                                    g_titleBranchPatchCount];

                            patchInfo.operand = operand;
                            patchInfo.original = currentOperand;

                            if (!WriteRuntimeByte(
                                    operand,
                                    kTitleBranchSkipMainMenuOffset))
                            {
                                patchInfo.operand = nullptr;
                                patchInfo.original = 0;
                                continue;
                            }

                            ++g_titleBranchPatchCount;
                            ++matches;

                            Log(
                                "[AutoStart06] Suppressed title MAIN_MENU "
                                "action at runtime stream=%p "
                                "branchOperand=%p (1C -> 25).\n",
                                reinterpret_cast<void*>(
                                    candidateAddress),
                                operand);

                            // This candidate was already handled. Skip its
                            // complete signature rather than rescanning it.
                            offset = candidateOffset + kPatternSize;
                        }
                    }

                    if (!readOk && bytesRead == 0)
                    {
                        ++skippedChangingRegions;
                        break;
                    }

                    // Advance by the non-overlap portion. The next snapshot
                    // re-reads kOverlap bytes so a signature spanning two
                    // chunks cannot be missed.
                    if (remaining <= kScanChunk)
                        break;

                    regionOffset += kScanChunk;
                }
            }

            cursor = regionEnd;
        }

        const DWORD scanDurationMs = GetTickCount() - scanStartedAt;
        Log(
            "[AutoStart06] TIMING title MAIN_MENU scan: %lu ms, "
            "snapshots=%llu bytes, matches=%u.\n",
            static_cast<unsigned long>(scanDurationMs),
            static_cast<unsigned long long>(snapshotBytesRead),
            static_cast<unsigned>(matches));

        if (!matches)
        {
            Log(
                "[AutoStart06] WARNING: live title MAIN_MENU action stream "
                "was not found. Autostart will still use the native "
                "GD_GAME_INIT handoff, but MAIN_MENU suppression was not "
                "applied. changingRegionsSkipped=%u\n",
                static_cast<unsigned>(skippedChangingRegions));

            return false;
        }

        Log(
            "[AutoStart06] Title MAIN_MENU suppression active: "
            "%u runtime copy/copies patched. "
            "changingRegionsSkipped=%u\n",
            static_cast<unsigned>(matches),
            static_cast<unsigned>(skippedChangingRegions));

        return true;
    }

void __cdecl GetStartupScreen_AutoStart(void* aptCall)
    {
        void* feSystem =
            *reinterpret_cast<void**>(kFESystemGlobal);

        const int feState = ReadFEState(feSystem);
        const int gdState = ReadGDState(feSystem);

        // title.const asks GetStartupScreen() during FE_INIT.  That is not
        // itself the "title finished" moment, so use it only to arm the
        // one-shot autostart request.  The FE_RUN update hook below performs
        // the actual transition after the title has been live for the
        // configured delay.
        if (g_enabled &&
            !g_consumed &&
            !g_pending &&
            feSystem)
        {
            g_pending = true;
            g_feRunSeenAt = 0;
            g_titleStartupCallbackAt = GetTickCount();
            Log(
                "[AutoStart06] TIMING title GetStartupScreen at +%lu ms "
                "since launcher initialization.\n",
                static_cast<unsigned long>(
                    g_titleStartupCallbackAt - g_autoStartInitializedAt));

            // End this one-shot boot override at the Title lifecycle, before
            // any later menu navigation can request the boot files again.
            if (InterlockedExchange(&g_bootAssetOverridesActive, 0) != 0)
            {
                Log("[AutoStart06] Title initialized: boot asset overrides "
                    "disabled (splash requests=%ld, health requests=%ld).\n",
                    InterlockedCompareExchange(&g_splashOverrideRequests, 0, 0),
                    InterlockedCompareExchange(&g_healthOverrideRequests, 0, 0));
            }

            Log(
                "[AutoStart06] Title GetStartupScreen observed. "
                "Autostart ARMED. FE=%d GD=%d; suppressing MAIN_MENU "
                "and waiting for FE_RUN.\n",
                feState,
                gdState);

            PatchLiveTitleMainMenuBranch();
            Log(
                "[AutoStart06] TIMING GetStartupScreen after "
                "MAIN_MENU scan: +%lu ms since callback.\n",
                static_cast<unsigned long>(
                    GetTickCount() - g_titleStartupCallbackAt));

            DumpUberState("title-arm");
        }
        else
        {
            Log(
                "[AutoStart06] GetStartupScreen: enabled=%d "
                "consumed=%d pending=%d FE=%d GD=%d\n",
                g_enabled ? 1 : 0,
                g_consumed ? 1 : 0,
                g_pending ? 1 : 0,
                feState,
                gdState);
        }

        // Preserve the stock title script result:
        // STARTUP_SCREEN_MAINMENU == 0.
        //
        // title.const will still believe its normal destination is MAIN_MENU;
        // our native FE_RUN transition is consumed before that frontend flow
        // becomes the user's next interactive screen.
        reinterpret_cast<void(__thiscall*)(void*, int)>(
            kSetAptEnumReturn)(
                aptCall,
                0);
    }

int __fastcall FESystemUpdate_AutoStart(
        void* feSystem,
        void* /*edx*/,
        int delta)
    {
        const int originalResult =
            reinterpret_cast<int(__thiscall*)(void*, int)>(
                kFESystemUpdate)(
                    feSystem,
                    delta);

        if (!g_enabled ||
            g_consumed ||
            !g_pending)
        {
            return originalResult;
        }

        const int feStateBefore =
            ReadFEState(feSystem);

        const int gdStateBefore =
            ReadGDState(feSystem);

        // Do nothing until the title/frontend has actually reached FE_RUN.
        // This is the correction from v2: GetStartupScreen() itself occurs in
        // FE_INIT on the supplied title package.
        if (feStateBefore != kStateFeRun ||
            originalResult != kGDFeRun)
        {
            return originalResult;
        }

        const DWORD now = GetTickCount();

        // AUTO_START_DELAY_MS=0 means: launch on the first safe FE_RUN
        // boundary.  The title package has already initialized by this point,
        // but we do not allow another timed FE_RUN interval in which the
        // frontend can advance toward MAIN_MENU.
        if (g_feRunSeenAt == 0)
        {
            g_feRunSeenAt = now ? now : 1;
            Log(
                "[AutoStart06] TIMING first safe FE_RUN: +%lu ms "
                "since title callback, +%lu ms since initialization.\n",
                static_cast<unsigned long>(
                    now - g_titleStartupCallbackAt),
                static_cast<unsigned long>(
                    now - g_autoStartInitializedAt));

            if (g_autoStartDelayMs != 0)
            {
                Log(
                    "[AutoStart06] Title reached FE_RUN. "
                    "Holding it on screen for %lu ms before game start.\n",
                    static_cast<unsigned long>(g_autoStartDelayMs));

                DumpUberState("title-visible");
                return originalResult;
            }

            Log(
                "[AutoStart06] Title reached FE_RUN with zero delay. "
                "Launching immediately at the first safe FE_RUN boundary.\n");
        }

        const DWORD elapsed =
            (g_autoStartDelayMs == 0)
                ? 0
                : (now - g_feRunSeenAt);

        if (g_autoStartDelayMs != 0 &&
            elapsed < g_autoStartDelayMs)
        {
            return originalResult;
        }

        g_pending = false;
        g_consumed = true;

        if (g_autoStartDelayMs == 0)
        {
            Log(
                "[AutoStart06] Zero-delay title handoff: "
                "Returning GD_GAME_INIT=14 to GameDirector WITHOUT changing "
                "FESystem state.\n");
        }
        else
        {
            Log(
                "[AutoStart06] Title display delay complete (%lu ms). "
                "Returning GD_GAME_INIT=14 to GameDirector WITHOUT changing "
                "FESystem state.\n",
                static_cast<unsigned long>(elapsed));
        }

        DumpUberState("before-gd-game-init-request");

        // The title's non-online branch has already executed by now.
        // Restore its bytecode before frontend teardown so this remains a
        // strictly one-shot runtime modification.
        RestoreTitleMainMenuBranch();

        // IMPORTANT:
        //
        // Do NOT call FESystem::SetState(STATE_GAME_INIT) here.
        //
        // Native GameDirector sequencing is:
        //
        //   GD_FE_RUN:
        //       result = FESystem::Update(...)
        //       if result != GD_FE_RUN:
        //           nextState    = result
        //           currentState = GD_FE_TERM
        //
        //   GD_FE_TERM:
        //       FESystem::SetState(STATE_FE_TERM)
        //       currentState = nextState
        //
        //   GD_GAME_INIT -> GD_GAME_SYNC_ENTRY -> GD_GAME_SYNC_ENTRY_WAIT
        //
        //   GD_GAME_SYNC_ENTRY_WAIT:
        //       native game setup (0x005F6730)
        //       -> mode-specific preparation
        //       -> FESystem::SetState(STATE_GAME_INIT)
        //       -> later STATE_GAME_RUN
        //
        // Our v3 implementation called SetState(9) here, while the frontend
        // was still live.  GameDirector then entered GD_FE_TERM and called
        // SetState(STATE_FE_TERM) on an FESystem that had already been moved
        // into GAME_INIT.  The resulting teardown hit an indirect null call.
        //
        // The APT load-game action's essential state-machine effect is the
        // return value, not an early SetState(9).
        const int feStateStill =
            ReadFEState(feSystem);

        const int gdMappedStill =
            ReadGDState(feSystem);

        Log(
            "[AutoStart06] Synthetic director request: "
            "return=14, FESystem remains FE=%d mappedGD=%d "
            "(expected FE=4 mappedGD=5).\n",
            feStateStill,
            gdMappedStill);

        return kGDGameInit;
    }

bool VerifyOriginalBytes()
    {
        // 005CBA30:
        //   8B 4C 24 04 6A 00 ...
        const unsigned char startupExpected[] =
            { 0x8B, 0x4C, 0x24, 0x04, 0x6A };

        // 005F6AAF:
        //   E8 CC 1E FA FF   call 00598980
        const unsigned char updateExpected[] =
            { 0xE8, 0xCC, 0x1E, 0xFA, 0xFF };

        if (g_enabled)
        {
            for (unsigned int i = 0;
                 i < sizeof(startupExpected);
                 ++i)
            {
                if (patch::GetUChar(kGetStartupScreen + i) !=
                    startupExpected[i])
                {
                    Log(
                        "[AutoStart06] Refusing install: "
                        "GetStartupScreen bytes differ at %08X.\n",
                        kGetStartupScreen + i);
                    return false;
                }
            }

            for (unsigned int i = 0;
                 i < sizeof(updateExpected);
                 ++i)
            {
                if (patch::GetUChar(kFEUpdateCall + i) !=
                    updateExpected[i])
                {
                    Log(
                        "[AutoStart06] Refusing install: "
                        "FE_RUN Update call bytes differ at %08X.\n",
                        kFEUpdateCall + i);
                    return false;
                }
            }

        }

        return true;
    }

}


namespace autostart08 { void Initialize(); }
namespace autostart07 { void Initialize(); }
namespace autostart05 { void Initialize(); }

void InitializeAutoStartGame()
{
    // NBA Live 2005 has a distinct entry point. All other version code remains untouched.
    if (FM::GetEntryPoint() == 0x00CD8005)
    {
        autostart05::Initialize();
        return;
    }
    // Keep existing Live 06/07/08 implementations and dispatch unchanged.
    if (FM::GetEntryPoint() == 0x0040109F &&
        patch::GetFloat(0x00C3DF84) == 1.3333334f)
    {
        autostart08::Initialize();
        return;
    }
    // Live 07 shares the entry point but has its own stock aspect marker.
    if (FM::GetEntryPoint() == 0x0040109F &&
        patch::GetFloat(0x00BBBC3C) == 1.3333334f)
    {
        autostart07::Initialize();
        return;
    }
    using namespace autostartdetail;
    if (!IsLive06())
        return;

    g_autoStartInitializedAt = GetTickCount();
    g_titleStartupCallbackAt = 0;

    const std::string iniPath = GetMainIniPath();

    char rawValue[64] = {};
    const DWORD rawLength =
        GetPrivateProfileStringA(
            "STARTUP",
            "AUTO_START_GAME",
            "<missing>",
            rawValue,
            static_cast<DWORD>(sizeof(rawValue)),
            iniPath.c_str());

    const DWORD attributes = GetFileAttributesA(iniPath.c_str());
    const bool iniExists =
        attributes != INVALID_FILE_ATTRIBUTES &&
        (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;

    const int iniValue =
        GetPrivateProfileIntA(
            "STARTUP",
            "AUTO_START_GAME",
            0,
            iniPath.c_str());

    int delayValue =
        GetPrivateProfileIntA(
            "STARTUP",
            "AUTO_START_DELAY_MS",
            750,
            iniPath.c_str());

    const int bootSelectorTraceValue =
        GetPrivateProfileIntA(
            "STARTUP",
            "BOOT_SELECTOR_TRACE",
            0,
            iniPath.c_str());

    g_bootSelectorTrace =
        bootSelectorTraceValue != 0;

    if (delayValue < 0)
        delayValue = 0;
    if (delayValue > 10000)
        delayValue = 10000;

    g_autoStartDelayMs =
        static_cast<DWORD>(delayValue);

    g_enabled = iniValue != 0;

    g_pending = false;
    g_consumed = false;
    g_feRunSeenAt = 0;
    InterlockedExchange(&g_splashOverrideRequests, 0);
    InterlockedExchange(&g_healthOverrideRequests, 0);
    g_tracedLegal = false;
    g_tracedNbaLogo = false;
    g_tracedTitle = false;

    g_splashOverridePath = g_enabled
        ? ChooseBootOverride06(kSplashAssetNative, kSplashAssetShort)
        : nullptr;
    g_healthOverridePath = g_enabled
        ? ChooseBootOverride06(kHealthAssetNative, kHealthAssetShort)
        : nullptr;
    InterlockedExchange(
        &g_bootAssetOverridesActive,
        (g_enabled && (g_splashOverridePath || g_healthOverridePath)) ? 1 : 0);

    g_titleBranchPatchCount = 0;
    std::memset(
        g_titleBranchPatches,
        0,
        sizeof(g_titleBranchPatches));

    char cwd[MAX_PATH] = {};
    GetCurrentDirectoryA(
        static_cast<DWORD>(sizeof(cwd)),
        cwd);

    Log(
        "[AutoStart06] INI path='%s' exists=%d cwd='%s' "
        "raw AUTO_START_GAME='%s' rawLen=%lu parsed=%d\n",
        iniPath.c_str(),
        iniExists ? 1 : 0,
        cwd,
        rawValue,
        static_cast<unsigned long>(rawLength),
        iniValue);

    Log(
        "[AutoStart06] Initialize: AUTO_START_GAME=%d "
        "AUTO_START_DELAY_MS=%lu "
        "ASSET_OVERRIDE=%d BOOT_SELECTOR_TRACE=%d\n",
        g_enabled ? 1 : 0,
        static_cast<unsigned long>(g_autoStartDelayMs),
        g_bootAssetOverridesActive ? 1 : 0,
        g_bootSelectorTrace ? 1 : 0);

    if (g_enabled)
    {
        Log("[AutoStart06] Asset overrides: splash='%s' health='%s'.\n",
            g_splashOverridePath ? g_splashOverridePath : "<stock>",
            g_healthOverridePath ? g_healthOverridePath : "<stock>");
        if (!g_splashOverridePath || !g_healthOverridePath)
            Log("[AutoStart06] WARNING: one or both custom boot assets are "
                "missing; missing files will use the stock package.\n");
    }

    if (!g_enabled && !g_bootSelectorTrace)
        return;

    if (!VerifyOriginalBytes())
        return;

    if (g_bootSelectorTrace)
    {
        if (!InstallBootRequestCtorTraceHook06())
        {
            Log(
                "[AutoStart06] WARNING: BOOT_SELECTOR_TRACE requested "
                "but the request-constructor hook could not be installed.\n");
        }
    }

    if (g_bootAssetOverridesActive || g_bootSelectorTrace)
    {
        if (!InstallBootOpenResolvedHook06())
        {
            InterlockedExchange(&g_bootAssetOverridesActive, 0);
            Log("[AutoStart06] ERROR: asset override hook installation failed; "
                "boot uses stock BIG files.\n");
        }
    }

    if (g_enabled)
    {
        // Preserve the already working Title -> GD_GAME_INIT=14 handoff.
        patch::RedirectJump(
            kGetStartupScreen,
            reinterpret_cast<void*>(&GetStartupScreen_AutoStart));
        patch::RedirectCall(
            kFEUpdateCall,
            reinterpret_cast<void*>(&FESystemUpdate_AutoStart));
    }

    Log(
        "[AutoStart06] Hooks installed: "
        "GetStartupScreen=%d FE_RUN_UpdateCall=%d "
        "Asset_Override=%d\n",
        g_enabled ? 1 : 0,
        g_enabled ? 1 : 0,
        g_bootAssetOverridesActive ? 1 : 0);
}


// ============================================================================
// NBA Live 08 1.0 NOCD — separate one-shot Title -> exhibition launch.
//
// The 08 boot package overrides are intentionally file-based (not an APT heap
// patch): assets/autostart/08/{screens~bootup~splash,health}.big.  Once Title
// initializes, overrides switch off, so gameplay -> normal Main Menu is stock.
// All addresses / original bytes were verified against the uploaded 08 EXE.
// ============================================================================
namespace autostart08 {
namespace {
constexpr uintptr_t kEntryPoint           = 0x0040109F;
constexpr uintptr_t kAspectMarker         = 0x00C3DF84;
constexpr float     kStockAspect          = 1.3333334f;
constexpr uintptr_t kGetStartupScreen     = 0x005CA970;
constexpr uintptr_t kAptEnumReturn        = 0x005C7540;
constexpr uintptr_t kFESystemUpdate       = 0x005960C0;
constexpr uintptr_t kInitialFEUpdateCall  = 0x00669B0E; // GD_FE_RUN=5 only
constexpr uintptr_t kOpenResolved         = 0x0082E4ED;
constexpr int kFERun = 4;
constexpr int kGDRun = 5;
constexpr int kGDGameInit = 14;

constexpr char kSplashName[] = "screens~bootup~splash.big";
constexpr char kHealthName[] = "screens~bootup~health.big";
constexpr char kSplashNative[] = "assets\\autostart\\08\\screens~bootup~splash.big";
constexpr char kHealthNative[] = "assets\\autostart\\08\\screens~bootup~health.big";
constexpr char kSplashShort[] = "assets\\autostart\\08\\splash.big";
constexpr char kHealthShort[] = "assets\\autostart\\08\\health.big";

bool g_enabled = false;
bool g_pending = false;
bool g_consumed = false;
DWORD g_delayMs = 0;
DWORD g_feRunSince = 0;
DWORD g_titleCallbackAt = 0;
DWORD g_initAt = 0;
volatile LONG g_bootOverridesActive = 0;
volatile LONG g_splashCount = 0;
volatile LONG g_healthCount = 0;
const char* g_splashPath = nullptr;
const char* g_healthPath = nullptr;

#if defined(_M_IX86)
uintptr_t g_resolverContinuation = 0;
bool g_resolverHooked = false;
#endif

struct BranchPatch {
    unsigned char* location = nullptr;
    unsigned char original = 0;
};
BranchPatch g_branchPatches[8] = {};
size_t g_patchCount = 0;

void Log(const char* format, ...)
{
    char message[768] = {};
    va_list args;
    va_start(args, format);
    vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);
    va_end(args);
    OutputDebugStringA(message);
    std::printf("%s", message);
    std::fflush(stdout);

    // The diagnostic does not depend on DebugConsole or a running GUI.
    const std::string iniPath = autostartdetail::GetMainIniPath();
    const size_t slash = iniPath.find_last_of("\\/");
    if (slash == std::string::npos)
        return;
    const std::string logsDir = iniPath.substr(0, slash + 1) + "logs";
    CreateDirectoryA(logsDir.c_str(), nullptr);
    const std::string logPath = logsDir + "\\autostart08.log";
    FILE* log = nullptr;
    if (fopen_s(&log, logPath.c_str(), "a") == 0 && log)
    {
        std::fputs(message, log);
        std::fclose(log);
    }
}

bool ExistsAtGameRoot(const char* relative)
{
    if (!relative) return false;
    const std::string ini = autostartdetail::GetMainIniPath();
    const size_t slash = ini.find_last_of("\\/");
    if (slash == std::string::npos) return false;
    const std::string fullPath = ini.substr(0, slash + 1) + relative;
    const DWORD attr = GetFileAttributesA(fullPath.c_str());
    return attr != INVALID_FILE_ATTRIBUTES &&
           (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

const char* ChoosePath(const char* native, const char* shortName)
{
    if (ExistsAtGameRoot(native)) return native;
    if (ExistsAtGameRoot(shortName)) return shortName;
    return nullptr;
}

const char* BaseName(const char* path)
{
    if (!path) return "";
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '\\' || *p == '/') name = p + 1;
    return name;
}

bool ReadByte(const unsigned char* address, unsigned char& value)
{
    SIZE_T got = 0;
    return address &&
           ReadProcessMemory(GetCurrentProcess(), address, &value, 1, &got) &&
           got == 1;
}

bool WriteByte(unsigned char* address, unsigned char value)
{
    if (!address) return false;
    DWORD old = 0;
    if (!VirtualProtect(address, 1, PAGE_EXECUTE_READWRITE, &old))
        return false;
    SIZE_T wrote = 0;
    const BOOL ok = WriteProcessMemory(
        GetCurrentProcess(), address, &value, 1, &wrote);
    if (ok && wrote == 1)
        FlushInstructionCache(GetCurrentProcess(), address, 1);
    DWORD ignored = 0;
    VirtualProtect(address, 1, old, &ignored);
    return ok != FALSE && wrote == 1;
}

// Signature verified once in title.apt at offset 0x19E99 (Live 08 BIG).
// Operand 0x1C jumps to SCREEN.MAIN_MENU/changeMainScreen;
// operand 0x25 skips those last two actions. It is restored at game start.
constexpr unsigned char kTitlePattern[] = {
    0xA2,0x1D,0x5A,0xA2,0x0D,0x3D,0xA2,0x1E,0x49,0x12,
    0x9D,0x1C,0x00,0x00,0x00,
    0xA2,0x1F,0x5A,0xB0,0x0D,0xAE,0x0E,0xAF,0x20,0x5A,
    0xAE,0x10,0xB2,0x21,0xAE,0x0E,0xAF,0x22,0x5A,
    0xAE,0x10,0xB2,0x11,0x99,0x09,0x00,0x00,0x00,
    0xAE,0x0E,0xAF,0x20,0x5A,0xAE,0x10,0xB2,0x11
};
constexpr size_t kBranchOperand = 11;

bool SafeRegion(DWORD protect)
{
    if (protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    switch (protect & 0xff)
    {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool PatchTitleMainMenu()
{
    if (g_patchCount) return true;
    SYSTEM_INFO si = {};
    GetSystemInfo(&si);
    const uintptr_t first = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t last  = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    const size_t kChunk = 64 * 1024;
    const size_t kOverlap = sizeof(kTitlePattern) - 1;
    std::vector<unsigned char> snapshot(kChunk + kOverlap);
    const DWORD start = GetTickCount();

    uintptr_t cursor = first;
    while (cursor < last && g_patchCount < 8)
    {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi)))
            break;
        const uintptr_t region = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t regionSize = static_cast<size_t>(mbi.RegionSize);
        // VirtualQuery returns the size of the current region (not guaranteed
        // stable across threads). Handle overflow and advance on every pass.
        if (!regionSize) break;
        const uintptr_t next = region + regionSize;
        if (next <= cursor || next < region) break;
        cursor = next;

        if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE ||
            !SafeRegion(mbi.Protect) || regionSize < sizeof(kTitlePattern))
            continue;

        for (size_t offset = 0; offset < regionSize; offset += kChunk)
        {
            const size_t remaining = regionSize - offset;
            const size_t wanted = std::min<size_t>(remaining, kChunk + kOverlap);
            SIZE_T got = 0;
            const uintptr_t readAddress = region + offset;
            ReadProcessMemory(GetCurrentProcess(),
                reinterpret_cast<const void*>(readAddress),
                snapshot.data(), wanted, &got);
            if (got < sizeof(kTitlePattern)) continue;

            const size_t stop = got - sizeof(kTitlePattern);
            size_t pos = 0;
            while (pos <= stop && g_patchCount < 8)
            {
                const unsigned char* hit = static_cast<const unsigned char*>(
                    std::memchr(snapshot.data() + pos, kTitlePattern[0],
                        stop - pos + 1));
                if (!hit) break;
                const size_t found = static_cast<size_t>(hit - snapshot.data());
                pos = found + 1;
                if (std::memcmp(snapshot.data() + found, kTitlePattern,
                                sizeof(kTitlePattern)) != 0)
                    continue;
                unsigned char* operand = reinterpret_cast<unsigned char*>(
                    readAddress + found + kBranchOperand);
                unsigned char current = 0;
                if (!ReadByte(operand, current) || current != 0x1c)
                    continue;
                if (!WriteByte(operand, 0x25)) continue;
                g_branchPatches[g_patchCount++] = { operand, current };
                Log("[AutoStart08] Title MAIN_MENU branch %p patched (1C -> 25).\n",
                    operand);
                pos = found + sizeof(kTitlePattern);
            }
        }
    }
    Log("[AutoStart08] Title scan %lu ms; patched %u copy/copies.\n",
        static_cast<unsigned long>(GetTickCount() - start),
        static_cast<unsigned>(g_patchCount));
    return g_patchCount != 0;
}

void RestoreTitleMainMenu()
{
    const size_t count = g_patchCount;
    unsigned restored = 0;
    for (size_t i = 0; i < count; ++i)
    {
        unsigned char current = 0;
        if (ReadByte(g_branchPatches[i].location, current) &&
            current == 0x25 &&
            WriteByte(g_branchPatches[i].location, g_branchPatches[i].original))
            ++restored;
        g_branchPatches[i] = {};
    }
    g_patchCount = 0;
    Log("[AutoStart08] Restored Title branch %u/%u.\n", restored,
        static_cast<unsigned>(count));
}

#if defined(_M_IX86)
bool CopyBootPath(const char* source, char* destination, size_t capacity)
{
    // Short SEH-protected reads avoid an overlong ReadProcessMemory request
    // crossing an unreadable page when the filename itself is valid.
    if (!source || !destination || capacity < 2) return false;
    destination[0] = '\0';
    __try
    {
        for (size_t i = 0; i + 1 < capacity; ++i)
        {
            const char ch = source[i];
            destination[i] = ch;
            if (ch == '\0') return i > 0;
            if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t')
                return false;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        destination[0] = '\0';
    }
    return false;
}

void __cdecl RedirectBootAsset(uintptr_t* entryStack)
{
    if (!entryStack || !InterlockedCompareExchange(&g_bootOverridesActive, 0, 0))
        return;
    // Same OpenResolved ABI as 06/07: [ret,type,filename,flags,context].
    // Do not edit the caller's string; replace only its filename argument.
    const char* candidate = reinterpret_cast<const char*>(entryStack[2]);
    char requested[260] = {};
    if (!CopyBootPath(candidate, requested, sizeof(requested)))
        return;
    const char* basename = BaseName(requested);
    const char* path = nullptr;
    volatile LONG* counter = nullptr;
    if (_stricmp(basename, kSplashName) == 0)
    {
        path = g_splashPath; counter = &g_splashCount;
    }
    else if (_stricmp(basename, kHealthName) == 0)
    {
        path = g_healthPath; counter = &g_healthCount;
    }
    if (!path || _stricmp(requested, path) == 0) return;
    entryStack[2] = reinterpret_cast<uintptr_t>(path);
    const LONG n = InterlockedIncrement(counter);
    if (n <= 4)
        Log("[AutoStart08] Boot asset override #%ld: '%s' -> '%s'.\n",
            n, requested, path);
}

__declspec(naked) void ResolverHook()
{
    __asm {
        pushfd
        pushad
        lea eax, [esp+36]
        push eax
        call RedirectBootAsset
        add esp, 4
        popad
        popfd
        jmp dword ptr [g_resolverContinuation]
    }
}

bool InstallResolver()
{
    if (g_resolverHooked) return true;
    unsigned char* target = reinterpret_cast<unsigned char*>(kOpenResolved);
    // StageSetup.cpp already hooks this entry before AutoStartGame.cpp.
    // Preserve its implementation by chaining its existing 5-byte JMP.
    const unsigned char stock[] = {0x55,0x8b,0xec,0x81,0xec,0x08,0x01,0x00,0x00};
    if (target[0] == 0xE9)
    {
        int32_t relative = 0;
        std::memcpy(&relative, target+1, sizeof(relative));
        g_resolverContinuation = kOpenResolved + 5 + relative;
    }
    else if (std::memcmp(target, stock, sizeof(stock)) == 0)
    {
        unsigned char* trampoline = static_cast<unsigned char*>(VirtualAlloc(
            nullptr, 32, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!trampoline) return false;
        std::memcpy(trampoline, stock, sizeof(stock));
        trampoline[sizeof(stock)] = 0xE9;
        const int32_t rel = static_cast<int32_t>(
            (kOpenResolved + sizeof(stock)) -
            reinterpret_cast<uintptr_t>(trampoline + sizeof(stock) + 5));
        std::memcpy(trampoline + sizeof(stock) + 1, &rel, sizeof(rel));
        g_resolverContinuation = reinterpret_cast<uintptr_t>(trampoline);
    }
    else
    {
        Log("[AutoStart08] ERROR: resolver bytes changed at %08X.\n",
            static_cast<unsigned>(kOpenResolved));
        return false;
    }

    DWORD old = 0;
    if (!VirtualProtect(target, sizeof(stock), PAGE_EXECUTE_READWRITE, &old))
        return false;
    target[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&ResolverHook) - (kOpenResolved + 5));
    std::memcpy(target+1, &rel, sizeof(rel));
    std::memset(target+5, 0x90, sizeof(stock)-5);
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(stock), old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(stock));
    g_resolverHooked = true;
    Log("[AutoStart08] Resolver hook at %08X chained to %08lX.\n",
        static_cast<unsigned>(kOpenResolved),
        static_cast<unsigned long>(g_resolverContinuation));
    return true;
}
#endif

void __cdecl GetStartupScreenHook(void* aptCall)
{
    if (g_enabled && !g_pending && !g_consumed)
    {
        g_titleCallbackAt = GetTickCount();
        InterlockedExchange(&g_bootOverridesActive, 0);
        // APT script calls this before performing its MAIN_MENU action.
        // Failure is safe: let the normal Title -> Main Menu path run.
        if (PatchTitleMainMenu())
        {
            g_pending = true;
            g_feRunSince = 0;
            Log("[AutoStart08] Title callback +%lu ms; armed (splash=%ld health=%ld).\n",
                static_cast<unsigned long>(g_titleCallbackAt - g_initAt),
                InterlockedCompareExchange(&g_splashCount, 0, 0),
                InterlockedCompareExchange(&g_healthCount, 0, 0));
        }
        else
        {
            Log("[AutoStart08] WARNING: Title branch not found; "
                "autostart aborted safely.\n");
        }
    }
    // Preserve EA's STARTUP_SCREEN_MAINMENU enum (0); do not force FE states.
    reinterpret_cast<void(__thiscall*)(void*, int)>(kAptEnumReturn)(aptCall, 0);
}

int __fastcall FEUpdateHook(void* fe, void*, int delta)
{
    const int result = reinterpret_cast<int(__thiscall*)(void*, int)>(
        kFESystemUpdate)(fe, delta);
    if (!g_enabled || !g_pending || g_consumed || !fe)
        return result;
    // FESystem state +0x0c, mapped director state +0x10 (validated in 08).
    const int feState = *reinterpret_cast<const int*>(
        static_cast<const unsigned char*>(fe) + 0x0c);
    if (feState != kFERun || result != kGDRun)
        return result;
    const DWORD now = GetTickCount();
    if (!g_feRunSince)
    {
        g_feRunSince = now ? now : 1;
        Log("[AutoStart08] First safe FE_RUN +%lu ms after Title callback.\n",
            static_cast<unsigned long>(now - g_titleCallbackAt));
    }
    if (now - g_feRunSince < g_delayMs) return result;
    g_pending = false;
    g_consumed = true;
    RestoreTitleMainMenu();
    Log("[AutoStart08] Returning GD_GAME_INIT=14 (FE still 4; delay %lu ms).\n",
        static_cast<unsigned long>(g_delayMs));
    // Never call FESystem::SetState(9) here: the native director executes
    // GD_FE_TERM (6) before GD_GAME_INIT (14), sync/setup, and GAME_RUN.
    return kGDGameInit;
}

bool VerifyHooks()
{
    const unsigned char startup[] = {0x8b,0x4c,0x24,0x04,0x6a,0x00};
    const unsigned char update[] = {0xe8,0xad,0xc5,0xf2,0xff};
    const bool ok =
        std::memcmp(reinterpret_cast<const void*>(kGetStartupScreen),
                    startup, sizeof(startup)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(kInitialFEUpdateCall),
                    update, sizeof(update)) == 0;
    if (!ok)
        Log("[AutoStart08] ERROR: GetStartupScreen/FE_RUN bytes not stock; "
            "no hooks installed.\n");
    return ok;
}
} // anonymous namespace

void Initialize()
{
    if (FM::GetEntryPoint() != kEntryPoint ||
        patch::GetFloat(kAspectMarker) != kStockAspect)
        return;
    const std::string ini = autostartdetail::GetMainIniPath();
    g_enabled = GetPrivateProfileIntA("STARTUP", "AUTO_START_GAME", 0,
                                     ini.c_str()) != 0;
    if (!g_enabled) return;
    int delay = GetPrivateProfileIntA("STARTUP", "AUTO_START_DELAY_MS", 0,
                                     ini.c_str());
    if (delay < 0) delay = 0;
    if (delay > 10000) delay = 10000;
    g_delayMs = static_cast<DWORD>(delay);
    g_initAt = GetTickCount();
    g_pending = false;
    g_consumed = false;
    g_patchCount = 0;
    g_splashPath = ChoosePath(kSplashNative, kSplashShort);
    g_healthPath = ChoosePath(kHealthNative, kHealthShort);
    Log("[AutoStart08] STARTUP enabled delay=%lu ms; splash='%s' health='%s'.\n",
        static_cast<unsigned long>(g_delayMs),
        g_splashPath ? g_splashPath : "<missing>",
        g_healthPath ? g_healthPath : "<missing>");
    if (!g_splashPath || !g_healthPath)
    {
        Log("[AutoStart08] ERROR: both assets/autostart/08 boot BIGs are "
            "required; using stock startup.\n");
        g_enabled = false;
        return;
    }
    if (!VerifyHooks())
    {
        g_enabled = false;
        return;
    }
#if defined(_M_IX86)
    if (!InstallResolver())
    {
        Log("[AutoStart08] ERROR: boot resolver hook failed; using stock startup.\n");
        g_enabled = false;
        return;
    }
    InterlockedExchange(&g_splashCount, 0);
    InterlockedExchange(&g_healthCount, 0);
    InterlockedExchange(&g_bootOverridesActive, 1);
    patch::RedirectJump(kGetStartupScreen,
        reinterpret_cast<void*>(&GetStartupScreenHook));
    patch::RedirectCall(kInitialFEUpdateCall,
        reinterpret_cast<void*>(&FEUpdateHook));
    Log("[AutoStart08] Hooks installed: Title=%08X FE_RUN=%08X "
        "resolver=%08X.\n", static_cast<unsigned>(kGetStartupScreen),
        static_cast<unsigned>(kInitialFEUpdateCall),
        static_cast<unsigned>(kOpenResolved));
#else
    Log("[AutoStart08] ERROR: 32-bit x86 build required.\n");
    g_enabled = false;
#endif
}
} // namespace autostart08

// ============================================================================
// NBA Live 07 (supplied EXE) — separate one-shot Title -> exhibition launch.
//
// The 07 boot package overrides are intentionally file-based (not an APT heap
// patch): assets/autostart/07/{screens~bootup~splash,health}.big.  Once Title
// initializes, overrides switch off, so gameplay -> normal Main Menu is stock.
// All addresses / original bytes were verified against the uploaded 07 EXE.
// ============================================================================
namespace autostart07 {
namespace {
constexpr uintptr_t kEntryPoint           = 0x0040109F;
constexpr uintptr_t kAspectMarker         = 0x00BBBC3C;
constexpr float     kStockAspect          = 1.3333334f;
constexpr uintptr_t kGetStartupScreen     = 0x005B2890;
constexpr uintptr_t kAptEnumReturn        = 0x005AFA80;
constexpr uintptr_t kFESystemUpdate       = 0x00583000;
constexpr uintptr_t kInitialFEUpdateCall  = 0x0064952E; // GD_FE_RUN=5 only
constexpr uintptr_t kOpenResolved         = 0x007FF4CE;
constexpr int kFERun = 4;
constexpr int kGDRun = 5;
constexpr int kGDGameInit = 14;

constexpr char kSplashName[] = "screens~bootup~splash.big";
constexpr char kHealthName[] = "screens~bootup~health.big";
constexpr char kSplashNative[] = "assets\\autostart\\07\\screens~bootup~splash.big";
constexpr char kHealthNative[] = "assets\\autostart\\07\\screens~bootup~health.big";
constexpr char kSplashShort[] = "assets\\autostart\\07\\splash.big";
constexpr char kHealthShort[] = "assets\\autostart\\07\\health.big";

bool g_enabled = false;
bool g_pending = false;
bool g_consumed = false;
DWORD g_delayMs = 0;
DWORD g_feRunSince = 0;
DWORD g_titleCallbackAt = 0;
DWORD g_initAt = 0;
volatile LONG g_bootOverridesActive = 0;
volatile LONG g_splashCount = 0;
volatile LONG g_healthCount = 0;
const char* g_splashPath = nullptr;
const char* g_healthPath = nullptr;

#if defined(_M_IX86)
uintptr_t g_resolverContinuation = 0;
bool g_resolverHooked = false;
#endif

struct BranchPatch {
    unsigned char* location = nullptr;
    unsigned char original = 0;
};
BranchPatch g_branchPatches[8] = {};
size_t g_patchCount = 0;

void Log(const char* format, ...)
{
    char message[768] = {};
    va_list args;
    va_start(args, format);
    vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);
    va_end(args);
    OutputDebugStringA(message);
    std::printf("%s", message);
    std::fflush(stdout);

    // The diagnostic does not depend on DebugConsole or a running GUI.
    const std::string iniPath = autostartdetail::GetMainIniPath();
    const size_t slash = iniPath.find_last_of("\\/");
    if (slash == std::string::npos)
        return;
    const std::string logsDir = iniPath.substr(0, slash + 1) + "logs";
    CreateDirectoryA(logsDir.c_str(), nullptr);
    const std::string logPath = logsDir + "\\autostart07.log";
    FILE* log = nullptr;
    if (fopen_s(&log, logPath.c_str(), "a") == 0 && log)
    {
        std::fputs(message, log);
        std::fclose(log);
    }
}

bool ExistsAtGameRoot(const char* relative)
{
    if (!relative) return false;
    const std::string ini = autostartdetail::GetMainIniPath();
    const size_t slash = ini.find_last_of("\\/");
    if (slash == std::string::npos) return false;
    const std::string fullPath = ini.substr(0, slash + 1) + relative;
    const DWORD attr = GetFileAttributesA(fullPath.c_str());
    return attr != INVALID_FILE_ATTRIBUTES &&
           (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

const char* ChoosePath(const char* native, const char* shortName)
{
    if (ExistsAtGameRoot(native)) return native;
    if (ExistsAtGameRoot(shortName)) return shortName;
    return nullptr;
}

const char* BaseName(const char* path)
{
    if (!path) return "";
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '\\' || *p == '/') name = p + 1;
    return name;
}

bool ReadByte(const unsigned char* address, unsigned char& value)
{
    SIZE_T got = 0;
    return address &&
           ReadProcessMemory(GetCurrentProcess(), address, &value, 1, &got) &&
           got == 1;
}

bool WriteByte(unsigned char* address, unsigned char value)
{
    if (!address) return false;
    DWORD old = 0;
    if (!VirtualProtect(address, 1, PAGE_EXECUTE_READWRITE, &old))
        return false;
    SIZE_T wrote = 0;
    const BOOL ok = WriteProcessMemory(
        GetCurrentProcess(), address, &value, 1, &wrote);
    if (ok && wrote == 1)
        FlushInstructionCache(GetCurrentProcess(), address, 1);
    DWORD ignored = 0;
    VirtualProtect(address, 1, old, &ignored);
    return ok != FALSE && wrote == 1;
}

// Signature verified once in title.apt at offset 0x2779 (Live 07 BIG).
// Operand 0x1C jumps to SCREEN.MAIN_MENU/changeMainScreen;
// operand 0x25 skips those last two actions. It is restored at game start.
constexpr unsigned char kTitlePattern[] = {
    0xA2, 0x1E, 0x5A, 0xA2, 0x0B, 0x3D, 0xA2, 0x1F, 0x49, 0x12, 0x9D, 0x1C,
    0x00, 0x00, 0x00, 0xA2, 0x20, 0x5A, 0xB0, 0x0B, 0xAE, 0x0F, 0xAF, 0x21,
    0x5A, 0xAE, 0x11, 0xB2, 0x22, 0xAE, 0x0F, 0xAF, 0x23, 0x5A, 0xAE, 0x11,
    0xB2, 0x12, 0x99, 0x09, 0x00, 0x00, 0x00, 0xAE, 0x0F, 0xAF, 0x21, 0x5A,
    0xAE, 0x11, 0xB2, 0x12
};
constexpr size_t kBranchOperand = 11;

bool SafeRegion(DWORD protect)
{
    if (protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    switch (protect & 0xff)
    {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool PatchTitleMainMenu()
{
    if (g_patchCount) return true;
    SYSTEM_INFO si = {};
    GetSystemInfo(&si);
    const uintptr_t first = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t last  = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    const size_t kChunk = 64 * 1024;
    const size_t kOverlap = sizeof(kTitlePattern) - 1;
    std::vector<unsigned char> snapshot(kChunk + kOverlap);
    const DWORD start = GetTickCount();

    uintptr_t cursor = first;
    while (cursor < last && g_patchCount < 8)
    {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi)))
            break;
        const uintptr_t region = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t regionSize = static_cast<size_t>(mbi.RegionSize);
        // VirtualQuery returns the size of the current region (not guaranteed
        // stable across threads). Handle overflow and advance on every pass.
        if (!regionSize) break;
        const uintptr_t next = region + regionSize;
        if (next <= cursor || next < region) break;
        cursor = next;

        if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE ||
            !SafeRegion(mbi.Protect) || regionSize < sizeof(kTitlePattern))
            continue;

        for (size_t offset = 0; offset < regionSize; offset += kChunk)
        {
            const size_t remaining = regionSize - offset;
            const size_t wanted = std::min<size_t>(remaining, kChunk + kOverlap);
            SIZE_T got = 0;
            const uintptr_t readAddress = region + offset;
            ReadProcessMemory(GetCurrentProcess(),
                reinterpret_cast<const void*>(readAddress),
                snapshot.data(), wanted, &got);
            if (got < sizeof(kTitlePattern)) continue;

            const size_t stop = got - sizeof(kTitlePattern);
            size_t pos = 0;
            while (pos <= stop && g_patchCount < 8)
            {
                const unsigned char* hit = static_cast<const unsigned char*>(
                    std::memchr(snapshot.data() + pos, kTitlePattern[0],
                        stop - pos + 1));
                if (!hit) break;
                const size_t found = static_cast<size_t>(hit - snapshot.data());
                pos = found + 1;
                if (std::memcmp(snapshot.data() + found, kTitlePattern,
                                sizeof(kTitlePattern)) != 0)
                    continue;
                unsigned char* operand = reinterpret_cast<unsigned char*>(
                    readAddress + found + kBranchOperand);
                unsigned char current = 0;
                if (!ReadByte(operand, current) || current != 0x1c)
                    continue;
                if (!WriteByte(operand, 0x25)) continue;
                g_branchPatches[g_patchCount++] = { operand, current };
                Log("[AutoStart07] Title MAIN_MENU branch %p patched (1C -> 25).\n",
                    operand);
                pos = found + sizeof(kTitlePattern);
            }
        }
    }
    Log("[AutoStart07] Title scan %lu ms; patched %u copy/copies.\n",
        static_cast<unsigned long>(GetTickCount() - start),
        static_cast<unsigned>(g_patchCount));
    return g_patchCount != 0;
}

void RestoreTitleMainMenu()
{
    const size_t count = g_patchCount;
    unsigned restored = 0;
    for (size_t i = 0; i < count; ++i)
    {
        unsigned char current = 0;
        if (ReadByte(g_branchPatches[i].location, current) &&
            current == 0x25 &&
            WriteByte(g_branchPatches[i].location, g_branchPatches[i].original))
            ++restored;
        g_branchPatches[i] = {};
    }
    g_patchCount = 0;
    Log("[AutoStart07] Restored Title branch %u/%u.\n", restored,
        static_cast<unsigned>(count));
}

#if defined(_M_IX86)
bool CopyBootPath(const char* source, char* destination, size_t capacity)
{
    // Short SEH-protected reads avoid an overlong ReadProcessMemory request
    // crossing an unreadable page when the filename itself is valid.
    if (!source || !destination || capacity < 2) return false;
    destination[0] = '\0';
    __try
    {
        for (size_t i = 0; i + 1 < capacity; ++i)
        {
            const char ch = source[i];
            destination[i] = ch;
            if (ch == '\0') return i > 0;
            if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t')
                return false;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        destination[0] = '\0';
    }
    return false;
}

void __cdecl RedirectBootAsset(uintptr_t* entryStack)
{
    if (!entryStack || !InterlockedCompareExchange(&g_bootOverridesActive, 0, 0))
        return;
    // Same OpenResolved ABI as 06/08: [ret,type,filename,flags,context].
    // Do not edit the caller's string; replace only its filename argument.
    const char* candidate = reinterpret_cast<const char*>(entryStack[2]);
    char requested[260] = {};
    if (!CopyBootPath(candidate, requested, sizeof(requested)))
        return;
    const char* basename = BaseName(requested);
    const char* path = nullptr;
    volatile LONG* counter = nullptr;
    if (_stricmp(basename, kSplashName) == 0)
    {
        path = g_splashPath; counter = &g_splashCount;
    }
    else if (_stricmp(basename, kHealthName) == 0)
    {
        path = g_healthPath; counter = &g_healthCount;
    }
    if (!path || _stricmp(requested, path) == 0) return;
    entryStack[2] = reinterpret_cast<uintptr_t>(path);
    const LONG n = InterlockedIncrement(counter);
    if (n <= 4)
        Log("[AutoStart07] Boot asset override #%ld: '%s' -> '%s'.\n",
            n, requested, path);
}

__declspec(naked) void ResolverHook()
{
    __asm {
        pushfd
        pushad
        lea eax, [esp+36]
        push eax
        call RedirectBootAsset
        add esp, 4
        popad
        popfd
        jmp dword ptr [g_resolverContinuation]
    }
}

bool InstallResolver()
{
    if (g_resolverHooked) return true;
    unsigned char* target = reinterpret_cast<unsigned char*>(kOpenResolved);
    // StageSetup.cpp already hooks this 07 entry before AutoStartGame.cpp.
    // Preserve its implementation by chaining its existing 5-byte JMP.
    const unsigned char stock[] = {0x55,0x8b,0xec,0x81,0xec,0x08,0x01,0x00,0x00};
    if (target[0] == 0xE9)
    {
        int32_t relative = 0;
        std::memcpy(&relative, target+1, sizeof(relative));
        g_resolverContinuation = kOpenResolved + 5 + relative;
    }
    else if (std::memcmp(target, stock, sizeof(stock)) == 0)
    {
        unsigned char* trampoline = static_cast<unsigned char*>(VirtualAlloc(
            nullptr, 32, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!trampoline) return false;
        std::memcpy(trampoline, stock, sizeof(stock));
        trampoline[sizeof(stock)] = 0xE9;
        const int32_t rel = static_cast<int32_t>(
            (kOpenResolved + sizeof(stock)) -
            reinterpret_cast<uintptr_t>(trampoline + sizeof(stock) + 5));
        std::memcpy(trampoline + sizeof(stock) + 1, &rel, sizeof(rel));
        g_resolverContinuation = reinterpret_cast<uintptr_t>(trampoline);
    }
    else
    {
        Log("[AutoStart07] ERROR: resolver bytes changed at %08X.\n",
            static_cast<unsigned>(kOpenResolved));
        return false;
    }

    DWORD old = 0;
    if (!VirtualProtect(target, sizeof(stock), PAGE_EXECUTE_READWRITE, &old))
        return false;
    target[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&ResolverHook) - (kOpenResolved + 5));
    std::memcpy(target+1, &rel, sizeof(rel));
    std::memset(target+5, 0x90, sizeof(stock)-5);
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(stock), old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(stock));
    g_resolverHooked = true;
    Log("[AutoStart07] Resolver hook at %08X chained to %08lX.\n",
        static_cast<unsigned>(kOpenResolved),
        static_cast<unsigned long>(g_resolverContinuation));
    return true;
}
#endif

void __cdecl GetStartupScreenHook(void* aptCall)
{
    if (g_enabled && !g_pending && !g_consumed)
    {
        g_titleCallbackAt = GetTickCount();
        InterlockedExchange(&g_bootOverridesActive, 0);
        // APT script calls this before performing its MAIN_MENU action.
        // Failure is safe: let the normal Title -> Main Menu path run.
        if (PatchTitleMainMenu())
        {
            g_pending = true;
            g_feRunSince = 0;
            Log("[AutoStart07] Title callback +%lu ms; armed (splash=%ld health=%ld).\n",
                static_cast<unsigned long>(g_titleCallbackAt - g_initAt),
                InterlockedCompareExchange(&g_splashCount, 0, 0),
                InterlockedCompareExchange(&g_healthCount, 0, 0));
        }
        else
        {
            Log("[AutoStart07] WARNING: Title branch not found; "
                "autostart aborted safely.\n");
        }
    }
    // Preserve EA's STARTUP_SCREEN_MAINMENU enum (0); do not force FE states.
    reinterpret_cast<void(__thiscall*)(void*, int)>(kAptEnumReturn)(aptCall, 0);
}

int __fastcall FEUpdateHook(void* fe, void*, int delta)
{
    const int result = reinterpret_cast<int(__thiscall*)(void*, int)>(
        kFESystemUpdate)(fe, delta);
    if (!g_enabled || !g_pending || g_consumed || !fe)
        return result;
    // FESystem state +0x0c, mapped director state +0x10 (validated in 07).
    const int feState = *reinterpret_cast<const int*>(
        static_cast<const unsigned char*>(fe) + 0x0c);
    if (feState != kFERun || result != kGDRun)
        return result;
    const DWORD now = GetTickCount();
    if (!g_feRunSince)
    {
        g_feRunSince = now ? now : 1;
        Log("[AutoStart07] First safe FE_RUN +%lu ms after Title callback.\n",
            static_cast<unsigned long>(now - g_titleCallbackAt));
    }
    if (now - g_feRunSince < g_delayMs) return result;
    g_pending = false;
    g_consumed = true;
    RestoreTitleMainMenu();
    Log("[AutoStart07] Returning GD_GAME_INIT=14 (FE still 4; delay %lu ms).\n",
        static_cast<unsigned long>(g_delayMs));
    // Never call FESystem::SetState(9) here: the native director executes
    // GD_FE_TERM (6) before GD_GAME_INIT (14), sync/setup, and GAME_RUN.
    return kGDGameInit;
}

bool VerifyHooks()
{
    const unsigned char startup[] = {0x8b,0x4c,0x24,0x04,0x6a,0x00};
    const unsigned char update[] = {0xe8,0xcd,0x9a,0xf3,0xff};
    const bool ok =
        std::memcmp(reinterpret_cast<const void*>(kGetStartupScreen),
                    startup, sizeof(startup)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(kInitialFEUpdateCall),
                    update, sizeof(update)) == 0;
    if (!ok)
        Log("[AutoStart07] ERROR: GetStartupScreen/FE_RUN bytes not stock; "
            "no hooks installed.\n");
    return ok;
}
} // anonymous namespace

void Initialize()
{
    if (FM::GetEntryPoint() != kEntryPoint ||
        patch::GetFloat(kAspectMarker) != kStockAspect)
        return;
    const std::string ini = autostartdetail::GetMainIniPath();
    g_enabled = GetPrivateProfileIntA("STARTUP", "AUTO_START_GAME", 0,
                                     ini.c_str()) != 0;
    if (!g_enabled) return;
    int delay = GetPrivateProfileIntA("STARTUP", "AUTO_START_DELAY_MS", 0,
                                     ini.c_str());
    if (delay < 0) delay = 0;
    if (delay > 10000) delay = 10000;
    g_delayMs = static_cast<DWORD>(delay);
    g_initAt = GetTickCount();
    g_pending = false;
    g_consumed = false;
    g_patchCount = 0;
    g_splashPath = ChoosePath(kSplashNative, kSplashShort);
    g_healthPath = ChoosePath(kHealthNative, kHealthShort);
    Log("[AutoStart07] STARTUP enabled delay=%lu ms; splash='%s' health='%s'.\n",
        static_cast<unsigned long>(g_delayMs),
        g_splashPath ? g_splashPath : "<missing>",
        g_healthPath ? g_healthPath : "<missing>");
    if (!g_splashPath || !g_healthPath)
    {
        Log("[AutoStart07] ERROR: both assets/autostart/07 boot BIGs are "
            "required; using stock startup.\n");
        g_enabled = false;
        return;
    }
    if (!VerifyHooks())
    {
        g_enabled = false;
        return;
    }
#if defined(_M_IX86)
    if (!InstallResolver())
    {
        Log("[AutoStart07] ERROR: boot resolver hook failed; using stock startup.\n");
        g_enabled = false;
        return;
    }
    InterlockedExchange(&g_splashCount, 0);
    InterlockedExchange(&g_healthCount, 0);
    InterlockedExchange(&g_bootOverridesActive, 1);
    patch::RedirectJump(kGetStartupScreen,
        reinterpret_cast<void*>(&GetStartupScreenHook));
    patch::RedirectCall(kInitialFEUpdateCall,
        reinterpret_cast<void*>(&FEUpdateHook));
    Log("[AutoStart07] Hooks installed: Title=%08X FE_RUN=%08X "
        "resolver=%08X.\n", static_cast<unsigned>(kGetStartupScreen),
        static_cast<unsigned>(kInitialFEUpdateCall),
        static_cast<unsigned>(kOpenResolved));
#else
    Log("[AutoStart07] ERROR: 32-bit x86 build required.\n");
    g_enabled = false;
#endif
}
} // namespace autostart07


// ============================================================================
// NBA Live 2005 (supplied EXE) — separate one-shot Title -> exhibition launch.
//
// The 2005 boot package overrides are intentionally file-based (not an APT heap
// patch): assets/autostart/05/{screens~bootup~splash,health}.big.  Once Title
// initializes, overrides switch off, so gameplay -> normal Main Menu is stock.
// All addresses / original bytes were verified against the uploaded 2005 EXE.
// ============================================================================
namespace autostart05 {
namespace {
constexpr uintptr_t kEntryPoint           = 0x00CD8005;
constexpr uintptr_t kGetStartupScreen     = 0x005BE770;
constexpr uintptr_t kAptEnumReturn        = 0x005BB7F0;
constexpr uintptr_t kFESystemUpdate       = 0x00592340;
constexpr uintptr_t kInitialFEUpdateCall  = 0x005DB8BE; // GD_FE_RUN=5 only
constexpr uintptr_t kOpenResolved         = 0x006C5E6D;
constexpr int kFERun = 4;
constexpr int kGDRun = 5;
constexpr int kGDGameSetup = 11;  // FE_TERM -> native game setup (11/12/13) -> GAME_INIT (14)

constexpr char kSplashName[] = "screens~bootup~splash.big";
constexpr char kHealthName[] = "screens~bootup~health.big";
constexpr char kSplashNative[] = "assets\\autostart\\05\\screens~bootup~splash.big";
constexpr char kHealthNative[] = "assets\\autostart\\05\\screens~bootup~health.big";
constexpr char kSplashShort[] = "assets\\autostart\\05\\splash.big";
constexpr char kHealthShort[] = "assets\\autostart\\05\\health.big";

bool g_enabled = false;
bool g_traceEnabled = false;
bool g_pending = false;
bool g_consumed = false;
DWORD g_delayMs = 0;
DWORD g_feRunSince = 0;
DWORD g_titleCallbackAt = 0;
DWORD g_initAt = 0;
volatile LONG g_bootOverridesActive = 0;
volatile LONG g_splashCount = 0;
volatile LONG g_healthCount = 0;
const char* g_splashPath = nullptr;
const char* g_healthPath = nullptr;

// Read-only helper for optional frontend tracing. Do not infer GameDirector
// ownership from 0x00C49F00: that address was not a valid director pointer.
bool ReadMemory(const void* src, void* dst, size_t size)
{
    SIZE_T n = 0;
    return src && dst &&
        ReadProcessMemory(GetCurrentProcess(), src, dst, size, &n) && n == size;
}

#if defined(_M_IX86)
uintptr_t g_resolverContinuation = 0;
bool g_resolverHooked = false;
#endif

struct BranchPatch {
    unsigned char* location = nullptr;
    unsigned char original = 0;
};
BranchPatch g_branchPatches[8] = {};
size_t g_patchCount = 0;

void Log(const char* format, ...)
{
    char message[768] = {};
    va_list args;
    va_start(args, format);
    vsnprintf_s(message, sizeof(message), _TRUNCATE, format, args);
    va_end(args);
    OutputDebugStringA(message);
    std::printf("%s", message);
    std::fflush(stdout);

    // The diagnostic does not depend on DebugConsole or a running GUI.
    const std::string iniPath = autostartdetail::GetMainIniPath();
    const size_t slash = iniPath.find_last_of("\\/");
    if (slash == std::string::npos)
        return;
    const std::string logsDir = iniPath.substr(0, slash + 1) + "logs";
    CreateDirectoryA(logsDir.c_str(), nullptr);
    const std::string logPath = logsDir + "\\autostart05.log";
    FILE* log = nullptr;
    if (fopen_s(&log, logPath.c_str(), "a") == 0 && log)
    {
        std::fputs(message, log);
        std::fclose(log);
    }
}

bool ExistsAtGameRoot(const char* relative)
{
    if (!relative) return false;
    const std::string ini = autostartdetail::GetMainIniPath();
    const size_t slash = ini.find_last_of("\\/");
    if (slash == std::string::npos) return false;
    const std::string fullPath = ini.substr(0, slash + 1) + relative;
    const DWORD attr = GetFileAttributesA(fullPath.c_str());
    return attr != INVALID_FILE_ATTRIBUTES &&
           (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

const char* ChoosePath(const char* native, const char* shortName)
{
    if (ExistsAtGameRoot(native)) return native;
    if (ExistsAtGameRoot(shortName)) return shortName;
    return nullptr;
}

const char* BaseName(const char* path)
{
    if (!path) return "";
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '\\' || *p == '/') name = p + 1;
    return name;
}

bool ReadByte(const unsigned char* address, unsigned char& value)
{
    SIZE_T got = 0;
    return address &&
           ReadProcessMemory(GetCurrentProcess(), address, &value, 1, &got) &&
           got == 1;
}

bool WriteByte(unsigned char* address, unsigned char value)
{
    if (!address) return false;
    DWORD old = 0;
    if (!VirtualProtect(address, 1, PAGE_EXECUTE_READWRITE, &old))
        return false;
    SIZE_T wrote = 0;
    const BOOL ok = WriteProcessMemory(
        GetCurrentProcess(), address, &value, 1, &wrote);
    if (ok && wrote == 1)
        FlushInstructionCache(GetCurrentProcess(), address, 1);
    DWORD ignored = 0;
    VirtualProtect(address, 1, old, &ignored);
    return ok != FALSE && wrote == 1;
}

// Signature verified once in title.apt at offset 0x3B15 (Live 2005 BIG).
// Operand 0x1C jumps to SCREEN.MAIN_MENU/changeMainScreen;
// operand 0x25 skips those last two actions. It is restored at game start.
constexpr unsigned char kTitlePattern[] = {
    0xA2, 0x26, 0x5A, 0xA2, 0x01, 0x3D, 0xA2, 0x27, 0x49, 0x12, 0x9D, 0x1C,
    0x00, 0x00, 0x00, 0xA2, 0x28, 0x5A, 0xB0, 0x01, 0xAE, 0x1A, 0xAF, 0x29,
    0x5A, 0xAE, 0x1C, 0xB2, 0x2A, 0xAE, 0x1A, 0xAF, 0x2B, 0x5A, 0xAE, 0x1C,
    0xB2, 0x1D, 0x99, 0x09, 0x00, 0x00, 0x00, 0xAE, 0x1A, 0xAF, 0x29, 0x5A,
    0xAE, 0x1C, 0xB2, 0x1D
};
constexpr size_t kBranchOperand = 11;

bool SafeRegion(DWORD protect)
{
    if (protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    switch (protect & 0xff)
    {
    case PAGE_READONLY:
    case PAGE_READWRITE:
    case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ:
    case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:
        return true;
    default:
        return false;
    }
}

bool PatchTitleMainMenu()
{
    if (g_patchCount) return true;
    SYSTEM_INFO si = {};
    GetSystemInfo(&si);
    const uintptr_t first = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
    const uintptr_t last  = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    const size_t kChunk = 64 * 1024;
    const size_t kOverlap = sizeof(kTitlePattern) - 1;
    std::vector<unsigned char> snapshot(kChunk + kOverlap);
    const DWORD start = GetTickCount();

    uintptr_t cursor = first;
    while (cursor < last && g_patchCount < 8)
    {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi)))
            break;
        const uintptr_t region = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        const size_t regionSize = static_cast<size_t>(mbi.RegionSize);
        // VirtualQuery returns the size of the current region (not guaranteed
        // stable across threads). Handle overflow and advance on every pass.
        if (!regionSize) break;
        const uintptr_t next = region + regionSize;
        if (next <= cursor || next < region) break;
        cursor = next;

        if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE ||
            !SafeRegion(mbi.Protect) || regionSize < sizeof(kTitlePattern))
            continue;

        for (size_t offset = 0; offset < regionSize; offset += kChunk)
        {
            const size_t remaining = regionSize - offset;
            const size_t wanted = std::min<size_t>(remaining, kChunk + kOverlap);
            SIZE_T got = 0;
            const uintptr_t readAddress = region + offset;
            ReadProcessMemory(GetCurrentProcess(),
                reinterpret_cast<const void*>(readAddress),
                snapshot.data(), wanted, &got);
            if (got < sizeof(kTitlePattern)) continue;

            const size_t stop = got - sizeof(kTitlePattern);
            size_t pos = 0;
            while (pos <= stop && g_patchCount < 8)
            {
                const unsigned char* hit = static_cast<const unsigned char*>(
                    std::memchr(snapshot.data() + pos, kTitlePattern[0],
                        stop - pos + 1));
                if (!hit) break;
                const size_t found = static_cast<size_t>(hit - snapshot.data());
                pos = found + 1;
                if (std::memcmp(snapshot.data() + found, kTitlePattern,
                                sizeof(kTitlePattern)) != 0)
                    continue;
                unsigned char* operand = reinterpret_cast<unsigned char*>(
                    readAddress + found + kBranchOperand);
                unsigned char current = 0;
                if (!ReadByte(operand, current) || current != 0x1c)
                    continue;
                if (!WriteByte(operand, 0x25)) continue;
                g_branchPatches[g_patchCount++] = { operand, current };
                Log("[AutoStart05] Title MAIN_MENU branch %p patched (1C -> 25).\n",
                    operand);
                pos = found + sizeof(kTitlePattern);
            }
        }
    }
    Log("[AutoStart05] Title scan %lu ms; patched %u copy/copies.\n",
        static_cast<unsigned long>(GetTickCount() - start),
        static_cast<unsigned>(g_patchCount));
    return g_patchCount != 0;
}

void RestoreTitleMainMenu()
{
    const size_t count = g_patchCount;
    unsigned restored = 0;
    for (size_t i = 0; i < count; ++i)
    {
        unsigned char current = 0;
        if (ReadByte(g_branchPatches[i].location, current) &&
            current == 0x25 &&
            WriteByte(g_branchPatches[i].location, g_branchPatches[i].original))
            ++restored;
        g_branchPatches[i] = {};
    }
    g_patchCount = 0;
    Log("[AutoStart05] Restored Title branch %u/%u.\n", restored,
        static_cast<unsigned>(count));
}

#if defined(_M_IX86)
bool CopyBootPath(const char* source, char* destination, size_t capacity)
{
    // Short SEH-protected reads avoid an overlong ReadProcessMemory request
    // crossing an unreadable page when the filename itself is valid.
    if (!source || !destination || capacity < 2) return false;
    destination[0] = '\0';
    __try
    {
        for (size_t i = 0; i + 1 < capacity; ++i)
        {
            const char ch = source[i];
            destination[i] = ch;
            if (ch == '\0') return i > 0;
            if (static_cast<unsigned char>(ch) < 0x20 && ch != '\t')
                return false;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        destination[0] = '\0';
    }
    return false;
}

void __cdecl RedirectBootAsset(uintptr_t* entryStack)
{
    if (!entryStack || !InterlockedCompareExchange(&g_bootOverridesActive, 0, 0))
        return;
    // Live 2005 ABI: [ret,filename,flags] (unlike 06/07/08).
    // Do not edit the caller's string; replace only its filename argument.
    const char* candidate = reinterpret_cast<const char*>(entryStack[1]);
    char requested[260] = {};
    if (!CopyBootPath(candidate, requested, sizeof(requested)))
        return;
    const char* basename = BaseName(requested);
    const char* path = nullptr;
    volatile LONG* counter = nullptr;
    if (_stricmp(basename, kSplashName) == 0)
    {
        path = g_splashPath; counter = &g_splashCount;
    }
    else if (_stricmp(basename, kHealthName) == 0)
    {
        path = g_healthPath; counter = &g_healthCount;
    }
    if (!path || _stricmp(requested, path) == 0) return;
    entryStack[1] = reinterpret_cast<uintptr_t>(path);
    const LONG n = InterlockedIncrement(counter);
    if (n <= 4)
        Log("[AutoStart05] Boot asset override #%ld: '%s' -> '%s'.\n",
            n, requested, path);
}

__declspec(naked) void ResolverHook()
{
    __asm {
        pushfd
        pushad
        lea eax, [esp+36]
        push eax
        call RedirectBootAsset
        add esp, 4
        popad
        popfd
        jmp dword ptr [g_resolverContinuation]
    }
}

bool InstallResolver()
{
    if (g_resolverHooked) return true;
    unsigned char* target = reinterpret_cast<unsigned char*>(kOpenResolved);
    // StageSetup.cpp already hooks this 07 entry before AutoStartGame.cpp.
    // Preserve its implementation by chaining its existing 5-byte JMP.
    const unsigned char stock[] = {0x55,0x8b,0xec,0x81,0xec,0x04,0x01,0x00,0x00};
    if (target[0] == 0xE9)
    {
        int32_t relative = 0;
        std::memcpy(&relative, target+1, sizeof(relative));
        g_resolverContinuation = kOpenResolved + 5 + relative;
    }
    else if (std::memcmp(target, stock, sizeof(stock)) == 0)
    {
        unsigned char* trampoline = static_cast<unsigned char*>(VirtualAlloc(
            nullptr, 32, MEM_COMMIT|MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!trampoline) return false;
        std::memcpy(trampoline, stock, sizeof(stock));
        trampoline[sizeof(stock)] = 0xE9;
        const int32_t rel = static_cast<int32_t>(
            (kOpenResolved + sizeof(stock)) -
            reinterpret_cast<uintptr_t>(trampoline + sizeof(stock) + 5));
        std::memcpy(trampoline + sizeof(stock) + 1, &rel, sizeof(rel));
        g_resolverContinuation = reinterpret_cast<uintptr_t>(trampoline);
    }
    else
    {
        Log("[AutoStart05] ERROR: resolver bytes changed at %08X.\n",
            static_cast<unsigned>(kOpenResolved));
        return false;
    }

    DWORD old = 0;
    if (!VirtualProtect(target, sizeof(stock), PAGE_EXECUTE_READWRITE, &old))
        return false;
    target[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&ResolverHook) - (kOpenResolved + 5));
    std::memcpy(target+1, &rel, sizeof(rel));
    std::memset(target+5, 0x90, sizeof(stock)-5);
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(stock), old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(stock));
    g_resolverHooked = true;
    Log("[AutoStart05] Resolver hook at %08X chained to %08lX.\n",
        static_cast<unsigned>(kOpenResolved),
        static_cast<unsigned long>(g_resolverContinuation));
    return true;
}
#endif

void __cdecl GetStartupScreenHook(void* aptCall)
{
    if (g_enabled && !g_pending && !g_consumed)
    {
        g_titleCallbackAt = GetTickCount();
        InterlockedExchange(&g_bootOverridesActive, 0);
        // Do not require an existing game-session object here: native
        // GameDirector state 11 is responsible for constructing it.
        // APT script calls this before its normal MAIN_MENU action.
        if (PatchTitleMainMenu())
        {
            g_pending = true;
            g_feRunSince = 0;
            Log("[AutoStart05] Title callback +%lu ms; armed for native state 11 "
                "(splash=%ld health=%ld).\n",
                static_cast<unsigned long>(g_titleCallbackAt - g_initAt),
                InterlockedCompareExchange(&g_splashCount, 0, 0),
                InterlockedCompareExchange(&g_healthCount, 0, 0));
        }
        else
        {
            Log("[AutoStart05] WARNING: Title branch not found; "
                "autostart aborted safely.\n");
        }
    }
    // Preserve EA's STARTUP_SCREEN_MAINMENU enum (0); do not force FE states.
    reinterpret_cast<void(__thiscall*)(void*, int)>(kAptEnumReturn)(aptCall, 0);
}

int __fastcall FEUpdateHook(void* fe, void*, int delta)
{
    const int result = reinterpret_cast<int(__thiscall*)(void*, int)>(
        kFESystemUpdate)(fe, delta);
    if (g_traceEnabled)
    {
        int feState = -1;
        if (fe)
            ReadMemory(static_cast<const unsigned char*>(fe) + 0x0c,
                       &feState, sizeof(feState));
        static bool havePrevious = false;
        static int previousFEState = -1;
        static int previousResult = -1;
        if (!havePrevious || previousFEState != feState || previousResult != result)
        {
            Log("[AutoStart05] PROBE: FE=%d nativeResult=%d.\n",
                feState, result);
            havePrevious = true;
            previousFEState = feState;
            previousResult = result;
        }
    }
    if (!g_enabled || !g_pending || g_consumed || !fe)
        return result;
    // FESystem state +0x0c, mapped director state +0x10 (verified for 2005).
    const int feState = *reinterpret_cast<const int*>(
        static_cast<const unsigned char*>(fe) + 0x0c);
    if (feState != kFERun || result != kGDRun)
        return result;
    const DWORD now = GetTickCount();
    if (!g_feRunSince)
    {
        g_feRunSince = now ? now : 1;
        Log("[AutoStart05] First safe FE_RUN +%lu ms after Title callback.\n",
            static_cast<unsigned long>(now - g_titleCallbackAt));
    }
    if (now - g_feRunSince < g_delayMs) return result;
    g_pending = false;
    g_consumed = true;
    RestoreTitleMainMenu();
    Log("[AutoStart05] Returning native GD_SETUP=11 (FE still 4; "
        "delay %lu ms; FE_TERM -> 11/12/13 -> GAME_INIT=14).\n",
        static_cast<unsigned long>(g_delayMs));
    // Unlike Live 06/07/08, Live 2005 must pass through the director's
    // game-setup state 11. Let the native director handle FE_TERM (6), then
    // states 11/12/13 and GAME_INIT (14). Never force FESystem::SetState(9).
    return kGDGameSetup;
}

bool VerifyHooks()
{
    const unsigned char startup[] = {0x8b,0x4c,0x24,0x04,0x6a,0x00};
    const unsigned char update[] = {0xe8,0x7d,0x6a,0xfb,0xff};
    const bool ok =
        std::memcmp(reinterpret_cast<const void*>(kGetStartupScreen),
                    startup, sizeof(startup)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(kInitialFEUpdateCall),
                    update, sizeof(update)) == 0;
    if (!ok)
        Log("[AutoStart05] ERROR: GetStartupScreen/FE_RUN bytes not stock; "
            "no hooks installed.\n");
    return ok;
}
} // anonymous namespace

void Initialize()
{
    if (FM::GetEntryPoint() != kEntryPoint)
        return;
    const std::string ini = autostartdetail::GetMainIniPath();
    g_enabled = GetPrivateProfileIntA("STARTUP", "AUTO_START_GAME", 0,
                                     ini.c_str()) != 0;
    g_traceEnabled = GetPrivateProfileIntA("STARTUP", "AUTOSTART05_TRACE", 0,
                                          ini.c_str()) != 0;
    if (!g_enabled && !g_traceEnabled) return;
    if (!g_enabled)
    {
        // Stock game, observation only. Keep title/boot paths untouched.
        if (!VerifyHooks()) return;
#if defined(_M_IX86)
        patch::RedirectCall(kInitialFEUpdateCall,
            reinterpret_cast<void*>(&FEUpdateHook));
        Log("[AutoStart05] PROBE-ONLY installed: stock boot and stock "
            "game-start sequence (no synthetic handoff).\n");
#else
        Log("[AutoStart05] PROBE requires Win32 x86.\n");
#endif
        return;
    }
    int delay = GetPrivateProfileIntA("STARTUP", "AUTO_START_DELAY_MS", 0,
                                     ini.c_str());
    if (delay < 0) delay = 0;
    if (delay > 10000) delay = 10000;
    g_delayMs = static_cast<DWORD>(delay);
    g_initAt = GetTickCount();
    g_pending = false;
    g_consumed = false;
    g_patchCount = 0;
    g_splashPath = ChoosePath(kSplashNative, kSplashShort);
    g_healthPath = ChoosePath(kHealthNative, kHealthShort);
    Log("[AutoStart05] STARTUP enabled delay=%lu ms; splash='%s' health='%s'.\n",
        static_cast<unsigned long>(g_delayMs),
        g_splashPath ? g_splashPath : "<missing>",
        g_healthPath ? g_healthPath : "<missing>");
    if (!g_splashPath || !g_healthPath)
    {
        Log("[AutoStart05] ERROR: both assets/autostart/2005 boot BIGs are "
            "required; using stock startup.\n");
        g_enabled = false;
        return;
    }
    if (!VerifyHooks())
    {
        g_enabled = false;
        return;
    }
#if defined(_M_IX86)
    if (!InstallResolver())
    {
        Log("[AutoStart05] ERROR: boot resolver hook failed; using stock startup.\n");
        g_enabled = false;
        return;
    }
    InterlockedExchange(&g_splashCount, 0);
    InterlockedExchange(&g_healthCount, 0);
    InterlockedExchange(&g_bootOverridesActive, 1);
    patch::RedirectJump(kGetStartupScreen,
        reinterpret_cast<void*>(&GetStartupScreenHook));
    patch::RedirectCall(kInitialFEUpdateCall,
        reinterpret_cast<void*>(&FEUpdateHook));
    Log("[AutoStart05] Hooks installed: Title=%08X FE_RUN=%08X "
        "resolver=%08X.\n", static_cast<unsigned>(kGetStartupScreen),
        static_cast<unsigned>(kInitialFEUpdateCall),
        static_cast<unsigned>(kOpenResolved));
#else
    Log("[AutoStart05] ERROR: 32-bit x86 build required.\n");
    g_enabled = false;
#endif
}
} // namespace autostart05
