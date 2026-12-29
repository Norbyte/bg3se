#include <stdafx.h>
#include <Extender/ScriptExtender.h>
#include <Extender/Client/ExtensionStateClient.h>
#include <Extender/Client/SDLManager.h>
#include <CoreLib/Wrappers.h>
#include <imgui.h>
#include <backends/imgui_impl_sdl2.h>
#include <detours.h>
#include <SDL_syswm.h>
#include <imm.h>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "imm32.lib")

BEGIN_SE()

SDLManager::SDLManager()
{}

SDLManager::~SDLManager()
{
    DestroyUI();
    DisableHooks();
}

void SDLManager::EnableHooks()
{
    // Must be set before SDL_CreateWindow / first IME_Init so SDL lets the OS display candidate UI
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");

    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    CreateWindowHook_.Wrap(ResolveFunctionTrampoline(&SDL_CreateWindow));
    PollEventHook_.Wrap(ResolveFunctionTrampoline(&SDL_PollEvent));
    IsTextInputActiveHook_.Wrap(ResolveFunctionTrampoline(&SDL_IsTextInputActive));
    StartTextInputHook_.Wrap(ResolveFunctionTrampoline(&SDL_StartTextInput));
    StopTextInputHook_.Wrap(ResolveFunctionTrampoline(&SDL_StopTextInput));
    DetourTransactionCommit();

    CreateWindowHook_.SetPostHook(&SDLManager::SDLCreateWindowHooked, this);
    PollEventHook_.SetWrapper(&SDLManager::SDLPollEventHooked, this);
    IsTextInputActiveHook_.SetPostHook(&SDLManager::SDLIsTextInputActiveHooked, this);
    StartTextInputHook_.SetWrapper(&SDLManager::SDLStartTextInputHooked, this);
    StopTextInputHook_.SetWrapper(&SDLManager::SDLStopTextInputHooked, this);
}

void SDLManager::DisableHooks()
{
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    CreateWindowHook_.Unwrap();
    PollEventHook_.Unwrap();
    StartTextInputHook_.Unwrap();
    StopTextInputHook_.Unwrap();
    DetourTransactionCommit();
}

void SDLManager::InitializeUI()
{
    if (enableUI_) return;

    ImGui_ImplSDL2_InitForVulkan(window_);
    enableUI_ = true;
}

void SDLManager::DestroyUI()
{
    if (!enableUI_) return;

    enableUI_ = false;
    {
        std::lock_guard _(imeMutex_);
        pendingIme_ = {};
    }
    wasWantTextInput_ = false;
    ImGui_ImplSDL2_Shutdown();
}

void SDLManager::NewFrame()
{
    ImGui_ImplSDL2_NewFrame();
}

void SDLManager::InjectEvent(SDL_Event const& evt)
{
    std::lock_guard _(injectedEventMutex_);
    injectedEvents_.push_back(evt);
}

void SDLManager::SetImeData(bool wantVisible, float inputPosX, float inputPosY, float inputLineHeight, float displaySizeX, float displaySizeY)
{
    if (!enableUI_) return;

    std::lock_guard _(imeMutex_);
    pendingIme_.Dirty = wantVisible;
    pendingIme_.WantVisible = wantVisible;
    pendingIme_.InputPosX = inputPosX;
    pendingIme_.InputPosY = inputPosY;
    pendingIme_.InputLineHeight = inputLineHeight;
    pendingIme_.DisplaySizeX = displaySizeX;
    pendingIme_.DisplaySizeY = displaySizeY;
}

