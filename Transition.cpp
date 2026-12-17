// NBA Live 2005/06/07/08 -- popup-owned native transition archive and animated wipes, v0.3.
// Replace the previous Transition.cpp. Existing startup call remains:
//   namespace transition { bool Initialize(); bool Shutdown(); }
//   NBAResolution0508();
//   transition::Initialize();
// Call once, before any match/resource initialization. Win32/x86 only.
// Do not include this .cpp from another .cpp or add a second DllMain.
//
// main.ini [OVERLAY]: CUSTOM_OVERLAY_NAME=ESPN07, DISABLE_TRANSITIONS=0.
// Uses assets\popups\ESPN07\transition\xtrans.viv when present/readable.
// No custom archive: retain native default resolution. Global disable=1 hides
// transition visuals using the tested suppression patches, retaining playback.
// Optional theme transition\transition.ini: [TRANSITION] ENABLED=0 hides it
// for that popup. Defaults enabled. CUSTOM_OVERLAY=0 bypasses theme settings.
// Restart the game after changing theme/archive/config; native caches persist.
//
// Archive routing patches ONLY the 4-byte operand of the native physical-open
// function's mov esi,[CreateFileA import slot]. The operand points to a stable
// ASI-owned function pointer. Calls and calling convention are unchanged.
// EXE import slots and unrelated fopen/main.ini paths are NOT modified.
// The wrapper substitutes only read-only OPEN_EXISTING xtrans.viv requests;
// all other files pass through. Failed custom OS open retries original path.
// Already-loaded assets and malformed/incompatible archive contents cannot be
// recovered through open fallback. Use game-version-compatible native assets.
//
// Physical-open instruction VAs / original CreateFileA import slot VAs:
// 2005 006C8FF4 / 00CCED4C; 06 006DFB27 / 00D30DF8;
// 07   008026FC / 00D49E04; 08 0083171B / 00E07E04.
// Native suppression: 2005 005F14CE; 06 005FF52E;
// 07 0069151C,00687CD6,00691456,0069148D;
// 08 006B6830,006AC346,006B67A6. Tables use RVAs at image base 00400000.
// Supplied EXE hashes (identity documentation, not runtime hash checks):
// 2005 af79f88ec7c18ef18d60bbc1965f64a0237ab11385b7d1fb2cfa1abb369ea74b
// 06   4ea37d103ee80cd43d26f5680d6e345dd7be92bfa1d3fa6d31cfa8857161e9dc
// 07   2f2fcbfb1fe6ee513cddbe2c0d50e0a1ee6aa3a30db8bad4ed58e3bce1597216
// 08   54e5a6b1f41b0e45783e7ffdf97bdf9a43daa4aaef1310efa89f1bae981f3161
// Validate PE metadata, playback signatures, and physical-open instruction
// before patching. Native timing, event calls, updates and teardown continue.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <objidl.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <d3d9.h>
#include "GameSetup.h"
#include "TransitionLayout.h"
#pragma comment(lib,"gdiplus.lib")

static_assert(sizeof(void*) == 4, "Transition.cpp requires Win32/x86.");

namespace transition {
namespace {
    struct Guard {
        std::uintptr_t rva;
        const unsigned char* bytes;
        std::size_t size;
    };
    struct Edit {
        std::uintptr_t rva;
        std::size_t size;
        unsigned char original[3];
        unsigned char hidden[3];
    };
    struct Profile {
        const char* name;
        DWORD timestamp, imageSize, entryRva;
        const Guard* guards;
        std::size_t guardCount;
        const Edit* edits;
        std::size_t editCount;
        std::uintptr_t fileOpenLoadRva, fileOpenIatRva;
    };
    bool gSuppressed = false;
    constexpr std::size_t kMaxEdits = 4;

