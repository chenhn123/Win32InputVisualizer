#pragma once

#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>

namespace win32viz
{
    class EdgeGestureUtil
    {
    public:
        // Sets PKEY_EdgeGesture_DisableTouchWhenFullscreen ({32CE38B2-2C9A-41B1-9BC5-B3784394AA44}, pid 2)
        // on the window's IPropertyStore via SHGetPropertyStoreForWindow to suppress Windows edge gestures.
        static bool DisableEdgeGestures(HWND hwnd, bool disable);
    };
}
