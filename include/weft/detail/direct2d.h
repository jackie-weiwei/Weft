#pragma once

#if !defined(_WIN32)
#error "The Weft Direct2D backend requires Windows."
#endif

#include "direct2d_canvas.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "ole32.lib")

namespace deuiDirect2D
{
using Microsoft::WRL::ComPtr;

#ifdef DEUI_D2D_TESTING
struct FaultInjection
{
    HRESULT (*createTarget)(HWND) noexcept {};
    HRESULT (*endDraw)(HWND, HRESULT) noexcept {};
};

inline thread_local FaultInjection faultInjection;
#endif

inline std::string errorMessage(const char* operation, HRESULT result)
{
    char code[11] {};
    std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(result));
    return std::string(operation) + " failed (" + code + ").";
}

inline void check(HRESULT result, const char* operation)
{
    if (FAILED(result))
    {
        throw std::runtime_error(errorMessage(operation, result));
    }
}

class ComApartment
{
public:
    ComApartment()
    {
        const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (result != RPC_E_CHANGED_MODE)
        {
            check(result, "CoInitializeEx");
            m_initialized = true;
        }
    }

    ~ComApartment()
    {
        if (m_initialized)
        {
            CoUninitialize();
        }
    }

    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;

private:
    bool m_initialized {};
};

struct Resources
{
    Resources()
    {
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()),
            "D2D1CreateFactory");
    }

    ComApartment apartment;
    ComPtr<ID2D1Factory> factory;
    DWriteFontRegistry fonts;
};

class Surface final : public RenderSurface
{
public:
    Surface(HWND window, std::shared_ptr<Resources> resources)
        : m_window(window), m_resources(std::move(resources)), m_canvas(m_resources->fonts)
    {
        RECT client {};
        if (!GetClientRect(m_window, &client))
        {
            throw std::invalid_argument("Direct2D requires a valid window handle.");
        }
        m_width = client.right - client.left;
        m_height = client.bottom - client.top;
        m_dpi = windowDpi();
    }

    ~Surface() override
    {
        if (m_frameActive)
        {
            finishFrame();
        }
    }

    bool needsFullRepaint() const noexcept override
    {
        return m_needsFullRepaint;
    }

    bool frameReady() const noexcept override
    {
        return m_frameActive && m_target;
    }

    unsigned frameRetryDelayMilliseconds() const noexcept override
    {
        if (m_failedFrames == 0 || m_failedFrames > retryDelays.size())
        {
            return 0;
        }
        return retryDelays[m_failedFrames - 1];
    }

    Canvas& beginFrame(const DirtyRegion& dirtyRegion) override
    {
        if (m_frameActive)
        {
            endFrame();
        }
        if (!BeginPaint(m_window, &m_paint))
        {
            ValidateRect(m_window, nullptr);
            m_canvas.begin(nullptr);
            reportFrameFailure("BeginPaint", E_FAIL);
            return m_canvas;
        }
        m_frameActive = true;

        if (!m_target)
        {
            const HRESULT result = createTarget();
            if (FAILED(result))
            {
                m_canvas.begin(nullptr);
                finishFrame();
                reportFrameFailure("CreateHwndRenderTarget", result);
                return m_canvas;
            }
        }
        m_target->BeginDraw();
        try
        {
            m_target->SetTransform(D2D1::Matrix3x2F::Identity());
            pushDirtyClip(dirtyRegion);
            m_canvas.begin(m_target.Get());
            return m_canvas;
        }
        catch (...)
        {
            abortFrame();
            throw;
        }
    }

    void endFrame() override
    {
        if (!m_frameActive)
        {
            return;
        }

        HRESULT result = finishFrame();
#ifdef DEUI_D2D_TESTING
        if (faultInjection.endDraw != nullptr)
        {
            result = faultInjection.endDraw(m_window, result);
        }
#endif
        if (SUCCEEDED(result))
        {
            m_needsFullRepaint = false;
            m_failedFrames = 0;
            return;
        }
        reportFrameFailure("Direct2D EndDraw", result);
    }

    void abortFrame() noexcept override
    {
        if (m_frameActive)
        {
            finishFrame();
        }
        recordFrameFailure();
    }

    void resize(int width, int height) override
    {
        const UINT dpi = windowDpi();
        const bool sizeChanged = m_width != width || m_height != height;
        if (!sizeChanged && m_dpi == dpi)
        {
            return;
        }

        m_width = width;
        m_height = height;
        m_needsFullRepaint = true;
        if (m_dpi != dpi)
        {
            m_dpi = dpi;
            m_canvas.discardDeviceResources();
            if (m_target)
            {
                m_target->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
            }
        }

        if (width <= 0 || height <= 0)
        {
            return;
        }
        if (sizeChanged && m_target && FAILED(m_target->Resize(pixelSize())))
        {
            resetTarget();
        }
        InvalidateRect(m_window, nullptr, FALSE);
    }

    float getDevicePixelRatio() const noexcept override
    {
        return static_cast<float>(windowDpi()) / USER_DEFAULT_SCREEN_DPI;
    }

    void invalidateCachedLayer(const void* key) noexcept override
    {
        m_canvas.invalidateCachedLayer(key);
    }

private:
    enum class DirtyClip { None, Rectangle, Geometry };
    static constexpr std::array<unsigned, 4> retryDelays { 30, 60, 120, 240 };

    [[nodiscard]] UINT windowDpi() const noexcept
    {
        const UINT dpi = GetDpiForWindow(m_window);
        return dpi != 0 ? dpi : USER_DEFAULT_SCREEN_DPI;
    }

