# Win32 Input Visualizer (Visual C++ / Win32 API + GDI+)

A native Visual C++ (Win32) application that receives **Touch**, **Mouse**, and **Pen (Stylus)** input events directly in `WndProc`, visualizes every event point and path on an anti-aliased double-buffered canvas, and supports **Full-Screen** and **Multi-Monitor Full-Screen** modes for edge-to-edge input testing.

## Features

- **Unified `WndProc` Input Handling (`src/InputHandler.cpp`)**
  - **Touch & Pen (`WM_POINTER*`)**:
    - Handles `WM_POINTERDOWN`, `WM_POINTERUPDATE`, `WM_POINTERUP`, `WM_POINTERENTER`, `WM_POINTERLEAVE`, `WM_POINTERCAPTURECHANGED`, `WM_POINTERWHEEL`, and `WM_POINTERHWHEEL`.
    - Uses `GetPointerType` to separate `PT_PEN`, `PT_TOUCH`, and `PT_MOUSE`.
    - Uses `GetPointerPenInfoHistory` and `GetPointerTouchInfoHistory` (iterated oldest-to-newest) to capture all coalesced high-frequency samples.
    - Extracts pen pressure (`0..1024`), `tiltX` / `tiltY`, `PEN_FLAG_BARREL`, and `PEN_FLAG_ERASER | PEN_FLAG_INVERTED`.
    - Tracks concurrent multi-touch contacts by `pointerId` and discards strokes marked `POINTER_FLAG_CANCELED`.
    - Returns `0` without calling `DefWindowProc` so Windows does not promote touch/pen contacts into duplicate legacy mouse messages.
  - **Mouse (`WM_*BUTTONDOWN`, `WM_MOUSEMOVE`, `WM_*BUTTONUP`, `WM_MOUSELEAVE`, `WM_CAPTURECHANGED`, `WM_MOUSEWHEEL`)**:
    - Uses `SetCapture` / `ReleaseCapture` for drag continuity and `TrackMouseEvent` (`TME_LEAVE`) for hover tracking.
    - Checks `GetMessageExtraInfo()` against `0xFF515700` (`MI_WP_SIGNATURE`) to ignore legacy synthesized mouse events promoted from touch/pen.

- **Canvas & Telemetry Visualization (`src/CanvasRenderer.cpp`)**
  - Color-coded strokes by input source:
    - **Mouse**: Cyan / Indigo / Teal / Blue by button (`Left`, `Right`, `Middle`, `X1`/`X2`)
    - **Touch**: Per-finger rotating palette + translucent contact bounding ellipse (`rcContact`)
    - **Pen**: Pressure-modulated stroke width — Amber (Nib), Violet (Barrel), Rose (Eraser/Inverted), plus tilt vector & hover proximity ring
  - Renders individual **event sample nodes** along paths (solid dots for primary events, hollow rings for coalesced history samples).
  - Live telemetry HUD & recent `WndProc` message log.

- **Full-Screen & Pure Canvas Mode (`src/MainWindow.cpp`)**
  - **`F11`** (or **`Alt+Enter`** or toolbar button): Toggle borderless **Full-Screen** covering the entire current monitor (including taskbar).
  - **`Shift+F11`** (or toolbar button): Toggle **All-Monitors Full-Screen** spanning the entire virtual desktop.
  - **`H` or `Tab`** (or **`Hide (H)`**): Enter **Pure Canvas Mode** with **zero** HUD panels and **zero** corner buttons/hit-testing, so every corner and edge behaves identically for input testing. Press `H` or `Tab` again to bring the HUD back.
  - **`Esc`**: Exit full-screen back to windowed mode.
  - **Edge Gesture Suppression (`src/EdgeGestureUtil.cpp`)**: Sets `PKEY_EdgeGesture_DisableTouchWhenFullscreen` (`{32CE38B2-2C9A-41B1-9BC5-B3784394AA44}`, `pid = 2`) via `SHGetPropertyStoreForWindow` so Windows system edge-swipe gestures do not interrupt full-screen edge testing (toggleable via `E`).
  - Optional launch flags: `--fullscreen` and `--no-hud` (or `--pure`).
  - Per-Monitor V2 DPI-aware (`app.manifest` + `SetProcessDpiAwarenessContext`) for 1:1 physical pixel accuracy.

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `F11` / `Alt+Enter` | Toggle Full-Screen (current monitor) |
| `Shift+F11` | Toggle Full-Screen (all monitors) |
| `Esc` | Exit Full-Screen |
| `H` or `Tab` | Show / Hide HUD overlay |
| `P` | Toggle raw event sample points |
| `G` | Toggle precision grid & edge border |
| `E` | Toggle Windows edge-gesture suppression (Full-Screen) |
| `T` | Toggle live pointer telemetry badges |
| `Ctrl+Z` | Undo last stroke |
| `C` or `Delete` | Clear canvas |

## Building

Open `Win32InputVisualizer.sln` in **Visual Studio 2022** and build (`x64` or `Win32`, `Debug` or `Release`), or build from the command line with MSBuild:

```powershell
MSBuild.exe Win32InputVisualizer.sln /p:Configuration=Release /p:Platform=x64
```
