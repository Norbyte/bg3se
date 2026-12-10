#include <stdafx.h>
#include "GameHelpers.h"
#include "resource.h"
#include "Manifest.h"

#include <Shlwapi.h>
#include <Shlobj.h>
#include <psapi.h>
#include <corecrt_startup.h>
#include <SDL.h>

#include <Config.inl>
#include <ThreadInfo.inl>

extern "C" {
    int default_CSPRNG(uint8_t* dest, unsigned int size)
    {
        bg3se::Fail("Signature verifier should not call CSPRNG");
    }
}

BEGIN_SE()

std::unique_ptr<GameHelpers> gGameHelpers;

_Post_writable_byte_size_(size) void* OSAlloc(std::size_t size)
{
    return malloc(size);
}

void OSFree(_Post_ptr_invalid_ _Pre_valid_ void* ptr) noexcept
{
    return free(ptr);
}

GameHelpers::GameHelpers()
{
    gCoreLibPlatformInterface.GlobalConsole = new Console();
    gCoreLibPlatformInterface.Alloc = &OSAlloc;
    gCoreLibPlatformInterface.Free = &OSFree;
}

GameHelpers::~GameHelpers()
{
    delete gCoreLibPlatformInterface.GlobalConsole;
    gCoreLibPlatformInterface.GlobalConsole = nullptr;
}

#define SYM_OFF(name) mappings_.StaticSymbols.insert(std::make_pair(#name, SymbolMappings::StaticSymbol{ (int)offsetof(UpdaterSymbols, name) }))

DWORD WINAPI GameHelpers::ShowErrorThreadMain(LPVOID param)
{
    auto self = reinterpret_cast<GameHelpers*>(param);
    DWORD flags = MB_OK | (self->isWarning_ ? MB_ICONWARNING : MB_ICONERROR);
    auto message = FromStdUTF8(self->errorMsg_);
    MessageBoxW(NULL, message.c_str(), L"Script Extender Updater Error", flags);

    return 0;
}

void GameHelpers::ShowError(std::string_view msg, bool isWarning)
{
    errorMsg_ = msg;
    isWarning_ = isWarning;
    auto thread = CreateThread(NULL, 0, &ShowErrorThreadMain, this, 0, NULL);
    if (thread != NULL) CloseHandle(thread);
}

static HANDLE gGameStartedEvent{ NULL };

using InitTermEProc = int (__cdecl*)(_PIFV*, _PIFV*);
static InitTermEProc gOriginalInitTermE{ nullptr };

// The executable calls _initterm_e once from its entry point; __scrt_initialize_thread_safe_statics
// (which sets up _Tss_mutex) is one of the initializers it runs.
static int __cdecl InitTermEHook(_PIFV* first, _PIFV* last)
{
    auto result = gOriginalInitTermE(first, last);
    SignalGameStarted();
    return result;
}

static bool HookExeInitTermE()
{
    auto exe = reinterpret_cast<uint8_t*>(GetExeHandle());
    if (exe == nullptr) return false;

    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(exe);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(exe + dos->e_lfanew);
    auto const& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0) return false;

    for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(exe + dir.VirtualAddress); imp->Name != 0; imp++) {
        auto dllName = reinterpret_cast<char const*>(exe + imp->Name);
        if (_strnicmp(dllName, "api-ms-win-crt-runtime", 22) != 0 && _stricmp(dllName, "ucrtbase.dll") != 0) continue;
        if (imp->OriginalFirstThunk == 0) continue;

        auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(exe + imp->OriginalFirstThunk);
        auto funcs = reinterpret_cast<IMAGE_THUNK_DATA*>(exe + imp->FirstThunk);
        for (; names->u1.AddressOfData != 0; names++, funcs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            auto byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(exe + names->u1.AddressOfData);
            if (strcmp(byName->Name, "_initterm_e") != 0) continue;

            DWORD oldProtect;
            if (!VirtualProtect(&funcs->u1.Function, sizeof(funcs->u1.Function), PAGE_READWRITE, &oldProtect)) return false;
            gOriginalInitTermE = reinterpret_cast<InitTermEProc>(funcs->u1.Function);
            funcs->u1.Function = reinterpret_cast<ULONGLONG>(&InitTermEHook);
            VirtualProtect(&funcs->u1.Function, sizeof(funcs->u1.Function), oldProtect, &oldProtect);
            return true;
        }
    }

    return false;
}