    const unsigned char kLive2005Guard0[] = {
        0x8B,0x46,0x18,0x85,0xC0,0xC6,0x46,0x1C,0x01,0x74,0x06,0xC7,
        0x00,0x01,0x00,0x00,0x00,0x8B,0x4E,0x14,0x6A,0x00,0xE8,0xB4,
        0x24,0x2B,0x00,0x8B,0x16,0x6A,0x00,0x8B,0xCE,0xFF,0x52,0x20
    };
    const unsigned char kLive2005Guard1[] = {
        0x8B,0x46,0x18,0x85,0xC0,0xC6,0x46,0x1C,0x00,0x74,0x06,0xC7,
        0x00,0x00,0x00,0x00,0x00,0x8B,0x4E,0x14,0xE8,0xF6,0xDE,0x2A,
        0x00,0x5E,0x83,0xC4,0x08
    };
    const unsigned char kLive2005Guard2[] = {
        0x8B,0x4E,0x14,0x3B,0xCA,0x74,0x1E,0x38,0x56,0x1C,0x74,0x19,
        0x8B,0x56,0x0C,0x8B,0x44,0x24,0x1C,0x52,0x50,0xE8,0x59,0xDE,
        0x2A,0x00,0x84,0xC0,0x75,0x07,0x8B,0xCE,0xE8,0xCE,0xFE,0xFF,
        0xFF
    };
    const Guard kLive2005Guards[] = {
        {0x001F14C1, kLive2005Guard0, sizeof(kLive2005Guard0)},
        {0x001F1531, kLive2005Guard1, sizeof(kLive2005Guard1)},
        {0x001F15FD, kLive2005Guard2, sizeof(kLive2005Guard2)},
    };
    const Edit kLive2005Edits[] = {
        {0x001F14CE, 1, {0x01}, {0x00}},
    };

    const unsigned char kLive06Guard0[] = {
        0x8B,0x46,0x18,0x85,0xC0,0xC6,0x46,0x1C,0x01,0x74,0x06,0xC7,
        0x00,0x01,0x00,0x00,0x00,0x8B,0x4E,0x14,0x6A,0x00,0xE8,0x74,
        0x0C,0x2E,0x00,0x8B,0x16,0x6A,0x00,0x8B,0xCE,0xFF,0x52,0x20
    };
    const unsigned char kLive06Guard1[] = {
        0x8B,0x46,0x18,0x85,0xC0,0xC6,0x46,0x1C,0x00,0x74,0x06,0xC7,
        0x00,0x00,0x00,0x00,0x00,0x8B,0x4E,0x14,0xE8,0x46,0xCD,0x2D,
        0x00,0x5E,0x83,0xC4,0x08
    };
    const unsigned char kLive06Guard2[] = {
        0x8B,0x4E,0x14,0x3B,0xCA,0x74,0x1E,0x38,0x56,0x1C,0x74,0x19,
        0x8B,0x56,0x0C,0x8B,0x44,0x24,0x28,0x52,0x50,0xE8,0xCC,0xC5,
        0x2C,0x00,0x84,0xC0,0x75,0x07,0x8B,0xCE,0xE8,0xF1,0xF7,0xFE,
        0xFF
    };
    const Guard kLive06Guards[] = {
        {0x001FF521, kLive06Guard0, sizeof(kLive06Guard0)},
        {0x001FF591, kLive06Guard1, sizeof(kLive06Guard1)},
        {0x0020FD3A, kLive06Guard2, sizeof(kLive06Guard2)},
    };
    const Edit kLive06Edits[] = {
        {0x001FF52E, 1, {0x01}, {0x00}},
    };

