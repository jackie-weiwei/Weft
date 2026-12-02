#pragma once

#include "directwrite.h"

#include <d2d1.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <list>
#include <utility>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace deuiDirect2DDetail
{
inline D2D1_RECT_F toRect(const Rect& rect) noexcept
{
    return D2D1::RectF(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height);
}

inline D2D1_POINT_2F toPoint(const Point& point) noexcept
{
    return D2D1::Point2F(point.x, point.y);
}

inline D2D1_COLOR_F toColor(const Color& color) noexcept
{
    constexpr float unit = 1.0f / 255.0f;
    return D2D1::ColorF(color.red * unit, color.green * unit,
        color.blue * unit, color.alpha * unit);
}

inline D2D1_ROUNDED_RECT toRoundedRect(const Rect& rect, float radius) noexcept
{
    const float normalized = std::clamp(radius, 0.0f,
        (std::min)(rect.width, rect.height) * 0.5f);
    return D2D1::RoundedRect(toRect(rect), normalized, normalized);
}
}

class Direct2DCanvas final : public Canvas
{
public:
    explicit Direct2DCanvas(const DWriteFontRegistry& fonts) noexcept
        : m_fonts(fonts), m_fontRevision(fonts.revision())
    {
    }

    void begin(ID2D1RenderTarget* target) noexcept;
    void end() noexcept;
    void discardDeviceResources() noexcept;
    [[nodiscard]] HRESULT frameResult() const noexcept { return m_frameResult; }

    void save() override;
    void restore() override;
    void translate(float x, float y) override;
    void scale(float x, float y) override;
    void pushClipRect(const Rect& rect) override;
    void popClip() override;

    void clear(const Color& color) override;
    void fillRect(const Rect& rect, const Paint& paint) override;
    void fillLinearGradient(const Rect& rect, const LinearGradient& gradient, float radius = 0.0f) override;
    void drawRect(const Rect& rect, const Paint& paint) override;
    void drawLine(const Point& start, const Point& end, const Paint& paint) override;
    void fillPath(const Path& path, const Paint& paint) override;
    void drawPath(const Path& path, const Paint& paint) override;
    void fillRoundedRect(const Rect& rect, float radius, const Paint& paint) override;
    void drawRoundedRect(const Rect& rect, float radius, const Paint& paint) override;

    [[nodiscard]] Size imageSize(const std::string& path) override;
    void drawImage(const std::string& path, const Rect& sourceRect,
        const Rect& destinationRect, float opacity = 1.0f) override;

    void drawText(const std::string& text, const Point& point, const Paint& paint,
        float fontSize, const std::string& fontFamily = {}) override;
    void drawText(const std::string& text, const Point& point, const Paint& paint,
        float fontSize, const std::string& fontFamily, FontWeight fontWeight) override;
    [[nodiscard]] Size measureText(const std::string& text, float fontSize,
        const std::string& fontFamily = {}) override;
    [[nodiscard]] Size measureText(const std::string& text, float fontSize,
        const std::string& fontFamily, FontWeight fontWeight) override;
    [[nodiscard]] bool hasFontFamily(const std::string& family) const noexcept override;

    bool drawCachedLayer(const void* key, const Size& size) override;
    bool beginCachedLayer(const void* key, const Size& size) override;
    void endCachedLayer() override;
    void invalidateCachedLayer(const void* key) noexcept override;

private:
    enum class StateKind { Save, Clip };

    struct State
    {
        StateKind kind {};
        D2D1_MATRIX_3X2_F transform {};
    };

    struct Image
    {
        Size size;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    };

    struct CachedImage
    {
        std::string path;
        Image image;
        std::uint64_t bytes {};
    };

    struct TextLayout
    {
        std::string text;
        std::string family;
        float fontSize {};
        FontWeight fontWeight { FontWeight::Normal };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    };

    struct CachedLayer
    {
        const void* key {};
        Size size;
        std::uint64_t bytes {};
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;
    };

