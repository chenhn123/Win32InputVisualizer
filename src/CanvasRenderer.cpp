#include "CanvasRenderer.h"
#include "version.h"

#include <cmath>
#include <cstdio>

namespace win32viz
{
    namespace
    {
        constexpr float kPi = 3.14159265358979323846f;

        Gdiplus::Color TouchPaletteColor(UINT32 index)
        {
            static const Gdiplus::Color kPalette[] = {
                Gdiplus::Color(255, 52, 211, 153),   // Emerald
                Gdiplus::Color(255, 163, 230, 53),   // Lime
                Gdiplus::Color(255, 34, 211, 238),   // Cyan
                Gdiplus::Color(255, 244, 114, 182),  // Pink
                Gdiplus::Color(255, 251, 146, 60),   // Orange
                Gdiplus::Color(255, 192, 132, 252),  // Purple
            };
            constexpr size_t kCount = sizeof(kPalette) / sizeof(kPalette[0]);
            return kPalette[index % kCount];
        }

        void DrawRoundedRect(Gdiplus::Graphics& g, const Gdiplus::RectF& rect, float radius, const Gdiplus::Brush* fill, const Gdiplus::Pen* border)
        {
            Gdiplus::GraphicsPath path;
            const float d = radius * 2.0f;
            path.AddArc(rect.X, rect.Y, d, d, 180.0f, 90.0f);
            path.AddArc(rect.X + rect.Width - d, rect.Y, d, d, 270.0f, 90.0f);
            path.AddArc(rect.X + rect.Width - d, rect.Y + rect.Height - d, d, d, 0.0f, 90.0f);
            path.AddArc(rect.X, rect.Y + rect.Height - d, d, d, 90.0f, 90.0f);
            path.CloseFigure();

            if (fill)
            {
                g.FillPath(fill, &path);
            }
            if (border)
            {
                g.DrawPath(border, &path);
            }
        }
    }

    CanvasRenderer::CanvasRenderer() = default;

    CanvasRenderer::~CanvasRenderer()
    {
        ReleaseBackBuffer();
    }

    void CanvasRenderer::ReleaseBackBuffer()
    {
        if (memDc_)
        {
            if (oldBitmap_)
            {
                SelectObject(memDc_, oldBitmap_);
                oldBitmap_ = nullptr;
            }
            DeleteDC(memDc_);
            memDc_ = nullptr;
        }
        if (backBitmap_)
        {
            DeleteObject(backBitmap_);
            backBitmap_ = nullptr;
        }
        pixelBits_ = nullptr;
    }

    void CanvasRenderer::Resize(int width, int height)
    {
        if (width <= 0 || height <= 0)
        {
            return;
        }
        if (width == width_ && height == height_ && memDc_ && backBitmap_)
        {
            return;
        }

        ReleaseBackBuffer();

        HDC screenDc = GetDC(nullptr);
        memDc_ = CreateCompatibleDC(screenDc);

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height; // Top-down DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        backBitmap_ = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &pixelBits_, nullptr, 0);
        ReleaseDC(nullptr, screenDc);

        if (memDc_ && backBitmap_)
        {
            oldBitmap_ = static_cast<HBITMAP>(SelectObject(memDc_, backBitmap_));
            width_ = width;
            height_ = height;
        }
        else
        {
            ReleaseBackBuffer();
            width_ = 0;
            height_ = 0;
        }
    }

    void CanvasRenderer::Render(const CanvasState& state)
    {
        if (!memDc_ || width_ <= 0 || height_ <= 0)
        {
            return;
        }

        Gdiplus::Graphics g(memDc_);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

        // Deep slate canvas background
        g.Clear(Gdiplus::Color(255, 11, 17, 32));

        if (state.showGrid)
        {
            DrawGrid(g, state);
        }

        for (const Stroke& stroke : state.completedStrokes)
        {
            DrawStroke(g, stroke, state.showEventPoints);
        }
        for (const auto& kv : state.activeStrokes)
        {
            DrawStroke(g, kv.second, state.showEventPoints);
        }

        DrawLivePointers(g, state);
        DrawHud(g, state);
    }