    const unsigned char kLive07Guard0[] = {
        0x8B,0x8E,0xF0,0x08,0x00,0x00,0x6A,0x00,0xC6,0x46,0x01,0x01,
        0xE8,0x5B,0xB0,0x32,0x00,0x6A,0x00,0x8B,0xCE,0xE8,0x52,0x68,
        0xFF,0xFF,0x80,0x3E,0x01,0x74,0x0C,0xC6,0x06,0x01,0x8B,0xB6,
        0xE8,0x08,0x00,0x00,0x80,0x0E,0x01,0x5E,0x83,0xC4,0x08,0xC3
    };
    const unsigned char kLive07Guard1[] = {
        0x8B,0x8E,0xF0,0x08,0x00,0x00,0xC6,0x46,0x01,0x00,0xE8,0x8D,
        0x03,0x33,0x00,0x80,0x3E,0x00,0x74,0x0C,0xC6,0x06,0x00,0x8B,
        0xB6,0xE8,0x08,0x00,0x00,0x80,0x26,0xFE,0x5E,0x83,0xC4,0x08,
        0xC3
    };
    const unsigned char kLive07Guard2[] = {
        0x8B,0x8E,0xF0,0x08,0x00,0x00,0x3B,0xC8,0x74,0x21,0x38,0x46,
        0x01,0x74,0x1C,0x8B,0x54,0x24,0x24,0x8D,0x86,0x60,0x01,0x00,
        0x00,0x50,0x52,0xE8,0x92,0x02,0x33,0x00,0x84,0xC0,0x75,0x07,
        0x8B,0xCE,0xE8,0x77,0xFE,0xFF,0xFF,0x5E,0x83,0xC4,0x1C,0xC2,
        0x04
    };
    const unsigned char kLive07Guard3[] = {
        0x8A,0x44,0x24,0x04,0x38,0x01,0x74,0x19,0x88,0x01,0x8B,0x89,
        0xE8,0x08,0x00,0x00,0x84,0xC0,0x8A,0x01,0x74,0x07,0x0C,0x01,
        0x88,0x01,0xC2,0x04,0x00,0x24,0xFE,0x88,0x01,0xC2,0x04,0x00
    };
    const unsigned char kLive07Guard4[] = {
        0x8A,0x44,0x24,0x04,0x38,0x01,0x74,0x19,0x88,0x01,0x8B,0x89,
        0xE8,0x08,0x00,0x00,0x84,0xC0,0x8A,0x01,0x74,0x07,0x0C,0x01,
        0x88,0x01,0xC2,0x04,0x00,0x24,0xFE,0x88,0x01,0xC2,0x04,0x00
    };
    const unsigned char kLive07Guard5[] = {
        0x8A,0x44,0x24,0x04,0x8A,0x11,0x84,0xC0,0x0F,0x94,0xC0,0x3A,
        0xD0,0x74,0x19,0x88,0x01,0x8B,0x89,0xE8,0x08,0x00,0x00,0x84,
        0xC0,0x8A,0x01,0x74,0x07,0x0C,0x01,0x88,0x01,0xC2,0x04,0x00,
        0x24,0xFE,0x88,0x01,0xC2,0x04,0x00
    };
    const unsigned char kLive07Guard6[] = {
        0x8B,0x0F,0x83,0xC4,0x40,0x51,0x8B,0xCB,0xE8,0x87,0xD8,0x33,
        0x00,0x80,0x3E,0x00,0x74,0x08,0x8B,0x3F,0xC6,0x06,0x00,0x80,
        0x27,0xFE,0x5F,0x5E,0x5D,0x5B,0x59,0xC3
    };
    const Guard kLive07Guards[] = {
        {0x002914F4, kLive07Guard0, sizeof(kLive07Guard0)},
        {0x00287D34, kLive07Guard1, sizeof(kLive07Guard1)},
        {0x00287E4E, kLive07Guard2, sizeof(kLive07Guard2)},
        {0x00287CC0, kLive07Guard3, sizeof(kLive07Guard3)},
        {0x00291440, kLive07Guard4, sizeof(kLive07Guard4)},
        {0x00291470, kLive07Guard5, sizeof(kLive07Guard5)},
        {0x0029478C, kLive07Guard6, sizeof(kLive07Guard6)},
    };
    const Edit kLive07Edits[] = {
        {0x0029151C, 3, {0x80,0x0E,0x01}, {0x80,0x26,0xFE}},
        {0x00287CD6, 2, {0x0C,0x01}, {0x24,0xFE}},
        {0x00291456, 2, {0x0C,0x01}, {0x24,0xFE}},
        {0x0029148D, 2, {0x0C,0x01}, {0x24,0xFE}},
    };