    struct LayerFrame
    {
        CachedLayer layer;
        ID2D1RenderTarget* parent {};
        Microsoft::WRL::ComPtr<ID2D1BitmapRenderTarget> target;
        std::vector<State> parentStates;
    };

    void pushState(StateKind kind);
    void popState(StateKind kind) noexcept;
    void restoreTransformAndClips() noexcept;
    void transform(const D2D1::Matrix3x2F& transform) noexcept;
    void clearLayerCache() noexcept;

    [[nodiscard]] ID2D1SolidColorBrush* brush(const Color& color) noexcept;
    [[nodiscard]] ID2D1StrokeStyle* roundStrokeStyle() noexcept;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry(const Path& path);
    [[nodiscard]] Image imageForPath(const std::string& path);
    [[nodiscard]] Microsoft::WRL::ComPtr<IDWriteTextLayout> layoutFor(
        const std::string& text, float fontSize, const std::string& family, FontWeight fontWeight);
    [[nodiscard]] LayerFrame closeLayerFrame() noexcept;

    const DWriteFontRegistry& m_fonts;
    std::size_t m_fontRevision {};
    ID2D1RenderTarget* m_rootTarget {};
    ID2D1RenderTarget* m_target {};
    Microsoft::WRL::ComPtr<ID2D1Factory> m_factory;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> m_brush;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> m_roundStrokeStyle;
    Microsoft::WRL::ComPtr<IWICImagingFactory> m_wic;
    std::vector<State> m_states;
    std::list<CachedImage> m_images;
    std::uint64_t m_imageBytes {};
    std::list<TextLayout> m_textLayouts;
    std::vector<LayerFrame> m_layerFrames;
    std::list<CachedLayer> m_layers;
    std::uint64_t m_layerBytes {};
    HRESULT m_frameResult { S_OK };
};

inline void Direct2DCanvas::begin(ID2D1RenderTarget* target) noexcept
{
    m_rootTarget = target;
    m_target = target;
    m_frameResult = S_OK;
    if (m_target)
    {
        m_target->SetTransform(D2D1::Matrix3x2F::Identity());
        if (!m_factory)
        {
            m_target->GetFactory(m_factory.GetAddressOf());
        }
    }

    if (m_fontRevision != m_fonts.revision())
    {
        m_fontRevision = m_fonts.revision();
        m_textLayouts.clear();
        clearLayerCache();
    }
}

inline void Direct2DCanvas::end() noexcept
{
    while (!m_layerFrames.empty())
    {
        (void)closeLayerFrame();
    }
    restoreTransformAndClips();
    m_rootTarget = nullptr;
    m_target = nullptr;
}

inline void Direct2DCanvas::discardDeviceResources() noexcept
{
    m_brush.Reset();
    m_roundStrokeStyle.Reset();
    m_factory.Reset();
    m_images.clear();
    m_imageBytes = 0;
    clearLayerCache();
}

inline void Direct2DCanvas::pushState(StateKind kind)
{
    State state { kind };
    m_target->GetTransform(&state.transform);
    m_states.push_back(state);
}

inline void Direct2DCanvas::popState(StateKind kind) noexcept
{
    if (!m_target || m_states.empty() || m_states.back().kind != kind)
    {
        return;
    }
    if (kind == StateKind::Clip)
    {
        m_target->PopAxisAlignedClip();
    }
    m_target->SetTransform(m_states.back().transform);
    m_states.pop_back();
}

inline void Direct2DCanvas::restoreTransformAndClips() noexcept
{
    while (!m_states.empty())
    {
        popState(m_states.back().kind);
    }
}

inline void Direct2DCanvas::save()
{
    if (m_target)
    {
        pushState(StateKind::Save);
    }
}

inline void Direct2DCanvas::restore()
{
    popState(StateKind::Save);
}