    [[nodiscard]] D2D1_SIZE_U pixelSize() const noexcept
    {
        return D2D1::SizeU(static_cast<UINT32>((std::max)(m_width, 1)),
            static_cast<UINT32>((std::max)(m_height, 1)));
    }

    [[nodiscard]] static D2D1_RECT_F toNativeRect(const Rect& rect) noexcept
    {
        return D2D1::RectF(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height);
    }

    HRESULT createTarget() noexcept
    {
#ifdef DEUI_D2D_TESTING
        if (faultInjection.createTarget != nullptr)
        {
            const HRESULT injected = faultInjection.createTarget(m_window);
            if (FAILED(injected))
            {
                return injected;
            }
        }
#endif
        const float dpi = static_cast<float>(m_dpi);
        const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_IGNORE), dpi, dpi);
        // Keep pixels for dirty paints without waiting for display refresh on the UI thread.
        constexpr auto presentOptions = static_cast<D2D1_PRESENT_OPTIONS>(
            D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS | D2D1_PRESENT_OPTIONS_IMMEDIATELY);
        const auto windowProperties = D2D1::HwndRenderTargetProperties(m_window, pixelSize(),
            presentOptions);
        ComPtr<ID2D1HwndRenderTarget> target;
        const HRESULT result = m_resources->factory->CreateHwndRenderTarget(properties, windowProperties,
            target.GetAddressOf());
        if (SUCCEEDED(result))
        {
            m_target = std::move(target);
        }
        return result;
    }

    void pushDirtyClip(const DirtyRegion& dirtyRegion)
    {
        const auto& rects = dirtyRegion.rects();
        if (rects.empty())
        {
            return;
        }
        if (rects.size() == 1)
        {
            m_target->PushAxisAlignedClip(toNativeRect(rects.front()), D2D1_ANTIALIAS_MODE_ALIASED);
            m_dirtyClip = DirtyClip::Rectangle;
            return;
        }

        std::vector<ComPtr<ID2D1RectangleGeometry>> rectangles(rects.size());
        std::vector<ID2D1Geometry*> geometries;
        geometries.reserve(rects.size());
        for (std::size_t index = 0; index < rects.size(); ++index)
        {
            check(m_resources->factory->CreateRectangleGeometry(toNativeRect(rects[index]),
                rectangles[index].GetAddressOf()), "CreateRectangleGeometry");
            geometries.push_back(rectangles[index].Get());
        }

        ComPtr<ID2D1GeometryGroup> geometry;
        check(m_resources->factory->CreateGeometryGroup(D2D1_FILL_MODE_WINDING,
            geometries.data(), static_cast<UINT32>(geometries.size()), geometry.GetAddressOf()),
            "CreateGeometryGroup");
        if (!m_dirtyLayer)
        {
            check(m_target->CreateLayer(nullptr, m_dirtyLayer.GetAddressOf()), "CreateLayer");
        }
        m_target->PushLayer(D2D1::LayerParameters(toNativeRect(dirtyRegion.boundingRect()),
            geometry.Get(), D2D1_ANTIALIAS_MODE_ALIASED), m_dirtyLayer.Get());
        m_dirtyClip = DirtyClip::Geometry;
    }

    HRESULT finishFrame() noexcept
    {
        m_canvas.end();
        if (m_dirtyClip == DirtyClip::Rectangle)
        {
            m_target->PopAxisAlignedClip();
        }
        else if (m_dirtyClip == DirtyClip::Geometry)
        {
            m_target->PopLayer();
        }
        m_dirtyClip = DirtyClip::None;
        const HRESULT result = m_target ? m_target->EndDraw() : S_FALSE;
        EndPaint(m_window, &m_paint);
        m_frameActive = false;
        return FAILED(result) ? result : m_canvas.frameResult();
    }

    void resetTarget() noexcept
    {
        m_canvas.discardDeviceResources();
        m_dirtyLayer.Reset();
        m_target.Reset();
        m_needsFullRepaint = true;
    }

    void recordFrameFailure() noexcept
    {
        resetTarget();
        if (m_failedFrames <= retryDelays.size())
        {
            ++m_failedFrames;
        }
    }

    void reportFrameFailure(const char* operation, HRESULT result)
    {
        const bool report = m_failedFrames <= retryDelays.size();
        recordFrameFailure();
        if (report)
        {
            emitDiagnostic(DiagnosticLevel::Error, "render", errorMessage(operation, result));
        }
    }

    HWND m_window;
    std::shared_ptr<Resources> m_resources;
    ComPtr<ID2D1HwndRenderTarget> m_target;
    ComPtr<ID2D1Layer> m_dirtyLayer;
    Direct2DCanvas m_canvas;
    PAINTSTRUCT m_paint {};
    int m_width {};
    int m_height {};
    UINT m_dpi { USER_DEFAULT_SCREEN_DPI };
    DirtyClip m_dirtyClip { DirtyClip::None };
    std::size_t m_failedFrames {};
    bool m_frameActive {};
    bool m_needsFullRepaint { true };
};
}

class Direct2DBackend final : public RenderBackend
{
public:
    std::unique_ptr<RenderSurface> createSurface(NativeWindowHandle nativeWindow) override
    {
        return std::make_unique<deuiDirect2D::Surface>(static_cast<HWND>(nativeWindow), m_resources);
    }

    FontRegistry& fonts() override { return m_resources->fonts; }
    const FontRegistry& fonts() const override { return m_resources->fonts; }

private:
    std::shared_ptr<deuiDirect2D::Resources> m_resources = std::make_shared<deuiDirect2D::Resources>();
};