    const unsigned char kLive08Guard0[] = {
        0x8B,0x8E,0x30,0x0B,0x00,0x00,0x6A,0x00,0xC6,0x46,0x01,0x01,
        0xE8,0xE7,0xEB,0x33,0x00,0x6A,0x00,0x8B,0xCE,0xE8,0x8E,0x5B,
        0xFF,0xFF,0x80,0x3E,0x01,0x74,0x0C,0xC6,0x06,0x01,0x8B,0xB6,
        0x28,0x0B,0x00,0x00,0x80,0x0E,0x01,0x5F,0x5E,0xC2,0x04,0x00
    };
    const unsigned char kLive08Guard1[] = {
        0x8B,0x8E,0x30,0x0B,0x00,0x00,0xC6,0x46,0x01,0x00,0xE8,0xDC,
        0x4A,0x34,0x00,0x80,0x3E,0x00,0x74,0x0C,0xC6,0x06,0x00,0x8B,
        0xB6,0x28,0x0B,0x00,0x00,0x80,0x26,0xFE,0x5E,0xC3
    };
    const unsigned char kLive08Guard2[] = {
        0x8B,0x8E,0x30,0x0B,0x00,0x00,0x3B,0xC8,0x74,0x21,0x38,0x46,
        0x01,0x74,0x1C,0x8B,0x54,0x24,0x24,0x8D,0x86,0xA0,0x03,0x00,
        0x00,0x50,0x52,0xE8,0xE2,0x49,0x34,0x00,0x84,0xC0,0x75,0x07,
        0x8B,0xCE,0xE8,0x97,0xFE,0xFF,0xFF,0x5E,0x83,0xC4,0x1C,0xC2,
        0x04
    };
    const unsigned char kLive08Guard3[] = {
        0x8A,0x44,0x24,0x04,0x38,0x01,0x74,0x19,0x88,0x01,0x8B,0x89,
        0x28,0x0B,0x00,0x00,0x84,0xC0,0x8A,0x01,0x74,0x07,0x0C,0x01,
        0x88,0x01,0xC2,0x04,0x00,0x24,0xFE,0x88,0x01,0xC2,0x04,0x00
    };
    const unsigned char kLive08Guard4[] = {
        0x8A,0x44,0x24,0x04,0x38,0x01,0x74,0x19,0x88,0x01,0x8B,0x89,
        0x28,0x0B,0x00,0x00,0x84,0xC0,0x8A,0x01,0x74,0x07,0x0C,0x01,
        0x88,0x01,0xC2,0x04,0x00,0x24,0xFE,0x88,0x01,0xC2,0x04,0x00
    };
    const unsigned char kLive08Guard5[] = {
        0x8B,0x17,0x83,0xC4,0x40,0x52,0x8B,0xCB,0xE8,0x55,0x14,0x35,
        0x00,0x80,0x3E,0x00,0x74,0x08,0x8B,0x3F,0xC6,0x06,0x00,0x80,
        0x27,0xFE,0x5F,0x5E,0x5D,0x5B,0x59,0xC3
    };
    const Guard kLive08Guards[] = {
        {0x002B6808, kLive08Guard0, sizeof(kLive08Guard0)},
        {0x002AC385, kLive08Guard1, sizeof(kLive08Guard1)},
        {0x002AC49E, kLive08Guard2, sizeof(kLive08Guard2)},
        {0x002AC330, kLive08Guard3, sizeof(kLive08Guard3)},
        {0x002B6790, kLive08Guard4, sizeof(kLive08Guard4)},
        {0x002B9F2E, kLive08Guard5, sizeof(kLive08Guard5)},
    };
    const Edit kLive08Edits[] = {
        {0x002B6830, 3, {0x80,0x0E,0x01}, {0x80,0x26,0xFE}},
        {0x002AC346, 2, {0x0C,0x01}, {0x24,0xFE}},
        {0x002B67A6, 2, {0x0C,0x01}, {0x24,0xFE}},
    };

