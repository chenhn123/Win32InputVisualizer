#include "InputHandler.h"

#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace win32viz
{
    namespace
    {
        constexpr uint32_t kMiWpSignatureMask = 0xFFFFFF00u;
        constexpr uint32_t kMiWpSignature = 0xFF515700u;
        constexpr float kMaxPenPressure = 1024.0f;

        float NormalizePressure(UINT32 rawPressure, float fallback)
        {
            if (rawPressure == 0)
            {
                return fallback;
            }
            const float normalized = static_cast<float>(rawPressure) / kMaxPenPressure;
            return std::clamp(normalized, 0.02f, 1.0f);
        }
    }

    InputHandler::InputHandler(CanvasState& state)
        : state_(state)
    {
    }

    void InputHandler::ResetTracking()
    {
        trackingMouseLeave_ = false;
        state_.activeStrokes.clear();
        state_.livePointers.clear();
    }

    bool InputHandler::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result)
    {
        switch (msg)
        {
        case WM_POINTERENTER:
        case WM_POINTERLEAVE:
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP:
        case WM_POINTERCAPTURECHANGED:
        case WM_POINTERWHEEL:
        case WM_POINTERHWHEEL:
            return HandlePointerMessage(hwnd, msg, wParam, lParam, result);

        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN:
        case WM_MOUSEMOVE:
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
        case WM_XBUTTONUP:
        case WM_MOUSELEAVE:
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
        case WM_CAPTURECHANGED:
            return HandleMouseMessage(hwnd, msg, wParam, lParam, result);

        default:
            return false;
        }
    }

    bool InputHandler::HandlePointerMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM /*lParam*/, LRESULT& result)
    {
        const UINT32 pointerId = GET_POINTERID_WPARAM(wParam);
        POINTER_INPUT_TYPE pointerType = PT_POINTER;
        if (!GetPointerType(pointerId, &pointerType))
        {
            // Fallback to basic pointer info if GetPointerType fails (e.g., pointer already gone)
            POINTER_INFO info{};
            if (GetPointerInfo(pointerId, &info))
            {
                pointerType = info.pointerType;
            }
            else if (msg == WM_POINTERLEAVE || msg == WM_POINTERCAPTURECHANGED)
            {
                FinishStroke(pointerId, msg == WM_POINTERCAPTURECHANGED);
                state_.livePointers.erase(pointerId);
                result = 0;
                return true;
            }
            else
            {
                return false;
            }
        }

        // Only handle Touch, Pen, or Pointer-wrapped Mouse
        InputSourceType source = InputSourceType::Touch;
        if (pointerType == PT_PEN)
        {
            source = InputSourceType::Pen;
        }
        else if (pointerType == PT_TOUCH)
        {
            source = InputSourceType::Touch;
        }
        else if (pointerType == PT_MOUSE)
        {
            source = InputSourceType::Mouse;
        }
        else
        {
            return false;
        }

        if (msg == WM_POINTERWHEEL || msg == WM_POINTERHWHEEL)
        {
            POINTER_INFO info{};
            if (GetPointerInfo(pointerId, &info))
            {
                const POINT clientPt = ScreenToClientPoint(hwnd, info.ptPixelLocation);
                InputPoint pt;
                pt.x = static_cast<float>(clientPt.x);
                pt.y = static_cast<float>(clientPt.y);
                pt.timestampMs = info.dwTime;
                const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                wchar_t buf[64]{};
                swprintf_s(buf, L"delta=%d", delta);
                RecordEvent(PointerMessageName(msg), source, pointerId, pt, 1, buf);
            }
            result = 0;
            return true;
        }

        std::vector<InputPoint> samples;
        PenToolMode penMode = PenToolMode::Nib;
        bool inContact = false;
        bool inRange = false;
        bool canceled = false;

        ExtractPointerSamples(hwnd, pointerId, pointerType, samples, penMode, inContact, inRange, canceled);

        if (msg == WM_POINTERLEAVE)
        {
            FinishStroke(pointerId, canceled);
            state_.livePointers.erase(pointerId);
            if (!samples.empty())
            {
                RecordEvent(PointerMessageName(msg), source, pointerId, samples.back(), 1, L"left window");
            }
            result = 0;
            return true;
        }

        if (msg == WM_POINTERCAPTURECHANGED)
        {
            FinishStroke(pointerId, true);
            state_.livePointers.erase(pointerId);
            if (!samples.empty())
            {
                RecordEvent(PointerMessageName(msg), source, pointerId, samples.back(), 1, L"capture lost");
            }
            result = 0;
            return true;
        }

        if (samples.empty())
        {
            result = 0;
            return true;
        }

        const InputPoint& latest = samples.back();
        const UINT32 sampleCount = static_cast<UINT32>(samples.size());

        std::wstring details;
        if (source == InputSourceType::Pen)
        {
            wchar_t buf[96]{};
            swprintf_s(
                buf,
                L"%s P=%.0f%% tilt=(%d,%d)",
                PenModeToString(penMode),
                latest.pressure * 100.0f,
                latest.tiltX,
                latest.tiltY);
            details = buf;
        }
        else if (source == InputSourceType::Touch)
        {
            wchar_t buf[96]{};
            swprintf_s(
                buf,
                L"%s rect=%.0fx%.0f",
                inContact ? L"Contact" : L"Hover",
                latest.contactWidth,
                latest.contactHeight);
            details = buf;
        }
        else
        {
            details = inContact ? L"Drag" : L"Hover";
        }

        if (canceled)
        {
            FinishStroke(pointerId, true);
            state_.livePointers.erase(pointerId);
            RecordEvent(PointerMessageName(msg), source, pointerId, latest, sampleCount, L"CANCELED");
            result = 0;
            return true;
        }

        if (msg == WM_POINTERDOWN)
        {
            BeginStroke(pointerId, source, penMode, MouseButtonType::Left, samples);
            UpdateLivePointer(pointerId, source, penMode, MouseButtonType::Left, true, true, latest);
        }
        else if (msg == WM_POINTERUPDATE)
        {
            if (inContact)
            {
                if (state_.activeStrokes.find(pointerId) == state_.activeStrokes.end())
                {
                    BeginStroke(pointerId, source, penMode, MouseButtonType::Left, samples);
                }
                else
                {
                    AppendSamples(pointerId, source, penMode, MouseButtonType::Left, samples);
                }
            }
            UpdateLivePointer(pointerId, source, penMode, MouseButtonType::Left, inContact, inRange, latest);
        }
        else if (msg == WM_POINTERUP)
        {
            if (state_.activeStrokes.find(pointerId) != state_.activeStrokes.end())
            {
                AppendSamples(pointerId, source, penMode, MouseButtonType::Left, samples);
                FinishStroke(pointerId, false);
            }
            if (inRange)
            {
                UpdateLivePointer(pointerId, source, penMode, MouseButtonType::Left, false, true, latest);
            }
            else
            {
                state_.livePointers.erase(pointerId);
            }
        }
        else if (msg == WM_POINTERENTER)
        {
            UpdateLivePointer(pointerId, source, penMode, MouseButtonType::Left, inContact, inRange, latest);
        }

        RecordEvent(PointerMessageName(msg), source, pointerId, latest, sampleCount, details);

        // Returning 0 prevents Windows from promoting touch/pen into legacy mouse messages.
        result = 0;
        return true;
    }

    bool InputHandler::HandleMouseMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result)
    {
        if (msg == WM_CAPTURECHANGED)
        {
            if (reinterpret_cast<HWND>(lParam) != hwnd)
            {
                FinishStroke(kMousePointerId, false);
            }
            return false;
        }

        if (msg == WM_MOUSELEAVE)
        {
            trackingMouseLeave_ = false;
            if (state_.activeStrokes.find(kMousePointerId) == state_.activeStrokes.end())
            {
                state_.livePointers.erase(kMousePointerId);
            }
            return false;
        }

        // Ignore legacy mouse messages synthesized from Touch/Pen by Windows
        if (IsSynthesizedMouseEvent())
        {
            return false;
        }

        if (msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL)
        {
            POINT screenPt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            const POINT clientPt = ScreenToClientPoint(hwnd, screenPt);
            InputPoint pt;
            pt.x = static_cast<float>(clientPt.x);
            pt.y = static_cast<float>(clientPt.y);
            pt.timestampMs = GetTickCount();
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            wchar_t buf[64]{};
            swprintf_s(buf, L"delta=%d", delta);
            RecordEvent(MouseMessageName(msg), InputSourceType::Mouse, kMousePointerId, pt, 1, buf);
            result = 0;
            return true;
        }

        InputPoint pt;
        pt.x = static_cast<float>(GET_X_LPARAM(lParam));
        pt.y = static_cast<float>(GET_Y_LPARAM(lParam));
        pt.pressure = 0.5f;
        pt.timestampMs = GetTickCount();

        if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_XBUTTONDOWN)
        {
            const MouseButtonType btn = MouseButtonFromMessage(msg, wParam);
            SetCapture(hwnd);

            std::vector<InputPoint> samples{ pt };
            if (state_.activeStrokes.find(kMousePointerId) == state_.activeStrokes.end())
            {
                BeginStroke(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, btn, samples);
            }
            else
            {
                AppendSamples(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, btn, samples);
            }
            UpdateLivePointer(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, btn, true, true, pt);
            RecordEvent(MouseMessageName(msg), InputSourceType::Mouse, kMousePointerId, pt, 1, MouseButtonToString(btn));

            result = (msg == WM_XBUTTONDOWN) ? TRUE : 0;
            return true;
        }

        if (msg == WM_MOUSEMOVE)
        {
            if (!trackingMouseLeave_)
            {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                if (TrackMouseEvent(&tme))
                {
                    trackingMouseLeave_ = true;
                }
            }

            const MouseButtonType activeBtn = ActiveMouseButtonFromWParam(wParam);
            const bool isDragging = (activeBtn != MouseButtonType::None);

            if (isDragging)
            {
                std::vector<InputPoint> samples{ pt };
                if (state_.activeStrokes.find(kMousePointerId) == state_.activeStrokes.end())
                {
                    BeginStroke(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, activeBtn, samples);
                }
                else
                {
                    AppendSamples(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, activeBtn, samples);
                }
            }

            UpdateLivePointer(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, activeBtn, isDragging, true, pt);
            RecordEvent(
                MouseMessageName(msg),
                InputSourceType::Mouse,
                kMousePointerId,
                pt,
                1,
                isDragging ? MouseButtonToString(activeBtn) : L"Hover");

            result = 0;
            return true;
        }

        if (msg == WM_LBUTTONUP || msg == WM_RBUTTONUP || msg == WM_MBUTTONUP || msg == WM_XBUTTONUP)
        {
            const MouseButtonType releasedBtn = MouseButtonFromMessage(msg, wParam);
            const MouseButtonType remainingBtn = ActiveMouseButtonFromWParam(wParam);

            if (state_.activeStrokes.find(kMousePointerId) != state_.activeStrokes.end())
            {
                std::vector<InputPoint> samples{ pt };
                AppendSamples(kMousePointerId, InputSourceType::Mouse, PenToolMode::Nib, releasedBtn, samples);
                if (remainingBtn == MouseButtonType::None)
                {
                    FinishStroke(kMousePointerId, false);
                }
            }

            if (remainingBtn == MouseButtonType::None && GetCapture() == hwnd)
            {
                ReleaseCapture();
            }

            UpdateLivePointer(
                kMousePointerId,
                InputSourceType::Mouse,
                PenToolMode::Nib,
                remainingBtn,
                remainingBtn != MouseButtonType::None,
                true,
                pt);

            RecordEvent(
                MouseMessageName(msg),
                InputSourceType::Mouse,
                kMousePointerId,
                pt,
                1,
                MouseButtonToString(releasedBtn));

            result = (msg == WM_XBUTTONUP) ? TRUE : 0;
            return true;
        }

        return false;
    }

    void InputHandler::ExtractPointerSamples(
        HWND hwnd,
        UINT32 pointerId,
        POINTER_INPUT_TYPE pointerType,
        std::vector<InputPoint>& outPoints,
        PenToolMode& outPenMode,
        bool& outInContact,
        bool& outInRange,
        bool& outCanceled) const
    {
        outPoints.clear();
        outPenMode = PenToolMode::Nib;
        outInContact = false;
        outInRange = false;
        outCanceled = false;

        if (pointerType == PT_PEN)
        {
            UINT32 count = 0;
            std::vector<POINTER_PEN_INFO> history;
            if (GetPointerPenInfoHistory(pointerId, &count, nullptr) && count > 0)
            {
                history.resize(count);
                if (!GetPointerPenInfoHistory(pointerId, &count, history.data()))
                {
                    history.clear();
                }
            }
            if (history.empty())
            {
                POINTER_PEN_INFO single{};
                if (GetPointerPenInfo(pointerId, &single))
                {
                    history.push_back(single);
                }
            }

            if (!history.empty())
            {
                // Index 0 is the newest event in Windows pointer history.
                const POINTER_PEN_INFO& newest = history[0];
                outPenMode = DetectPenMode(newest.penFlags);
                outInContact = (newest.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
                outInRange = (newest.pointerInfo.pointerFlags & POINTER_FLAG_INRANGE) != 0;
                outCanceled = (newest.pointerInfo.pointerFlags & POINTER_FLAG_CANCELED) != 0;

                outPoints.reserve(history.size());
                for (int i = static_cast<int>(history.size()) - 1; i >= 0; --i)
                {
                    const POINTER_PEN_INFO& info = history[static_cast<size_t>(i)];
                    const POINT clientPt = ScreenToClientPoint(hwnd, info.pointerInfo.ptPixelLocation);
                    InputPoint pt;
                    pt.x = static_cast<float>(clientPt.x);
                    pt.y = static_cast<float>(clientPt.y);
                    const bool sampleContact = (info.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
                    pt.pressure = (info.penMask & PEN_MASK_PRESSURE)
                        ? NormalizePressure(info.pressure, sampleContact ? 0.5f : 0.0f)
                        : (sampleContact ? 0.5f : 0.0f);
                    pt.tiltX = (info.penMask & PEN_MASK_TILT_X) ? info.tiltX : 0;
                    pt.tiltY = (info.penMask & PEN_MASK_TILT_Y) ? info.tiltY : 0;
                    pt.rotation = (info.penMask & PEN_MASK_ROTATION) ? info.rotation : 0;
                    pt.timestampMs = info.pointerInfo.dwTime;
                    pt.isCoalesced = (i > 0);
                    outPoints.push_back(pt);
                }
            }
            return;
        }

        if (pointerType == PT_TOUCH)
        {
            UINT32 count = 0;
            std::vector<POINTER_TOUCH_INFO> history;
            if (GetPointerTouchInfoHistory(pointerId, &count, nullptr) && count > 0)
            {
                history.resize(count);
                if (!GetPointerTouchInfoHistory(pointerId, &count, history.data()))
                {
                    history.clear();
                }
            }
            if (history.empty())
            {
                POINTER_TOUCH_INFO single{};
                if (GetPointerTouchInfo(pointerId, &single))
                {
                    history.push_back(single);
                }
            }

            if (!history.empty())
            {
                const POINTER_TOUCH_INFO& newest = history[0];
                outInContact = (newest.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
                outInRange = (newest.pointerInfo.pointerFlags & POINTER_FLAG_INRANGE) != 0;
                outCanceled = (newest.pointerInfo.pointerFlags & POINTER_FLAG_CANCELED) != 0;

                outPoints.reserve(history.size());
                for (int i = static_cast<int>(history.size()) - 1; i >= 0; --i)
                {
                    const POINTER_TOUCH_INFO& info = history[static_cast<size_t>(i)];
                    const POINT clientPt = ScreenToClientPoint(hwnd, info.pointerInfo.ptPixelLocation);
                    InputPoint pt;
                    pt.x = static_cast<float>(clientPt.x);
                    pt.y = static_cast<float>(clientPt.y);
                    pt.pressure = (info.touchMask & TOUCH_MASK_PRESSURE)
                        ? NormalizePressure(info.pressure, 0.5f)
                        : 0.5f;
                    pt.rotation = (info.touchMask & TOUCH_MASK_ORIENTATION) ? info.orientation : 0;
                    if (info.touchMask & TOUCH_MASK_CONTACTAREA)
                    {
                        pt.contactWidth = static_cast<float>(std::max<LONG>(1, info.rcContact.right - info.rcContact.left));
                        pt.contactHeight = static_cast<float>(std::max<LONG>(1, info.rcContact.bottom - info.rcContact.top));
                    }
                    else
                    {
                        pt.contactWidth = 24.0f;
                        pt.contactHeight = 24.0f;
                    }
                    pt.timestampMs = info.pointerInfo.dwTime;
                    pt.isCoalesced = (i > 0);
                    outPoints.push_back(pt);
                }
            }
            return;
        }

        // Generic pointer / PT_MOUSE
        UINT32 count = 0;
        std::vector<POINTER_INFO> history;
        if (GetPointerInfoHistory(pointerId, &count, nullptr) && count > 0)
        {
            history.resize(count);
            if (!GetPointerInfoHistory(pointerId, &count, history.data()))
            {
                history.clear();
            }
        }
        if (history.empty())
        {
            POINTER_INFO single{};
            if (GetPointerInfo(pointerId, &single))
            {
                history.push_back(single);
            }
        }

        if (!history.empty())
        {
            const POINTER_INFO& newest = history[0];
            outInContact = (newest.pointerFlags & POINTER_FLAG_INCONTACT) != 0;
            outInRange = (newest.pointerFlags & POINTER_FLAG_INRANGE) != 0;
            outCanceled = (newest.pointerFlags & POINTER_FLAG_CANCELED) != 0;

            outPoints.reserve(history.size());
            for (int i = static_cast<int>(history.size()) - 1; i >= 0; --i)
            {
                const POINTER_INFO& info = history[static_cast<size_t>(i)];
                const POINT clientPt = ScreenToClientPoint(hwnd, info.ptPixelLocation);
                InputPoint pt;
                pt.x = static_cast<float>(clientPt.x);
                pt.y = static_cast<float>(clientPt.y);
                pt.pressure = 0.5f;
                pt.timestampMs = info.dwTime;
                pt.isCoalesced = (i > 0);
                outPoints.push_back(pt);
            }
        }
    }

    void InputHandler::BeginStroke(
        UINT32 pointerId,
        InputSourceType source,
        PenToolMode penMode,
        MouseButtonType mouseBtn,
        const std::vector<InputPoint>& samples)
    {
        if (samples.empty())
        {
            return;
        }

        // Finalize any dangling stroke on this pointerId just in case
        FinishStroke(pointerId, false);

        Stroke stroke;
        stroke.strokeId = state_.nextStrokeId++;
        stroke.pointerId = pointerId;
        stroke.source = source;
        stroke.penMode = penMode;
        stroke.mouseButton = mouseBtn;
        stroke.colorIndex = (source == InputSourceType::Touch) ? (touchColorSeq_++) : 0;
        stroke.isActive = true;
        stroke.points = samples;

        state_.totalPoints += samples.size();
        state_.activeStrokes[pointerId] = std::move(stroke);
    }

    void InputHandler::AppendSamples(
        UINT32 pointerId,
        InputSourceType source,
        PenToolMode penMode,
        MouseButtonType mouseBtn,
        const std::vector<InputPoint>& samples)
    {
        auto it = state_.activeStrokes.find(pointerId);
        if (it == state_.activeStrokes.end())
        {
            return;
        }

        Stroke& stroke = it->second;
        stroke.source = source;
        stroke.penMode = penMode;
        stroke.mouseButton = mouseBtn;

        for (const InputPoint& pt : samples)
        {
            if (!stroke.points.empty())
            {
                const InputPoint& prev = stroke.points.back();
                const float dx = pt.x - prev.x;
                const float dy = pt.y - prev.y;
                // Deduplicate identical zero-movement samples unless pressure/pen state changed meaningfully
                if (std::fabs(dx) < 0.25f && std::fabs(dy) < 0.25f && std::fabs(pt.pressure - prev.pressure) < 0.02f)
                {
                    continue;
                }
            }
            stroke.points.push_back(pt);
            ++state_.totalPoints;
        }
    }

    void InputHandler::FinishStroke(UINT32 pointerId, bool canceled)
    {
        auto it = state_.activeStrokes.find(pointerId);
        if (it == state_.activeStrokes.end())
        {
            return;
        }

        if (canceled)
        {
            const size_t removed = it->second.points.size();
            state_.totalPoints = (state_.totalPoints >= removed) ? (state_.totalPoints - removed) : 0;
        }
        else
        {
            it->second.isActive = false;
            if (!it->second.points.empty())
            {
                state_.completedStrokes.push_back(std::move(it->second));
            }
        }

        state_.activeStrokes.erase(it);
    }

    void InputHandler::UpdateLivePointer(
        UINT32 pointerId,
        InputSourceType source,
        PenToolMode penMode,
        MouseButtonType mouseBtn,
        bool inContact,
        bool inRange,
        const InputPoint& point)
    {
        ActivePointerState& live = state_.livePointers[pointerId];
        live.pointerId = pointerId;
        live.source = source;
        live.penMode = penMode;
        live.mouseButton = mouseBtn;
        live.inContact = inContact;
        live.inRange = inRange;
        live.latestPoint = point;
    }

    void InputHandler::RecordEvent(
        const wchar_t* messageName,
        InputSourceType source,
        UINT32 pointerId,
        const InputPoint& point,
        UINT32 sampleCount,
        const std::wstring& details)
    {
        ++state_.totalEvents;
        switch (source)
        {
        case InputSourceType::Mouse: ++state_.mouseEvents; break;
        case InputSourceType::Touch: ++state_.touchEvents; break;
        case InputSourceType::Pen:   ++state_.penEvents; break;
        }

        EventLogEntry entry;
        entry.messageName = messageName;
        entry.source = source;
        entry.pointerId = pointerId;
        entry.x = point.x;
        entry.y = point.y;
        entry.pressure = point.pressure;
        entry.sampleCount = sampleCount;
        entry.details = details;

        state_.eventLog.push_front(std::move(entry));
        if (state_.eventLog.size() > kMaxEventLogEntries)
        {
            state_.eventLog.pop_back();
        }
    }

    bool InputHandler::IsSynthesizedMouseEvent()
    {
        const LPARAM extra = GetMessageExtraInfo();
        const uint32_t low32 = static_cast<uint32_t>(static_cast<uintptr_t>(extra) & 0xFFFFFFFFu);
        return (low32 & kMiWpSignatureMask) == kMiWpSignature;
    }

    POINT InputHandler::ScreenToClientPoint(HWND hwnd, POINT screenPt)
    {
        POINT clientPt = screenPt;
        ScreenToClient(hwnd, &clientPt);
        return clientPt;
    }

    PenToolMode InputHandler::DetectPenMode(UINT32 penFlags)
    {
        if ((penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0)
        {
            return PenToolMode::Eraser;
        }
        if ((penFlags & PEN_FLAG_BARREL) != 0)
        {
            return PenToolMode::Barrel;
        }
        return PenToolMode::Nib;
    }

    MouseButtonType InputHandler::MouseButtonFromMessage(UINT msg, WPARAM wParam)
    {
        switch (msg)
        {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
            return MouseButtonType::Left;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            return MouseButtonType::Right;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP:
            return MouseButtonType::Middle;
        case WM_XBUTTONDOWN:
        case WM_XBUTTONUP:
            return (GET_XBUTTON_WPARAM(wParam) == XBUTTON2) ? MouseButtonType::X2 : MouseButtonType::X1;
        default:
            return MouseButtonType::None;
        }
    }

    MouseButtonType InputHandler::ActiveMouseButtonFromWParam(WPARAM wParam)
    {
        if (wParam & MK_LBUTTON)  return MouseButtonType::Left;
        if (wParam & MK_RBUTTON)  return MouseButtonType::Right;
        if (wParam & MK_MBUTTON)  return MouseButtonType::Middle;
        if (wParam & MK_XBUTTON1) return MouseButtonType::X1;
        if (wParam & MK_XBUTTON2) return MouseButtonType::X2;
        return MouseButtonType::None;
    }

    const wchar_t* InputHandler::PointerMessageName(UINT msg)
    {
        switch (msg)
        {
        case WM_POINTERENTER:          return L"WM_POINTERENTER";
        case WM_POINTERLEAVE:          return L"WM_POINTERLEAVE";
        case WM_POINTERDOWN:           return L"WM_POINTERDOWN";
        case WM_POINTERUPDATE:         return L"WM_POINTERUPDATE";
        case WM_POINTERUP:             return L"WM_POINTERUP";
        case WM_POINTERCAPTURECHANGED: return L"WM_POINTERCAPTURECHANGED";
        case WM_POINTERWHEEL:          return L"WM_POINTERWHEEL";
        case WM_POINTERHWHEEL:         return L"WM_POINTERHWHEEL";
        default:                       return L"WM_POINTER";
        }
    }

    const wchar_t* InputHandler::MouseMessageName(UINT msg)
    {
        switch (msg)
        {
        case WM_LBUTTONDOWN: return L"WM_LBUTTONDOWN";
        case WM_RBUTTONDOWN: return L"WM_RBUTTONDOWN";
        case WM_MBUTTONDOWN: return L"WM_MBUTTONDOWN";
        case WM_XBUTTONDOWN: return L"WM_XBUTTONDOWN";
        case WM_MOUSEMOVE:   return L"WM_MOUSEMOVE";
        case WM_LBUTTONUP:   return L"WM_LBUTTONUP";
        case WM_RBUTTONUP:   return L"WM_RBUTTONUP";
        case WM_MBUTTONUP:   return L"WM_MBUTTONUP";
        case WM_XBUTTONUP:   return L"WM_XBUTTONUP";
        case WM_MOUSEWHEEL:  return L"WM_MOUSEWHEEL";
        case WM_MOUSEHWHEEL: return L"WM_MOUSEHWHEEL";
        default:             return L"WM_MOUSE";
        }
    }
}
