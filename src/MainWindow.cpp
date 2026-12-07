#include "MainWindow.h"
#include "EdgeGestureUtil.h"
#include "version.h"

#include <windowsx.h>

namespace win32viz
{
    namespace
    {
        constexpr wchar_t kWindowClassName[] = L"Win32InputVisualizerWindowClass";
        constexpr wchar_t kWindowTitle[] = L"Win32 Input Visualizer v" APP_VERSION_SHORT_W L" (Touch/Mouse/Pen)";
        constexpr UINT_PTR kToastTimerId = 1;
    }

    MainWindow::MainWindow()
        : inputHandler_(state_)
    {
    }

    bool MainWindow::Create(HINSTANCE hInstance, int nCmdShow, bool startFullScreen, bool startPureCanvas)
    {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &MainWindow::StaticWndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        wc.hbrBackground = nullptr; // Handled via double-buffered WM_PAINT
        wc.lpszClassName = kWindowClassName;

        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        {
            return false;
        }

        // Start with a generous centered window; F11 or the HUD button enters full-screen.
        const int initialWidth = 1280;
        const int initialHeight = 800;

        hwnd_ = CreateWindowExW(
            0,
            kWindowClassName,
            kWindowTitle,
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
            initialWidth,
            initialHeight,
            nullptr,
            nullptr,
            hInstance,
            this);

        if (!hwnd_)
        {
            return false;
        }

        EdgeGestureUtil::DisableEdgeGestures(hwnd_, state_.disableEdgeGestures);

        if (startPureCanvas)
        {
            state_.showHud = false;
            state_.showPureModeToast = true;
            SetTimer(hwnd_, kToastTimerId, 2200, nullptr);
        }
        if (startFullScreen)
        {
            SetFullScreenMode(FullScreenMode::SingleMonitor);
        }

        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);
        return true;
    }

    int MainWindow::RunMessageLoop()
    {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

    LRESULT CALLBACK MainWindow::StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        MainWindow* self = nullptr;
        if (msg == WM_NCCREATE)
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<MainWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        }
        else
        {
            self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self)
        {
            return self->WndProc(hwnd, msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        switch (msg)
        {
        case WM_SIZE:
        {
            const int width = LOWORD(lParam);
            const int height = HIWORD(lParam);
            renderer_.Resize(width, height);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            renderer_.Render(state_);
            renderer_.Present(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DPICHANGED:
        {
            if (state_.fullScreenMode == FullScreenMode::Windowed)
            {
                const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
                SetWindowPos(
                    hwnd,
                    nullptr,
                    suggested->left,
                    suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            else
            {
                ApplyFullScreenBounds(state_.fullScreenMode);
            }
            return 0;
        }

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            HandleKeyDown(wParam, lParam);
            if (msg == WM_SYSKEYDOWN && wParam == VK_RETURN && (lParam & (1LL << 29)) != 0)
            {
                return 0;
            }
            break;

        case WM_TIMER:
            if (wParam == kToastTimerId)
            {
                KillTimer(hwnd, kToastTimerId);
                state_.showPureModeToast = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;

        case WM_DESTROY:
            KillTimer(hwnd, kToastTimerId);
            PostQuitMessage(0);
            return 0;

        default:
            break;
        }

        // Intercept clicks/taps on floating HUD buttons before drawing on the canvas
        LRESULT hudResult = 0;
        if (TryHandleHudClick(hwnd, msg, wParam, lParam, hudResult))
        {
            InvalidateRect(hwnd, nullptr, FALSE);
            return hudResult;
        }

        // Dispatch Touch, Pen, and Mouse events directly through InputHandler
        LRESULT inputResult = 0;
        if (inputHandler_.HandleMessage(hwnd, msg, wParam, lParam, inputResult))
        {
            InvalidateRect(hwnd, nullptr, FALSE);
            return inputResult;
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    bool MainWindow::TryHandleHudClick(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result)
    {
        if (!state_.showHud && hudSuppressedPointers_.empty() && !hudMouseSuppressed_)
        {
            return false;
        }

        if (msg == WM_POINTERDOWN)
        {
            if (!state_.showHud)
            {
                return false;
            }
            const UINT32 pointerId = GET_POINTERID_WPARAM(wParam);
            POINTER_INFO info{};
            if (GetPointerInfo(pointerId, &info))
            {
                POINT pt = info.ptPixelLocation;
                ScreenToClient(hwnd, &pt);
                const HudAction action = renderer_.HitTestHud(static_cast<float>(pt.x), static_cast<float>(pt.y));
                if (action != HudAction::None)
                {
                    hudSuppressedPointers_.insert(pointerId);
                    ExecuteHudAction(action);
                    result = 0;
                    return true;
                }
            }
            return false;
        }

        if (msg == WM_POINTERUPDATE || msg == WM_POINTERUP || msg == WM_POINTERCAPTURECHANGED)
        {
            const UINT32 pointerId = GET_POINTERID_WPARAM(wParam);
            if (hudSuppressedPointers_.find(pointerId) != hudSuppressedPointers_.end())
            {
                if (msg == WM_POINTERUP || msg == WM_POINTERCAPTURECHANGED)
                {
                    hudSuppressedPointers_.erase(pointerId);
                }
                result = 0;
                return true;
            }
            return false;
        }

        if (msg == WM_LBUTTONUP && hudMouseSuppressed_)
        {
            hudMouseSuppressed_ = false;
            result = 0;
            return true;
        }

        if (msg == WM_LBUTTONDOWN)
        {
            if (!state_.showHud)
            {
                return false;
            }
            const LPARAM extra = GetMessageExtraInfo();
            const uint32_t low32 = static_cast<uint32_t>(static_cast<uintptr_t>(extra) & 0xFFFFFFFFu);
            if ((low32 & 0xFFFFFF00u) == 0xFF515700u)
            {
                return false;
            }

            const float x = static_cast<float>(GET_X_LPARAM(lParam));
            const float y = static_cast<float>(GET_Y_LPARAM(lParam));
            const HudAction action = renderer_.HitTestHud(x, y);
            if (action != HudAction::None)
            {
                hudMouseSuppressed_ = true;
                ExecuteHudAction(action);
                result = 0;
                return true;
            }
        }

        return false;
    }

    void MainWindow::HandleKeyDown(WPARAM vk, LPARAM lParam)
    {
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool alt = (lParam & (1LL << 29)) != 0;

        switch (vk)
        {
        case VK_F11:
            if (shift)
            {
                SetFullScreenMode(
                    state_.fullScreenMode == FullScreenMode::AllMonitors
                        ? FullScreenMode::Windowed
                        : FullScreenMode::AllMonitors);
            }
            else
            {
                SetFullScreenMode(
                    state_.fullScreenMode == FullScreenMode::SingleMonitor
                        ? FullScreenMode::Windowed
                        : FullScreenMode::SingleMonitor);
            }
            break;

        case VK_RETURN:
            if (alt)
            {
                SetFullScreenMode(
                    state_.fullScreenMode == FullScreenMode::SingleMonitor
                        ? FullScreenMode::Windowed
                        : FullScreenMode::SingleMonitor);
            }
            break;

        case VK_ESCAPE:
            if (state_.fullScreenMode != FullScreenMode::Windowed)
            {
                SetFullScreenMode(FullScreenMode::Windowed);
            }
            break;

        case VK_TAB:
        case 'H':
            ExecuteHudAction(HudAction::ToggleHud);
            break;

        case 'P':
            ExecuteHudAction(HudAction::TogglePoints);
            break;

        case 'G':
            ExecuteHudAction(HudAction::ToggleGrid);
            break;

        case 'T':
            state_.showTelemetry = !state_.showTelemetry;
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        case 'E':
            ExecuteHudAction(HudAction::ToggleEdgeGestures);
            break;

        case 'C':
        case VK_DELETE:
            ExecuteHudAction(HudAction::Clear);
            break;

        case 'Z':
            if (ctrl)
            {
                ExecuteHudAction(HudAction::Undo);
            }
            break;

        default:
            break;
        }
    }

    void MainWindow::ExecuteHudAction(HudAction action)
    {
        switch (action)
        {
        case HudAction::ToggleFullScreen:
            SetFullScreenMode(
                state_.fullScreenMode == FullScreenMode::SingleMonitor
                    ? FullScreenMode::Windowed
                    : FullScreenMode::SingleMonitor);
            break;

        case HudAction::ToggleSpanAllMonitors:
            SetFullScreenMode(
                state_.fullScreenMode == FullScreenMode::AllMonitors
                    ? FullScreenMode::Windowed
                    : FullScreenMode::AllMonitors);
            break;

        case HudAction::TogglePoints:
            state_.showEventPoints = !state_.showEventPoints;
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        case HudAction::ToggleGrid:
            state_.showGrid = !state_.showGrid;
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        case HudAction::ToggleEdgeGestures:
            state_.disableEdgeGestures = !state_.disableEdgeGestures;
            EdgeGestureUtil::DisableEdgeGestures(hwnd_, state_.disableEdgeGestures);
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        case HudAction::Undo:
            state_.UndoLastStroke();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        case HudAction::Clear:
            state_.ClearStrokes();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        case HudAction::ToggleHud:
            state_.showHud = !state_.showHud;
            if (!state_.showHud)
            {
                state_.showPureModeToast = true;
                SetTimer(hwnd_, kToastTimerId, 2200, nullptr);
            }
            else
            {
                KillTimer(hwnd_, kToastTimerId);
                state_.showPureModeToast = false;
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;

        default:
            break;
        }
    }

    void MainWindow::SetFullScreenMode(FullScreenMode targetMode)
    {
        if (!hwnd_ || state_.fullScreenMode == targetMode)
        {
            return;
        }

        if (state_.fullScreenMode == FullScreenMode::Windowed)
        {
            savedStyle_ = GetWindowLongPtrW(hwnd_, GWL_STYLE);
            savedExStyle_ = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
            savedPlacement_.length = sizeof(WINDOWPLACEMENT);
            hasSavedPlacement_ = GetWindowPlacement(hwnd_, &savedPlacement_) != FALSE;
        }

        state_.fullScreenMode = targetMode;

        if (targetMode == FullScreenMode::Windowed)
        {
            SetWindowLongPtrW(hwnd_, GWL_STYLE, savedStyle_);
            SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, savedExStyle_);
            if (hasSavedPlacement_)
            {
                SetWindowPlacement(hwnd_, &savedPlacement_);
            }
            SetWindowPos(
                hwnd_,
                nullptr,
                0,
                0,
                0,
                0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
        else
        {
            const LONG_PTR borderlessStyle = (savedStyle_ & ~WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_VISIBLE;
            SetWindowLongPtrW(hwnd_, GWL_STYLE, borderlessStyle);
            ApplyFullScreenBounds(targetMode);
        }

        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void MainWindow::ApplyFullScreenBounds(FullScreenMode mode)
    {
        RECT targetRect{};
        if (mode == FullScreenMode::AllMonitors)
        {
            targetRect.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
            targetRect.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
            targetRect.right = targetRect.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
            targetRect.bottom = targetRect.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
        }
        else
        {
            HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(monitor, &mi))
            {
                targetRect = mi.rcMonitor;
            }
            else
            {
                targetRect.left = 0;
                targetRect.top = 0;
                targetRect.right = GetSystemMetrics(SM_CXSCREEN);
                targetRect.bottom = GetSystemMetrics(SM_CYSCREEN);
            }
        }

        SetWindowPos(
            hwnd_,
            HWND_TOP,
            targetRect.left,
            targetRect.top,
            targetRect.right - targetRect.left,
            targetRect.bottom - targetRect.top,
            SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}