    const Profile kProfiles[] = {
        {"Live2005", 0x4169BF90, 0x008DF000, 0x008D8005,
         kLive2005Guards, sizeof(kLive2005Guards)/sizeof(Guard),
         kLive2005Edits, sizeof(kLive2005Edits)/sizeof(Edit),
         0x002C8FF4, 0x008CED4C},
        {"Live06", 0x4301389F, 0x00946000, 0x0000109F,
         kLive06Guards, sizeof(kLive06Guards)/sizeof(Guard),
         kLive06Edits, sizeof(kLive06Edits)/sizeof(Edit),
         0x002DFB27, 0x00930DF8},
        {"Live07", 0x562B029A, 0x00959000, 0x0000109F,
         kLive07Guards, sizeof(kLive07Guards)/sizeof(Guard),
         kLive07Edits, sizeof(kLive07Edits)/sizeof(Edit),
         0x004026FC, 0x00949E04},
        {"Live08", 0x46C628FE, 0x00A48000, 0x0000109F,
         kLive08Guards, sizeof(kLive08Guards)/sizeof(Guard),
         kLive08Edits, sizeof(kLive08Edits)/sizeof(Edit),
         0x0043171B, 0x00A07E04},
    };

    void Log(const char* message) { OutputDebugStringA(message); }

    bool Matches(unsigned char* base, const Profile& profile)
    {
        for (std::size_t g = 0; g < profile.guardCount; ++g) {
            const Guard& guard = profile.guards[g];
            if (guard.rva >= profile.imageSize ||
                guard.size > profile.imageSize - guard.rva) return false;
            for (std::size_t b = 0; b < guard.size; ++b) {
                unsigned char expected = guard.bytes[b];
                if (gSuppressed) {
                    for (std::size_t e = 0; e < profile.editCount; ++e) {
                        const Edit& edit = profile.edits[e];
                        const std::uintptr_t rva = guard.rva + b;
                        if (rva >= edit.rva && rva - edit.rva < edit.size)
                            expected = edit.hidden[rva - edit.rva];
                    }
                }
                if (base[guard.rva + b] != expected) return false;
            }
        }
        return true;
    }

    const Profile* Detect(unsigned char*& base)
    {
        base = reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        if (!base) return nullptr;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
            dos->e_lfanew > 0x100000) return nullptr;
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE ||
            nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC)
            return nullptr;
        for (const Profile& profile : kProfiles) {
            if (nt->FileHeader.TimeDateStamp == profile.timestamp &&
                nt->OptionalHeader.SizeOfImage == profile.imageSize &&
                nt->OptionalHeader.AddressOfEntryPoint == profile.entryRva &&
                profile.editCount <= kMaxEdits && Matches(base, profile))
                return &profile;
        }
        return nullptr;
    }

    bool RestoreProtection(unsigned char* base, const Profile& profile,
                           const DWORD* previous, std::size_t count)
    {
        bool ok = true;
        // Reverse order also handles multiple edits on the same code page.
        while (count != 0) {
            --count;
            DWORD ignored = 0;
            const Edit& edit = profile.edits[count];
            if (!VirtualProtect(base + edit.rva, edit.size, previous[count], &ignored))
                ok = false;
        }
        return ok;
    }
} // namespace