inline void Direct2DCanvas::transform(const D2D1::Matrix3x2F& transform) noexcept
{
    if (m_target)
    {
        D2D1::Matrix3x2F current;
        m_target->GetTransform(&current);
        m_target->SetTransform(transform * current);
    }
}

inline void Direct2DCanvas::translate(float x, float y)
{
    transform(D2D1::Matrix3x2F::Translation(x, y));
}

inline void Direct2DCanvas::scale(float x, float y)
{
    transform(D2D1::Matrix3x2F::Scale(x, y));
}

inline void Direct2DCanvas::pushClipRect(const Rect& rect)
{
    if (m_target)
    {
        pushState(StateKind::Clip);
        m_target->PushAxisAlignedClip(deuiDirect2DDetail::toRect(rect),
            D2D1_ANTIALIAS_MODE_ALIASED);
    }
}

inline void Direct2DCanvas::popClip()
{
    popState(StateKind::Clip);
}

inline ID2D1SolidColorBrush* Direct2DCanvas::brush(const Color& color) noexcept
{
    const auto nativeColor = deuiDirect2DDetail::toColor(color);
    if (!m_brush)
    {
        const HRESULT result = m_rootTarget->CreateSolidColorBrush(
            nativeColor, m_brush.GetAddressOf());
        if (FAILED(result) && SUCCEEDED(m_frameResult))
        {
            m_frameResult = result;
        }
    }
    else
    {
        m_brush->SetColor(nativeColor);
    }
    return m_brush.Get();
}

inline ID2D1StrokeStyle* Direct2DCanvas::roundStrokeStyle() noexcept
{
    if (!m_roundStrokeStyle)
    {
        const auto properties = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
            D2D1_LINE_JOIN_ROUND);
        (void)m_factory->CreateStrokeStyle(properties, nullptr, 0,
            m_roundStrokeStyle.GetAddressOf());
    }
    return m_roundStrokeStyle.Get();
}

inline void Direct2DCanvas::clear(const Color& color)
{
    if (m_target)
    {
        m_target->Clear(deuiDirect2DDetail::toColor(color));
    }
}

inline void Direct2DCanvas::fillRect(const Rect& rect, const Paint& paint)
{
    if (!m_target || rect.empty() || paint.color.alpha == 0)
    {
        return;
    }
    if (auto* nativeBrush = brush(paint.color))
    {
        m_target->FillRectangle(deuiDirect2DDetail::toRect(rect), nativeBrush);
    }
}

inline void Direct2DCanvas::fillLinearGradient(
    const Rect& rect, const LinearGradient& gradient, float radius)
{
    if (!m_target || rect.empty() || !detail::validGradientStops(gradient))
    {
        return;
    }

    const Point start = detail::gradientPoint(rect, gradient.start);
    const Point end = detail::gradientPoint(rect, gradient.end);
    if (gradient.stops.size() == 1 || !detail::validGradientAxis(start, end) ||
        gradient.stops.size() > (std::numeric_limits<UINT32>::max)())
    {
        fillRoundedRect(rect, radius, { gradient.stops.front().color });
        return;
    }

    using namespace deuiDirect2DDetail;
    std::vector<D2D1_GRADIENT_STOP> stops;
    stops.reserve(gradient.stops.size());
    for (const auto& stop : gradient.stops)
    {
        stops.push_back({ stop.position, toColor(stop.color) });
    }

    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> gradientBrush;
    HRESULT result = m_target->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()),
        D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, collection.GetAddressOf());
    if (SUCCEEDED(result))
    {
        result = m_target->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(toPoint(start), toPoint(end)),
            collection.Get(), gradientBrush.GetAddressOf());
    }
    if (FAILED(result))
    {
        if (SUCCEEDED(m_frameResult))
        {
            m_frameResult = result;
        }
        return;
    }

    if (radius > 0.0f)
    {
        m_target->FillRoundedRectangle(toRoundedRect(rect, radius), gradientBrush.Get());
    }
    else
    {
        m_target->FillRectangle(toRect(rect), gradientBrush.Get());
    }
}

