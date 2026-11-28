#pragma once

#include "weft.h"
#include "weft/detail/gdiplus.h"
#include "weft/detail/direct2d.h"
#include "weft/detail/win32.h"

enum class Win32RenderBackend
{
    Direct2D,
    GdiPlus,
};

[[nodiscard]] inline std::unique_ptr<RenderBackend> createWin32RenderBackend(
    Win32RenderBackend backend)
{
    switch (backend)
    {
    case Win32RenderBackend::Direct2D:
        return std::make_unique<Direct2DBackend>();
    case Win32RenderBackend::GdiPlus:
        return std::make_unique<GdiPlusBackend>();
    }
    throw std::invalid_argument("Invalid Win32 render backend.");
}

struct Win32AppOptions
{
    WindowOptions window { .title = "Weft" };
    Win32RenderBackend backend { Win32RenderBackend::Direct2D };
};

class Win32App : public Application
{
public:
    explicit Win32App(Win32AppOptions options = {})
        : Application(
              std::move(options.window.title),
              options.window.width,
              options.window.height,
              createWin32RenderBackend(options.backend))
    {
        setWindowState(options.window.state);
    }

protected:
    bool onInit() override { return true; }
    void onUninit() noexcept override {}
};