bool SetNativeSuppressed(bool suppress)
{
    unsigned char* base = nullptr;
    const Profile* profile = Detect(base);
    if (!profile) {
        Log("[Transition] Refused: unsupported EXE or transition code modified.\n");
        return false;
    }
    if (gSuppressed == suppress) return true;

    DWORD previous[kMaxEdits] = {};
    std::size_t writable = 0;
    // Obtain access for ALL edits before modifying any executable bytes.
    for (; writable < profile->editCount; ++writable) {
        const Edit& edit = profile->edits[writable];
        if (!VirtualProtect(base + edit.rva, edit.size, PAGE_EXECUTE_READWRITE,
                            &previous[writable])) {
            const bool restored = RestoreProtection(base, *profile, previous, writable);
            Log("[Transition] Failed to obtain write access; no code bytes changed.\n");
            if (!restored) Log("[Transition] Could not restore all page protections.\n");
            return false;
        }
    }
    for (std::size_t i = 0; i < profile->editCount; ++i) {
        const Edit& edit = profile->edits[i];
        std::memcpy(base + edit.rva, suppress ? edit.hidden : edit.original, edit.size);
    }
    gSuppressed = suppress; // Track actual writes even if housekeeping fails.
    bool flushed = true;
    for (std::size_t i = 0; i < profile->editCount; ++i) {
        const Edit& edit = profile->edits[i];
        if (!FlushInstructionCache(GetCurrentProcess(), base + edit.rva, edit.size))
            flushed = false;
    }
    const bool restored = RestoreProtection(base, *profile, previous, writable);
    Log("[Transition] ");
    Log(profile->name);
    Log(suppress ? ": native visual suppressed; native playback retained.\n"
                 : ": native visual code restored for subsequent transitions.\n");
    if (!flushed || !restored) {
        Log("[Transition] Code changed, but cache flush/protection restore failed.\n");
        return false;
    }
    return true;
}