inline void Direct2DCanvas::drawRect(const Rect& rect, const Paint& paint)
{
    if (!m_target || rect.empty() || paint.color.alpha == 0 || paint.strokeWidth <= 0.0f)
    {
        return;
    }
    if (auto* nativeBrush = brush(paint.color))
    {
        m_target->DrawRectangle(deuiDirect2DDetail::toRect(rect), nativeBrush, paint.strokeWidth);
    }
}

inline void Direct2DCanvas::drawLine(const Point& start, const Point& end, const Paint& paint)
{
    if (!m_target || paint.color.alpha == 0 || paint.strokeWidth <= 0.0f)
    {
        return;
    }
    if (auto* nativeBrush = brush(paint.color))
    {
        m_target->DrawLine(deuiDirect2DDetail::toPoint(start), deuiDirect2DDetail::toPoint(end),
            nativeBrush, paint.strokeWidth, roundStrokeStyle());
    }
}

inline Microsoft::WRL::ComPtr<ID2D1PathGeometry> Direct2DCanvas::geometry(const Path& path)
{
    using deuiDirect2DDetail::toPoint;
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> result;
    Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(m_factory->CreatePathGeometry(result.GetAddressOf())) ||
        FAILED(result->Open(sink.GetAddressOf())))
    {
        return {};
    }

    sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    bool open = false;
    for (const PathCommand& command : path.commands())
    {
        switch (command.kind)
        {
        case PathCommandKind::MoveTo:
            if (open)
            {
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
            }
            sink->BeginFigure(toPoint(command.points[0]), D2D1_FIGURE_BEGIN_FILLED);
            open = true;
            break;
        case PathCommandKind::LineTo:
            if (open)
            {
                sink->AddLine(toPoint(command.points[0]));
            }
            else
            {
                sink->BeginFigure(toPoint(command.points[0]), D2D1_FIGURE_BEGIN_FILLED);
                open = true;
            }
            break;
        case PathCommandKind::CubicTo:
            if (open)
            {
                sink->AddBezier(D2D1::BezierSegment(toPoint(command.points[0]),
                    toPoint(command.points[1]), toPoint(command.points[2])));
            }
            else
            {
                sink->BeginFigure(toPoint(command.points[2]), D2D1_FIGURE_BEGIN_FILLED);
                open = true;
            }
            break;
        case PathCommandKind::QuadraticTo:
            if (open)
            {
                sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                    toPoint(command.points[0]), toPoint(command.points[1])));
            }
            else
            {
                sink->BeginFigure(toPoint(command.points[1]), D2D1_FIGURE_BEGIN_FILLED);
                open = true;
            }
            break;
        case PathCommandKind::Close:
            if (open)
            {
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                open = false;
            }
            break;
        }
    }
    if (open)
    {
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
    if (FAILED(sink->Close()))
    {
        return {};
    }
    return result;
}

inline void Direct2DCanvas::fillPath(const Path& path, const Paint& paint)
{
    if (!m_target || path.empty() || paint.color.alpha == 0)
    {
        return;
    }
    const auto nativePath = geometry(path);
    if (auto* nativeBrush = nativePath ? brush(paint.color) : nullptr)
    {
        m_target->FillGeometry(nativePath.Get(), nativeBrush);
    }
}

inline void Direct2DCanvas::drawPath(const Path& path, const Paint& paint)
{
    if (!m_target || path.empty() || paint.color.alpha == 0 || paint.strokeWidth <= 0.0f)
    {
        return;
    }
    const auto nativePath = geometry(path);
    if (auto* nativeBrush = nativePath ? brush(paint.color) : nullptr)
    {
        m_target->DrawGeometry(nativePath.Get(), nativeBrush, paint.strokeWidth, roundStrokeStyle());
    }
}

