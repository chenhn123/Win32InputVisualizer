#include "EdgeGestureUtil.h"

#include <propsys.h>
#include <shobjidl.h>

namespace win32viz
{
    namespace
    {
        // Equivalent to PKEY_EdgeGesture_DisableTouchWhenFullscreen:
        // {32CE38B2-2C9A-41B1-9BC5-B3784394AA44}, pid = 2
        constexpr PROPERTYKEY kEdgeGestureDisableTouchWhenFullscreen = {
            { 0x32CE38B2, 0x2C9A, 0x41B1, { 0x9B, 0xC5, 0xB3, 0x78, 0x43, 0x94, 0xAA, 0x44 } },
            2
        };
    }

    bool EdgeGestureUtil::DisableEdgeGestures(HWND hwnd, bool disable)
    {
        if (!hwnd)
        {
            return false;
        }

        IPropertyStore* propStore = nullptr;
        HRESULT hr = SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&propStore));
        if (FAILED(hr) || !propStore)
        {
            return false;
        }

        PROPVARIANT pv{};
        PropVariantInit(&pv);
        pv.vt = VT_BOOL;
        pv.boolVal = disable ? VARIANT_TRUE : VARIANT_FALSE;

        hr = propStore->SetValue(kEdgeGestureDisableTouchWhenFullscreen, pv);
        if (SUCCEEDED(hr))
        {
            propStore->Commit();
        }

        PropVariantClear(&pv);
        propStore->Release();
        return SUCCEEDED(hr);
    }
}