    void CanvasRenderer::Present(HDC targetDc) const
    {
        if (!memDc_ || !targetDc || width_ <= 0 || height_ <= 0)
        {
            return;
        }
        BitBlt(targetDc, 0, 0, width_, height_, memDc_, 0, 0, SRCCOPY);
    }

    HudAction CanvasRenderer::HitTestHud(float x, float y) const
    {
        for (const HudButtonHitbox& btn : hudButtons_)
        {
            if (btn.bounds.Contains(x, y))
            {
                return btn.action;
            }
        }
        return HudAction::None;
    }

    void CanvasRenderer::DrawGrid(Gdiplus::Graphics& g, const CanvasState& /*state*/) const
    {
        const float w = static_cast<float>(width_);
        const float h = static_cast<float>(height_);

        Gdiplus::Pen minorPen(Gdiplus::Color(22, 148, 163, 184), 1.0f);
        Gdiplus::Pen majorPen(Gdiplus::Color(45, 148, 163, 184), 1.0f);
        Gdiplus::Pen axisPen(Gdiplus::Color(65, 56, 189, 248), 1.0f);

        constexpr int kMinorStep = 40;
        constexpr int kMajorStep = 200;

        for (int x = kMinorStep; x < width_; x += kMinorStep)
        {
            const float fx = static_cast<float>(x);
            g.DrawLine((x % kMajorStep == 0) ? &majorPen : &minorPen, fx, 0.0f, fx, h);
        }
        for (int y = kMinorStep; y < height_; y += kMinorStep)
        {
            const float fy = static_cast<float>(y);
            g.DrawLine((y % kMajorStep == 0) ? &majorPen : &minorPen, 0.0f, fy, w, fy);
        }

        // Center crosshair for screen-symmetry & dead-zone testing
        const float cx = w * 0.5f;
        const float cy = h * 0.5f;
        g.DrawLine(&axisPen, cx, 0.0f, cx, h);
        g.DrawLine(&axisPen, 0.0f, cy, w, cy);

        // Edge border highlight (1px inside screen bounds) to verify edge-to-edge full-screen reach
        Gdiplus::Pen edgePen(Gdiplus::Color(90, 56, 189, 248), 1.0f);
        g.DrawRectangle(&edgePen, 0.5f, 0.5f, w - 1.0f, h - 1.0f);
    }

