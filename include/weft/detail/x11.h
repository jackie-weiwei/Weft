#pragma once

#include "../../weft.h"

#if !defined(__linux__) && !defined(__unix__)
#error "The Weft X11 backend requires Linux/Unix with X11."
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <clocale>
#include <cstring>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

#include <fcntl.h>
#include <sys/select.h>
#include <unistd.h>

#define KeyCode DeuiX11KeyCode
#define Window DeuiX11NativeWindow
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#undef Window
#undef KeyCode

struct X11NativeWindowHandle
{
    Display* display {};
    DeuiX11NativeWindow window {};
    int screen {};
    Visual* visual {};
    Colormap colormap {};
};

class X11Application;
class X11Window;

class X11FontRegistry final : public FontRegistry
{
public:
    bool registerFontFile(const std::string& path) override;
    [[nodiscard]] bool hasFamily(const std::string& family) const noexcept override;
};

class X11Canvas final : public Canvas
{
public:
    ~X11Canvas() override;

    void begin(
        Display* display,
        Drawable drawable,
        GC gc,
        int screen,
        Colormap colormap,
        Size size);
    void end() noexcept;

    void save() override;
    void restore() override;
    void translate(float x, float y) override;
    void scale(float x, float y) override;
    void pushClipRect(const Rect& rect) override;
    void popClip() override;
    void clear(const Color& color) override;
    void fillRect(const Rect& rect, const Paint& paint) override;
    void drawRect(const Rect& rect, const Paint& paint) override;
    void drawLine(const Point& start, const Point& end, const Paint& paint) override;
    void fillPath(const Path& path, const Paint& paint) override;
    void drawPath(const Path& path, const Paint& paint) override;
    [[nodiscard]] Size imageSize(const std::string& path) override;
    void drawImage(
        const std::string& path,
        const Rect& sourceRect,
        const Rect& destinationRect,
        float opacity = 1.0f) override;
    void fillRoundedRect(const Rect& rect, float radius, const Paint& paint) override;
    void drawRoundedRect(const Rect& rect, float radius, const Paint& paint) override;
    void drawText(
        const std::string& text,
        const Point& point,
        const Paint& paint,
        float fontSize,
        const std::string& fontFamily = {}) override;
    [[nodiscard]] Size measureText(
        const std::string& text,
        float fontSize,
        const std::string& fontFamily = {}) override;
    [[nodiscard]] bool hasFontFamily(
        const std::string& fontFamily) const noexcept override;

private:
    struct State
    {
        float tx {};
        float ty {};
        float sx { 1.0f };
        float sy { 1.0f };
        std::optional<Rect> clip;
    };

    [[nodiscard]] int px(float value) const noexcept;
    [[nodiscard]] int py(float value) const noexcept;
    [[nodiscard]] int pw(float value) const noexcept;
    [[nodiscard]] int ph(float value) const noexcept;
    [[nodiscard]] Rect transformed(const Rect& rect) const noexcept;
    [[nodiscard]] unsigned long pixelFor(Color color);
    void setPaint(const Paint& paint);
    void applyClip();
    [[nodiscard]] XFontSet fontSetFor(float fontSize);
    [[nodiscard]] int textAscent(XFontSet fontSet) const noexcept;
    [[nodiscard]] std::vector<XPoint> pointsForPath(const Path& path) const;

    Display* m_display {};
    Drawable m_drawable {};
    GC m_gc {};
    int m_screen {};
    Colormap m_colormap {};
    Size m_size {};
    State m_state {};
    std::vector<State> m_stack;
    std::vector<std::optional<Rect>> m_clipStack;
    std::unordered_map<int, XFontSet> m_fontSets;
    bool m_reportedImageWarning {};
};

class X11RenderSurface final : public RenderSurface
{
public:
    explicit X11RenderSurface(X11NativeWindowHandle* nativeWindow);
    ~X11RenderSurface() override;

    Canvas& beginFrame(const DirtyRegion& dirtyRegion) override;
    void endFrame() override;
    void resize(int width, int height) override;
    float getDevicePixelRatio() const noexcept override;

private:
    void ensureBackBuffer();
    void destroyBackBuffer() noexcept;

    X11NativeWindowHandle* m_native {};
    Display* m_display {};
    DeuiX11NativeWindow m_window {};
    GC m_gc {};
    Pixmap m_backBuffer {};
    int m_width {};
    int m_height {};
    X11Canvas m_canvas;
};

class X11RenderBackend final : public RenderBackend
{
public:
    std::unique_ptr<RenderSurface> createSurface(
        NativeWindowHandle nativeWindow) override;
    [[nodiscard]] FontRegistry& fonts() override;
    [[nodiscard]] const FontRegistry& fonts() const override;

private:
    X11FontRegistry m_fonts;
};

class X11Application final : public PlatformApplication
{
public:
    X11Application();
    ~X11Application() override;

    std::shared_ptr<Window> createWindow(
        Application& application,
        const WindowOptions& options) override;
    int run() override;
    void quit(int exitCode = 0) noexcept override;

    [[nodiscard]] Display* display() const noexcept;
    [[nodiscard]] int screen() const noexcept;
    [[nodiscard]] Atom wmDeleteAtom() const noexcept;
    [[nodiscard]] Atom netWmNameAtom() const noexcept;
    [[nodiscard]] Atom utf8StringAtom() const noexcept;
    [[nodiscard]] Atom clipboardAtom() const noexcept;
    [[nodiscard]] Atom targetsAtom() const noexcept;
    [[nodiscard]] Atom textAtom() const noexcept;
    [[nodiscard]] Atom netWmStateAtom() const noexcept;
    [[nodiscard]] Atom netWmStateMaximizedHorzAtom() const noexcept;
    [[nodiscard]] Atom netWmStateMaximizedVertAtom() const noexcept;
    [[nodiscard]] Atom netWmMoveresizeAtom() const noexcept;

    void registerWindow(X11Window* window, DeuiX11NativeWindow nativeWindow);
    void unregisterWindow(DeuiX11NativeWindow nativeWindow) noexcept;
    void wake() noexcept;

private:
    [[nodiscard]] Atom intern(const char* name) const;
    void drainWakePipe() noexcept;
    void dispatchWakeCallbacks();
    void dispatchPendingFrames();
    [[nodiscard]] bool hasPendingFrame() const noexcept;