void SDLManager::ApplyImePositionOnWindowThread()
{
    bool wantTextInput = ImGui::GetIO().WantTextInput;
    if (wantTextInput && !wasWantTextInput_) {
        // Call unconditionally on transition: SDL 2.30.6 may report active before any window is bound
        SDL_StartTextInput();
    }
    wasWantTextInput_ = wantTextInput;

    PendingImeData ime;
    {
        std::lock_guard _(imeMutex_);
        if (!pendingIme_.Dirty) return;
        ime = pendingIme_;
        pendingIme_.Dirty = false;
    }

    if (!ime.WantVisible || window_ == nullptr) return;

    if (hwnd_ == nullptr) {
        SDL_SysWMinfo wmInfo;
        SDL_VERSION(&wmInfo.version);
        if (SDL_GetWindowWMInfo(window_, &wmInfo) && wmInfo.subsystem == SDL_SYSWM_WINDOWS) {
            hwnd_ = wmInfo.info.win.window;
        }
    }

    if (hwnd_ == nullptr || !::IsWindow(hwnd_)) return;
    if (ime.DisplaySizeX <= 0.0f || ime.DisplaySizeY <= 0.0f) return;
    if (!std::isfinite(ime.InputPosX) || !std::isfinite(ime.InputPosY) || !std::isfinite(ime.InputLineHeight)) return;

    RECT rc{};
    if (!::GetClientRect(hwnd_, &rc)) return;

    LONG clientW = rc.right - rc.left;
    LONG clientH = rc.bottom - rc.top;
    if (clientW <= 0 || clientH <= 0) return;

    float sx = static_cast<float>(clientW) / ime.DisplaySizeX;
    float sy = static_cast<float>(clientH) / ime.DisplaySizeY;
    LONG x = std::clamp(static_cast<LONG>(ime.InputPosX * sx), 0L, clientW - 1);
    LONG y = std::clamp(static_cast<LONG>(ime.InputPosY * sy), 0L, clientH - 1);
    LONG lineH = std::max(1L, static_cast<LONG>(ime.InputLineHeight * sy));
    LONG yBottom = std::clamp(y + lineH, 0L, clientH - 1);

    if (HIMC himc = ::ImmGetContext(hwnd_)) {
        COMPOSITIONFORM cf{};
        cf.dwStyle = CFS_FORCE_POSITION;
        cf.ptCurrentPos.x = x;
        cf.ptCurrentPos.y = y;
        ::ImmSetCompositionWindow(himc, &cf);

        CANDIDATEFORM cand{};
        cand.dwIndex = 0;
        cand.dwStyle = CFS_CANDIDATEPOS;
        cand.ptCurrentPos.x = x;
        cand.ptCurrentPos.y = yBottom;
        ::ImmSetCandidateWindow(himc, &cand);

        ::ImmReleaseContext(hwnd_, himc);
    }

    SDL_Rect rect;
    rect.x = static_cast<int>(x);
    rect.y = static_cast<int>(y);
    rect.w = 1;
    rect.h = static_cast<int>(lineH);
    SDL_SetTextInputRect(&rect);
}

void SDLManager::SDLCreateWindowHooked(const char* title,
    int x, int y, int w,
    int h, uint32_t flags,
    SDL_Window* window)
{
    window_ = window;
    hwnd_ = nullptr;
    if (window_ != nullptr) {
        SDL_SysWMinfo wmInfo;
        SDL_VERSION(&wmInfo.version);
        if (SDL_GetWindowWMInfo(window_, &wmInfo) && wmInfo.subsystem == SDL_SYSWM_WINDOWS) {
            hwnd_ = wmInfo.info.win.window;
        }
    }
}

int SDLManager::SDLPollEventHooked(SDLPollEventProc* wrapped, SDL_Event* event)
{
    if (!injectedEvents_.empty()) {
        std::lock_guard _(injectedEventMutex_);
        *event = *injectedEvents_.begin();
        injectedEvents_.ordered_remove_at(0);
        return 1;
    }

    int result = wrapped(event);
    result = SDLPollEventSEH(event, result);

    return result;
}

int SDLManager::SDLPollEventSEH(SDL_Event* event, int result)
{
    BEGIN_GUARDED()
    return SDLPollEventInternal(event, result);
    END_GUARDED()
    return 0;
}

int SDLManager::SDLPollEventInternal(SDL_Event* event, int result)
{
    gExtender->OnSDLEvent(event);

    if (enableUI_ && result == 1) {
        {
            std::lock_guard _(mutex_);
            ImGui_ImplSDL2_ProcessEvent(event);
        }

        ImGuiIO& io = ImGui::GetIO();
        if (io.WantTextInput
            && (event->type == SDL_KEYDOWN || event->type == SDL_KEYUP || event->type == SDL_TEXTEDITING || event->type == SDL_TEXTINPUT)) {
            result = 0;
        }

        if (io.WantCaptureMouse
            && (event->type == SDL_MOUSEMOTION || event->type == SDL_MOUSEBUTTONDOWN || event->type == SDL_MOUSEBUTTONUP || event->type == SDL_MOUSEWHEEL)) {
            result = 0;
        }
    }

    if (enableUI_) {
        ApplyImePositionOnWindowThread();
    }

    if (result == 1 && gExtender->GetClient().HasExtensionState()) {
        ecl::ExtensionState::Get().OnInputEvent(event, result);
    }

    return result;
}

void SDLManager::SDLIsTextInputActiveHooked(SDL_bool active)
{
    if (enableUI_ && ImGui::GetIO().WantTextInput && !active) {
        SDL_StartTextInput();
    }
}

void SDLManager::SDLStartTextInputHooked(SDLStartTextInputProc* wrapped)
{
    wrapped();
}

void SDLManager::SDLStopTextInputHooked(SDLStartTextInputProc* wrapped)
{
    if (enableUI_ && ImGui::GetIO().WantTextInput) {
        if (!SDL_IsTextInputActive()) {
            SDL_StartTextInput();
        }
    } else {
        wrapped();
    }
}

END_SE()
