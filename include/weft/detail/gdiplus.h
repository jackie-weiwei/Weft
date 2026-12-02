#pragma once

#include "../../weft.h"

#if !defined(UI_WINDOWS) && !defined(_WIN32)
#error "The Weft GDI+ backend requires Windows."
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objidl.h>
#include <olectl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#pragma comment(lib, "gdiplus.lib")

// ---- Backend\GdiPlus\GdiPlusCanvas.h ----




class GdiPlusRenderSurface;

class GdiPlusFontRegistry final : public FontRegistry
{
public:
    bool registerFontFile(const std::string& path) override;
    [[nodiscard]] bool hasFamily(
        const std::string& family) const noexcept override;
    [[nodiscard]] const Gdiplus::PrivateFontCollection* collection()
        const noexcept;

private:
    Gdiplus::PrivateFontCollection m_fonts;
    std::vector<std::wstring> m_families;
};

class GdiPlusCanvas final : public Canvas
{
public:
    void setFontRegistry(const GdiPlusFontRegistry* fonts) noexcept;
    void setDevicePixelRatio(float ratio) noexcept;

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
    void drawLine(
        const Point& start,
        const Point& end,
        const Paint& paint) override;
    void fillPath(
        const Path& path,
        const Paint& paint) override;
    void drawPath(
        const Path& path,
        const Paint& paint) override;
    [[nodiscard]] Size imageSize(
        const std::string& path) override;
    void drawImage(
        const std::string& path,
        const Rect& sourceRect,
        const Rect& destinationRect,
        float opacity = 1.0f) override;
    void fillRoundedRect(
        const Rect& rect,
        float radius,
        const Paint& paint) override;
    void drawRoundedRect(
        const Rect& rect,
        float radius,
        const Paint& paint) override;
    void drawText(
        const std::string& text,
        const Point& point,
        const Paint& paint,
        float fontSize,
        const std::string& fontFamily = {}) override;
    void drawText(
        const std::string& text,
        const Point& point,
        const Paint& paint,
        float fontSize,
        const std::string& fontFamily,
        FontWeight fontWeight) override;
    [[nodiscard]] Size measureText(
        const std::string& text,
        float fontSize,
        const std::string& fontFamily = {}) override;
    [[nodiscard]] Size measureText(
        const std::string& text,
        float fontSize,
        const std::string& fontFamily,
        FontWeight fontWeight) override;
    [[nodiscard]] bool hasFontFamily(
        const std::string& fontFamily) const noexcept override;
    bool drawCachedLayer(const void* key, const Size& size) override;
    bool beginCachedLayer(const void* key, const Size& size) override;
    void endCachedLayer() override;
    void invalidateCachedLayer(const void* key) noexcept override;

private:
    friend class GdiPlusRenderSurface;

    enum class StateKind
    {
        save,
        clip,
    };

    struct StateEntry
    {
        StateKind kind {};
        Gdiplus::GraphicsState state {};
    };

    struct ImageEntry
    {
        std::string path;
        std::unique_ptr<Gdiplus::Image> image;
    };

    struct FontEntry
    {
        std::string family;
        float size {};
        FontWeight weight { FontWeight::Normal };
        std::unique_ptr<Gdiplus::FontFamily> resolvedFamily;
        std::unique_ptr<Gdiplus::Font> font;
    };

    struct TextMetricsEntry
    {
        std::string text;
        std::string family;
        float size {};
        FontWeight weight { FontWeight::Normal };
        std::wstring wideText;
        Gdiplus::RectF bounds;
    };

    struct LayerEntry
    {
        const void* key {};
        Size size {};
        float devicePixelRatio { 1.0f };
        std::unique_ptr<Gdiplus::Bitmap> bitmap;
    };

    struct LayerFrame
    {
        Gdiplus::Graphics* previousGraphics {};
        std::vector<StateEntry> previousStates;
        LayerEntry* entry {};
        std::unique_ptr<Gdiplus::Graphics> graphics;
    };

    void begin(Gdiplus::Graphics* graphics);
    void end();
    void restoreState(StateKind kind);
    [[nodiscard]] std::unique_ptr<Gdiplus::FontFamily> createFontFamily(
        const std::string& fontFamily) const;
    [[nodiscard]] Gdiplus::Font* fontFor(
        float fontSize,
        const std::string& fontFamily,
        FontWeight fontWeight);
    [[nodiscard]] const TextMetricsEntry* textMetricsFor(
        const std::string& text,
        float fontSize,
        const std::string& fontFamily,
        FontWeight fontWeight);
    [[nodiscard]] Gdiplus::Image* imageForPath(const std::string& path);

    Gdiplus::Graphics* m_graphics {};
    const GdiPlusFontRegistry* m_fonts {};
    float m_devicePixelRatio { 1.0f };
    std::vector<StateEntry> m_states;
    std::vector<ImageEntry> m_images;
    std::vector<FontEntry> m_fontCache;
    std::vector<TextMetricsEntry> m_textMetricsCache;
    std::vector<std::unique_ptr<LayerEntry>> m_layerCache;
    std::vector<LayerFrame> m_layerFrames;
};

// ---- Backend\GdiPlus\GdiPlusRenderSurface.h ----




class GdiPlusRenderSurface final : public RenderSurface
{
public:
    GdiPlusRenderSurface(
        HWND window,
        const GdiPlusFontRegistry& fonts);
    ~GdiPlusRenderSurface() override;

    Canvas& beginFrame(const DirtyRegion& dirtyRegion) override;
    void endFrame() override;
    void resize(int width, int height) override;
    float getDevicePixelRatio() const noexcept override;
    void invalidateCachedLayer(const void* key) noexcept override;

private:
    void ensureBackBuffer();
    void resetBackBuffer() noexcept;
    [[nodiscard]] DirtyRegion effectiveDirtyRegion(
        const DirtyRegion& dirtyRegion) const;
    [[nodiscard]] Rect logicalToPhysicalRect(const Rect& rect) const noexcept;