    Display* m_display {};
    int m_screen {};
    Atom m_wmDelete {};
    Atom m_netWmName {};
    Atom m_utf8String {};
    Atom m_clipboard {};
    Atom m_targets {};
    Atom m_text {};
    Atom m_netWmState {};
    Atom m_netWmStateMaximizedHorz {};
    Atom m_netWmStateMaximizedVert {};
    Atom m_netWmMoveresize {};
    int m_wakePipe[2] { -1, -1 };
    bool m_quit {};
    int m_exitCode {};
    std::unordered_map<DeuiX11NativeWindow, X11Window*> m_windows;
};

class X11Window final : public Window
{
public:
    X11Window(
        Application& application,
        X11Application& platformApplication,
        const WindowOptions& options);
    ~X11Window() override;

    void show() override;
    void close() noexcept override;
    void invalidate() noexcept override;
    void invalidateRect(const Rect& rect) noexcept override;
    void requestFrame() noexcept override;
    void beginMoveDrag() noexcept override;
    void minimize() noexcept override;
    void toggleMaximizeRestore() noexcept override;
    void setTitle(const std::string& title) override;
    [[nodiscard]] std::string clipboardText() const override;
    bool setClipboardText(const std::string& text) override;
    void setTextInputCursorRect(const Rect& rect) override;

    void handleEvent(XEvent& event);
    void dispatchWakeCallbacks();
    void dispatchFrameIfNeeded(double timestampSeconds);
    [[nodiscard]] bool frameRequested() const noexcept;
    [[nodiscard]] DeuiX11NativeWindow nativeWindow() const noexcept;

private:
    void create();
    void paintExpose(const XExposeEvent& event);
    void resizeTo(int width, int height);
    [[nodiscard]] Point pointerPosition(int x, int y) const noexcept;
    [[nodiscard]] KeyCode keyCodeFor(KeySym symbol) const noexcept;
    void sendNetWmStateToggle(Atom first, Atom second = 0) noexcept;
    void handleSelectionRequest(const XSelectionRequestEvent& request);
    void wakeUiThread() noexcept override;

    X11Application* m_platformApplication {};
    std::string m_title;
    int m_width {};
    int m_height {};
    WindowState m_initialState { WindowState::Normal };
    X11NativeWindowHandle m_native;
    Rect m_textInputCursorRect {};
    bool m_frameRequested {};
    bool m_closed {};
    std::string m_clipboardText;
};

inline std::unique_ptr<PlatformApplication> createDefaultPlatformApplication()
{
    return std::make_unique<X11Application>();
}

inline std::unique_ptr<RenderBackend> createDefaultRenderBackend()
{
    return std::make_unique<X11RenderBackend>();
}