inline void Direct2DCanvas::fillRoundedRect(const Rect& rect, float radius, const Paint& paint)
{
    if (radius <= 0.0f)
    {
        fillRect(rect, paint);
        return;
    }
    if (!m_target || rect.empty() || paint.color.alpha == 0)
    {
        return;
    }
    if (auto* nativeBrush = brush(paint.color))
    {
        m_target->FillRoundedRectangle(deuiDirect2DDetail::toRoundedRect(rect, radius), nativeBrush);
    }
}

inline void Direct2DCanvas::drawRoundedRect(const Rect& rect, float radius, const Paint& paint)
{
    if (radius <= 0.0f)
    {
        drawRect(rect, paint);
        return;
    }
    if (!m_target || rect.empty() || paint.color.alpha == 0 || paint.strokeWidth <= 0.0f)
    {
        return;
    }
    if (auto* nativeBrush = brush(paint.color))
    {
        m_target->DrawRoundedRectangle(deuiDirect2DDetail::toRoundedRect(rect, radius),
            nativeBrush, paint.strokeWidth);
    }
}

inline Direct2DCanvas::Image Direct2DCanvas::imageForPath(const std::string& path)
{
    if (path.empty())
    {
        return {};
    }
    const auto found = std::find_if(m_images.begin(), m_images.end(),
        [&path](const CachedImage& entry) { return entry.path == path; });
    if (found != m_images.end())
    {
        m_images.splice(m_images.begin(), m_images, found);
        return m_images.front().image;
    }

    if (!m_wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory,
            nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m_wic.GetAddressOf()))))
    {
        warnResourceLoadFailureOnce("image", path, "WIC is unavailable");
        return {};
    }

    const auto imagePath = deuiDirect2DDetail::resolveApplicationFilePath(path);
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    UINT width {};
    UINT height {};
    if (imagePath.empty() || FAILED(m_wic->CreateDecoderFromFilename(imagePath.c_str(),
            nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf())) ||
        FAILED(decoder->GetFrame(0, frame.GetAddressOf())) ||
        FAILED(frame->GetSize(&width, &height)) || width == 0 || height == 0)
    {
        warnResourceLoadFailureOnce("image", path, "WIC could not read the image");
        return {};
    }

    Image image { { static_cast<float>(width), static_cast<float>(height) }, {} };
    if (!m_rootTarget)
    {
        return image;
    }

    const UINT maxSize = m_rootTarget->GetMaximumBitmapSize();
    if (width > maxSize || height > maxSize)
    {
        warnResourceLoadFailureOnce("image", path, "image exceeds the Direct2D bitmap size limit");
        return image;
    }

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if (FAILED(m_wic->CreateFormatConverter(converter.GetAddressOf())) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
    {
        warnResourceLoadFailureOnce("image", path, "WIC could not convert the image");
        return image;
    }

    // At 96 DPI a source rectangle expressed in pixels maps to the same bitmap coordinates.
    const auto properties = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    if (FAILED(m_rootTarget->CreateBitmapFromWicBitmap(converter.Get(), properties,
            image.bitmap.GetAddressOf())))
    {
        warnResourceLoadFailureOnce("image", path, "Direct2D could not create a bitmap");
        return image;
    }

    constexpr std::uint64_t imageBudget = 64U * 1024U * 1024U;
    constexpr std::size_t maxImages = 64;
    const std::uint64_t bytes = static_cast<std::uint64_t>(width) * height * 4U;
    if (bytes <= imageBudget)
    {
        while (m_imageBytes + bytes > imageBudget || m_images.size() >= maxImages)
        {
            m_imageBytes -= m_images.back().bytes;
            m_images.pop_back();
        }
        m_images.push_front({ path, image, bytes });
        m_imageBytes += bytes;
    }
    return image;
}

inline Size Direct2DCanvas::imageSize(const std::string& path)
{
    return imageForPath(path).size;
}

