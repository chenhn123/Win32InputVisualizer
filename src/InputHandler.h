#pragma once

#include "InputTypes.h"

namespace win32viz
{
    class InputHandler
    {
    public:
        explicit InputHandler(CanvasState& state);

        // Processes mouse and WM_POINTER* messages from WndProc.
        // Returns true if the message was handled (and result is set).
        bool HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result);

        void ResetTracking();

    private:
        bool HandlePointerMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result);
        bool HandleMouseMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result);

        void ExtractPointerSamples(
            HWND hwnd,
            UINT32 pointerId,
            POINTER_INPUT_TYPE pointerType,
            std::vector<InputPoint>& outPoints,
            PenToolMode& outPenMode,
            bool& outInContact,
            bool& outInRange,
            bool& outCanceled) const;

        void BeginStroke(
            UINT32 pointerId,
            InputSourceType source,
            PenToolMode penMode,
            MouseButtonType mouseBtn,
            const std::vector<InputPoint>& samples);

        void AppendSamples(
            UINT32 pointerId,
            InputSourceType source,
            PenToolMode penMode,
            MouseButtonType mouseBtn,
            const std::vector<InputPoint>& samples);

        void FinishStroke(UINT32 pointerId, bool canceled);

        void UpdateLivePointer(
            UINT32 pointerId,
            InputSourceType source,
            PenToolMode penMode,
            MouseButtonType mouseBtn,
            bool inContact,
            bool inRange,
            const InputPoint& point);

        void RecordEvent(
            const wchar_t* messageName,
            InputSourceType source,
            UINT32 pointerId,
            const InputPoint& point,
            UINT32 sampleCount,
            const std::wstring& details);

        static bool IsSynthesizedMouseEvent();
        static POINT ScreenToClientPoint(HWND hwnd, POINT screenPt);
        static PenToolMode DetectPenMode(UINT32 penFlags);
        static MouseButtonType MouseButtonFromMessage(UINT msg, WPARAM wParam);
        static MouseButtonType ActiveMouseButtonFromWParam(WPARAM wParam);
        static const wchar_t* PointerMessageName(UINT msg);
        static const wchar_t* MouseMessageName(UINT msg);

        CanvasState& state_;
        bool trackingMouseLeave_ = false;
        UINT32 touchColorSeq_ = 0;
    };
}