namespace
{
[[nodiscard]] inline int deuiX11Round(float value) noexcept
{
    return static_cast<int>(std::lround(value));
}

[[nodiscard]] inline int deuiX11Extent(float value) noexcept
{
    return std::max(1, static_cast<int>(std::ceil(value)));
}

[[nodiscard]] inline double deuiX11TimestampSeconds()
{
    using Clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(
        Clock::now().time_since_epoch()).count();
}

inline void deuiX11SetNonBlocking(int fd) noexcept
{
    if (fd < 0)
    {
        return;
    }
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
    {
        (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}
}

inline bool X11FontRegistry::registerFontFile(const std::string& path)
{
    emitDiagnostic(
        DiagnosticLevel::Warning,
        "font",
        "Native X11 backend cannot load font files directly: " + path);
    return false;
}

inline bool X11FontRegistry::hasFamily(
    const std::string& family) const noexcept
{
    return family.empty() ||
        family == "fixed" ||
        family == "sans" ||
        family == "serif" ||
        family == "monospace";
}

inline X11Canvas::~X11Canvas()
{
    for (auto& item : m_fontSets)
    {
        if (m_display != nullptr && item.second != nullptr)
        {
            XFreeFontSet(m_display, item.second);
        }
    }
}

inline void X11Canvas::begin(
    Display* display,
    Drawable drawable,
    GC gc,
    int screen,
    Colormap colormap,
    Size size)
{
    m_display = display;
    m_drawable = drawable;
    m_gc = gc;
    m_screen = screen;
    m_colormap = colormap;
    m_size = size;
    m_state = {};
    m_stack.clear();
    m_clipStack.clear();
    XSetClipMask(m_display, m_gc, None);
}

inline void X11Canvas::end() noexcept
{
    if (m_display != nullptr && m_gc != nullptr)
    {
        XSetClipMask(m_display, m_gc, None);
    }
    m_drawable = 0;
    m_gc = nullptr;
}

inline void X11Canvas::save()
{
    m_stack.push_back(m_state);
}

inline void X11Canvas::restore()
{
    if (m_stack.empty())
    {
        return;
    }
    m_state = m_stack.back();
    m_stack.pop_back();
    applyClip();
}

inline void X11Canvas::translate(float x, float y)
{
    m_state.tx += x * m_state.sx;
    m_state.ty += y * m_state.sy;
}

inline void X11Canvas::scale(float x, float y)
{
    m_state.sx *= x;
    m_state.sy *= y;
}

inline void X11Canvas::pushClipRect(const Rect& rect)
{
    Rect next = transformed(rect);
    if (m_state.clip.has_value())
    {
        const Rect current = *m_state.clip;
        const float left = std::max(current.x, next.x);
        const float top = std::max(current.y, next.y);
        const float right = std::min(current.x + current.width, next.x + next.width);
        const float bottom = std::min(current.y + current.height, next.y + next.height);
        next = { left, top, std::max(0.0f, right - left), std::max(0.0f, bottom - top) };
    }
    m_clipStack.push_back(m_state.clip);
    m_state.clip = next;
    applyClip();
}

inline void X11Canvas::popClip()
{
    if (m_clipStack.empty())
    {
        m_state.clip.reset();
    }
    else
    {
        m_state.clip = m_clipStack.back();
        m_clipStack.pop_back();
    }
    applyClip();
}

inline void X11Canvas::clear(const Color& color)
{
    fillRect({ 0.0f, 0.0f, m_size.width, m_size.height }, { color });
}

inline void X11Canvas::fillRect(const Rect& rect, const Paint& paint)
{
    if (paint.color.alpha == 0 || m_display == nullptr || m_drawable == 0)
    {
        return;
    }
    setPaint(paint);
    const Rect r = transformed(rect);
    XFillRectangle(
        m_display,
        m_drawable,
        m_gc,
        deuiX11Round(r.x),
        deuiX11Round(r.y),
        static_cast<unsigned int>(deuiX11Extent(r.width)),
        static_cast<unsigned int>(deuiX11Extent(r.height)));
}

inline void X11Canvas::drawRect(const Rect& rect, const Paint& paint)
{
    if (paint.color.alpha == 0 || m_display == nullptr || m_drawable == 0)
    {
        return;
    }
    setPaint(paint);
    const Rect r = transformed(rect);
    XDrawRectangle(
        m_display,
        m_drawable,
        m_gc,
        deuiX11Round(r.x),
        deuiX11Round(r.y),
        static_cast<unsigned int>(deuiX11Extent(r.width)),
        static_cast<unsigned int>(deuiX11Extent(r.height)));
}

inline void X11Canvas::drawLine(
    const Point& start,
    const Point& end,
    const Paint& paint)
{
    if (paint.color.alpha == 0 || m_display == nullptr || m_drawable == 0)
    {
        return;
    }
    setPaint(paint);
    XDrawLine(
        m_display,
        m_drawable,
        m_gc,
        px(start.x),
        py(start.y),
        px(end.x),
        py(end.y));
}

inline void X11Canvas::fillPath(const Path& path, const Paint& paint)
{
    if (paint.color.alpha == 0 || m_display == nullptr || m_drawable == 0)
    {
        return;
    }
    std::vector<XPoint> points = pointsForPath(path);
    if (points.size() < 3)
    {
        return;
    }
    setPaint(paint);
    XFillPolygon(
        m_display,
        m_drawable,
        m_gc,
        points.data(),
        static_cast<int>(points.size()),
        Complex,
        CoordModeOrigin);
}

inline void X11Canvas::drawPath(const Path& path, const Paint& paint)
{
    if (paint.color.alpha == 0 || m_display == nullptr || m_drawable == 0)
    {
        return;
    }
    std::vector<XPoint> points = pointsForPath(path);
    if (points.size() < 2)
    {
        return;
    }
    setPaint(paint);
    XDrawLines(
        m_display,
        m_drawable,
        m_gc,
        points.data(),
        static_cast<int>(points.size()),
        CoordModeOrigin);
}

inline Size X11Canvas::imageSize(const std::string& path)
{
    if (!m_reportedImageWarning)
    {
        m_reportedImageWarning = true;
        emitDiagnostic(
            DiagnosticLevel::Warning,
            "image",
            "Native X11 backend does not decode images without an image loader.");
    }
    (void)path;
    return {};
}

inline void X11Canvas::drawImage(
    const std::string& path,
    const Rect&,
    const Rect&,
    float)
{
    if (!m_reportedImageWarning)
    {
        m_reportedImageWarning = true;
        emitDiagnostic(
            DiagnosticLevel::Warning,
            "image",
            "Native X11 backend skipped image draw without an image loader: " + path);
    }
}

inline void X11Canvas::fillRoundedRect(
    const Rect& rect,
    float radius,
    const Paint& paint)
{
    if (paint.color.alpha == 0)
    {
        return;
    }
    const Rect r = transformed(rect);
    const int x = deuiX11Round(r.x);
    const int y = deuiX11Round(r.y);
    const int w = deuiX11Extent(r.width);
    const int h = deuiX11Extent(r.height);
    const int d = std::max(0, std::min({ w, h, deuiX11Round(radius * 2.0f) }));
    if (d <= 1)
    {
        fillRect(rect, paint);
        return;
    }

    setPaint(paint);
    XFillRectangle(m_display, m_drawable, m_gc, x + d / 2, y, w - d, h);
    XFillRectangle(m_display, m_drawable, m_gc, x, y + d / 2, w, h - d);
    XFillArc(m_display, m_drawable, m_gc, x, y, d, d, 90 * 64, 90 * 64);
    XFillArc(m_display, m_drawable, m_gc, x + w - d, y, d, d, 0, 90 * 64);
    XFillArc(m_display, m_drawable, m_gc, x, y + h - d, d, d, 180 * 64, 90 * 64);
    XFillArc(m_display, m_drawable, m_gc, x + w - d, y + h - d, d, d, 270 * 64, 90 * 64);
}

inline void X11Canvas::drawRoundedRect(
    const Rect& rect,
    float radius,
    const Paint& paint)
{
    if (paint.color.alpha == 0)
    {
        return;
    }
    const Rect r = transformed(rect);
    const int x = deuiX11Round(r.x);
    const int y = deuiX11Round(r.y);
    const int w = deuiX11Extent(r.width);
    const int h = deuiX11Extent(r.height);
    const int d = std::max(0, std::min({ w, h, deuiX11Round(radius * 2.0f) }));
    if (d <= 1)
    {
        drawRect(rect, paint);
        return;
    }

    setPaint(paint);
    XDrawLine(m_display, m_drawable, m_gc, x + d / 2, y, x + w - d / 2, y);
    XDrawLine(m_display, m_drawable, m_gc, x + d / 2, y + h, x + w - d / 2, y + h);
    XDrawLine(m_display, m_drawable, m_gc, x, y + d / 2, x, y + h - d / 2);
    XDrawLine(m_display, m_drawable, m_gc, x + w, y + d / 2, x + w, y + h - d / 2);
    XDrawArc(m_display, m_drawable, m_gc, x, y, d, d, 90 * 64, 90 * 64);
    XDrawArc(m_display, m_drawable, m_gc, x + w - d, y, d, d, 0, 90 * 64);
    XDrawArc(m_display, m_drawable, m_gc, x, y + h - d, d, d, 180 * 64, 90 * 64);
    XDrawArc(m_display, m_drawable, m_gc, x + w - d, y + h - d, d, d, 270 * 64, 90 * 64);
}

inline void X11Canvas::drawText(
    const std::string& text,
    const Point& point,
    const Paint& paint,
    float fontSize,
    const std::string&)
{
    if (text.empty() || paint.color.alpha == 0 || m_display == nullptr)
    {
        return;
    }
    XFontSet fontSet = fontSetFor(fontSize);
    setPaint(paint);
    Xutf8DrawString(
        m_display,
        m_drawable,
        fontSet,
        m_gc,
        px(point.x),
        py(point.y) + textAscent(fontSet),
        text.c_str(),
        static_cast<int>(text.size()));
}

inline Size X11Canvas::measureText(
    const std::string& text,
    float fontSize,
    const std::string&)
{
    if (text.empty() || m_display == nullptr)
    {
        return {};
    }
    XFontSet fontSet = fontSetFor(fontSize);
    XRectangle ink {};
    XRectangle logical {};
    Xutf8TextExtents(
        fontSet,
        text.c_str(),
        static_cast<int>(text.size()),
        &ink,
        &logical);
    return {
        static_cast<float>(logical.width),
        static_cast<float>(std::max<int>(1, logical.height)),
    };
}

inline bool X11Canvas::hasFontFamily(
    const std::string& fontFamily) const noexcept
{
    return fontFamily.empty() ||
        fontFamily == "fixed" ||
        fontFamily == "sans" ||
        fontFamily == "serif" ||
        fontFamily == "monospace";
}

inline int X11Canvas::px(float value) const noexcept
{
    return deuiX11Round(m_state.tx + value * m_state.sx);
}

inline int X11Canvas::py(float value) const noexcept
{
    return deuiX11Round(m_state.ty + value * m_state.sy);
}

inline int X11Canvas::pw(float value) const noexcept
{
    return deuiX11Extent(value * m_state.sx);
}

inline int X11Canvas::ph(float value) const noexcept
{
    return deuiX11Extent(value * m_state.sy);
}

inline Rect X11Canvas::transformed(const Rect& rect) const noexcept
{
    return {
        m_state.tx + rect.x * m_state.sx,
        m_state.ty + rect.y * m_state.sy,
        rect.width * m_state.sx,
        rect.height * m_state.sy,
    };
}

inline unsigned long X11Canvas::pixelFor(Color color)
{
    if (m_display == nullptr)
    {
        return 0;
    }
    XColor native {};
    native.red = static_cast<unsigned short>(color.red * 257U);
    native.green = static_cast<unsigned short>(color.green * 257U);
    native.blue = static_cast<unsigned short>(color.blue * 257U);
    native.flags = DoRed | DoGreen | DoBlue;
    if (XAllocColor(m_display, m_colormap, &native) == 0)
    {
        return BlackPixel(m_display, m_screen);
    }
    return native.pixel;
}

inline void X11Canvas::setPaint(const Paint& paint)
{
    XSetForeground(m_display, m_gc, pixelFor(paint.color));
    XSetLineAttributes(
        m_display,
        m_gc,
        static_cast<unsigned int>(std::max(1, deuiX11Round(paint.strokeWidth))),
        LineSolid,
        CapRound,
        JoinRound);
}

inline void X11Canvas::applyClip()
{
    if (m_display == nullptr || m_gc == nullptr)
    {
        return;
    }
    if (!m_state.clip.has_value())
    {
        XSetClipMask(m_display, m_gc, None);
        return;
    }
    XRectangle rect {};
    if (!m_state.clip->empty())
    {
        rect = {
            static_cast<short>(deuiX11Round(m_state.clip->x)),
            static_cast<short>(deuiX11Round(m_state.clip->y)),
            static_cast<unsigned short>(deuiX11Extent(m_state.clip->width)),
            static_cast<unsigned short>(deuiX11Extent(m_state.clip->height)),
        };
    }
    XSetClipRectangles(m_display, m_gc, 0, 0, &rect, 1, Unsorted);
}

inline XFontSet X11Canvas::fontSetFor(float fontSize)
{
    const int pixelSize = std::max(8, deuiX11Round(fontSize));
    if (const auto found = m_fontSets.find(pixelSize); found != m_fontSets.end())
    {
        return found->second;
    }

    std::string pattern =
        "-*-*-medium-r-normal--" + std::to_string(pixelSize) +
        "-*-*-*-*-*-iso10646-1";
    char** missingList = nullptr;
    int missingCount = 0;
    char* defaultString = nullptr;
    XFontSet fontSet = XCreateFontSet(
        m_display,
        pattern.c_str(),
        &missingList,
        &missingCount,
        &defaultString);
    if (missingList != nullptr)
    {
        XFreeStringList(missingList);
    }
    if (fontSet == nullptr)
    {
        fontSet = XCreateFontSet(
            m_display,
            "fixed",
            &missingList,
            &missingCount,
            &defaultString);
        if (missingList != nullptr)
        {
            XFreeStringList(missingList);
        }
    }
    if (fontSet == nullptr)
    {
        throw std::runtime_error("XCreateFontSet failed.");
    }
    m_fontSets.emplace(pixelSize, fontSet);
    return fontSet;
}

inline int X11Canvas::textAscent(XFontSet fontSet) const noexcept
{
    if (fontSet == nullptr)
    {
        return 0;
    }
    XFontSetExtents* extents = XExtentsOfFontSet(fontSet);
    if (extents == nullptr)
    {
        return 0;
    }
    return -extents->max_logical_extent.y;
}

inline std::vector<XPoint> X11Canvas::pointsForPath(const Path& path) const
{
    std::vector<XPoint> points;
    Point current {};
    Point start {};
    bool hasStart {};

    const auto append = [this, &points](Point point) {
        points.push_back({
            static_cast<short>(px(point.x)),
            static_cast<short>(py(point.y)),
        });
    };

    for (const PathCommand& command : path.commands())
    {
        switch (command.kind)
        {
        case PathCommandKind::MoveTo:
            current = command.points[0];
            start = current;
            hasStart = true;
            append(current);
            break;

        case PathCommandKind::LineTo:
            current = command.points[0];
            append(current);
            break;

        case PathCommandKind::QuadraticTo:
            for (int step = 1; step <= 12; ++step)
            {
                const float t = static_cast<float>(step) / 12.0f;
                const float u = 1.0f - t;
                Point point {
                    u * u * current.x +
                        2.0f * u * t * command.points[0].x +
                        t * t * command.points[1].x,
                    u * u * current.y +
                        2.0f * u * t * command.points[0].y +
                        t * t * command.points[1].y,
                };
                append(point);
            }
            current = command.points[1];
            break;

        case PathCommandKind::CubicTo:
            for (int step = 1; step <= 16; ++step)
            {
                const float t = static_cast<float>(step) / 16.0f;
                const float u = 1.0f - t;
                Point point {
                    u * u * u * current.x +
                        3.0f * u * u * t * command.points[0].x +
                        3.0f * u * t * t * command.points[1].x +
                        t * t * t * command.points[2].x,
                    u * u * u * current.y +
                        3.0f * u * u * t * command.points[0].y +
                        3.0f * u * t * t * command.points[1].y +
                        t * t * t * command.points[2].y,
                };
                append(point);
            }
            current = command.points[2];
            break;

        case PathCommandKind::Close:
            if (hasStart)
            {
                current = start;
                append(start);
            }
            break;
        }
    }
    return points;
}

inline X11RenderSurface::X11RenderSurface(
    X11NativeWindowHandle* nativeWindow)
    : m_native(nativeWindow),
      m_display(nativeWindow == nullptr ? nullptr : nativeWindow->display),
      m_window(nativeWindow == nullptr ? 0 : nativeWindow->window)
{
    if (m_native == nullptr || m_display == nullptr || m_window == 0)
    {
        throw std::invalid_argument("X11RenderSurface requires a native window.");
    }
    m_gc = XCreateGC(m_display, m_window, 0, nullptr);
    if (m_gc == nullptr)
    {
        throw std::runtime_error("XCreateGC failed.");
    }
}

inline X11RenderSurface::~X11RenderSurface()
{
    destroyBackBuffer();
    if (m_display != nullptr && m_gc != nullptr)
    {
        XFreeGC(m_display, m_gc);
    }
}

inline Canvas& X11RenderSurface::beginFrame(const DirtyRegion&)
{
    ensureBackBuffer();
    m_canvas.begin(
        m_display,
        m_backBuffer,
        m_gc,
        m_native->screen,
        m_native->colormap,
        {
            static_cast<float>(m_width),
            static_cast<float>(m_height),
        });
    return m_canvas;
}

inline void X11RenderSurface::endFrame()
{
    m_canvas.end();
    if (m_backBuffer != 0)
    {
        XCopyArea(
            m_display,
            m_backBuffer,
            m_window,
            m_gc,
            0,
            0,
            static_cast<unsigned int>(std::max(1, m_width)),
            static_cast<unsigned int>(std::max(1, m_height)),
            0,
            0);
        XFlush(m_display);
    }
}

inline void X11RenderSurface::resize(int width, int height)
{
    width = std::max(1, width);
    height = std::max(1, height);
    if (m_width == width && m_height == height)
    {
        return;
    }
    m_width = width;
    m_height = height;
    destroyBackBuffer();
}

inline float X11RenderSurface::getDevicePixelRatio() const noexcept
{
    return 1.0f;
}

inline void X11RenderSurface::ensureBackBuffer()
{
    if (m_backBuffer != 0)
    {
        return;
    }
    if (m_width <= 0 || m_height <= 0)
    {
        XWindowAttributes attributes {};
        if (XGetWindowAttributes(m_display, m_window, &attributes) != 0)
        {
            m_width = std::max(1, attributes.width);
            m_height = std::max(1, attributes.height);
        }
    }
    m_backBuffer = XCreatePixmap(
        m_display,
        m_window,
        static_cast<unsigned int>(std::max(1, m_width)),
        static_cast<unsigned int>(std::max(1, m_height)),
        static_cast<unsigned int>(DefaultDepth(m_display, m_native->screen)));
}

inline void X11RenderSurface::destroyBackBuffer() noexcept
{
    if (m_display != nullptr && m_backBuffer != 0)
    {
        XFreePixmap(m_display, m_backBuffer);
        m_backBuffer = 0;
    }
}

inline std::unique_ptr<RenderSurface> X11RenderBackend::createSurface(
    NativeWindowHandle nativeWindow)
{
    return std::make_unique<X11RenderSurface>(
        static_cast<X11NativeWindowHandle*>(nativeWindow));
}

inline FontRegistry& X11RenderBackend::fonts()
{
    return m_fonts;
}

inline const FontRegistry& X11RenderBackend::fonts() const
{
    return m_fonts;
}

inline X11Application::X11Application()
{
    std::setlocale(LC_CTYPE, "");
    m_display = XOpenDisplay(nullptr);
    if (m_display == nullptr)
    {
        throw std::runtime_error("XOpenDisplay failed.");
    }
    m_screen = DefaultScreen(m_display);
    m_wmDelete = intern("WM_DELETE_WINDOW");
    m_netWmName = intern("_NET_WM_NAME");
    m_utf8String = intern("UTF8_STRING");
    m_clipboard = intern("CLIPBOARD");
    m_targets = intern("TARGETS");
    m_text = intern("TEXT");
    m_netWmState = intern("_NET_WM_STATE");
    m_netWmStateMaximizedHorz = intern("_NET_WM_STATE_MAXIMIZED_HORZ");
    m_netWmStateMaximizedVert = intern("_NET_WM_STATE_MAXIMIZED_VERT");
    m_netWmMoveresize = intern("_NET_WM_MOVERESIZE");
    if (pipe(m_wakePipe) == 0)
    {
        deuiX11SetNonBlocking(m_wakePipe[0]);
        deuiX11SetNonBlocking(m_wakePipe[1]);
    }
}

inline X11Application::~X11Application()
{
    if (m_wakePipe[0] >= 0)
    {
        close(m_wakePipe[0]);
    }
    if (m_wakePipe[1] >= 0)
    {
        close(m_wakePipe[1]);
    }
    if (m_display != nullptr)
    {
        XCloseDisplay(m_display);
    }
}

inline std::shared_ptr<Window> X11Application::createWindow(
    Application& application,
    const WindowOptions& options)
{
    return std::make_shared<X11Window>(application, *this, options);
}

inline int X11Application::run()
{
    while (!m_quit)
    {
        while (XPending(m_display) > 0)
        {
            XEvent event {};
            XNextEvent(m_display, &event);
            DeuiX11NativeWindow eventWindow = event.xany.window;
            if (event.type == SelectionRequest)
            {
                eventWindow = event.xselectionrequest.owner;
            }
            if (auto found = m_windows.find(eventWindow);
                found != m_windows.end() && found->second != nullptr)
            {
                found->second->handleEvent(event);
            }
        }

        dispatchPendingFrames();

        fd_set readSet;
        FD_ZERO(&readSet);
        const int x11Fd = ConnectionNumber(m_display);
        FD_SET(x11Fd, &readSet);
        int maxFd = x11Fd;
        if (m_wakePipe[0] >= 0)
        {
            FD_SET(m_wakePipe[0], &readSet);
            maxFd = std::max(maxFd, m_wakePipe[0]);
        }

        timeval timeout {};
        timeval* timeoutPtr = nullptr;
        if (hasPendingFrame())
        {
            timeout.tv_usec = 16000;
            timeoutPtr = &timeout;
        }

        const int ready = select(maxFd + 1, &readSet, nullptr, nullptr, timeoutPtr);
        if (ready > 0 && m_wakePipe[0] >= 0 && FD_ISSET(m_wakePipe[0], &readSet))
        {
            drainWakePipe();
            dispatchWakeCallbacks();
        }
    }
    return m_exitCode;
}

inline void X11Application::quit(int exitCode) noexcept
{
    m_exitCode = exitCode;
    m_quit = true;
    wake();
}

inline Display* X11Application::display() const noexcept
{
    return m_display;
}

inline int X11Application::screen() const noexcept
{
    return m_screen;
}

inline Atom X11Application::wmDeleteAtom() const noexcept { return m_wmDelete; }
inline Atom X11Application::netWmNameAtom() const noexcept { return m_netWmName; }
inline Atom X11Application::utf8StringAtom() const noexcept { return m_utf8String; }
inline Atom X11Application::clipboardAtom() const noexcept { return m_clipboard; }
inline Atom X11Application::targetsAtom() const noexcept { return m_targets; }
inline Atom X11Application::textAtom() const noexcept { return m_text; }
inline Atom X11Application::netWmStateAtom() const noexcept { return m_netWmState; }
inline Atom X11Application::netWmStateMaximizedHorzAtom() const noexcept { return m_netWmStateMaximizedHorz; }
inline Atom X11Application::netWmStateMaximizedVertAtom() const noexcept { return m_netWmStateMaximizedVert; }
inline Atom X11Application::netWmMoveresizeAtom() const noexcept { return m_netWmMoveresize; }

inline void X11Application::registerWindow(
    X11Window* window,
    DeuiX11NativeWindow nativeWindow)
{
    m_windows[nativeWindow] = window;
}

inline void X11Application::unregisterWindow(
    DeuiX11NativeWindow nativeWindow) noexcept
{
    m_windows.erase(nativeWindow);
}

inline void X11Application::wake() noexcept
{
    if (m_wakePipe[1] >= 0)
    {
        const char value = 1;
        (void)write(m_wakePipe[1], &value, 1);
    }
}

inline Atom X11Application::intern(const char* name) const
{
    return XInternAtom(m_display, name, False);
}

inline void X11Application::drainWakePipe() noexcept
{
    char buffer[64];
    while (m_wakePipe[0] >= 0 && read(m_wakePipe[0], buffer, sizeof(buffer)) > 0)
    {
    }
}

inline void X11Application::dispatchWakeCallbacks()
{
    std::vector<X11Window*> windows;
    windows.reserve(m_windows.size());
    for (auto& item : m_windows)
    {
        windows.push_back(item.second);
    }
    for (X11Window* window : windows)
    {
        if (window != nullptr)
        {
            window->dispatchWakeCallbacks();
        }
    }
}

inline void X11Application::dispatchPendingFrames()
{
    const double timestamp = deuiX11TimestampSeconds();
    std::vector<X11Window*> windows;
    windows.reserve(m_windows.size());
    for (auto& item : m_windows)
    {
        windows.push_back(item.second);
    }
    for (X11Window* window : windows)
    {
        if (window != nullptr)
        {
            window->dispatchFrameIfNeeded(timestamp);
        }
    }
}

inline bool X11Application::hasPendingFrame() const noexcept
{
    for (const auto& item : m_windows)
    {
        if (item.second != nullptr && item.second->frameRequested())
        {
            return true;
        }
    }
    return false;
}

inline X11Window::X11Window(
    Application& application,
    X11Application& platformApplication,
    const WindowOptions& options)
    : Window(&application),
      m_platformApplication(&platformApplication),
      m_title(options.title),
      m_width(options.width),
      m_height(options.height),
      m_initialState(options.state)
{
    create();
}

inline X11Window::~X11Window()
{
    close();
}

inline void X11Window::show()
{
    if (m_native.window == 0)
    {
        return;
    }
    XMapRaised(m_native.display, m_native.window);
    if (m_initialState == WindowState::Maximized)
    {
        sendNetWmStateToggle(
            m_platformApplication->netWmStateMaximizedHorzAtom(),
            m_platformApplication->netWmStateMaximizedVertAtom());
    }
    XFlush(m_native.display);
}

inline void X11Window::close() noexcept
{
    if (m_native.display != nullptr && m_native.window != 0 && !m_closed)
    {
        m_closed = true;
        XDestroyWindow(m_native.display, m_native.window);
        XFlush(m_native.display);
    }
}

inline void X11Window::invalidate() noexcept
{
    if (m_native.display != nullptr && m_native.window != 0)
    {
        XClearArea(m_native.display, m_native.window, 0, 0, 0, 0, True);
        XFlush(m_native.display);
    }
}

inline void X11Window::invalidateRect(const Rect& rect) noexcept
{
    if (m_native.display == nullptr || m_native.window == 0 || rect.empty())
    {
        invalidate();
        return;
    }
    XClearArea(
        m_native.display,
        m_native.window,
        deuiX11Round(rect.x),
        deuiX11Round(rect.y),
        static_cast<unsigned int>(deuiX11Extent(rect.width)),
        static_cast<unsigned int>(deuiX11Extent(rect.height)),
        True);
    XFlush(m_native.display);
}

inline void X11Window::requestFrame() noexcept
{
    m_frameRequested = true;
    if (m_platformApplication != nullptr)
    {
        m_platformApplication->wake();
    }
}

inline void X11Window::beginMoveDrag() noexcept
{
    if (m_native.display == nullptr || m_native.window == 0)
    {
        return;
    }
    DeuiX11NativeWindow root {};
    DeuiX11NativeWindow child {};
    int rootX {};
    int rootY {};
    int windowX {};
    int windowY {};
    unsigned int mask {};
    if (XQueryPointer(
            m_native.display,
            m_native.window,
            &root,
            &child,
            &rootX,
            &rootY,
            &windowX,
            &windowY,
            &mask) == 0)
    {
        return;
    }

    XUngrabPointer(m_native.display, CurrentTime);
    XEvent event {};
    event.xclient.type = ClientMessage;
    event.xclient.window = m_native.window;
    event.xclient.message_type = m_platformApplication->netWmMoveresizeAtom();
    event.xclient.format = 32;
    event.xclient.data.l[0] = rootX;
    event.xclient.data.l[1] = rootY;
    event.xclient.data.l[2] = 8;
    event.xclient.data.l[3] = 1;
    event.xclient.data.l[4] = 0;
    XSendEvent(
        m_native.display,
        RootWindow(m_native.display, m_native.screen),
        False,
        SubstructureRedirectMask | SubstructureNotifyMask,
        &event);
}

inline void X11Window::minimize() noexcept
{
    if (m_native.display != nullptr && m_native.window != 0)
    {
        XIconifyWindow(m_native.display, m_native.window, m_native.screen);
    }
}

inline void X11Window::toggleMaximizeRestore() noexcept
{
    sendNetWmStateToggle(
        m_platformApplication->netWmStateMaximizedHorzAtom(),
        m_platformApplication->netWmStateMaximizedVertAtom());
}

inline void X11Window::setTitle(const std::string& title)
{
    m_title = title;
    if (m_native.display == nullptr || m_native.window == 0)
    {
        return;
    }
    XStoreName(m_native.display, m_native.window, m_title.c_str());
    XChangeProperty(
        m_native.display,
        m_native.window,
        m_platformApplication->netWmNameAtom(),
        m_platformApplication->utf8StringAtom(),
        8,
        PropModeReplace,
        reinterpret_cast<const unsigned char*>(m_title.data()),
        static_cast<int>(m_title.size()));
}

inline std::string X11Window::clipboardText() const
{
    if (m_native.display == nullptr || m_native.window == 0)
    {
        return {};
    }
    if (XGetSelectionOwner(
            m_native.display,
            m_platformApplication->clipboardAtom()) == m_native.window)
    {
        return m_clipboardText;
    }

    const Atom property = XInternAtom(
        m_native.display,
        "DEUI_CLIPBOARD_RESULT",
        False);
    XConvertSelection(
        m_native.display,
        m_platformApplication->clipboardAtom(),
        m_platformApplication->utf8StringAtom(),
        property,
        m_native.window,
        CurrentTime);
    XFlush(m_native.display);

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (std::chrono::steady_clock::now() < deadline)
    {
        XEvent event {};
        if (XCheckTypedWindowEvent(
                m_native.display,
                m_native.window,
                SelectionNotify,
                &event) == 0)
        {
            usleep(1000);
            continue;
        }
        if (event.xselection.property == None)
        {
            return {};
        }
        Atom actualType {};
        int actualFormat {};
        unsigned long itemCount {};
        unsigned long bytesAfter {};
        unsigned char* data {};
        if (XGetWindowProperty(
                m_native.display,
                m_native.window,
                property,
                0,
                1 << 20,
                True,
                AnyPropertyType,
                &actualType,
                &actualFormat,
                &itemCount,
                &bytesAfter,
                &data) == Success && data != nullptr)
        {
            std::string result(
                reinterpret_cast<const char*>(data),
                reinterpret_cast<const char*>(data) + itemCount);
            XFree(data);
            return result;
        }
    }
    return {};
}

inline bool X11Window::setClipboardText(const std::string& text)
{
    if (m_native.display == nullptr || m_native.window == 0)
    {
        return false;
    }
    m_clipboardText = text;
    XSetSelectionOwner(
        m_native.display,
        m_platformApplication->clipboardAtom(),
        m_native.window,
        CurrentTime);
    return XGetSelectionOwner(
        m_native.display,
        m_platformApplication->clipboardAtom()) == m_native.window;
}

inline void X11Window::setTextInputCursorRect(const Rect& rect)
{
    m_textInputCursorRect = rect;
}

inline void X11Window::handleEvent(XEvent& event)
{
    NativeDispatch dispatch(*this);
    switch (event.type)
    {
    case Expose:
        paintExpose(event.xexpose);
        break;

    case ConfigureNotify:
        resizeTo(event.xconfigure.width, event.xconfigure.height);
        break;

    case ButtonPress:
        if (event.xbutton.button == Button1)
        {
            dispatchPointerEvent({
                PointerEventType::Down,
                pointerPosition(event.xbutton.x, event.xbutton.y),
            });
        }
        else if (event.xbutton.button == Button4 ||
            event.xbutton.button == Button5)
        {
            dispatchPointerEvent({
                PointerEventType::Scroll,
                pointerPosition(event.xbutton.x, event.xbutton.y),
                event.xbutton.button == Button4 ? 1.0f : -1.0f,
            });
        }
        break;

    case ButtonRelease:
        if (event.xbutton.button == Button1)
        {
            dispatchPointerEvent({
                PointerEventType::Up,
                pointerPosition(event.xbutton.x, event.xbutton.y),
            });
        }
        else if (event.xbutton.button == Button3)
        {
            dispatchPointerEvent({
                PointerEventType::ContextMenu,
                pointerPosition(event.xbutton.x, event.xbutton.y),
            });
        }
        break;

    case MotionNotify:
        dispatchPointerEvent({
            PointerEventType::Move,
            pointerPosition(event.xmotion.x, event.xmotion.y),
        });
        break;

    case EnterNotify:
        dispatchPointerEvent({
            PointerEventType::Move,
            pointerPosition(event.xcrossing.x, event.xcrossing.y),
        });
        break;

    case LeaveNotify:
        dispatchPointerEvent({
            PointerEventType::Leave,
            pointerPosition(event.xcrossing.x, event.xcrossing.y),
        });
        break;

    case KeyPress:
        {
            char buffer[32] {};
            KeySym symbol {};
            const int length = XLookupString(
                &event.xkey,
                buffer,
                static_cast<int>(sizeof(buffer)),
                &symbol,
                nullptr);
            const bool shift = (event.xkey.state & ShiftMask) != 0;
            const bool control = (event.xkey.state & ControlMask) != 0;
            dispatchKeyEvent({
                KeyEventType::Down,
                keyCodeFor(symbol),
                {},
                shift,
                control,
            });
            if (length > 0 && static_cast<unsigned char>(buffer[0]) >= 0x20U)
            {
                dispatchKeyEvent({
                    KeyEventType::Character,
                    KeyCode::Unknown,
                    static_cast<unsigned char>(buffer[0]),
                    shift,
                    control,
                    std::string(buffer, buffer + length),
                });
            }
        }
        break;

    case ClientMessage:
        if (static_cast<Atom>(event.xclient.data.l[0]) ==
            m_platformApplication->wmDeleteAtom())
        {
            close();
        }
        break;

    case SelectionRequest:
        handleSelectionRequest(event.xselectionrequest);
        break;

    case DestroyNotify:
        releaseRenderSurface();
        if (m_platformApplication != nullptr)
        {
            m_platformApplication->unregisterWindow(m_native.window);
        }
        m_native.window = 0;
        onDestroyed();
        break;

    default:
        break;
    }
}

inline void X11Window::dispatchWakeCallbacks()
{
    NativeDispatch dispatch(*this);
    dispatchPostedCallbacks();
}

inline void X11Window::dispatchFrameIfNeeded(double timestampSeconds)
{
    if (!m_frameRequested)
    {
        return;
    }
    NativeDispatch dispatch(*this);
    m_frameRequested = false;
    dispatchFrame(timestampSeconds);
}

inline bool X11Window::frameRequested() const noexcept
{
    return m_frameRequested;
}

inline DeuiX11NativeWindow X11Window::nativeWindow() const noexcept
{
    return m_native.window;
}

inline void X11Window::create()
{
    Display* display = m_platformApplication->display();
    const int screen = m_platformApplication->screen();
    m_native.display = display;
    m_native.screen = screen;
    m_native.visual = DefaultVisual(display, screen);
    m_native.colormap = DefaultColormap(display, screen);
    m_native.window = XCreateSimpleWindow(
        display,
        RootWindow(display, screen),
        0,
        0,
        static_cast<unsigned int>(std::max(1, m_width)),
        static_cast<unsigned int>(std::max(1, m_height)),
        0,
        BlackPixel(display, screen),
        WhitePixel(display, screen));
    if (m_native.window == 0)
    {
        throw std::runtime_error("XCreateSimpleWindow failed.");
    }

    XSelectInput(
        display,
        m_native.window,
        ExposureMask |
            StructureNotifyMask |
            ButtonPressMask |
            ButtonReleaseMask |
            PointerMotionMask |
            EnterWindowMask |
            LeaveWindowMask |
            KeyPressMask);
    Atom wmDelete = m_platformApplication->wmDeleteAtom();
    XSetWMProtocols(
        display,
        m_native.window,
        &wmDelete,
        1);
    setTitle(m_title);
    m_platformApplication->registerWindow(this, m_native.window);
    createRenderSurface(&m_native);
    resize(m_width, m_height);
}

inline void X11Window::paintExpose(const XExposeEvent& event)
{
    DirtyRegion dirty;
    dirty.add({
        static_cast<float>(event.x),
        static_cast<float>(event.y),
        static_cast<float>(event.width),
        static_cast<float>(event.height),
    });
    Window::paint(dirty);
}

inline void X11Window::resizeTo(int width, int height)
{
    m_width = std::max(1, width);
    m_height = std::max(1, height);
    resize(m_width, m_height);
    invalidate();
}

inline Point X11Window::pointerPosition(int x, int y) const noexcept
{
    return {
        static_cast<float>(x),
        static_cast<float>(y),
    };
}

inline KeyCode X11Window::keyCodeFor(KeySym symbol) const noexcept
{
    switch (symbol)
    {
    case XK_BackSpace: return KeyCode::Backspace;
    case XK_Delete: return KeyCode::Delete;
    case XK_Left: return KeyCode::Left;
    case XK_Right: return KeyCode::Right;
    case XK_Up: return KeyCode::Up;
    case XK_Down: return KeyCode::Down;
    case XK_Home: return KeyCode::Home;
    case XK_End: return KeyCode::End;
    case XK_Return:
    case XK_KP_Enter:
        return KeyCode::Enter;
    case XK_Escape: return KeyCode::Escape;
    case XK_Tab:
    case XK_ISO_Left_Tab:
        return KeyCode::Tab;
    case XK_space: return KeyCode::Space;
    case XK_a:
    case XK_A:
        return KeyCode::A;
    case XK_c:
    case XK_C:
        return KeyCode::C;
    case XK_v:
    case XK_V:
        return KeyCode::V;
    case XK_x:
    case XK_X:
        return KeyCode::X;
    default:
        return KeyCode::Unknown;
    }
}

inline void X11Window::sendNetWmStateToggle(Atom first, Atom second) noexcept
{
    if (m_native.display == nullptr || m_native.window == 0 || first == 0)
    {
        return;
    }
    XEvent event {};
    event.xclient.type = ClientMessage;
    event.xclient.window = m_native.window;
    event.xclient.message_type = m_platformApplication->netWmStateAtom();
    event.xclient.format = 32;
    event.xclient.data.l[0] = 2;
    event.xclient.data.l[1] = static_cast<long>(first);
    event.xclient.data.l[2] = static_cast<long>(second);
    event.xclient.data.l[3] = 1;
    XSendEvent(
        m_native.display,
        RootWindow(m_native.display, m_native.screen),
        False,
        SubstructureRedirectMask | SubstructureNotifyMask,
        &event);
}

inline void X11Window::handleSelectionRequest(
    const XSelectionRequestEvent& request)
{
    const Atom property = request.property == None
        ? request.target
        : request.property;
    XSelectionEvent response {};
    response.type = SelectionNotify;
    response.display = request.display;
    response.requestor = request.requestor;
    response.selection = request.selection;
    response.target = request.target;
    response.time = request.time;
    response.property = None;

    if (request.target == m_platformApplication->targetsAtom())
    {
        Atom targets[] = {
            m_platformApplication->utf8StringAtom(),
            m_platformApplication->textAtom(),
        };
        XChangeProperty(
            request.display,
            request.requestor,
            property,
            XA_ATOM,
            32,
            PropModeReplace,
            reinterpret_cast<const unsigned char*>(targets),
            2);
        response.property = property;
    }
    else if (request.target == m_platformApplication->utf8StringAtom() ||
        request.target == m_platformApplication->textAtom())
    {
        XChangeProperty(
            request.display,
            request.requestor,
            property,
            request.target,
            8,
            PropModeReplace,
            reinterpret_cast<const unsigned char*>(m_clipboardText.data()),
            static_cast<int>(m_clipboardText.size()));
        response.property = property;
    }

    XSendEvent(
        request.display,
        request.requestor,
        False,
        0,
        reinterpret_cast<XEvent*>(&response));
}

inline void X11Window::wakeUiThread() noexcept
{
    if (m_platformApplication != nullptr)
    {
        m_platformApplication->wake();
    }
}

// X11 exposes many constants as preprocessor macros with generic names such as
// None and Success. Keep them from leaking into DeUI user code included after
// this backend header.
#ifdef AnyPropertyType
#undef AnyPropertyType
#endif
#ifdef ButtonPress
#undef ButtonPress
#endif
#ifdef ButtonRelease
#undef ButtonRelease
#endif
#ifdef ClientMessage
#undef ClientMessage
#endif
#ifdef ConfigureNotify
#undef ConfigureNotify
#endif
#ifdef CurrentTime
#undef CurrentTime
#endif
#ifdef DestroyNotify
#undef DestroyNotify
#endif
#ifdef EnterNotify
#undef EnterNotify
#endif
#ifdef Expose
#undef Expose
#endif
#ifdef False
#undef False
#endif
#ifdef FocusIn
#undef FocusIn
#endif
#ifdef FocusOut
#undef FocusOut
#endif
#ifdef KeyPress
#undef KeyPress
#endif
#ifdef KeyRelease
#undef KeyRelease
#endif
#ifdef LeaveNotify
#undef LeaveNotify
#endif
#ifdef MotionNotify
#undef MotionNotify
#endif
#ifdef None
#undef None
#endif
#ifdef SelectionNotify
#undef SelectionNotify
#endif
#ifdef SelectionRequest
#undef SelectionRequest
#endif
#ifdef Success
#undef Success
#endif
#ifdef True
#undef True
#endif
