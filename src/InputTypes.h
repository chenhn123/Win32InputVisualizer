#pragma once

#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

namespace win32viz
{
    constexpr UINT32 kMousePointerId = 0xFFFFFFFEu;
    constexpr size_t kMaxEventLogEntries = 12;

    enum class InputSourceType
    {
        Mouse,
        Touch,
        Pen
    };

    enum class PenToolMode
    {
        Nib,
        Barrel,
        Eraser
    };

    enum class MouseButtonType
    {
        None,
        Left,
        Right,
        Middle,
        X1,
        X2
    };

    enum class FullScreenMode
    {
        Windowed,
        SingleMonitor,
        AllMonitors
    };

    struct InputPoint
    {
        float x = 0.0f;
        float y = 0.0f;
        float pressure = 0.5f;       // Normalized 0.0..1.0
        int tiltX = 0;               // Degrees (-90..90)
        int tiltY = 0;               // Degrees (-90..90)
        UINT32 rotation = 0;         // Degrees (0..359)
        float contactWidth = 0.0f;   // Touch contact width in client pixels
        float contactHeight = 0.0f;  // Touch contact height in client pixels
        DWORD timestampMs = 0;
        bool isCoalesced = false;    // True when extracted from pointer history
    };

    struct Stroke
    {
        UINT64 strokeId = 0;
        UINT32 pointerId = 0;
        InputSourceType source = InputSourceType::Mouse;
        PenToolMode penMode = PenToolMode::Nib;
        MouseButtonType mouseButton = MouseButtonType::None;
        UINT32 colorIndex = 0;
        std::vector<InputPoint> points;
        bool isActive = true;
    };

    struct ActivePointerState
    {
        UINT32 pointerId = 0;
        InputSourceType source = InputSourceType::Mouse;
        PenToolMode penMode = PenToolMode::Nib;
        MouseButtonType mouseButton = MouseButtonType::None;
        bool inContact = false;
        bool inRange = false;
        InputPoint latestPoint;
    };

    struct EventLogEntry
    {
        std::wstring messageName;
        InputSourceType source = InputSourceType::Mouse;
        UINT32 pointerId = 0;
        float x = 0.0f;
        float y = 0.0f;
        float pressure = 0.0f;
        UINT32 sampleCount = 1;
        std::wstring details;
    };

    struct CanvasState
    {
        std::vector<Stroke> completedStrokes;
        std::unordered_map<UINT32, Stroke> activeStrokes;
        std::unordered_map<UINT32, ActivePointerState> livePointers;
        std::deque<EventLogEntry> eventLog;

        UINT64 nextStrokeId = 1;
        UINT64 totalPoints = 0;
        UINT64 totalEvents = 0;
        UINT64 mouseEvents = 0;
        UINT64 touchEvents = 0;
        UINT64 penEvents = 0;

        bool showEventPoints = true;
        bool showGrid = true;
        bool showHud = true;
        bool showTelemetry = true;
        bool showPureModeToast = false;
        bool disableEdgeGestures = true;

        FullScreenMode fullScreenMode = FullScreenMode::Windowed;

        void ClearStrokes()
        {
            completedStrokes.clear();
            activeStrokes.clear();
            totalPoints = 0;
        }

        bool UndoLastStroke()
        {
            if (completedStrokes.empty())
            {
                return false;
            }
            const size_t removedPoints = completedStrokes.back().points.size();
            completedStrokes.pop_back();
            totalPoints = (totalPoints >= removedPoints) ? (totalPoints - removedPoints) : 0;
            return true;
        }
    };

    inline const wchar_t* InputSourceToString(InputSourceType source)
    {
        switch (source)
        {
        case InputSourceType::Mouse: return L"Mouse";
        case InputSourceType::Touch: return L"Touch";
        case InputSourceType::Pen:   return L"Pen";
        default:                     return L"Unknown";
        }
    }

    inline const wchar_t* PenModeToString(PenToolMode mode)
    {
        switch (mode)
        {
        case PenToolMode::Nib:    return L"Nib";
        case PenToolMode::Barrel: return L"Barrel";
        case PenToolMode::Eraser: return L"Eraser";
        default:                  return L"Nib";
        }
    }

    inline const wchar_t* MouseButtonToString(MouseButtonType btn)
    {
        switch (btn)
        {
        case MouseButtonType::Left:   return L"Left";
        case MouseButtonType::Right:  return L"Right";
        case MouseButtonType::Middle: return L"Middle";
        case MouseButtonType::X1:     return L"X1";
        case MouseButtonType::X2:     return L"X2";
        default:                      return L"Hover";
        }
    }
}