inline void Direct2DCanvas::drawImage(const std::string& path, const Rect& sourceRect,
    const Rect& destinationRect, float opacity)
{
    if (!m_target || sourceRect.empty() || destinationRect.empty() || opacity <= 0.0f)
    {
        return;
    }
    const auto image = imageForPath(path);
    if (image.bitmap)
    {
        m_target->DrawBitmap(image.bitmap.Get(), deuiDirect2DDetail::toRect(destinationRect),
            (std::min)(opacity, 1.0f), D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
            deuiDirect2DDetail::toRect(sourceRect));
    }
}

inline Microsoft::WRL::ComPtr<IDWriteTextLayout> Direct2DCanvas::layoutFor(
    const std::string& text, float fontSize, const std::string& family, FontWeight fontWeight)
{
    if (text.empty() || fontSize <= 0.0f || !std::isfinite(fontSize))
    {
        return {};
    }
    constexpr std::size_t maximumCachedTextLength = 256;
    if (text.size() > maximumCachedTextLength)
    {
        return m_fonts.createLayout(text, fontSize, family, fontWeight);
    }
    const auto found = std::find_if(m_textLayouts.begin(), m_textLayouts.end(),
        [&text, &family, fontSize, fontWeight](const TextLayout& entry) {
            return entry.text == text && entry.family == family &&
                entry.fontSize == fontSize && entry.fontWeight == fontWeight;
        });
    if (found != m_textLayouts.end())
    {
        m_textLayouts.splice(m_textLayouts.begin(), m_textLayouts, found);
        return m_textLayouts.front().layout;
    }

    auto layout = m_fonts.createLayout(text, fontSize, family, fontWeight);
    if (layout)
    {
        constexpr std::size_t maxTextLayouts = 256;
        if (m_textLayouts.size() >= maxTextLayouts)
        {
            m_textLayouts.pop_back();
        }
        m_textLayouts.push_front({ text, family, fontSize, fontWeight, layout });
    }
    return layout;
}

inline void Direct2DCanvas::drawText(const std::string& text, const Point& point,
    const Paint& paint, float fontSize, const std::string& fontFamily)
{
    drawText(text, point, paint, fontSize, fontFamily, FontWeight::Normal);
}

