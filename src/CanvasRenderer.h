#pragma once

#include "InputTypes.h"

#include <objidl.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>

#include <vector>

namespace win32viz
{
    enum class HudAction
    {
        None,
        ToggleFullScreen,
        ToggleSpanAllMonitors,
        TogglePoints,
        ToggleGrid,
        ToggleEdgeGestures,
        Undo,
        Clear,
        ToggleHud
    };

    struct HudButtonHitbox
    {
        HudAction action = HudAction::None;
        Gdiplus::RectF bounds;
        std::wstring label;
        bool active = false;
    };

    class CanvasRenderer
    {
    public:
        CanvasRenderer();
        ~CanvasRenderer();

        CanvasRenderer(const CanvasRenderer&) = delete;
        CanvasRenderer& operator=(const CanvasRenderer&) = delete;

        void Resize(int width, int height);
        void Render(const CanvasState& state);
        void Present(HDC targetDc) const;

        // Returns the HUD button action under client coordinates (x, y), or HudAction::None.
        HudAction HitTestHud(float x, float y) const;

        int Width() const { return width_; }
        int Height() const { return height_; }

    private:
        void ReleaseBackBuffer();
        void DrawGrid(Gdiplus::Graphics& g, const CanvasState& state) const;
        void DrawStroke(Gdiplus::Graphics& g, const Stroke& stroke, bool showEventPoints) const;
        void DrawLivePointers(Gdiplus::Graphics& g, const CanvasState& state) const;
        void DrawHud(Gdiplus::Graphics& g, const CanvasState& state);

        static Gdiplus::Color GetStrokeColor(const Stroke& stroke);
        static Gdiplus::Color GetSourceColor(InputSourceType source, PenToolMode penMode, MouseButtonType mouseBtn, UINT32 colorIndex);

        int width_ = 0;
        int height_ = 0;
        HDC memDc_ = nullptr;
        HBITMAP backBitmap_ = nullptr;
        HBITMAP oldBitmap_ = nullptr;
        void* pixelBits_ = nullptr;

        std::vector<HudButtonHitbox> hudButtons_;
    };
}