void InitGameStartedEvent()
{
    if (gGameStartedEvent != NULL) return;

    gGameStartedEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    // If the import can't be hooked, the SDL_Init hook still signals the event (later, but safe).
    HookExeInitTermE();

    // Loaded late (after the game already called SDL_Init): the CRT is up and neither hook
    // will fire any more.
    if (SDL_WasInit(0) != 0) {
        SignalGameStarted();
    }
}

void SignalGameStarted()
{
    if (gGameStartedEvent != NULL) {
        SetEvent(gGameStartedEvent);
    }
}

void WaitForGameStarted()
{
    if (gGameStartedEvent == NULL) return;

    // Neither hook fired yet: check now and then whether the game got past SDL_Init some other
    // way. Never go on before that: a thread ending before the CRT is up crashes the game.
    while (WaitForSingleObject(gGameStartedEvent, 5000) == WAIT_TIMEOUT) {
        if (SDL_WasInit(0) != 0) {
            return;
        }
    }
}

HMODULE GetExeHandle()
{
    HMODULE hGameModule = GetModuleHandleW(L"bg3.exe");
    if (hGameModule == NULL) {
        hGameModule = GetModuleHandleW(L"bg3_dx11.exe");
    }

    return hGameModule;
}

bool IsInEditor()
{
    // FIXME - editor not released yet!
    return false;
    // return GetModuleHandleW(L"DivinityEngine2.exe") != NULL;
}

std::optional<VersionNumber> GetModuleVersion(HMODULE hModule)
{
    if (hModule == NULL) {
        return {};
    }

    auto hResource = FindResource(hModule, MAKEINTRESOURCE(VS_VERSION_INFO), RT_VERSION);
    if (hResource == NULL) return {};
    auto dwSize = SizeofResource(hModule, hResource);
    auto hData = LoadResource(hModule, hResource);
    if (hData == NULL) return {};
    auto pRes = LockResource(hData);
    if (pRes == NULL) return {};

    auto pResCopy = LocalAlloc(LMEM_FIXED, dwSize);
    CopyMemory(pResCopy, pRes, dwSize);

    UINT verLength;
    VS_FIXEDFILEINFO* fixedFileInfo;
    if (VerQueryValue(pResCopy, L"\\", (LPVOID*)&fixedFileInfo, &verLength) != TRUE) return {};

    VersionNumber version(
        HIWORD(fixedFileInfo->dwFileVersionMS),
        LOWORD(fixedFileInfo->dwFileVersionMS),
        HIWORD(fixedFileInfo->dwFileVersionLS),
        LOWORD(fixedFileInfo->dwFileVersionLS));

    LocalFree(pResCopy);
    FreeResource(hData);
    return version;
}

std::optional<VersionNumber> GetGameVersion()
{
    HMODULE hGameModule = GetExeHandle();
    if (hGameModule == NULL) {
        return {};
    }

    return GetModuleVersion(hGameModule);
}

std::optional<VersionNumber> GetModuleVersion(std::wstring_view path)
{
    HMODULE hModule = LoadLibraryExW(path.data(), NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (hModule == NULL) {
        return {};
    }

    auto version = GetModuleVersion(hModule);
    FreeLibrary(hModule);
    return version;
}

std::string trim(std::string const & s)
{
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        first = 0;
    }

    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, (last - first + 1));
}

HANDLE UpdaterMutex{ NULL };

bool ShouldLoad()
{
    if (GetExeHandle() == NULL) {
        return false;
    }

    // Check to ensure that multiple instances of the updater were not chain-loaded in some fashion
    // (Rare, but users are surprisingly creative with DLL placement)
    if (UpdaterMutex == NULL) {
        char mutexName[MAX_PATH];
        sprintf_s(mutexName, "BG3SE_Upd_%d", GetCurrentProcessId());
        UpdaterMutex = CreateMutexA(NULL, TRUE, mutexName);
    }

    return UpdaterMutex != NULL;
}

END_SE()