inline void Direct2DCanvas::drawText(const std::string& text, const Point& point,
    const Paint& paint, float fontSize, const std::string& fontFamily, FontWeight fontWeight)
{
    if (!m_target || paint.color.alpha == 0)
    {
        return;
    }
    const auto layout = layoutFor(text, fontSize, fontFamily, fontWeight);
    if (auto* nativeBrush = layout ? brush(paint.color) : nullptr)
    {
        m_target->DrawTextLayout(deuiDirect2DDetail::toPoint(point), layout.Get(), nativeBrush,
            D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    }
}

inline Size Direct2DCanvas::measureText(const std::string& text, float fontSize,
    const std::string& fontFamily)
{
    return measureText(text, fontSize, fontFamily, FontWeight::Normal);
}

inline Size Direct2DCanvas::measureText(const std::string& text, float fontSize,
    const std::string& fontFamily, FontWeight fontWeight)
{
    const auto layout = layoutFor(text, fontSize, fontFamily, fontWeight);
    DWRITE_TEXT_METRICS metrics {};
    if (!layout || FAILED(layout->GetMetrics(&metrics)))
    {
        return {};
    }
    return { metrics.widthIncludingTrailingWhitespace, metrics.height };
}

inline bool Direct2DCanvas::hasFontFamily(const std::string& family) const noexcept
{
    return m_fonts.hasFamily(family);
}

inline bool Direct2DCanvas::drawCachedLayer(const void* key, const Size& size)
{
    if (!m_target)
    {
        return false;
    }
    const auto found = std::find_if(m_layers.begin(), m_layers.end(),
        [key, &size](const CachedLayer& layer) {
            return layer.key == key && layer.size.width == size.width &&
                layer.size.height == size.height;
        });
    if (found == m_layers.end())
    {
        return false;
    }

    m_layers.splice(m_layers.begin(), m_layers, found);
    m_target->DrawBitmap(m_layers.front().bitmap.Get(),
        D2D1::RectF(0.0f, 0.0f, size.width, size.height));
    return true;
}

inline bool Direct2DCanvas::beginCachedLayer(const void* key, const Size& size)
{
    if (!m_rootTarget || !key || size.width <= 0.0f || size.height <= 0.0f ||
        !std::isfinite(size.width) || !std::isfinite(size.height))
    {
        return false;
    }

    float dpiX {};
    float dpiY {};
    m_rootTarget->GetDpi(&dpiX, &dpiY);
    const double pixelWidth = std::ceil(static_cast<double>(size.width) * dpiX / 96.0);
    const double pixelHeight = std::ceil(static_cast<double>(size.height) * dpiY / 96.0);
    const double pixelBytes = pixelWidth * pixelHeight * 4.0;
    constexpr std::uint64_t maxLayerBytes = 32U * 1024U * 1024U;
    if (pixelBytes > maxLayerBytes)
    {
        return false;
    }

    Microsoft::WRL::ComPtr<ID2D1BitmapRenderTarget> target;
    if (FAILED(m_rootTarget->CreateCompatibleRenderTarget(
            D2D1::SizeF(size.width, size.height), target.GetAddressOf())))
    {
        return false;
    }

    invalidateCachedLayer(key);
    m_layerFrames.push_back({ { key, size, static_cast<std::uint64_t>(pixelBytes), {} },
        m_target, std::move(target), {} });
    LayerFrame& layer = m_layerFrames.back();
    layer.parentStates.swap(m_states);
    m_target = layer.target.Get();
    m_target->BeginDraw();
    m_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    m_target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    return true;
}

inline Direct2DCanvas::LayerFrame Direct2DCanvas::closeLayerFrame() noexcept
{
    restoreTransformAndClips();
    LayerFrame frame = std::move(m_layerFrames.back());
    m_layerFrames.pop_back();
    const HRESULT result = frame.target->EndDraw();
    if (FAILED(result) && SUCCEEDED(m_frameResult))
    {
        m_frameResult = result;
    }
    m_target = frame.parent;
    m_states = std::move(frame.parentStates);
    return frame;
}

inline void Direct2DCanvas::endCachedLayer()
{
    if (m_layerFrames.empty())
    {
        return;
    }

    LayerFrame frame = closeLayerFrame();
    if (FAILED(m_frameResult))
    {
        return;
    }
    const HRESULT result = frame.target->GetBitmap(frame.layer.bitmap.GetAddressOf());
    if (FAILED(result))
    {
        m_frameResult = result;
        return;
    }

    const Size& size = frame.layer.size;
    m_target->DrawBitmap(frame.layer.bitmap.Get(), D2D1::RectF(0.0f, 0.0f, size.width, size.height));
    constexpr std::size_t maxLayers = 32;
    constexpr std::uint64_t layerBudget = 64U * 1024U * 1024U;
    while (m_layerBytes + frame.layer.bytes > layerBudget || m_layers.size() >= maxLayers)
    {
        m_layerBytes -= m_layers.back().bytes;
        m_layers.pop_back();
    }
    m_layers.push_front(std::move(frame.layer));
    m_layerBytes += m_layers.front().bytes;
}

inline void Direct2DCanvas::invalidateCachedLayer(const void* key) noexcept
{
    const auto found = std::find_if(m_layers.begin(), m_layers.end(),
        [key](const CachedLayer& layer) { return layer.key == key; });
    if (found != m_layers.end())
    {
        m_layerBytes -= found->bytes;
        m_layers.erase(found);
    }
}

inline void Direct2DCanvas::clearLayerCache() noexcept
{
    m_layers.clear();
    m_layerBytes = 0;
}