namespace {
    using FileOpenFn = HANDLE (WINAPI*)(LPCSTR, DWORD, DWORD,
        LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

    char gDirectory[MAX_PATH] = {};
    char gArchivePath[MAX_PATH] = {};
    bool gInitialized = false;
    bool gInitializeResult = false;
    bool gArchiveHookInstalled = false;
    FileOpenFn* gUpstreamOpenSlot = nullptr;

    bool SameAscii(const char* left, const char* right)
    {
        if (!left || !right) return false;
        for (;;) {
            unsigned char a = static_cast<unsigned char>(*left++);
            unsigned char b = static_cast<unsigned char>(*right++);
            if (a >= 'A' && a <= 'Z') a += 'a' - 'A';
            if (b >= 'A' && b <= 'Z') b += 'a' - 'A';
            if (a != b) return false;
            if (!a) return true;
        }
    }

    bool IsTransitionArchive(const char* path)
    {
        if (!path) return false;
        const char* name = path;
        for (const char* p = path; *p; ++p)
            if (*p == '/' || *p == '\\') name = p + 1;
        return SameAscii(name, "xtrans.viv");
    }

    bool IsReadOpen(DWORD access, DWORD disposition, DWORD flags)
    {
        const DWORD writes = GENERIC_WRITE | GENERIC_ALL | DELETE |
            FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_EA |
            FILE_WRITE_ATTRIBUTES | WRITE_DAC | WRITE_OWNER;
        return disposition == OPEN_EXISTING && !(access & writes) &&
            !(flags & FILE_FLAG_DELETE_ON_CLOSE);
    }

    // Called ONLY by the game's physical filesystem open routine. Its import
    // table is untouched. Read the original slot on every call so existing
    // DebugConsole file diagnostics remain in the chain even if enabled later.
    // No allocation, logging, config reads, or filesystem probes on this path.
    HANDLE WINAPI OpenTransitionArchive(LPCSTR filename, DWORD access, DWORD share,
        LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags,
        HANDLE templateFile)
    {
        const FileOpenFn upstream = *gUpstreamOpenSlot;
        if (gArchivePath[0] && IsTransitionArchive(filename) &&
            IsReadOpen(access, disposition, flags) &&
            !SameAscii(filename, gArchivePath)) {
            const DWORD incomingError = GetLastError();
            HANDLE handle = upstream(gArchivePath, access, share, security,
                disposition, flags, templateFile);
            if (handle != INVALID_HANDLE_VALUE) return handle;
            // Missing/locked/deleted custom file: retry the ORIGINAL request,
            // keeping the caller's error state and every argument intact.
            SetLastError(incomingError);
        }
        return upstream(filename, access, share, security, disposition, flags,
            templateFile);
    }

    FileOpenFn gRedirectOpen = &OpenTransitionArchive;

    // Tail of the native "mov esi,[CreateFileA slot]" through its call and
    // failure branch. 2005 pushes EAX for the filename; the others push EDI.
    const unsigned char kPhysicalOpenTail[] = {
        0x6A,0x00,0xFF,0x75,0xFC,0x53,0x6A,0x00,0xFF,0x75,0xF8,
        0xFF,0x75,0xF4,0x57,0xFF,0xD6,0x83,0xF8,0xFF,0x75,0x2B,
        0x83,0x7D,0xF0,0x02,0x75,0x22,0xF6
    };

    bool SetArchiveHook(bool install)
    {
        unsigned char* base = nullptr;
        const Profile* profile = Detect(base);
        if (!profile) return false;
        const std::uintptr_t rva = profile->fileOpenLoadRva;
        if (rva + 6 + sizeof(kPhysicalOpenTail) > profile->imageSize ||
            profile->fileOpenIatRva + sizeof(FileOpenFn) > profile->imageSize)
            return false;
        unsigned char* instruction = base + rva;
        if (instruction[0] != 0x8B || instruction[1] != 0x35) return false;
        for (std::size_t i = 0; i < sizeof(kPhysicalOpenTail); ++i) {
            const unsigned char expected = (profile == &kProfiles[0] && i == 14)
                ? 0x50 : kPhysicalOpenTail[i];
            if (instruction[6 + i] != expected) return false;
        }
        auto* upstreamSlot = reinterpret_cast<FileOpenFn*>(base + profile->fileOpenIatRva);
        if (!*upstreamSlot || *upstreamSlot == &OpenTransitionArchive) return false;
        const std::uint32_t original = static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(upstreamSlot));
        const std::uint32_t redirected = static_cast<std::uint32_t>(
            reinterpret_cast<std::uintptr_t>(&gRedirectOpen));
        std::uint32_t current = 0;
        std::memcpy(&current, instruction + 2, sizeof(current));
        if (current != (gArchiveHookInstalled ? redirected : original)) {
            Log("[Transition] Physical-open instruction differs; override not changed.\n");
            return false;
        }
        if (gArchiveHookInstalled == install) return true;

        DWORD protection = 0;
        if (!VirtualProtect(instruction + 2, sizeof(current), PAGE_EXECUTE_READWRITE,
                            &protection)) return false;
        gUpstreamOpenSlot = upstreamSlot; // Publish before making wrapper reachable.
        const std::uint32_t replacement = install ? redirected : original;
        std::memcpy(instruction + 2, &replacement, sizeof(replacement));
        gArchiveHookInstalled = install;
        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), instruction, 6);
        DWORD ignored = 0;
        const BOOL restored = VirtualProtect(instruction + 2, sizeof(current),
                                             protection, &ignored);
        if (!flushed || !restored) {
            Log("[Transition] Open routing changed, but cache/protection restore failed.\n");
            return false;
        }
        return true;
    }

    bool IsSafeTheme(const char* name)
    {
        if (!name || !*name) return false;
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(name); *p; ++p)
            if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
                  (*p >= '0' && *p <= '9') || *p == '_' || *p == '-')) return false;
        return true;
    }

    bool ReadableBigArchive(const char* path)
    {
        FILE* file = nullptr;
#if defined(_MSC_VER)
        if (fopen_s(&file, path, "rb") != 0) return false;
#else
        file = std::fopen(path, "rb");
#endif
        if (!file) return false;
        unsigned char header[16] = {};
        const bool read = std::fread(header, 1, sizeof(header), file) == sizeof(header);
        std::fclose(file);
        // Header sanity only, not a guarantee of compatible geometry/animation.
        return read && (!std::memcmp(header, "BIGF", 4) || !std::memcmp(header, "BIG4", 4));
    }

    bool ReadSettings(bool& disabled)
    {
        disabled = false;
        gDirectory[0] = 0;
        gArchivePath[0] = '\0';
        char gameDirectory[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameA(nullptr, gameDirectory, MAX_PATH);
        if (!length || length >= MAX_PATH) return false;
        char* slash = std::strrchr(gameDirectory, '\\');
        if (!slash) return false;
        *slash = '\0';
        char ini[MAX_PATH] = {};
        int n = std::snprintf(ini, sizeof(ini), "%s\\main.ini", gameDirectory);
        if (n < 0 || static_cast<std::size_t>(n) >= sizeof(ini)) return false;
        disabled = GetPrivateProfileIntA("OVERLAY", "DISABLE_TRANSITIONS", 0, ini) != 0;
        if (disabled) return true;
        if (!GetPrivateProfileIntA("OVERLAY", "CUSTOM_OVERLAY", 1, ini)) return true;
        char theme[64] = {};
        GetPrivateProfileStringA("OVERLAY", "CUSTOM_OVERLAY_NAME", "TEST",
                                 theme, sizeof(theme), ini);
        if (!IsSafeTheme(theme)) std::memcpy(theme, "TEST", 5);

        char directory[MAX_PATH] = {};
        n = std::snprintf(directory, sizeof(directory), "%s\\assets\\popups\\%s\\transition",
                          gameDirectory, theme);
        if (n < 0 || static_cast<std::size_t>(n) >= sizeof(directory)) return false;
        char settings[MAX_PATH] = {};
        n = std::snprintf(settings, sizeof(settings), "%s\\transition.ini", directory);
        if (n < 0 || static_cast<std::size_t>(n) >= sizeof(settings)) return false;
        disabled = GetPrivateProfileIntA("TRANSITION", "ENABLED", 1, settings) == 0;
        if (disabled) return true;

        std::memcpy(gDirectory,directory,sizeof(directory));
        char archive[MAX_PATH] = {};
        n = std::snprintf(archive, sizeof(archive), "%s\\xtrans.viv", directory);
        if (n < 0 || static_cast<std::size_t>(n) >= sizeof(archive)) return false;
        const DWORD attributes = GetFileAttributesA(archive);
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
            return true;
        if (!ReadableBigArchive(archive)) {
            Log("[Transition] Custom xtrans.viv is unreadable or lacks a BIG header; using default.\n");
            return true;
        }
        std::memcpy(gArchivePath, archive, static_cast<std::size_t>(n) + 1);
        return true;
    }
} // namespace

