#include "MainWindow.h"

#include <objidl.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>
#include <cwchar>

namespace
{
    void EnablePerMonitorDpiAwareness()
    {
        // app.manifest already sets PerMonitorV2, and this serves as an explicit runtime fallback.
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (!user32)
        {
            return;
        }
        using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        auto setDpiCtx = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (setDpiCtx)
        {
            setDpiCtx(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }
    }

    bool HasFlag(PWSTR cmdLine, const wchar_t* flag)
    {
        return cmdLine && flag && wcsstr(cmdLine, flag) != nullptr;
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, PWSTR pCmdLine, int nCmdShow)
{
    EnablePerMonitorDpiAwareness();

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool comInitialized = SUCCEEDED(comHr);

    const bool startFullScreen = HasFlag(pCmdLine, L"--fullscreen");
    const bool startPureCanvas = HasFlag(pCmdLine, L"--no-hud") || HasFlag(pCmdLine, L"--pure");

    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    if (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, nullptr) != Gdiplus::Ok)
    {
        if (comInitialized)
        {
            CoUninitialize();
        }
        MessageBoxW(nullptr, L"Failed to initialize GDI+.", L"Win32InputVisualizer", MB_ICONERROR);
        return 1;
    }

    int exitCode = 0;
    {
        win32viz::MainWindow window;
        if (window.Create(hInstance, nCmdShow, startFullScreen, startPureCanvas))
        {
            exitCode = window.RunMessageLoop();
        }
        else
        {
            MessageBoxW(nullptr, L"Failed to create application window.", L"Win32InputVisualizer", MB_ICONERROR);
            exitCode = 1;
        }
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    if (comInitialized)
    {
        CoUninitialize();
    }
    return exitCode;
}