    void CanvasRenderer::DrawStroke(Gdiplus::Graphics& g, const Stroke& stroke, bool showEventPoints) const
    {
        if (stroke.points.empty())
        {
            return;
        }

        const Gdiplus::Color baseColor = GetStrokeColor(stroke);

        // Draw connecting path segments
        if (stroke.points.size() == 1)
        {
            const InputPoint& p = stroke.points[0];
            const float radius = (stroke.source == InputSourceType::Pen)
                ? (1.5f + p.pressure * 5.0f)
                : 2.5f;
            Gdiplus::SolidBrush brush(baseColor);
            g.FillEllipse(&brush, p.x - radius, p.y - radius, radius * 2.0f, radius * 2.0f);
        }
        else if (stroke.source == InputSourceType::Pen)
        {
            // Variable-width path per segment driven by pen pressure
            Gdiplus::Pen pen(baseColor, 2.0f);
            pen.SetStartCap(Gdiplus::LineCapRound);
            pen.SetEndCap(Gdiplus::LineCapRound);
            pen.SetLineJoin(Gdiplus::LineJoinRound);

            for (size_t i = 1; i < stroke.points.size(); ++i)
            {
                const InputPoint& a = stroke.points[i - 1];
                const InputPoint& b = stroke.points[i];
                const float avgPressure = (a.pressure + b.pressure) * 0.5f;
                const float width = (stroke.penMode == PenToolMode::Eraser)
                    ? (4.0f + avgPressure * 14.0f)
                    : (1.5f + avgPressure * 10.0f);
                pen.SetWidth(width);
                g.DrawLine(&pen, a.x, a.y, b.x, b.y);
            }
        }
        else
        {
            std::vector<Gdiplus::PointF> pts;
            pts.reserve(stroke.points.size());
            for (const InputPoint& p : stroke.points)
            {
                pts.emplace_back(p.x, p.y);
            }

            Gdiplus::Pen pen(baseColor, 3.0f);
            pen.SetStartCap(Gdiplus::LineCapRound);
            pen.SetEndCap(Gdiplus::LineCapRound);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawLines(&pen, pts.data(), static_cast<INT>(pts.size()));
        }

        // Draw raw event sample nodes along the path
        if (showEventPoints)
        {
            Gdiplus::SolidBrush darkCore(Gdiplus::Color(220, 11, 17, 32));
            Gdiplus::SolidBrush primaryDot(Gdiplus::Color(245, 248, 250, 252));
            Gdiplus::Pen coalescedRing(Gdiplus::Color(210, 255, 255, 255), 1.2f);
            Gdiplus::Pen rimPen(baseColor, 1.3f);

            for (const InputPoint& p : stroke.points)
            {
                if (p.isCoalesced)
                {
                    const float r = 2.4f;
                    g.DrawEllipse(&coalescedRing, p.x - r, p.y - r, r * 2.0f, r * 2.0f);
                }
                else
                {
                    const float r = 2.8f;
                    g.FillEllipse(&darkCore, p.x - (r + 1.0f), p.y - (r + 1.0f), (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);
                    g.FillEllipse(&primaryDot, p.x - r, p.y - r, r * 2.0f, r * 2.0f);
                    g.DrawEllipse(&rimPen, p.x - (r + 0.8f), p.y - (r + 0.8f), (r + 0.8f) * 2.0f, (r + 0.8f) * 2.0f);
                }
            }
        }
    }

    void CanvasRenderer::DrawLivePointers(Gdiplus::Graphics& g, const CanvasState& state) const
    {
        Gdiplus::FontFamily fontFamily(L"Segoe UI");
        Gdiplus::Font badgeFont(&fontFamily, 10.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(Gdiplus::Color(245, 248, 250, 252));
        Gdiplus::SolidBrush badgeBg(Gdiplus::Color(200, 15, 23, 42));

        for (const auto& kv : state.livePointers)
        {
            const ActivePointerState& ptr = kv.second;
            const InputPoint& pt = ptr.latestPoint;
            const Gdiplus::Color color = GetSourceColor(ptr.source, ptr.penMode, ptr.mouseButton, ptr.pointerId);

            if (ptr.source == InputSourceType::Touch)
            {
                const float cw = (std::max)(18.0f, pt.contactWidth);
                const float ch = (std::max)(18.0f, pt.contactHeight);

                Gdiplus::Color fillCol(60, color.GetR(), color.GetG(), color.GetB());
                Gdiplus::SolidBrush fillBrush(fillCol);
                Gdiplus::Pen ringPen(color, 1.8f);

                Gdiplus::GraphicsState saved = g.Save();
                g.TranslateTransform(pt.x, pt.y);
                if (pt.rotation != 0)
                {
                    g.RotateTransform(static_cast<float>(pt.rotation));
                }
                g.FillEllipse(&fillBrush, -cw * 0.5f, -ch * 0.5f, cw, ch);
                g.DrawEllipse(&ringPen, -cw * 0.5f, -ch * 0.5f, cw, ch);
                g.Restore(saved);

                // Crosshair center
                g.DrawLine(&ringPen, pt.x - 8.0f, pt.y, pt.x + 8.0f, pt.y);
                g.DrawLine(&ringPen, pt.x, pt.y - 8.0f, pt.x, pt.y + 8.0f);
            }
            else if (ptr.source == InputSourceType::Pen)
            {
                const float radius = ptr.inContact ? (10.0f + pt.pressure * 22.0f) : 14.0f;
                Gdiplus::Pen ringPen(color, ptr.inContact ? 2.0f : 1.4f);
                if (!ptr.inContact)
                {
                    ringPen.SetDashStyle(Gdiplus::DashStyleDash);
                }
                g.DrawEllipse(&ringPen, pt.x - radius, pt.y - radius, radius * 2.0f, radius * 2.0f);

                // Tilt vector indicator
                if (pt.tiltX != 0 || pt.tiltY != 0)
                {
                    const float tx = pt.x + static_cast<float>(pt.tiltX) * 0.65f;
                    const float ty = pt.y + static_cast<float>(pt.tiltY) * 0.65f;
                    Gdiplus::Pen tiltPen(Gdiplus::Color(220, 248, 250, 252), 1.6f);
                    g.DrawLine(&tiltPen, pt.x, pt.y, tx, ty);
                    Gdiplus::SolidBrush tipBrush(color);
                    g.FillEllipse(&tipBrush, tx - 3.0f, ty - 3.0f, 6.0f, 6.0f);
                }

                // Precision crosshair
                g.DrawLine(&ringPen, pt.x - 6.0f, pt.y, pt.x + 6.0f, pt.y);
                g.DrawLine(&ringPen, pt.x, pt.y - 6.0f, pt.x, pt.y + 6.0f);
            }
            else // Mouse
            {
                const float radius = ptr.inContact ? 11.0f : 8.0f;
                Gdiplus::Pen ringPen(color, ptr.inContact ? 2.0f : 1.2f);
                g.DrawEllipse(&ringPen, pt.x - radius, pt.y - radius, radius * 2.0f, radius * 2.0f);
            }

            if (state.showTelemetry)
            {
                wchar_t label[96]{};
                if (ptr.source == InputSourceType::Pen)
                {
                    swprintf_s(
                        label,
                        L"Pen #%u (%s) P=%.0f%% (%.0f,%.0f)",
                        ptr.pointerId,
                        ptr.inContact ? PenModeToString(ptr.penMode) : L"Hover",
                        pt.pressure * 100.0f,
                        pt.x,
                        pt.y);
                }
                else if (ptr.source == InputSourceType::Touch)
                {
                    swprintf_s(
                        label,
                        L"Touch #%u %.0fx%.0f (%.0f,%.0f)",
                        ptr.pointerId,
                        pt.contactWidth,
                        pt.contactHeight,
                        pt.x,
                        pt.y);
                }
                else
                {
                    swprintf_s(
                        label,
                        L"Mouse [%s] (%.0f,%.0f)",
                        MouseButtonToString(ptr.mouseButton),
                        pt.x,
                        pt.y);
                }

                Gdiplus::RectF measured;
                g.MeasureString(label, -1, &badgeFont, Gdiplus::PointF(0, 0), &measured);
                float bx = pt.x + 14.0f;
                float by = pt.y - measured.Height - 10.0f;
                if (bx + measured.Width + 10.0f > static_cast<float>(width_))
                {
                    bx = pt.x - measured.Width - 20.0f;
                }
                if (by < 4.0f)
                {
                    by = pt.y + 16.0f;
                }

                Gdiplus::RectF box(bx, by, measured.Width + 10.0f, measured.Height + 4.0f);
                Gdiplus::Pen boxBorder(Gdiplus::Color(150, color.GetR(), color.GetG(), color.GetB()), 1.0f);
                DrawRoundedRect(g, box, 4.0f, &badgeBg, &boxBorder);
                g.DrawString(label, -1, &badgeFont, Gdiplus::PointF(bx + 5.0f, by + 2.0f), &textBrush);
            }
        }
    }

    void CanvasRenderer::DrawHud(Gdiplus::Graphics& g, const CanvasState& state)
    {
        hudButtons_.clear();

        Gdiplus::FontFamily uiFamily(L"Segoe UI");
        Gdiplus::FontFamily monoFamily(L"Consolas");
        Gdiplus::Font titleFont(&uiFamily, 13.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font bodyFont(&uiFamily, 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font btnFont(&uiFamily, 11.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font monoFont(&monoFamily, 11.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

        Gdiplus::SolidBrush panelBg(Gdiplus::Color(205, 15, 23, 42));
        Gdiplus::Pen panelBorder(Gdiplus::Color(140, 71, 85, 105), 1.0f);
        Gdiplus::SolidBrush textPrimary(Gdiplus::Color(245, 248, 250, 252));
        Gdiplus::SolidBrush textMuted(Gdiplus::Color(220, 148, 163, 184));

        // When HUD is hidden, render ZERO buttons and ZERO hitboxes so all corners/edges
        // behave identically as a pure unobstructed canvas.
        if (!state.showHud)
        {
            if (state.showPureModeToast)
            {
                const wchar_t* toast = L"Pure Canvas Mode (no HUD buttons)  \u2022  Press H or Tab to show HUD";
                Gdiplus::RectF measured;
                g.MeasureString(toast, -1, &bodyFont, Gdiplus::PointF(0, 0), &measured);
                const float tw = measured.Width + 24.0f;
                const float th = 30.0f;
                const float tx = (static_cast<float>(width_) - tw) * 0.5f;
                const float ty = static_cast<float>(height_) - th - 20.0f;
                if (tx > 0.0f && ty > 0.0f)
                {
                    Gdiplus::RectF toastRect(tx, ty, tw, th);
                    DrawRoundedRect(g, toastRect, 8.0f, &panelBg, &panelBorder);
                    Gdiplus::StringFormat sf;
                    sf.SetAlignment(Gdiplus::StringAlignmentCenter);
                    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                    g.DrawString(toast, -1, &bodyFont, toastRect, &sf, &textPrimary);
                }
            }
            return;
        }

        // Top-right action toolbar
        const float margin = 12.0f;
        const float btnHeight = 28.0f;
        const float gap = 6.0f;

        std::vector<HudButtonHitbox> buttonsToDraw;
        buttonsToDraw.push_back({
            HudAction::ToggleFullScreen,
            Gdiplus::RectF{},
            state.fullScreenMode == FullScreenMode::SingleMonitor ? L"Exit Full (F11)" : L"Full Screen (F11)",
            state.fullScreenMode == FullScreenMode::SingleMonitor
        });
        buttonsToDraw.push_back({
            HudAction::ToggleSpanAllMonitors,
            Gdiplus::RectF{},
            L"Span All (Shift+F11)",
            state.fullScreenMode == FullScreenMode::AllMonitors
        });
        buttonsToDraw.push_back({
            HudAction::TogglePoints,
            Gdiplus::RectF{},
            state.showEventPoints ? L"Points: ON (P)" : L"Points: OFF (P)",
            state.showEventPoints
        });
        buttonsToDraw.push_back({
            HudAction::ToggleGrid,
            Gdiplus::RectF{},
            state.showGrid ? L"Grid: ON (G)" : L"Grid: OFF (G)",
            state.showGrid
        });
        buttonsToDraw.push_back({
            HudAction::ToggleEdgeGestures,
            Gdiplus::RectF{},
            state.disableEdgeGestures ? L"Edge Gestures: OFF (E)" : L"Edge Gestures: ON (E)",
            state.disableEdgeGestures
        });
        buttonsToDraw.push_back({ HudAction::Undo, Gdiplus::RectF{}, L"Undo (Ctrl+Z)", false });
        buttonsToDraw.push_back({ HudAction::Clear, Gdiplus::RectF{}, L"Clear (C)", false });
        buttonsToDraw.push_back({ HudAction::ToggleHud, Gdiplus::RectF{}, L"Hide (H)", false });

        const float panelWidth = (std::min)(430.0f, static_cast<float>(width_) - margin * 2.0f);
        const float minButtonLeft = (width_ > 700) ? (margin + panelWidth + 12.0f) : margin;
        float rightEdge = static_cast<float>(width_) - margin;
        float currentY = margin;
        for (int i = static_cast<int>(buttonsToDraw.size()) - 1; i >= 0; --i)
        {
            HudButtonHitbox& btn = buttonsToDraw[static_cast<size_t>(i)];
            Gdiplus::RectF measured;
            g.MeasureString(btn.label.c_str(), -1, &btnFont, Gdiplus::PointF(0, 0), &measured);
            const float bw = measured.Width + 18.0f;
            if (rightEdge - bw < minButtonLeft && rightEdge < static_cast<float>(width_) - margin - 1.0f)
            {
                rightEdge = static_cast<float>(width_) - margin;
                currentY += btnHeight + gap;
            }
            btn.bounds = Gdiplus::RectF(rightEdge - bw, currentY, bw, btnHeight);
            rightEdge = btn.bounds.X - gap;
        }
        const float toolbarBottom = currentY + btnHeight;

        for (const HudButtonHitbox& btn : buttonsToDraw)
        {
            Gdiplus::SolidBrush fill(btn.active ? Gdiplus::Color(220, 14, 116, 144) : Gdiplus::Color(210, 30, 41, 59));
            Gdiplus::Pen border(btn.active ? Gdiplus::Color(230, 56, 189, 248) : Gdiplus::Color(150, 71, 85, 105), 1.0f);
            DrawRoundedRect(g, btn.bounds, 6.0f, &fill, &border);

            Gdiplus::StringFormat sf;
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(btn.label.c_str(), -1, &btnFont, btn.bounds, &sf, &textPrimary);

            hudButtons_.push_back(btn);
        }

        if (!state.showHud)
        {
            return;
        }

        // Top-left Telemetry & Event Log Panel (shifts below toolbar on very narrow windows)
        const float panelTop = (width_ <= 700) ? (toolbarBottom + 8.0f) : margin;
        const float logRows = static_cast<float>((std::min<size_t>)(state.eventLog.size(), 8));
        const float panelHeight = 148.0f + logRows * 16.0f + (logRows > 0 ? 18.0f : 0.0f);
        Gdiplus::RectF panelRect(margin, panelTop, panelWidth, panelHeight);
        DrawRoundedRect(g, panelRect, 8.0f, &panelBg, &panelBorder);

        float x = margin + 12.0f;
        float y = panelTop + 10.0f;

        const wchar_t* modeStr = L"Windowed";
        if (state.fullScreenMode == FullScreenMode::SingleMonitor) modeStr = L"Full Screen";
        else if (state.fullScreenMode == FullScreenMode::AllMonitors) modeStr = L"All Monitors";

        wchar_t header[128]{};
        swprintf_s(header, L"Win32 WndProc Input Visualizer v%s  \u2022  %dx%d (%s)", APP_VERSION_SHORT_W, width_, height_, modeStr);
        g.DrawString(header, -1, &titleFont, Gdiplus::PointF(x, y), &textPrimary);
        y += 22.0f;

        // Color Legend row
        struct LegendItem { const wchar_t* name; Gdiplus::Color col; };
        const LegendItem legend[] = {
            { L"Mouse",  Gdiplus::Color(255, 56, 189, 248) },
            { L"Touch",  Gdiplus::Color(255, 52, 211, 153) },
            { L"Pen",    Gdiplus::Color(255, 251, 191, 36) },
            { L"Barrel", Gdiplus::Color(255, 167, 139, 250) },
            { L"Eraser", Gdiplus::Color(255, 251, 113, 133) },
        };
        float lx = x;
        for (const auto& item : legend)
        {
            Gdiplus::SolidBrush dotBrush(item.col);
            g.FillEllipse(&dotBrush, lx, y + 3.0f, 8.0f, 8.0f);
            g.DrawString(item.name, -1, &bodyFont, Gdiplus::PointF(lx + 12.0f, y), &textMuted);
            Gdiplus::RectF m;
            g.MeasureString(item.name, -1, &bodyFont, Gdiplus::PointF(0, 0), &m);
            lx += m.Width + 22.0f;
        }
        y += 22.0f;

        // Counters row
        wchar_t counts[160]{};
        swprintf_s(
            counts,
            L"Strokes: %zu   Points: %llu   Events: %llu  (M:%llu  T:%llu  P:%llu)",
            state.completedStrokes.size() + state.activeStrokes.size(),
            static_cast<unsigned long long>(state.totalPoints),
            static_cast<unsigned long long>(state.totalEvents),
            static_cast<unsigned long long>(state.mouseEvents),
            static_cast<unsigned long long>(state.touchEvents),
            static_cast<unsigned long long>(state.penEvents));
        g.DrawString(counts, -1, &bodyFont, Gdiplus::PointF(x, y), &textPrimary);
        y += 20.0f;

        // Shortcuts hint
        g.DrawString(
            L"F11 Full  |  Shift+F11 All  |  Esc Exit  |  H/Tab HUD  |  P Pts  |  G Grid  |  E Edge",
            -1,
            &bodyFont,
            Gdiplus::PointF(x, y),
            &textMuted);
        y += 22.0f;

        // Divider
        Gdiplus::Pen dividerPen(Gdiplus::Color(90, 71, 85, 105), 1.0f);
        g.DrawLine(&dividerPen, x, y, panelRect.X + panelRect.Width - 12.0f, y);
        y += 6.0f;

        g.DrawString(L"Recent WndProc Input Messages:", -1, &bodyFont, Gdiplus::PointF(x, y), &textMuted);
        y += 18.0f;

        size_t shown = 0;
        for (const EventLogEntry& entry : state.eventLog)
        {
            if (shown >= 8)
            {
                break;
            }
            const Gdiplus::Color srcCol = GetSourceColor(entry.source, PenToolMode::Nib, MouseButtonType::Left, entry.pointerId);
            Gdiplus::SolidBrush srcBrush(srcCol);

            wchar_t line[192]{};
            if (entry.pointerId == kMousePointerId)
            {
                swprintf_s(
                    line,
                    L"%-18s (%.0f, %.0f) %s",
                    entry.messageName.c_str(),
                    entry.x,
                    entry.y,
                    entry.details.c_str());
            }
            else
            {
                swprintf_s(
                    line,
                    L"%-18s #%u (%.0f, %.0f) x%u %s",
                    entry.messageName.c_str(),
                    entry.pointerId,
                    entry.x,
                    entry.y,
                    entry.sampleCount,
                    entry.details.c_str());
            }

            g.DrawString(line, -1, &monoFont, Gdiplus::PointF(x, y), &srcBrush);
            y += 16.0f;
            ++shown;
        }
    }

    Gdiplus::Color CanvasRenderer::GetStrokeColor(const Stroke& stroke)
    {
        return GetSourceColor(stroke.source, stroke.penMode, stroke.mouseButton, stroke.colorIndex);
    }

    Gdiplus::Color CanvasRenderer::GetSourceColor(
        InputSourceType source,
        PenToolMode penMode,
        MouseButtonType mouseBtn,
        UINT32 colorIndex)
    {
        if (source == InputSourceType::Touch)
        {
            return TouchPaletteColor(colorIndex);
        }
        if (source == InputSourceType::Pen)
        {
            switch (penMode)
            {
            case PenToolMode::Eraser: return Gdiplus::Color(255, 251, 113, 133); // Rose
            case PenToolMode::Barrel: return Gdiplus::Color(255, 167, 139, 250); // Violet
            default:                  return Gdiplus::Color(255, 251, 191, 36);  // Amber
            }
        }
        // Mouse
        switch (mouseBtn)
        {
        case MouseButtonType::Right:  return Gdiplus::Color(255, 129, 140, 248); // Indigo
        case MouseButtonType::Middle: return Gdiplus::Color(255, 45, 212, 191);  // Teal
        case MouseButtonType::X1:
        case MouseButtonType::X2:     return Gdiplus::Color(255, 96, 165, 250);  // Blue
        default:                      return Gdiplus::Color(255, 56, 189, 248);  // Cyan
        }
    }
}
