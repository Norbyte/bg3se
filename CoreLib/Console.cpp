#include "stdafx.h"
#include <CoreLib/Console.h>
#include <iostream>

BEGIN_SE()


Console::~Console()
{
    Destroy();
}

void Console::SetColor(DebugMessageType type)
{
    WORD wAttributes = 0;
    switch (type) {
    case DebugMessageType::Error:
        wAttributes = FOREGROUND_RED | FOREGROUND_INTENSITY;
        break;

    case DebugMessageType::Warning:
        wAttributes = FOREGROUND_RED | FOREGROUND_GREEN;
        break;

    case DebugMessageType::Osiris:
        wAttributes = FOREGROUND_INTENSITY | FOREGROUND_GREEN | FOREGROUND_BLUE;
        break;

    case DebugMessageType::Info:
        wAttributes = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
        break;

    case DebugMessageType::Debug:
    default:
        wAttributes = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
        break;
    }

    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(hConsole, wAttributes);
}

void Console::LocalPrint(DebugMessageType type, char const* msg)
{
    std::lock_guard lock(printMutex_);
    if (enabled_ && (!inputEnabled_ || !silence_)) {
        SetColor(type);
        OutputDebugStringA(msg);
        OutputDebugStringA("\r\n");
        std::cout << msg << std::endl;
        SetColor(DebugMessageType::Debug);
    }

    if (logToFile_) {
        logFile_.write(msg, strlen(msg));
        logFile_.write("\r\n", 2);
        logFile_.flush();
    }
}

void Console::Print(DebugMessageType type, char const* msg)
{
    LocalPrint(type, msg);

    if (logCallback_) {
        logCallback_(type, msg);
    }
}

void Console::Clear()
{
    std::lock_guard lock(printMutex_);
    // Clear screen, move cursor to top-left and clear scrollback
    std::cout << "\x1b[2J" "\x1b[H" "\x1b[3J";
}

void Console::EnableOutput(bool enabled)
{
    enabled_ = enabled;
}

void Console::SetLogCallback(LogCallbackProc* callback)
{
    logCallback_ = callback;
}

void Console::Create()
{
    if (created_) return;

    AllocConsole();

    if (IsValidCodePage(CP_UTF8)) {
        SetConsoleCP(CP_UTF8);
        SetConsoleOutputCP(CP_UTF8);
    }

    // A click in the console window starts a selection (QuickEdit) and, while it
    // lasts, every write to the console blocks: the game's start froze until the
    // user pressed Esc. Selecting stays possible from the window menu (Edit > Mark).
    // A launcher may have started the game with its std handles redirected (pipes); AllocConsole
    // keeps those, so the mode changes, colors and console input would go to the pipe.
    // Point the std handles at the new console in that case.
    DWORD probeMode = 0;
    if (!GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &probeMode)) {
        auto conIn = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (conIn != INVALID_HANDLE_VALUE) SetStdHandle(STD_INPUT_HANDLE, conIn);
    }
    if (!GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &probeMode)) {
        auto conOut = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (conOut != INVALID_HANDLE_VALUE) SetStdHandle(STD_OUTPUT_HANDLE, conOut);
    }

    auto hStdin = GetStdHandle(STD_INPUT_HANDLE);
    DWORD inputMode = 0;
    if (GetConsoleMode(hStdin, &inputMode)) {
        // Without QuickEdit, mouse input would send the wheel to the input buffer
        // instead of scrolling the window; the console only reads lines.
        SetConsoleMode(hStdin, (inputMode & ~(ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT)) | ENABLE_EXTENDED_FLAGS);
    }

    auto hStdout = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleMode(hStdout, ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    // Disable Ctrl+C handling
    SetConsoleCtrlHandler(NULL, TRUE);

    CONSOLE_FONT_INFOEX cfi{};
    cfi.cbSize = sizeof(cfi);
    // Windows Terminal can refuse the query; then the font is left alone
    bool haveFont = GetCurrentConsoleFontEx(hStdout, FALSE, &cfi) != FALSE;

    // Change to a more readable font if user has one of the default eyesore fonts
    if (haveFont && (wcscmp(cfi.FaceName, L"Terminal") == 0 || wcscmp(cfi.FaceName, L"Courier New") == 0 || (cfi.FontFamily & TMPF_VECTOR) == 0)) {
        cfi.cbSize = sizeof(cfi);
        cfi.nFont = 0;
        cfi.dwFontSize.X = 0;
        cfi.dwFontSize.Y = 14;
        cfi.FontFamily = FF_MODERN | TMPF_VECTOR | TMPF_TRUETYPE;
        cfi.FontWeight = FW_NORMAL;
        wcscpy_s(cfi.FaceName, L"Lucida Console");
        SetCurrentConsoleFontEx(hStdout, FALSE, &cfi);
    }

    FILE * outputStream;
    freopen_s(&outputStream, "CONOUT$", "w", stdout);
    FILE* inputStream;
    freopen_s(&inputStream, "CONIN$", "r", stdin);
    created_ = true;
}

void Console::Destroy()
{
    if (!created_) return;

    FreeConsole();
    created_ = false;
}

void Console::OpenLogFile(std::wstring const& path)
{
    bool opened;
    {
        std::lock_guard lock(printMutex_);
        if (logToFile_) {
            logFile_.close();
            logToFile_ = false;
        }

        logFile_.rdbuf()->pubsetbuf(0, 0);
        logFile_.open(path.c_str(), std::ios::binary | std::ios::out | std::ios::app);
        opened = logFile_.good();
        logToFile_ = opened;
    }

    if (!opened) {
        ERR("Failed to open log file '%s'", ToStdUTF8(path).c_str());
    }
}

void Console::CloseLogFile()
{
    std::lock_guard lock(printMutex_);
    if (!logToFile_) return;

    logFile_.close();
    logToFile_ = false;
}


END_SE()