    HWND m_window {};
    HDC m_deviceContext {};
    HDC m_backBufferContext {};
    HBITMAP m_backBufferBitmap {};
    HGDIOBJ m_previousBackBufferObject {};
    PAINTSTRUCT m_paint {};
    Size m_size {};
    std::vector<Rect> m_dirtyRects;
    float m_devicePixelRatio { 1.0f };
    std::unique_ptr<Gdiplus::Graphics> m_graphics;
    GdiPlusCanvas m_canvas;
    bool m_frameActive {};
};

// ---- Backend\GdiPlus\GdiPlusBackend.h ----



class GdiPlusBackend final : public RenderBackend
{
public:
    GdiPlusBackend();
    ~GdiPlusBackend() override;

    std::unique_ptr<RenderSurface> createSurface(
        NativeWindowHandle nativeWindow) override;
    [[nodiscard]] FontRegistry& fonts() override;
    [[nodiscard]] const FontRegistry& fonts() const override;

private:
    ULONG_PTR m_token {};
    std::unique_ptr<GdiPlusFontRegistry> m_fonts;
};

inline std::unique_ptr<RenderBackend> createDefaultRenderBackend()
{
    return std::make_unique<GdiPlusBackend>();
}


namespace
{
inline Gdiplus::Color toGdiPlusColor(const Color& color)
{
    return Gdiplus::Color(
        color.alpha,
        color.red,
        color.green,
        color.blue);
}

inline Gdiplus::RectF toGdiPlusRect(const Rect& rect)
{
    return Gdiplus::RectF(
        rect.x,
        rect.y,
        rect.width,
        rect.height);
}

inline float deuiGdiPlusSmaller(float first, float second) noexcept
{
    if (first < second)
    {
        return first;
    }
    return second;
}

inline float normalizedRadius(const Rect& rect, float radius) noexcept
{
    if (radius <= 0.0f)
    {
        return 0.0f;
    }

    return deuiGdiPlusSmaller(
        radius,
        deuiGdiPlusSmaller(rect.width, rect.height) * 0.5f);
}

inline void addRoundedRectPath(
    Gdiplus::GraphicsPath& path,
    const Rect& rect,
    float radius)
{
    const float normalized = normalizedRadius(rect, radius);
    if (normalized <= 0.0f)
    {
        path.AddRectangle(toGdiPlusRect(rect));
        return;
    }

    const float diameter = normalized * 2.0f;
    const float right = rect.x + rect.width;
    const float bottom = rect.y + rect.height;

    path.AddArc(rect.x, rect.y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(right - diameter, rect.y, diameter, diameter, 270.0f, 90.0f);
    path.AddArc(
        right - diameter,
        bottom - diameter,
        diameter,
        diameter,
        0.0f,
        90.0f);
    path.AddArc(rect.x, bottom - diameter, diameter, diameter, 90.0f, 90.0f);
    path.CloseFigure();
}

inline Point quadraticControlToCubicStart(
    Point start,
    Point control) noexcept
{
    return {
        start.x + (control.x - start.x) * (2.0f / 3.0f),
        start.y + (control.y - start.y) * (2.0f / 3.0f),
    };
}

inline Point quadraticControlToCubicEnd(
    Point control,
    Point end) noexcept
{
    return {
        end.x + (control.x - end.x) * (2.0f / 3.0f),
        end.y + (control.y - end.y) * (2.0f / 3.0f),
    };
}

inline void appendGdiPlusPath(
    Gdiplus::GraphicsPath& path,
    const Path& source)
{
    Point current {};
    Point figureStart {};
    bool hasCurrent {};

    for (const PathCommand& command : source.commands())
    {
        switch (command.kind)
        {
        case PathCommandKind::MoveTo:
            path.StartFigure();
            current = command.points[0];
            figureStart = current;
            hasCurrent = true;
            break;

        case PathCommandKind::LineTo:
            if (!hasCurrent)
            {
                path.StartFigure();
                current = command.points[0];
                figureStart = current;
                hasCurrent = true;
                break;
            }
            path.AddLine(
                current.x,
                current.y,
                command.points[0].x,
                command.points[0].y);
            current = command.points[0];
            break;

        case PathCommandKind::CubicTo:
            if (!hasCurrent)
            {
                path.StartFigure();
                current = command.points[2];
                figureStart = current;
                hasCurrent = true;
                break;
            }
            path.AddBezier(
                current.x,
                current.y,
                command.points[0].x,
                command.points[0].y,
                command.points[1].x,
                command.points[1].y,
                command.points[2].x,
                command.points[2].y);
            current = command.points[2];
            break;

        case PathCommandKind::QuadraticTo:
            if (!hasCurrent)
            {
                path.StartFigure();
                current = command.points[1];
                figureStart = current;
                hasCurrent = true;
                break;
            }
            {
                const Point control1 = quadraticControlToCubicStart(
                    current,
                    command.points[0]);
                const Point control2 = quadraticControlToCubicEnd(
                    command.points[0],
                    command.points[1]);
                path.AddBezier(
                    current.x,
                    current.y,
                    control1.x,
                    control1.y,
                    control2.x,
                    control2.y,
                    command.points[1].x,
                    command.points[1].y);
                current = command.points[1];
            }
            break;

        case PathCommandKind::Close:
            if (hasCurrent)
            {
                path.CloseFigure();
                current = figureStart;
                hasCurrent = false;
            }
            break;
        }
    }
}

inline std::wstring toWideString(const std::string& text)
{
    if (text.empty())
    {
        return {};
    }

    const int inputLength = static_cast<int>(text.size());
    const int wideLength = MultiByteToWideChar(
        CP_UTF8,
        0,
        text.data(),
        inputLength,
        nullptr,
        0);
    if (wideLength <= 0)
    {
        return {};
    }

    std::wstring result(static_cast<std::size_t>(wideLength), L'\0');
    MultiByteToWideChar(
        CP_UTF8,
        0,
        text.data(),
        inputLength,
        result.data(),
        wideLength);
    return result;
}

inline std::wstring toWidePathString(const std::filesystem::path& path)
{
    return path.wstring();
}

inline std::filesystem::path pathFromUtf8(const std::string& path)
{
    if (path.empty())
    {
        return {};
    }

    const std::wstring widePath = toWideString(path);
    if (widePath.empty())
    {
        return std::filesystem::path(path);
    }
    return std::filesystem::path(widePath);
}

inline std::filesystem::path executableDirectory()
{
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (length == 0)
        {
            return {};
        }
        if (length < buffer.size())
        {
            return std::filesystem::path(
                std::wstring(buffer.data(), length)).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
}

inline bool fileExists(const std::filesystem::path& path) noexcept
{
    std::error_code ignored;
    return std::filesystem::exists(path, ignored);
}

inline std::filesystem::path resolveApplicationFilePath(
    const std::string& path)
{
    std::filesystem::path filePath = pathFromUtf8(path);
    if (filePath.empty() || filePath.is_absolute())
    {
        return filePath;
    }

    const std::filesystem::path exeDirectory = executableDirectory();
    if (!exeDirectory.empty())
    {
        const std::filesystem::path exeRelativePath = exeDirectory / filePath;
        if (fileExists(exeRelativePath))
        {
            return exeRelativePath;
        }
    }

    if (fileExists(filePath))
    {
        return filePath;
    }

    if (!exeDirectory.empty())
    {
        return exeDirectory / filePath;
    }
    return filePath;
}

inline void configureTextStringFormat(Gdiplus::StringFormat& stringFormat)
{
    stringFormat.SetFormatFlags(
        stringFormat.GetFormatFlags() |
        Gdiplus::StringFormatFlagsMeasureTrailingSpaces |
        Gdiplus::StringFormatFlagsNoWrap);
}

inline Gdiplus::RectF measuredTextBounds(
    Gdiplus::Graphics& graphics,
    const std::wstring& text,
    Gdiplus::Font& font,
    Gdiplus::StringFormat& stringFormat)
{
    Gdiplus::RectF bounds;
    graphics.MeasureString(
        text.c_str(),
        static_cast<INT>(text.size()),
        &font,
        Gdiplus::PointF(0.0f, 0.0f),
        &stringFormat,
        &bounds);
    return bounds;
}
}

inline bool GdiPlusFontRegistry::registerFontFile(const std::string& path)
{
    const std::filesystem::path filePath = resolveApplicationFilePath(path);
    if (!fileExists(filePath))
    {
        warnResourceLoadFailureOnce("font", path, "file not found");
        return false;
    }

    const std::wstring widePath = toWidePathString(filePath);
    if (widePath.empty())
    {
        warnResourceLoadFailureOnce("font", path, "path conversion failed");
        return false;
    }

    if (m_fonts.AddFontFile(widePath.c_str()) != Gdiplus::Ok)
    {
        warnResourceLoadFailureOnce("font", path, "GDI+ rejected the file");
        return false;
    }

    const INT familyCount = m_fonts.GetFamilyCount();
    if (familyCount <= 0)
    {
        return true;
    }

    std::vector<Gdiplus::FontFamily> families(
        static_cast<std::size_t>(familyCount));
    INT found {};
    if (m_fonts.GetFamilies(familyCount, families.data(), &found) !=
        Gdiplus::Ok)
    {
        return true;
    }

    for (INT index = 0; index < found; ++index)
    {
        WCHAR name[LF_FACESIZE] {};
        if (families[static_cast<std::size_t>(index)].GetFamilyName(name) !=
            Gdiplus::Ok)
        {
            continue;
        }

        std::wstring familyName(name);
        bool alreadyKnown {};
        for (const std::wstring& knownFamily : m_families)
        {
            if (knownFamily == familyName)
            {
                alreadyKnown = true;
                break;
            }
        }
        if (!alreadyKnown)
        {
            m_families.push_back(std::move(familyName));
        }
    }

    return true;
}

inline bool GdiPlusFontRegistry::hasFamily(
    const std::string& family) const noexcept
{
    const std::wstring wideFamily = toWideString(family);
    if (wideFamily.empty())
    {
        return false;
    }

    for (const std::wstring& knownFamily : m_families)
    {
        if (knownFamily == wideFamily)
        {
            return true;
        }
    }

    return false;
}

inline const Gdiplus::PrivateFontCollection*
GdiPlusFontRegistry::collection() const noexcept
{
    return &m_fonts;
}

inline void GdiPlusCanvas::setFontRegistry(
    const GdiPlusFontRegistry* fonts) noexcept
{
    if (m_fonts != fonts)
    {
        m_fontCache.clear();
        m_textMetricsCache.clear();
    }
    m_fonts = fonts;
}

inline void GdiPlusCanvas::setDevicePixelRatio(float ratio) noexcept
{
    m_devicePixelRatio = ratio > 0.0f ? ratio : 1.0f;
}

inline void GdiPlusCanvas::save()
{
    if (m_graphics == nullptr)
    {
        return;
    }

    m_states.push_back({ StateKind::save, m_graphics->Save() });
}

inline void GdiPlusCanvas::restore()
{
    restoreState(StateKind::save);
}

inline void GdiPlusCanvas::translate(float x, float y)
{
    if (m_graphics != nullptr)
    {
        m_graphics->TranslateTransform(x, y);
    }
}

inline void GdiPlusCanvas::scale(float x, float y)
{
    if (m_graphics != nullptr)
    {
        m_graphics->ScaleTransform(x, y);
    }
}

inline void GdiPlusCanvas::pushClipRect(const Rect& rect)
{
    if (m_graphics == nullptr)
    {
        return;
    }

    m_states.push_back({ StateKind::clip, m_graphics->Save() });
    m_graphics->SetClip(
        toGdiPlusRect(rect),
        Gdiplus::CombineModeIntersect);
}

inline void GdiPlusCanvas::popClip()
{
    restoreState(StateKind::clip);
}

inline void GdiPlusCanvas::clear(const Color& color)
{
    if (m_graphics != nullptr)
    {
        m_graphics->Clear(toGdiPlusColor(color));
    }
}

inline void GdiPlusCanvas::fillRect(const Rect& rect, const Paint& paint)
{
    if (m_graphics == nullptr)
    {
        return;
    }

    Gdiplus::SolidBrush brush(toGdiPlusColor(paint.color));
    m_graphics->FillRectangle(&brush, toGdiPlusRect(rect));
}

inline void GdiPlusCanvas::fillLinearGradient(
    const Rect& rect, const LinearGradient& gradient, float radius)
{
    if (!m_graphics || rect.empty() || !detail::validGradientStops(gradient))
    {
        return;
    }

    const Point start = detail::gradientPoint(rect, gradient.start);
    const Point end = detail::gradientPoint(rect, gradient.end);
    const auto& first = gradient.stops.front();
    const auto& last = gradient.stops.back();
    if (gradient.stops.size() == 1 || !detail::validGradientAxis(start, end) ||
        gradient.stops.size() > (std::numeric_limits<INT>::max)() - 2)
    {
        fillRoundedRect(rect, radius, { first.color });
        return;
    }

    // A GDI+ linear brush tiles outside its axis. Extend the axis past all
    // rectangle corners and hold the endpoint colors outside the stops.
    const double dx = static_cast<double>(end.x) - start.x;
    const double dy = static_cast<double>(end.y) - start.y;
    const double lengthSquared = dx * dx + dy * dy;
    const double origin =
        ((static_cast<double>(rect.x) - start.x) * dx +
         (static_cast<double>(rect.y) - start.y) * dy) / lengthSquared;
    const double alongX = rect.width * dx / lengthSquared;
    const double alongY = rect.height * dy / lengthSquared;
    const double low = (std::min)(0.0, origin + (std::min)(0.0, alongX) + (std::min)(0.0, alongY));
    const double high = (std::max)(1.0, origin + (std::max)(0.0, alongX) + (std::max)(0.0, alongY));
    const auto pointAt = [&](double fraction) {
        return Gdiplus::PointF(static_cast<float>(start.x + fraction * dx),
            static_cast<float>(start.y + fraction * dy));
    };

    Gdiplus::LinearGradientBrush brush(pointAt(low), pointAt(high),
        toGdiPlusColor(first.color), toGdiPlusColor(last.color));
    if (brush.GetLastStatus() != Gdiplus::Ok)
    {
        fillRoundedRect(rect, radius, { first.color });
        return;
    }
    brush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);

    std::vector<Gdiplus::Color> colors;
    std::vector<Gdiplus::REAL> positions;
    colors.reserve(gradient.stops.size() + 2);
    positions.reserve(gradient.stops.size() + 2);
    const auto addStop = [&](double position, Color color) {
        colors.push_back(toGdiPlusColor(color));
        positions.push_back(static_cast<float>((position - low) / (high - low)));
    };
    if (first.position > low)
    {
        addStop(low, first.color);
    }
    for (const auto& stop : gradient.stops)
    {
        addStop(stop.position, stop.color);
    }
    if (last.position < high)
    {
        addStop(high, last.color);
    }

    if (brush.SetInterpolationColors(colors.data(), positions.data(),
        static_cast<INT>(colors.size())) != Gdiplus::Ok)
    {
        fillRoundedRect(rect, radius, { first.color });
        return;
    }

    if (radius > 0.0f)
    {
        Gdiplus::GraphicsPath path;
        addRoundedRectPath(path, rect, radius);
        m_graphics->FillPath(&brush, &path);
    }
    else
    {
        m_graphics->FillRectangle(&brush, toGdiPlusRect(rect));
    }
}

inline void GdiPlusCanvas::drawRect(const Rect& rect, const Paint& paint)
{
    if (m_graphics == nullptr)
    {
        return;
    }

    Gdiplus::Pen pen(toGdiPlusColor(paint.color), paint.strokeWidth);
    m_graphics->DrawRectangle(&pen, toGdiPlusRect(rect));
}

inline void GdiPlusCanvas::drawLine(
    const Point& start,
    const Point& end,
    const Paint& paint)
{
    if (m_graphics == nullptr)
    {
        return;
    }

    Gdiplus::Pen pen(toGdiPlusColor(paint.color), paint.strokeWidth);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    m_graphics->DrawLine(
        &pen,
        start.x,
        start.y,
        end.x,
        end.y);
}

inline void GdiPlusCanvas::fillPath(
    const Path& source,
    const Paint& paint)
{
    if (m_graphics == nullptr || source.empty())
    {
        return;
    }

    Gdiplus::SolidBrush brush(toGdiPlusColor(paint.color));
    Gdiplus::GraphicsPath path;
    appendGdiPlusPath(path, source);
    m_graphics->FillPath(&brush, &path);
}

inline void GdiPlusCanvas::drawPath(
    const Path& source,
    const Paint& paint)
{
    if (m_graphics == nullptr || source.empty())
    {
        return;
    }

    Gdiplus::Pen pen(toGdiPlusColor(paint.color), paint.strokeWidth);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::GraphicsPath path;
    appendGdiPlusPath(path, source);
    m_graphics->DrawPath(&pen, &path);
}

inline Size GdiPlusCanvas::imageSize(const std::string& path)
{
    Gdiplus::Image* image = imageForPath(path);
    if (image == nullptr)
    {
        return {};
    }

    return {
        static_cast<float>(image->GetWidth()),
        static_cast<float>(image->GetHeight()),
    };
}

inline void GdiPlusCanvas::drawImage(
    const std::string& path,
    const Rect& sourceRect,
    const Rect& destinationRect,
    float opacity)
{
    if (m_graphics == nullptr ||
        destinationRect.width <= 0.0f ||
        destinationRect.height <= 0.0f ||
        sourceRect.width <= 0.0f ||
        sourceRect.height <= 0.0f ||
        opacity <= 0.0f)
    {
        return;
    }

    Gdiplus::Image* image = imageForPath(path);
    if (image == nullptr)
    {
        return;
    }

    const Gdiplus::RectF destination = toGdiPlusRect(destinationRect);
    if (opacity >= 1.0f)
    {
        m_graphics->DrawImage(
            image,
            destination,
            sourceRect.x,
            sourceRect.y,
            sourceRect.width,
            sourceRect.height,
            Gdiplus::UnitPixel);
        return;
    }

    Gdiplus::ColorMatrix matrix {};
    matrix.m[0][0] = 1.0f;
    matrix.m[1][1] = 1.0f;
    matrix.m[2][2] = 1.0f;
    matrix.m[3][3] = opacity;
    matrix.m[4][4] = 1.0f;
    Gdiplus::ImageAttributes attributes;
    attributes.SetColorMatrix(
        &matrix,
        Gdiplus::ColorMatrixFlagsDefault,
        Gdiplus::ColorAdjustTypeBitmap);
    m_graphics->DrawImage(
        image,
        destination,
        sourceRect.x,
        sourceRect.y,
        sourceRect.width,
        sourceRect.height,
        Gdiplus::UnitPixel,
        &attributes);
}

inline void GdiPlusCanvas::fillRoundedRect(
    const Rect& rect,
    float radius,
    const Paint& paint)
{
    if (m_graphics == nullptr)
    {
        return;
    }

    if (radius <= 0.0f)
    {
        fillRect(rect, paint);
        return;
    }

    Gdiplus::SolidBrush brush(toGdiPlusColor(paint.color));
    Gdiplus::GraphicsPath path;
    addRoundedRectPath(path, rect, radius);
    m_graphics->FillPath(&brush, &path);
}

inline void GdiPlusCanvas::drawRoundedRect(
    const Rect& rect,
    float radius,
    const Paint& paint)
{
    if (m_graphics == nullptr)
    {
        return;
    }

    if (radius <= 0.0f)
    {
        drawRect(rect, paint);
        return;
    }

    Gdiplus::Pen pen(toGdiPlusColor(paint.color), paint.strokeWidth);
    Gdiplus::GraphicsPath path;
    addRoundedRectPath(path, rect, radius);
    m_graphics->DrawPath(&pen, &path);
}

inline void GdiPlusCanvas::drawText(
    const std::string& text,
    const Point& point,
    const Paint& paint,
    float fontSize,
    const std::string& fontFamily)
{
    drawText(text, point, paint, fontSize, fontFamily, FontWeight::Normal);
}

inline void GdiPlusCanvas::drawText(
    const std::string& text,
    const Point& point,
    const Paint& paint,
    float fontSize,
    const std::string& fontFamily,
    FontWeight fontWeight)
{
    if (m_graphics == nullptr || text.empty())
    {
        return;
    }

    const TextMetricsEntry* metrics = textMetricsFor(
        text,
        fontSize,
        fontFamily,
        fontWeight);
    Gdiplus::Font* font = fontFor(fontSize, fontFamily, fontWeight);
    if (metrics == nullptr || font == nullptr)
    {
        return;
    }

    Gdiplus::SolidBrush brush(toGdiPlusColor(paint.color));
    Gdiplus::StringFormat stringFormat(
        Gdiplus::StringFormat::GenericTypographic());
    configureTextStringFormat(stringFormat);
    const Gdiplus::PointF origin(
        point.x - metrics->bounds.X,
        point.y - metrics->bounds.Y);

    m_graphics->DrawString(
        metrics->wideText.c_str(),
        static_cast<INT>(metrics->wideText.size()),
        font,
        origin,
        &stringFormat,
        &brush);
}

inline Size GdiPlusCanvas::measureText(
    const std::string& text,
    float fontSize,
    const std::string& fontFamily)
{
    return measureText(text, fontSize, fontFamily, FontWeight::Normal);
}

inline Size GdiPlusCanvas::measureText(
    const std::string& text,
    float fontSize,
    const std::string& fontFamily,
    FontWeight fontWeight)
{
    if (text.empty())
    {
        return {};
    }

    if (m_graphics == nullptr)
    {
        return {
            static_cast<float>(text.size()) * fontSize * 0.68f,
            fontSize * 1.35f,
        };
    }

    const TextMetricsEntry* metrics = textMetricsFor(
        text,
        fontSize,
        fontFamily,
        fontWeight);
    if (metrics == nullptr)
    {
        return {};
    }

    return {
        metrics->bounds.Width,
        metrics->bounds.Height,
    };
}

inline bool GdiPlusCanvas::hasFontFamily(
    const std::string& fontFamily) const noexcept
{
    if (fontFamily.empty())
    {
        return true;
    }
    return m_fonts != nullptr && m_fonts->hasFamily(fontFamily);
}

inline bool GdiPlusCanvas::drawCachedLayer(
    const void* key,
    const Size& size)
{
    if (m_graphics == nullptr || key == nullptr ||
        size.width <= 0.0f || size.height <= 0.0f)
    {
        return false;
    }

    for (const std::unique_ptr<LayerEntry>& entry : m_layerCache)
    {
        if (entry != nullptr &&
            entry->key == key &&
            entry->size.width == size.width &&
            entry->size.height == size.height &&
            entry->devicePixelRatio == m_devicePixelRatio &&
            entry->bitmap != nullptr)
        {
            const UINT sourceWidth = entry->bitmap->GetWidth();
            const UINT sourceHeight = entry->bitmap->GetHeight();
            m_graphics->DrawImage(
                entry->bitmap.get(),
                Gdiplus::RectF(0.0f, 0.0f, size.width, size.height),
                0.0f,
                0.0f,
                static_cast<float>(sourceWidth),
                static_cast<float>(sourceHeight),
                Gdiplus::UnitPixel);
            return true;
        }
    }
    return false;
}

inline bool GdiPlusCanvas::beginCachedLayer(
    const void* key,
    const Size& size)
{
    if (m_graphics == nullptr || key == nullptr ||
        size.width <= 0.0f || size.height <= 0.0f)
    {
        return false;
    }

    LayerEntry* layer {};
    for (const std::unique_ptr<LayerEntry>& entry : m_layerCache)
    {
        if (entry != nullptr && entry->key == key)
        {
            layer = entry.get();
            break;
        }
    }
    if (layer == nullptr)
    {
        auto entry = std::make_unique<LayerEntry>();
        entry->key = key;
        layer = entry.get();
        m_layerCache.push_back(std::move(entry));
    }

    const int rawPixelWidth = static_cast<int>(
        std::ceil(size.width * m_devicePixelRatio));
    const int rawPixelHeight = static_cast<int>(
        std::ceil(size.height * m_devicePixelRatio));
    const int pixelWidth = rawPixelWidth < 1 ? 1 : rawPixelWidth;
    const int pixelHeight = rawPixelHeight < 1 ? 1 : rawPixelHeight;
    if (layer->bitmap == nullptr ||
        layer->size.width != size.width ||
        layer->size.height != size.height ||
        layer->devicePixelRatio != m_devicePixelRatio)
    {
        layer->bitmap = std::make_unique<Gdiplus::Bitmap>(
            pixelWidth,
            pixelHeight,
            PixelFormat32bppPARGB);
        if (layer->bitmap->GetLastStatus() != Gdiplus::Ok)
        {
            layer->bitmap.reset();
            return false;
        }
        layer->size = size;
        layer->devicePixelRatio = m_devicePixelRatio;
    }

    LayerFrame frame;
    frame.previousGraphics = m_graphics;
    frame.previousStates = std::move(m_states);
    frame.entry = layer;
    frame.graphics =
        std::make_unique<Gdiplus::Graphics>(layer->bitmap.get());
    if (frame.graphics->GetLastStatus() != Gdiplus::Ok)
    {
        m_states = std::move(frame.previousStates);
        return false;
    }

    Gdiplus::Graphics* layerGraphics = frame.graphics.get();
    m_layerFrames.push_back(std::move(frame));
    m_graphics = layerGraphics;
    m_states.clear();

    m_graphics->SetPageUnit(Gdiplus::UnitPixel);
    m_graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    m_graphics->SetTextRenderingHint(
        Gdiplus::TextRenderingHintAntiAliasGridFit);
    m_graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    m_graphics->ScaleTransform(m_devicePixelRatio, m_devicePixelRatio);
    m_graphics->Clear(Gdiplus::Color(0, 0, 0, 0));
    return true;
}

inline void GdiPlusCanvas::endCachedLayer()
{
    if (m_layerFrames.empty())
    {
        return;
    }

    while (!m_states.empty())
    {
        m_graphics->Restore(m_states.back().state);
        m_states.pop_back();
    }
    m_graphics->Flush(Gdiplus::FlushIntentionSync);

    LayerFrame frame = std::move(m_layerFrames.back());
    m_layerFrames.pop_back();
    frame.graphics.reset();
    m_graphics = frame.previousGraphics;
    m_states = std::move(frame.previousStates);

    if (m_graphics != nullptr &&
        frame.entry != nullptr &&
        frame.entry->bitmap != nullptr)
    {
        const Size& size = frame.entry->size;
        m_graphics->DrawImage(
            frame.entry->bitmap.get(),
            Gdiplus::RectF(0.0f, 0.0f, size.width, size.height),
            0.0f,
            0.0f,
            static_cast<float>(frame.entry->bitmap->GetWidth()),
            static_cast<float>(frame.entry->bitmap->GetHeight()),
            Gdiplus::UnitPixel);
    }
}

inline void GdiPlusCanvas::invalidateCachedLayer(const void* key) noexcept
{
    if (key == nullptr)
    {
        return;
    }

    for (std::size_t index = 0; index < m_layerCache.size(); ++index)
    {
        if (m_layerCache[index] != nullptr &&
            m_layerCache[index]->key == key)
        {
            m_layerCache.erase(
                m_layerCache.begin() +
                static_cast<std::ptrdiff_t>(index));
            return;
        }
    }
}

inline Gdiplus::Image* GdiPlusCanvas::imageForPath(const std::string& path)
{
    if (path.empty())
    {
        return nullptr;
    }

    for (ImageEntry& entry : m_images)
    {
        if (entry.path == path)
        {
            return entry.image.get();
        }
    }

    const std::filesystem::path imagePath = resolveApplicationFilePath(path);
    if (!fileExists(imagePath))
    {
        warnResourceLoadFailureOnce("image", path, "file not found");
        return nullptr;
    }

    const std::wstring widePath = toWidePathString(imagePath);
    if (widePath.empty())
    {
        warnResourceLoadFailureOnce("image", path, "path conversion failed");
        return nullptr;
    }

    std::unique_ptr<Gdiplus::Image> image(
        Gdiplus::Image::FromFile(widePath.c_str(), FALSE));
    if (image == nullptr ||
        image->GetLastStatus() != Gdiplus::Ok ||
        image->GetWidth() == 0 ||
        image->GetHeight() == 0)
    {
        warnResourceLoadFailureOnce("image", path, "GDI+ failed to decode");
        return nullptr;
    }

    m_images.push_back({
        path,
        std::move(image),
    });
    return m_images.back().image.get();
}

inline void GdiPlusCanvas::begin(Gdiplus::Graphics* graphics)
{
    m_graphics = graphics;
    m_states.clear();
}

inline void GdiPlusCanvas::end()
{
    while (!m_layerFrames.empty())
    {
        endCachedLayer();
    }

    if (m_graphics != nullptr)
    {
        while (!m_states.empty())
        {
            m_graphics->Restore(m_states.back().state);
            m_states.pop_back();
        }
    }

    m_graphics = nullptr;
}

inline void GdiPlusCanvas::restoreState(StateKind kind)
{
    if (m_graphics == nullptr ||
        m_states.empty() ||
        m_states.back().kind != kind)
    {
        return;
    }

    m_graphics->Restore(m_states.back().state);
    m_states.pop_back();
}

inline std::unique_ptr<Gdiplus::FontFamily> GdiPlusCanvas::createFontFamily(
    const std::string& fontFamily) const
{
    if (!fontFamily.empty() &&
        m_fonts != nullptr &&
        m_fonts->hasFamily(fontFamily))
    {
        auto family = std::make_unique<Gdiplus::FontFamily>(
            toWideString(fontFamily).c_str(),
            m_fonts->collection());
        if (family->IsAvailable())
        {
            return family;
        }
    }

    return std::make_unique<Gdiplus::FontFamily>(L"Segoe UI");
}

inline Gdiplus::Font* GdiPlusCanvas::fontFor(
    float fontSize,
    const std::string& fontFamily,
    FontWeight fontWeight)
{
    for (FontEntry& entry : m_fontCache)
    {
        if (entry.size == fontSize && entry.family == fontFamily && entry.weight == fontWeight)
        {
            return entry.font.get();
        }
    }

    std::unique_ptr<Gdiplus::FontFamily> resolvedFamily =
        createFontFamily(fontFamily);
    if (resolvedFamily == nullptr || !resolvedFamily->IsAvailable())
    {
        return nullptr;
    }

    const auto style = fontWeight == FontWeight::Bold &&
            resolvedFamily->IsStyleAvailable(Gdiplus::FontStyleBold)
        ? Gdiplus::FontStyleBold
        : Gdiplus::FontStyleRegular;
    auto font = std::make_unique<Gdiplus::Font>(
        resolvedFamily.get(),
        fontSize,
        style,
        Gdiplus::UnitPixel);
    if (font->GetLastStatus() != Gdiplus::Ok)
    {
        return nullptr;
    }

    constexpr std::size_t maxCachedFonts = 64;
    if (m_fontCache.size() >= maxCachedFonts)
    {
        m_fontCache.erase(m_fontCache.begin());
    }
    m_fontCache.push_back({
        fontFamily,
        fontSize,
        fontWeight,
        std::move(resolvedFamily),
        std::move(font),
    });
    return m_fontCache.back().font.get();
}

inline const GdiPlusCanvas::TextMetricsEntry*
GdiPlusCanvas::textMetricsFor(
    const std::string& text,
    float fontSize,
    const std::string& fontFamily,
    FontWeight fontWeight)
{
    for (const TextMetricsEntry& entry : m_textMetricsCache)
    {
        if (entry.size == fontSize &&
            entry.text == text &&
            entry.family == fontFamily &&
            entry.weight == fontWeight)
        {
            return &entry;
        }
    }

    if (m_graphics == nullptr)
    {
        return nullptr;
    }

    std::wstring wideText = toWideString(text);
    Gdiplus::Font* font = fontFor(fontSize, fontFamily, fontWeight);
    if (wideText.empty() || font == nullptr)
    {
        return nullptr;
    }

    Gdiplus::StringFormat stringFormat(
        Gdiplus::StringFormat::GenericTypographic());
    configureTextStringFormat(stringFormat);
    const Gdiplus::RectF bounds = measuredTextBounds(
        *m_graphics,
        wideText,
        *font,
        stringFormat);

    constexpr std::size_t maxCachedTextMetrics = 256;
    if (m_textMetricsCache.size() >= maxCachedTextMetrics)
    {
        m_textMetricsCache.erase(m_textMetricsCache.begin());
    }
    m_textMetricsCache.push_back({
        text,
        fontFamily,
        fontSize,
        fontWeight,
        std::move(wideText),
        bounds,
    });
    return &m_textMetricsCache.back();
}


inline GdiPlusRenderSurface::GdiPlusRenderSurface(
    HWND window,
    const GdiPlusFontRegistry& fonts)
    : m_window(window)
{
    m_canvas.setFontRegistry(&fonts);
}

inline GdiPlusRenderSurface::~GdiPlusRenderSurface()
{
    endFrame();
    resetBackBuffer();
}

inline Canvas& GdiPlusRenderSurface::beginFrame(
    const DirtyRegion& dirtyRegion)
{
    if (m_frameActive)
    {
        endFrame();
    }

    m_deviceContext = BeginPaint(m_window, &m_paint);
    try
    {
        ensureBackBuffer();
        m_devicePixelRatio = getDevicePixelRatio();
        m_canvas.setDevicePixelRatio(m_devicePixelRatio);
        const DirtyRegion logicalDirtyRegion =
            effectiveDirtyRegion(dirtyRegion);
        m_dirtyRects.clear();
        m_dirtyRects.reserve(logicalDirtyRegion.rects().size());
        for (const Rect& dirtyRect : logicalDirtyRegion.rects())
        {
            m_dirtyRects.push_back(logicalToPhysicalRect(dirtyRect));
        }

        if (m_graphics == nullptr)
        {
            m_graphics =
                std::make_unique<Gdiplus::Graphics>(m_backBufferContext);
        }
        else
        {
            m_graphics->ResetTransform();
            m_graphics->ResetClip();
        }
        m_graphics->SetPageUnit(Gdiplus::UnitPixel);
        m_graphics->SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        m_graphics->SetTextRenderingHint(
            Gdiplus::TextRenderingHintAntiAliasGridFit);
        m_graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        m_graphics->ScaleTransform(
            m_devicePixelRatio,
            m_devicePixelRatio);

        if (!logicalDirtyRegion.empty())
        {
            Gdiplus::Region clipRegion;
            clipRegion.MakeEmpty();
            for (const Rect& dirtyRect : logicalDirtyRegion.rects())
            {
                clipRegion.Union(Gdiplus::RectF(
                    dirtyRect.x,
                    dirtyRect.y,
                    dirtyRect.width,
                    dirtyRect.height));
            }
            m_graphics->SetClip(
                &clipRegion,
                Gdiplus::CombineModeReplace);
        }

        m_canvas.begin(m_graphics.get());
        m_frameActive = true;
        return m_canvas;
    }
    catch (...)
    {
        m_graphics.reset();
        EndPaint(m_window, &m_paint);
        m_deviceContext = nullptr;
        throw;
    }
}

inline void GdiPlusRenderSurface::endFrame()
{
    if (!m_frameActive)
    {
        return;
    }

    m_canvas.end();
    m_graphics->Flush(Gdiplus::FlushIntentionSync);

    if (m_backBufferContext != nullptr && m_deviceContext != nullptr)
    {
        for (const Rect& dirtyRect : m_dirtyRects)
        {
            if (dirtyRect.empty())
            {
                continue;
            }
            BitBlt(
                m_deviceContext,
                static_cast<int>(dirtyRect.x),
                static_cast<int>(dirtyRect.y),
                static_cast<int>(dirtyRect.width),
                static_cast<int>(dirtyRect.height),
                m_backBufferContext,
                static_cast<int>(dirtyRect.x),
                static_cast<int>(dirtyRect.y),
                SRCCOPY);
        }
    }

    EndPaint(m_window, &m_paint);

    m_deviceContext = nullptr;
    m_frameActive = false;
}

inline void GdiPlusRenderSurface::resize(int width, int height)
{
    m_size = {
        static_cast<float>(width),
        static_cast<float>(height),
    };
    m_devicePixelRatio = getDevicePixelRatio();
    resetBackBuffer();
}

inline float GdiPlusRenderSurface::getDevicePixelRatio() const noexcept
{
    const UINT dpi = GetDpiForWindow(m_window);
    return dpi == 0 ? 1.0f : static_cast<float>(dpi) / 96.0f;
}

inline void GdiPlusRenderSurface::invalidateCachedLayer(
    const void* key) noexcept
{
    m_canvas.invalidateCachedLayer(key);
}

inline void GdiPlusRenderSurface::ensureBackBuffer()
{
    if (m_backBufferContext != nullptr &&
        m_backBufferBitmap != nullptr)
    {
        return;
    }

    const int width = m_size.width <= 0.0f
        ? 1
        : static_cast<int>(m_size.width);
    const int height = m_size.height <= 0.0f
        ? 1
        : static_cast<int>(m_size.height);

    m_backBufferContext = CreateCompatibleDC(m_deviceContext);
    if (m_backBufferContext == nullptr)
    {
        throw std::runtime_error("CreateCompatibleDC failed.");
    }

    m_backBufferBitmap = CreateCompatibleBitmap(
        m_deviceContext,
        width,
        height);
    if (m_backBufferBitmap == nullptr)
    {
        DeleteDC(m_backBufferContext);
        m_backBufferContext = nullptr;
        throw std::runtime_error("CreateCompatibleBitmap failed.");
    }

    m_previousBackBufferObject = SelectObject(
        m_backBufferContext,
        m_backBufferBitmap);
    if (m_previousBackBufferObject == nullptr)
    {
        DeleteObject(m_backBufferBitmap);
        DeleteDC(m_backBufferContext);
        m_backBufferBitmap = nullptr;
        m_backBufferContext = nullptr;
        throw std::runtime_error("SelectObject failed.");
    }
}

inline void GdiPlusRenderSurface::resetBackBuffer() noexcept
{
    m_graphics.reset();

    if (m_backBufferContext != nullptr &&
        m_previousBackBufferObject != nullptr)
    {
        SelectObject(m_backBufferContext, m_previousBackBufferObject);
    }

    if (m_backBufferBitmap != nullptr)
    {
        DeleteObject(m_backBufferBitmap);
    }

    if (m_backBufferContext != nullptr)
    {
        DeleteDC(m_backBufferContext);
    }

    m_backBufferContext = nullptr;
    m_backBufferBitmap = nullptr;
    m_previousBackBufferObject = nullptr;
}

inline DirtyRegion GdiPlusRenderSurface::effectiveDirtyRegion(
    const DirtyRegion& dirtyRegion) const
{
    if (!dirtyRegion.empty())
    {
        return dirtyRegion;
    }

    DirtyRegion result;
    result.add({
        0.0f,
        0.0f,
        m_size.width / m_devicePixelRatio,
        m_size.height / m_devicePixelRatio,
    });
    return result;
}

inline Rect GdiPlusRenderSurface::logicalToPhysicalRect(
    const Rect& rect) const noexcept
{
    return {
        std::floor(rect.x * m_devicePixelRatio),
        std::floor(rect.y * m_devicePixelRatio),
        std::ceil((rect.x + rect.width) * m_devicePixelRatio) -
            std::floor(rect.x * m_devicePixelRatio),
        std::ceil((rect.y + rect.height) * m_devicePixelRatio) -
            std::floor(rect.y * m_devicePixelRatio),
    };
}





#pragma comment(lib, "gdiplus.lib")

inline GdiPlusBackend::GdiPlusBackend()
{
    Gdiplus::GdiplusStartupInput startupInput;
    const Gdiplus::Status status = Gdiplus::GdiplusStartup(
        &m_token,
        &startupInput,
        nullptr);

    if (status != Gdiplus::Ok)
    {
        throw std::runtime_error("GDI+ startup failed.");
    }

    m_fonts = std::make_unique<GdiPlusFontRegistry>();
}

inline GdiPlusBackend::~GdiPlusBackend()
{
    m_fonts.reset();
    if (m_token != 0)
    {
        Gdiplus::GdiplusShutdown(m_token);
    }
}

inline std::unique_ptr<RenderSurface> GdiPlusBackend::createSurface(
    NativeWindowHandle nativeWindow)
{
    if (nativeWindow == nullptr)
    {
        throw std::invalid_argument("Native window handle cannot be null.");
    }

    return std::make_unique<GdiPlusRenderSurface>(
        static_cast<HWND>(nativeWindow),
        *m_fonts);
}

inline FontRegistry& GdiPlusBackend::fonts()
{
    return *m_fonts;
}

inline const FontRegistry& GdiPlusBackend::fonts() const
{
    return *m_fonts;
}