#include "TransitionOverlay.inc"

// Startup only. Settings/path selection are frozen until process restart to
// avoid mixing native skeleton, animation, geometry and texture caches.
bool Initialize()
{
    if (gInitialized) return gInitializeResult;
    unsigned char* base = nullptr;
    if (!Detect(base)) {
        Log("[Transition] Unsupported executable or modified transition code.\n");
        return false;
    }
    bool disabled = false;
    if (!ReadSettings(disabled)) {
        Log("[Transition] Could not resolve settings paths; no transition changes applied.\n");
        return false;
    }
    bool success = SetNativeSuppressed(disabled);
    if (success && !disabled && gArchivePath[0]) {
        success = SetArchiveHook(true);
        if (success) {
            Log("[Transition] Custom archive selected: ");
            Log(gArchivePath);
            Log("\n");
        } else {
            // Keep storage alive if a write succeeded but housekeeping failed.
            Log("[Transition] Custom archive installation failed; check previous diagnostics.\n");
        }
    } else if (success && !disabled) {
        Log("[Transition] Enabled; using the game's default xtrans.viv resolver.\n");
    }
    gInitialized = true;
    gInitializeResult = success;
    return success;
}

// Call only at a quiescent point. Restores code for future loads/transitions;
// loaded native resources keep their current cache lifetime. No hot switching.
bool Shutdown()
{
    if (!ReleaseOverlay()) return false;
    const bool archive = !gArchiveHookInstalled || SetArchiveHook(false);
    const bool visual = SetNativeSuppressed(false);
    if (archive && visual) {
        gInitialized = false;
        gInitializeResult = false;
    }
    return archive && visual;
}
} // namespace transition
