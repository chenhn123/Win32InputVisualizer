#pragma once

#include "CanvasRenderer.h"
#include "InputHandler.h"
#include "InputTypes.h"

#include <unordered_set>

namespace win32viz
{
    class MainWindow
    {
    public:
        MainWindow();
        ~MainWindow() = default;

        bool Create(HINSTANCE hInstance, int nCmdShow, bool startFullScreen = false, bool startPureCanvas = false);
        int RunMessageLoop();

        HWND Handle() const { return hwnd_; }
        const CanvasState& State() const { return state_; }

    private:
        static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
        LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

        void HandleKeyDown(WPARAM vk, LPARAM lParam);
        bool TryHandleHudClick(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result);
        void ExecuteHudAction(HudAction action);
        void SetFullScreenMode(FullScreenMode targetMode);
        void ApplyFullScreenBounds(FullScreenMode mode);

        HWND hwnd_ = nullptr;
        CanvasState state_;
        InputHandler inputHandler_;
        CanvasRenderer renderer_;

        std::unordered_set<UINT32> hudSuppressedPointers_;
        bool hudMouseSuppressed_ = false;

        WINDOWPLACEMENT savedPlacement_{ sizeof(WINDOWPLACEMENT) };
        LONG_PTR savedStyle_ = 0;
        LONG_PTR savedExStyle_ = 0;
        bool hasSavedPlacement_ = false;
    };
}
