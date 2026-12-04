#pragma once

#include <chrono>
#include <condition_variable>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <typeinfo>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

// Weft core API and header-only implementation.

#if defined(WEFT_ENABLE_DEPRECATED_WARNINGS) || defined(DEUI_ENABLE_DEPRECATED_WARNINGS)
#define DEUI_COMPAT_API [[deprecated("Weft compatibility API; prefer the Options constructor.")]]
#define DEUI_COMPAT_STYLE_API [[deprecated("Weft compatibility style field; prefer the style object.")]]
#else
#define DEUI_COMPAT_API
#define DEUI_COMPAT_STYLE_API
#endif

// ---- Rendering\DrawingTypes.h ----


struct Point
{
    float x {};
    float y {};
};

enum class PointerEventType
{
    Down,
    Up,
    Move,
    DoubleClick,
    ContextMenu,
    Enter,
    Leave,
    Scroll,
};

struct PointerEvent
{
    PointerEventType type {};
    Point position {};
    float scrollDeltaY {};
};

enum class KeyEventType
{
    Down,
    Character,
    ImeStart,
    ImeComposition,
    ImeCommit,
    ImeEnd,
};

enum class KeyCode
{
    Unknown,
    Backspace,
    Delete,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    Enter,
    Escape,
    Tab,
    Space,
    A,
    C,
    V,
    X,
};

struct KeyEvent
{
    KeyEventType type {};
    KeyCode key { KeyCode::Unknown };
    char32_t character {};
    bool shift {};
    bool control {};
    std::string text;
};

struct FrameEvent
{
    double timestampSeconds {};
    double deltaSeconds {};
};

struct Size
{
    float width {};
    float height {};
};

struct Alignment
{
    float x {};
    float y {};
};

namespace Alignments
{
inline constexpr Alignment topLeft { -1.0f, -1.0f };
inline constexpr Alignment topCenter { 0.0f, -1.0f };
inline constexpr Alignment topRight { 1.0f, -1.0f };
inline constexpr Alignment centerLeft { -1.0f, 0.0f };
inline constexpr Alignment center { 0.0f, 0.0f };
inline constexpr Alignment centerRight { 1.0f, 0.0f };
inline constexpr Alignment bottomLeft { -1.0f, 1.0f };
inline constexpr Alignment bottomCenter { 0.0f, 1.0f };
inline constexpr Alignment bottomRight { 1.0f, 1.0f };
}

struct EdgeInsets
{
    float left {};
    float top {};
    float right {};
    float bottom {};

    [[nodiscard]] static EdgeInsets all(float value) noexcept
    {
        return { value, value, value, value };
    }

    [[nodiscard]] static EdgeInsets symmetric(
        float horizontal,
        float vertical) noexcept
    {
        return { horizontal, vertical, horizontal, vertical };
    }

    [[nodiscard]] float horizontal() const noexcept
    {
        return left + right;
    }

    [[nodiscard]] float vertical() const noexcept
    {
        return top + bottom;
    }
};

struct BoxConstraints
{
    float minWidth {};
    float maxWidth { (std::numeric_limits<float>::max)() };
    float minHeight {};
    float maxHeight { (std::numeric_limits<float>::max)() };

    [[nodiscard]] static BoxConstraints tight(const Size& size) noexcept
    {
        return {
            size.width,
            size.width,
            size.height,
            size.height,
        };
    }

    [[nodiscard]] static BoxConstraints loose(const Size& size) noexcept
    {
        return {
            0.0f,
            size.width,
            0.0f,
            size.height,
        };
    }

    [[nodiscard]] Size constrain(const Size& size) const noexcept
    {
        return {
            clamp(size.width, minWidth, maxWidth),
            clamp(size.height, minHeight, maxHeight),
        };
    }

private:
    [[nodiscard]] static float clamp(
        float value,
        float minimum,
        float maximum) noexcept
    {
        if (value < minimum)
        {
            return minimum;
        }
        if (value > maximum)
        {
            return maximum;
        }
        return value;
    }
};

struct Rect
{
    float x {};
    float y {};
    float width {};
    float height {};

    [[nodiscard]] bool empty() const noexcept
    {
        return width <= 0.0f || height <= 0.0f;
    }
};

class DirtyRegion
{
public:
    void add(const Rect& rect)
    {
        if (rect.empty())
        {
            return;
        }

        Rect merged = rect;
        for (std::size_t index = 0; index < m_rects.size();)
        {
            if (!overlapsOrTouches(merged, m_rects[index]))
            {
                ++index;
                continue;
            }

            merged = united(merged, m_rects[index]);
            m_rects.erase(
                m_rects.begin() + static_cast<std::ptrdiff_t>(index));
            index = 0;
        }
        m_rects.push_back(merged);

        m_bounds = m_hasBounds ? united(m_bounds, rect) : rect;
        m_hasBounds = true;

        constexpr std::size_t maxFragmentCount = 32;
        if (m_rects.size() > maxFragmentCount)
        {
            m_rects.clear();
            m_rects.push_back(m_bounds);
        }
    }

    void clear() noexcept
    {
        m_rects.clear();
        m_bounds = {};
        m_hasBounds = false;
    }

    [[nodiscard]] bool empty() const noexcept
    {
        return m_rects.empty();
    }

    [[nodiscard]] const std::vector<Rect>& rects() const noexcept
    {
        return m_rects;
    }

    [[nodiscard]] Rect boundingRect() const noexcept
    {
        return m_hasBounds ? m_bounds : Rect {};
    }

private:
    [[nodiscard]] static bool overlapsOrTouches(
        const Rect& first,
        const Rect& second) noexcept
    {
        return first.x <= second.x + second.width &&
            second.x <= first.x + first.width &&
            first.y <= second.y + second.height &&
            second.y <= first.y + first.height;
    }

    [[nodiscard]] static Rect united(
        const Rect& first,
        const Rect& second) noexcept
    {
        const float left = smaller(first.x, second.x);
        const float top = smaller(first.y, second.y);
        const float right = larger(
            first.x + first.width,
            second.x + second.width);
        const float bottom = larger(
            first.y + first.height,
            second.y + second.height);
        return { left, top, right - left, bottom - top };
    }

    [[nodiscard]] static float smaller(float first, float second) noexcept
    {
        return first < second ? first : second;
    }

    [[nodiscard]] static float larger(float first, float second) noexcept
    {
        return first > second ? first : second;
    }

    std::vector<Rect> m_rects;
    Rect m_bounds {};
    bool m_hasBounds {};
};

struct Color
{
    std::uint8_t red {};
    std::uint8_t green {};
    std::uint8_t blue {};
    std::uint8_t alpha { 255 };

    [[nodiscard]] static constexpr Color fromARGB(
        std::uint8_t alpha,
        std::uint8_t red,
        std::uint8_t green,
        std::uint8_t blue) noexcept
    {
        return { red, green, blue, alpha };
    }

    [[nodiscard]] static constexpr Color fromARGB(
        std::uint32_t argb) noexcept
    {
        return {
            static_cast<std::uint8_t>((argb >> 16U) & 0xFFU),
            static_cast<std::uint8_t>((argb >> 8U) & 0xFFU),
            static_cast<std::uint8_t>(argb & 0xFFU),
            static_cast<std::uint8_t>((argb >> 24U) & 0xFFU),
        };
    }

    [[nodiscard]] static constexpr Color fromRGB(
        std::uint8_t red,
        std::uint8_t green,
        std::uint8_t blue) noexcept
    {
        return { red, green, blue, 255 };
    }
};

[[nodiscard]] constexpr Color rgb(
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue) noexcept
{
    return Color::fromRGB(red, green, blue);
}

[[nodiscard]] constexpr Color rgba(
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue,
    std::uint8_t alpha) noexcept
{
    return Color::fromARGB(alpha, red, green, blue);
}

namespace Colors
{
inline constexpr Color transparent { 0, 0, 0, 0 };

inline constexpr Color black { 0, 0, 0, 255 };
inline constexpr Color black87 { 0, 0, 0, 0xDD };
inline constexpr Color black54 { 0, 0, 0, 0x8A };
inline constexpr Color black45 { 0, 0, 0, 0x73 };
inline constexpr Color black38 { 0, 0, 0, 0x61 };
inline constexpr Color black26 { 0, 0, 0, 0x42 };
inline constexpr Color black12 { 0, 0, 0, 0x1F };

inline constexpr Color white { 255, 255, 255, 255 };
inline constexpr Color white70 { 255, 255, 255, 0xB3 };
inline constexpr Color white60 { 255, 255, 255, 0x99 };
inline constexpr Color white54 { 255, 255, 255, 0x8A };
inline constexpr Color white38 { 255, 255, 255, 0x62 };
inline constexpr Color white30 { 255, 255, 255, 0x4D };
inline constexpr Color white24 { 255, 255, 255, 0x3D };
inline constexpr Color white12 { 255, 255, 255, 0x1F };
inline constexpr Color white10 { 255, 255, 255, 0x1A };

inline constexpr Color red = Color::fromARGB(0xFFF44336U);
inline constexpr Color pink = Color::fromARGB(0xFFE91E63U);
inline constexpr Color purple = Color::fromARGB(0xFF9C27B0U);
inline constexpr Color deepPurple = Color::fromARGB(0xFF673AB7U);
inline constexpr Color indigo = Color::fromARGB(0xFF3F51B5U);
inline constexpr Color blue = Color::fromARGB(0xFF2196F3U);
inline constexpr Color lightBlue = Color::fromARGB(0xFF03A9F4U);
inline constexpr Color cyan = Color::fromARGB(0xFF00BCD4U);
inline constexpr Color teal = Color::fromARGB(0xFF009688U);
inline constexpr Color green = Color::fromARGB(0xFF4CAF50U);
inline constexpr Color lightGreen = Color::fromARGB(0xFF8BC34AU);
inline constexpr Color lime = Color::fromARGB(0xFFCDDC39U);
inline constexpr Color yellow = Color::fromARGB(0xFFFFEB3BU);
inline constexpr Color amber = Color::fromARGB(0xFFFFC107U);
inline constexpr Color orange = Color::fromARGB(0xFFFF9800U);
inline constexpr Color deepOrange = Color::fromARGB(0xFFFF5722U);
inline constexpr Color brown = Color::fromARGB(0xFF795548U);
inline constexpr Color grey = Color::fromARGB(0xFF9E9E9EU);
inline constexpr Color gray = grey;
inline constexpr Color blueGrey = Color::fromARGB(0xFF607D8BU);
inline constexpr Color blueGray = blueGrey;
}

struct Paint
{
    Color color {};
    float strokeWidth { 1.0f };
};

enum class PathCommandKind
{
    MoveTo,
    LineTo,
    CubicTo,
    QuadraticTo,
    Close,
};

struct PathCommand
{
    PathCommandKind kind {};
    Point points[3] {};
};

class Path
{
public:
    Path& moveTo(Point point);
    Path& lineTo(Point point);
    Path& cubicTo(Point control1, Point control2, Point end);
    Path& quadraticTo(Point control, Point end);
    Path& close();

    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] const std::vector<PathCommand>& commands() const noexcept;

private:
    std::vector<PathCommand> m_commands;
};

struct BorderSide
{
    Color color { Colors::transparent };
    float width {};

    [[nodiscard]] static constexpr BorderSide solid(
        Color color,
        float width = 1.0f) noexcept
    {
        return { color, width };
    }

    [[nodiscard]] constexpr bool visible() const noexcept
    {
        return width > 0.0f && color.alpha > 0;
    }
};

struct Border
{
    BorderSide side {};

    [[nodiscard]] static constexpr Border all(
        Color color,
        float width = 1.0f) noexcept
    {
        return { BorderSide::solid(color, width) };
    }

    [[nodiscard]] constexpr bool visible() const noexcept
    {
        return side.visible();
    }
};

struct GradientStop
{
    float position {};
    Color color { Colors::transparent };
};

struct LinearGradient
{
    // Positions are in strictly increasing order from 0 to 1.
    std::vector<GradientStop> stops;
    // Points are relative to the painted bounds, where {1, 1} is bottom right.
    Point start { 0.0f, 0.0f };
    Point end { 1.0f, 0.0f };
};

struct BoxDecoration
{
    Color color { Colors::transparent };
    Border border {};
    float borderRadius {};
    // The gradient is painted over the solid color and inside the same shape.
    std::optional<LinearGradient> gradient {};
};

namespace detail
{
[[nodiscard]] inline bool validGradientStops(const LinearGradient& gradient) noexcept
{
    float previous = -1.0f;
    for (const auto& stop : gradient.stops)
    {
        if (!(stop.position >= 0.0f && stop.position <= 1.0f && stop.position > previous))
        {
            return false;
        }
        previous = stop.position;
    }
    return !gradient.stops.empty();
}

[[nodiscard]] inline Point gradientPoint(const Rect& rect, const Point& relative) noexcept
{
    return { rect.x + relative.x * rect.width, rect.y + relative.y * rect.height };
}

[[nodiscard]] inline bool validGradientAxis(const Point& start, const Point& end) noexcept
{
    return std::isfinite(start.x) && std::isfinite(start.y) &&
        std::isfinite(end.x) && std::isfinite(end.y) &&
        (start.x != end.x || start.y != end.y);
}
}

// ---- Rendering\Canvas.h ----



enum class FontWeight
{
    Normal = 400,
    Bold = 700,
};

class Canvas
{
public:
    virtual ~Canvas() = default;

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    virtual void save() = 0;
    virtual void restore() = 0;

    virtual void translate(float x, float y) = 0;
    virtual void scale(float x, float y) = 0;

    virtual void pushClipRect(const Rect& rect) = 0;
    virtual void popClip() = 0;

    virtual void clear(const Color& color) = 0;
    virtual void fillRect(const Rect& rect, const Paint& paint) = 0;
    virtual void fillLinearGradient(
        const Rect& rect,
        const LinearGradient& gradient,
        float radius = 0.0f)
    {
        // Backends without a gradient brush can still paint a solid fill.
        if (!rect.empty() && detail::validGradientStops(gradient))
        {
            fillRoundedRect(rect, radius, { gradient.stops.front().color });
        }
    }
    virtual void drawRect(const Rect& rect, const Paint& paint) = 0;
    virtual void drawLine(
        const Point& start,
        const Point& end,
        const Paint& paint) = 0;
    virtual void fillPath(
        const Path& path,
        const Paint& paint) = 0;
    virtual void drawPath(
        const Path& path,
        const Paint& paint) = 0;
    [[nodiscard]] virtual Size imageSize(
        const std::string& path) = 0;
    virtual void drawImage(
        const std::string& path,
        const Rect& sourceRect,
        const Rect& destinationRect,
        float opacity = 1.0f) = 0;
    virtual void fillRoundedRect(
        const Rect& rect,
        float radius,
        const Paint& paint) = 0;
    virtual void drawRoundedRect(
        const Rect& rect,
        float radius,
        const Paint& paint) = 0;
    virtual void drawText(
        const std::string& text,
        const Point& point,
        const Paint& paint,
        float fontSize,
        const std::string& fontFamily = {}) = 0;
    [[nodiscard]] virtual Size measureText(
        const std::string& text,
        float fontSize,
        const std::string& fontFamily = {}) = 0;
    virtual void drawText(
        const std::string& text,
        const Point& point,
        const Paint& paint,
        float fontSize,
        const std::string& fontFamily,
        FontWeight)
    {
        drawText(text, point, paint, fontSize, fontFamily);
    }
    [[nodiscard]] virtual Size measureText(
        const std::string& text,
        float fontSize,
        const std::string& fontFamily,
        FontWeight)
    {
        return measureText(text, fontSize, fontFamily);
    }
    [[nodiscard]] virtual bool hasFontFamily(
        const std::string& fontFamily) const noexcept = 0;

    virtual bool drawCachedLayer(const void*, const Size&)
    {
        return false;
    }
    virtual bool beginCachedLayer(const void*, const Size&)
    {
        return false;
    }
    virtual void endCachedLayer()
    {
    }
    virtual void invalidateCachedLayer(const void*) noexcept
    {
    }

protected:
    Canvas() = default;
};

// ---- Rendering\RenderBackend.h ----


class RenderSurface;
class FontRegistry;

using NativeWindowHandle = void*;

class FontRegistry
{
public:
    virtual ~FontRegistry() = default;

    FontRegistry(const FontRegistry&) = delete;
    FontRegistry& operator=(const FontRegistry&) = delete;

    virtual bool registerFontFile(const std::string& path) = 0;
    [[nodiscard]] virtual bool hasFamily(
        const std::string& family) const noexcept = 0;

protected:
    FontRegistry() = default;
};

class RenderBackend
{
public:
    virtual ~RenderBackend() = default;

    RenderBackend(const RenderBackend&) = delete;
    RenderBackend& operator=(const RenderBackend&) = delete;

    virtual std::unique_ptr<RenderSurface> createSurface(
        NativeWindowHandle nativeWindow) = 0;
    [[nodiscard]] virtual FontRegistry& fonts() = 0;
    [[nodiscard]] virtual const FontRegistry& fonts() const = 0;

protected:
    RenderBackend() = default;
};

// ---- Rendering\RenderSurface.h ----


class Canvas;

class RenderSurface
{
public:
    virtual ~RenderSurface() = default;

    RenderSurface(const RenderSurface&) = delete;
    RenderSurface& operator=(const RenderSurface&) = delete;

    virtual Canvas& beginFrame(const DirtyRegion& dirtyRegion) = 0;
    virtual void endFrame() = 0;
    // Balance a started frame if layout or drawing throws.
    virtual void abortFrame() noexcept
    {
        try
        {
            endFrame();
        }
        catch (...)
        {
        }
    }
    [[nodiscard]] virtual bool frameReady() const noexcept { return true; }
    // Zero means the window should wait for a normal invalidation.
    [[nodiscard]] virtual unsigned frameRetryDelayMilliseconds() const noexcept { return 0; }
    virtual void resize(int width, int height) = 0;
    virtual float getDevicePixelRatio() const noexcept = 0;
    // Some surfaces lose the previous frame when their backing target changes.
    virtual bool needsFullRepaint() const noexcept
    {
        return false;
    }
    virtual void invalidateCachedLayer(const void*) noexcept
    {
    }

protected:
    RenderSurface() = default;
};

// ---- Platform\PlatformApplication.h ----


class Application;
class Window;
struct WindowOptions;

class PlatformApplication
{
public:
    virtual ~PlatformApplication() = default;

    PlatformApplication(const PlatformApplication&) = delete;
    PlatformApplication& operator=(const PlatformApplication&) = delete;

    virtual std::shared_ptr<Window> createWindow(
        Application& application,
        const WindowOptions& options) = 0;
    virtual int run() = 0;
    virtual void quit(int exitCode = 0) noexcept = 0;

protected:
    PlatformApplication() = default;
};

std::unique_ptr<PlatformApplication> createDefaultPlatformApplication();
std::unique_ptr<RenderBackend> createDefaultRenderBackend();

// Single-file Demo UI framework and widgets.

// ---- Widget.h ----



class Element;
class RenderObject;
class Canvas;
struct ThemeData;
class Widget;
class WidgetObject;
class ScrollController;

struct CancellationState;

struct MountState
{
    std::atomic_bool mounted {};
    std::vector<std::weak_ptr<CancellationState>> progressTasks;

    void cancelProgressTasks() noexcept;
};

class MountToken
{
public:
    MountToken() = default;

    explicit MountToken(std::weak_ptr<MountState> state) noexcept
        : m_state(std::move(state))
    {
    }

    [[nodiscard]] bool mounted() const noexcept
    {
        const std::shared_ptr<MountState> state = m_state.lock();
        return state != nullptr &&
            state->mounted.load(std::memory_order_acquire);
    }

    explicit operator bool() const noexcept
    {
        return mounted();
    }

private:
    std::weak_ptr<MountState> m_state;
};

struct CancellationState
{
    std::atomic_bool cancelled {};
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::weak_ptr<CancellationState>> children;

    void cancel() noexcept
    {
        std::vector<std::weak_ptr<CancellationState>> pending;
        {
            std::lock_guard lock(mutex);
            if (cancelled.exchange(true, std::memory_order_acq_rel))
            {
                return;
            }
            pending.swap(children);
        }
        changed.notify_all();
        for (const auto& child : pending)
        {
            if (const auto state = child.lock())
            {
                state->cancel();
            }
        }
    }

    void link(const std::shared_ptr<CancellationState>& child)
    {
        {
            std::lock_guard lock(mutex);
            if (!cancelled.load(std::memory_order_relaxed))
            {
                std::erase_if(children, [](const auto& state) { return state.expired(); });
                children.push_back(child);
                return;
            }
        }
        child->cancel();
    }
};

inline void MountState::cancelProgressTasks() noexcept
{
    for (const auto& task : progressTasks)
    {
        if (const auto state = task.lock())
        {
            state->cancel();
        }
    }
    progressTasks.clear();
}

class CancellationToken
{
public:
    CancellationToken() = default;

    explicit CancellationToken(
        std::weak_ptr<CancellationState> state) noexcept
        : m_state(std::move(state))
    {
    }

    [[nodiscard]] bool cancelled() const noexcept
    {
        const std::shared_ptr<CancellationState> state = m_state.lock();
        return state == nullptr ||
            state->cancelled.load(std::memory_order_acquire);
    }

    [[nodiscard]] bool active() const noexcept
    {
        return !cancelled();
    }

    // Returns true when the delay expires and false when cancellation wins.
    [[nodiscard]] bool waitFor(std::chrono::milliseconds delay) const
    {
        const auto state = m_state.lock();
        if (!state)
        {
            return false;
        }

        std::unique_lock lock(state->mutex);
        return !state->changed.wait_for(lock, delay, [&] {
            return state->cancelled.load(std::memory_order_acquire);
        });
    }

private:
    friend class Widget;
    std::weak_ptr<CancellationState> m_state;
};

class CancellationSource
{
public:
    CancellationSource()
        : m_state(std::make_shared<CancellationState>())
    {
    }

    ~CancellationSource()
    {
        cancel();
    }

    CancellationSource(const CancellationSource&) = delete;
    CancellationSource& operator=(const CancellationSource&) = delete;

    CancellationSource(CancellationSource&& other) noexcept
        : m_state(std::move(other.m_state))
    {
    }

    CancellationSource& operator=(CancellationSource&& other) noexcept
    {
        if (this != &other)
        {
            cancel();
            m_state = std::move(other.m_state);
        }
        return *this;
    }

    [[nodiscard]] CancellationToken token() const noexcept
    {
        return CancellationToken(m_state);
    }

    void cancel() noexcept
    {
        if (m_state != nullptr)
        {
            m_state->cancel();
        }
    }

    [[nodiscard]] bool cancelled() const noexcept
    {
        return m_state == nullptr ||
            m_state->cancelled.load(std::memory_order_acquire);
    }

    void reset()
    {
        cancel();
        m_state = std::make_shared<CancellationState>();
    }

private:
    friend class Widget;
    std::shared_ptr<CancellationState> m_state;
};

using WidgetPtr = std::unique_ptr<Widget>;
using WidgetList = std::vector<WidgetPtr>;
using VoidCallback = std::function<void()>;
using BoolChangedCallback = std::function<void(bool)>;
using FloatChangedCallback = std::function<void(float)>;
using IndexChangedCallback = std::function<void(std::size_t)>;
using DialogHandle = std::uint64_t;
using PopoverHandle = DialogHandle;
using MessageHandle = DialogHandle;

template <typename Progress>
struct ProgressTaskOptions
{
    std::function<void(CancellationToken, const std::function<void(Progress)>&)> worker;
    std::function<void(const Progress&)> onProgress;
    VoidCallback onDone;
    std::function<void(std::exception_ptr)> onError;
};

template <typename Result = void>
struct TaskOptions
{
    std::function<Result(CancellationToken)> worker;
    std::function<void(const Result&)> onDone;
    std::function<void(std::exception_ptr)> onError;
};

template <>
struct TaskOptions<void>
{
    std::function<void(CancellationToken)> worker;
    VoidCallback onDone;
    std::function<void(std::exception_ptr)> onError;
};

enum class DialogResult
{
    None,
    Close,
    Confirm,
    Cancel,
    Dismiss,
    Escape,
};

using DialogClosedCallback = std::function<void(DialogResult)>;

enum class DiagnosticLevel
{
    Info,
    Warning,
    Error,
};

struct DiagnosticMessage
{
    DiagnosticLevel level { DiagnosticLevel::Info };
    std::string category;
    std::string message;
};

using DiagnosticHandler =
    std::function<void(const DiagnosticMessage& message)>;

void setDiagnosticHandler(DiagnosticHandler handler);
void emitDiagnostic(
    DiagnosticLevel level,
    std::string category,
    std::string message) noexcept;

template <typename Callback, typename... Args>
bool invokeUserCallback(
    const char* callbackName,
    Callback& callback,
    Args&&... args) noexcept
{
    if (!callback)
    {
        return false;
    }

    try
    {
        callback(std::forward<Args>(args)...);
        return true;
    }
    catch (const std::exception& exception)
    {
        emitDiagnostic(
            DiagnosticLevel::Error,
            "callback",
            std::string(callbackName == nullptr ? "callback" : callbackName) +
                " failed: " + exception.what());
    }
    catch (...)
    {
        emitDiagnostic(
            DiagnosticLevel::Error,
            "callback",
            std::string(callbackName == nullptr ? "callback" : callbackName) +
                " failed.");
    }
    return false;
}

struct DialogOptions;
struct AlertDialogOptions;
struct ConfirmDialogOptions;
struct PromptDialogOptions;
struct PopoverOptions;
struct MessageOptions;

template <typename T>
struct ValueBinding
{
    T value {};
    std::function<void(const T&)> onChanged;
};

template <typename Input, typename Result = void>
struct AsyncSubmitOptions
{
    std::function<Input()> input;
    // Return an empty string to accept the input.
    std::function<std::string(const Input&)> validate;
    std::function<Result(const Input&, CancellationToken)> worker;
    decltype(TaskOptions<Result>::onDone) onDone;
    std::function<std::string(std::exception_ptr)> errorMessage;
};

struct ButtonOptions;
struct TextBoxOptions;

class AsyncSubmission
{
public:
    // Use on the owning UI thread. Both controls submit through the same guard.
    [[nodiscard]] bool pending() const noexcept;
    [[nodiscard]] const std::string& error() const noexcept;
    void submit() const;
    [[nodiscard]] WidgetObject button(ButtonOptions options, std::string busyLabel = {}) const;
    [[nodiscard]] WidgetObject textBox(ValueBinding<std::string> binding, TextBoxOptions options) const;

private:
    friend class Widget;

    struct State
    {
        std::string error;
        bool pending {};
    };

    AsyncSubmission(Widget& owner, MountToken lifetime, std::shared_ptr<State> state, VoidCallback submit);

    Widget* m_owner;
    MountToken m_lifetime;
    std::shared_ptr<State> m_state;
    std::shared_ptr<const VoidCallback> m_submit;
};

namespace detail
{
template <typename Options, typename T>
[[nodiscard]] Options withValueBinding(Options options, ValueBinding<T> binding)
{
    options.value = std::move(binding.value);
    options.onChanged = std::move(binding.onChanged);
    return options;
}
}

struct ConfirmDialogLabels
{
    std::string confirmLabel { "Confirm" };
    std::string cancelLabel { "Cancel" };
};

class BuildContext
{
public:
    explicit BuildContext(Element& element) noexcept;

    [[nodiscard]] Element& element() const noexcept;
    [[nodiscard]] const ThemeData* themeData() const noexcept;
    void markNeedsBuild() const;

    // One state object per element, initialized once and kept across widget rebuilds.
    template <typename State, typename... Args>
    [[nodiscard]] State& state(Args&&... args) const;

private:
    Element* m_element {};
};

class Widget
{
public:
    virtual ~Widget();

    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    [[nodiscard]] virtual WidgetObject build(
        BuildContext& context);
    [[nodiscard]] virtual WidgetList buildChildren(
        BuildContext& context);
    [[nodiscard]] virtual std::unique_ptr<RenderObject> createRenderObject()
        const;
    virtual bool updateRenderObject(RenderObject& renderObject) const;
    [[nodiscard]] virtual std::optional<std::size_t>
        reconciliationId() const noexcept;
    // Text keys are compared by value and have a separate identity from numeric IDs.
    [[nodiscard]] virtual std::optional<std::string_view>
        reconciliationKey() const noexcept;
    [[nodiscard]] virtual const ThemeData* themeData() const noexcept;
    virtual void adoptStateFrom(const Widget& previous);
    [[nodiscard]] virtual Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const;
    [[nodiscard]] virtual BoxConstraints childConstraints(
        const BoxConstraints& constraints) const;
    [[nodiscard]] virtual Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const;
    [[nodiscard]] virtual Point childOffset(
        const Size& size,
        const Size& childSize) const;
    [[nodiscard]] virtual std::pair<std::size_t, std::size_t>
        visibleChildRange(std::size_t childCount) const noexcept;
    virtual void beforePaintChildren(
        Canvas& canvas,
        const Size& size);
    virtual void afterPaintChildren(
        Canvas& canvas,
        const Size& size);
    virtual bool handlePointerEventCapture(const PointerEvent& event);
    virtual bool handlePointerEvent(const PointerEvent& event);
    virtual bool handleKeyEvent(const KeyEvent& event);
    virtual bool handleFrameEvent(const FrameEvent& event);
    [[nodiscard]] virtual bool isRelayoutBoundary() const noexcept;
    [[nodiscard]] virtual bool isRepaintBoundary() const noexcept;
    [[nodiscard]] virtual bool focusable() const noexcept;
    [[nodiscard]] virtual std::optional<Rect> textInputCursorRect(
        const Size& size) const;

protected:
    Widget() = default;
    Widget(Widget&&) noexcept;
    Widget& operator=(Widget&&) = delete;

    void setState();
    // Start on the UI thread. The widget's mount owns cancellation.
    // A result or error is delivered on the owning window's UI thread.
    template <typename Result = void>
    void runTask(TaskOptions<Result> options) const
    {
        if (!options.worker)
        {
            throw std::invalid_argument("runTask requires a worker.");
        }
        auto state = std::make_shared<CancellationState>();
        if constexpr (std::is_void_v<Result>)
        {
            startProgressTask<std::monostate>(std::move(state),
                [worker = std::move(options.worker)](CancellationToken cancellation, const auto&) {
                    worker(cancellation);
                },
                {}, std::move(options.onError), std::move(options.onDone));
        }
        else
        {
            using Delivery = std::shared_ptr<const Result>;
            const bool deliverResult = static_cast<bool>(options.onDone);
            startProgressTask<Delivery>(std::move(state),
                [worker = std::move(options.worker), deliverResult](CancellationToken cancellation, const auto& report) {
                    auto result = worker(cancellation);
                    if (deliverResult && cancellation.active())
                    {
                        report(std::make_shared<const Result>(std::move(result)));
                    }
                },
                [onDone = std::move(options.onDone)](const Delivery& result) { onDone(*result); },
                std::move(options.onError), {});
        }
    }

    // Build one submission per widget. Input and validation run on the UI thread;
    // the worker receives the submitted snapshot and is cancelled on unmount.
    template <typename Input, typename Result = void>
    [[nodiscard]] AsyncSubmission asyncSubmit(AsyncSubmitOptions<Input, Result> options);

    // Start on the UI thread. Unmount cancels the worker's token. The owning UI
    // receives reports, then onDone for a normal return or onError for a throw.
    // Use the reporter from within the worker before it returns.
    template <typename Progress>
    [[nodiscard]] CancellationSource runWithProgress(ProgressTaskOptions<Progress> options) const
    {
        if (!options.worker)
        {
            throw std::invalid_argument("runWithProgress requires a worker.");
        }
        return runWithProgress<Progress>(std::move(options.worker), std::move(options.onProgress),
            std::move(options.onError), std::move(options.onDone));
    }

    template <typename Progress>
    void runWithProgress(CancellationToken cancellation, ProgressTaskOptions<Progress> options) const
    {
        if (!options.worker)
        {
            throw std::invalid_argument("runWithProgress requires a worker.");
        }
        runWithProgress<Progress>(std::move(cancellation), std::move(options.worker),
            std::move(options.onProgress), std::move(options.onError), std::move(options.onDone));
    }

    template <typename Progress, typename Worker>
    void runWithProgress(
        CancellationToken cancellation,
        Worker worker,
        std::function<void(const Progress&)> onProgress,
        std::function<void(std::exception_ptr)> onError = {},
        VoidCallback onDone = {}) const;
    // Keep the returned source for as long as the task should run.
    template <typename Progress, typename Worker>
        requires (!std::is_same_v<Worker, CancellationToken>)
    [[nodiscard]] CancellationSource runWithProgress(
        Worker worker,
        std::function<void(const Progress&)> onProgress,
        std::function<void(std::exception_ptr)> onError = {},
        VoidCallback onDone = {}) const
    {
        CancellationSource source;
        startProgressTask<Progress>(source.m_state, std::move(worker),
            std::move(onProgress), std::move(onError), std::move(onDone));
        return source;
    }
    void markNeedsLayout();
    void markNeedsPaint();
    void requestFocus(bool focusVisible = true);
    void clearFocus() const;
    void requestFrame();
    [[nodiscard]] bool hasFocus() const;
    [[nodiscard]] bool hasFocusVisible() const;
    [[nodiscard]] std::string clipboardText() const;
    bool setClipboardText(const std::string& text) const;
    void cancelImeComposition() const;
    void beginWindowDrag();
    void minimizeWindow();
    void toggleMaximizeRestoreWindow();
    void closeWindow();
    DialogHandle showDialog(DialogOptions options);
    DialogHandle showDialog(WidgetObject child);
    DialogHandle showDialog(float width, WidgetObject child);
    DialogHandle showAlert(AlertDialogOptions options);
    DialogHandle showConfirm(ConfirmDialogOptions options);
    DialogHandle showConfirm(
        std::string title,
        std::string message,
        VoidCallback onConfirm,
        ConfirmDialogLabels labels = {});
    DialogHandle showPrompt(PromptDialogOptions options);
    PopoverHandle showPopover(PopoverOptions options);
    MessageHandle showMessage(MessageOptions options);
    bool closeDialog(DialogHandle handle);
    bool closeDialog(DialogHandle handle, DialogResult result);
    bool closeDialog();
    bool closeDialog(DialogResult result);
    bool closePopover(PopoverHandle handle);
    bool closePopover(PopoverHandle handle, DialogResult result);
    bool closePopover();
    bool closePopover(DialogResult result);
    bool closeMessage(MessageHandle handle);
    [[nodiscard]] bool mounted() const noexcept;
    [[nodiscard]] MountToken mountToken() const noexcept;
    [[nodiscard]] std::optional<Rect> boundsInWindow() const noexcept;
    [[nodiscard]] const ThemeData& currentThemeData() const noexcept;
    virtual void onUnmount() noexcept;

    template <typename Callback>
    void setState(Callback callback)
    {
        callback();
        setState();
    }

    // Bind an onChanged callback on the UI thread to a widget or element state field.
    // The field must remain alive for this widget's mount.
    template <typename T>
    [[nodiscard]] auto bindState(T& field)
    {
        const auto lifetime = mountToken();
        return [this, lifetime, &field](const T& value) {
            if (lifetime.mounted())
            {
                field = value;
                setState();
            }
        };
    }

    // Supply both the current value and the change handler for a form control.
    // Build the binding on the UI thread from a field that outlives this widget's mount.
    template <typename T>
    [[nodiscard]] ValueBinding<T> bind(T& field, VoidCallback onChanged = {})
    {
        if (!onChanged)
        {
            return {field, bindState(field)};
        }

        auto write = [this, lifetime = mountToken(), &field, onChanged = std::move(onChanged)](const T& value) {
            const auto mount = lifetime;
            auto* owner = this;
            if (!mount.mounted())
            {
                return;
            }
            field = value;
            invokeUserCallback("bind.onChanged", onChanged);
            if (mount.mounted())
            {
                owner->setState();
            }
        };
        return {field, std::move(write)};
    }

private:
    friend class Element;
    friend class AsyncSubmission;
    friend class ListView;

    // A viewport can reconcile its children after receiving layout constraints.
    [[nodiscard]] virtual bool managesChildrenDuringLayout() const noexcept { return false; }

    template <typename Progress, typename Worker>
    void startProgressTask(
        std::shared_ptr<CancellationState> state,
        Worker worker,
        std::function<void(const Progress&)> onProgress,
        std::function<void(std::exception_ptr)> onError,
        VoidCallback onDone) const;
    void bindElement(Element* element) noexcept;
    void invalidateMountToken() noexcept;

    Element* m_element {};
    std::shared_ptr<MountState> m_mountState { std::make_shared<MountState>() };
    std::shared_ptr<AsyncSubmission::State> m_submission;
};

class StatelessWidget : public Widget
{
protected:
    StatelessWidget() = default;
};

class StatefulWidget : public Widget
{
protected:
    StatefulWidget() = default;
};

class WidgetObject
{
public:
    WidgetObject() noexcept = default;
    WidgetObject(std::nullptr_t) noexcept;
    WidgetObject(WidgetPtr widget) noexcept;

    WidgetObject(WidgetObject&&) noexcept = default;
    WidgetObject& operator=(WidgetObject&&) noexcept = default;

    WidgetObject(const WidgetObject&) = delete;
    WidgetObject& operator=(const WidgetObject&) = delete;

    template <
        typename T,
        typename WidgetType = std::remove_cvref_t<T>,
        typename = std::enable_if_t<
            std::is_base_of_v<Widget, WidgetType> &&
            !std::is_same_v<Widget, WidgetType>>>
    WidgetObject(T&& widget)
        : m_widget(
              std::make_unique<WidgetType>(
                  std::forward<T>(widget)))
    {
    }

    [[nodiscard]] explicit operator bool() const noexcept;
    [[nodiscard]] WidgetPtr take() && noexcept;

private:
    WidgetPtr m_widget;
};

template <typename T, typename... Args>
[[nodiscard]] WidgetPtr makeWidget(Args&&... args)
{
    static_assert(
        std::is_base_of_v<Widget, T>,
        "makeWidget<T> requires T to derive from Widget.");
    return std::make_unique<T>(std::forward<Args>(args)...);
}

template <typename T>
[[nodiscard]] WidgetPtr toWidgetPtr(T&& widget)
{
    return WidgetObject(std::forward<T>(widget)).take();
}

class ScrollController
{
public:
    [[nodiscard]] float offset() const noexcept
    {
        return m_offset;
    }

    [[nodiscard]] float contentExtent() const noexcept
    {
        return m_contentExtent;
    }

    [[nodiscard]] float viewportExtent() const noexcept
    {
        return m_viewportExtent;
    }

    [[nodiscard]] float maxScrollOffset() const noexcept
    {
        if (m_contentExtent <= m_viewportExtent)
        {
            return 0.0f;
        }
        return m_contentExtent - m_viewportExtent;
    }

    [[nodiscard]] bool canScroll() const noexcept
    {
        return maxScrollOffset() > 0.0f;
    }

    bool jumpTo(float offset) noexcept
    {
        if (!m_hasMetrics)
        {
            const float pendingOffset = offset < 0.0f ? 0.0f : offset;
            const bool changed =
                !m_pendingOffset.has_value() ||
                *m_pendingOffset != pendingOffset;
            m_pendingOffset = pendingOffset;
            return changed;
        }

        const float oldOffset = m_offset;
        m_offset = clampOffset(offset);
        const bool changed = oldOffset != m_offset;
        if (changed)
        {
            notifyListeners();
        }
        return changed;
    }

    bool scrollBy(float delta) noexcept
    {
        return jumpTo(m_offset + delta);
    }

    void setMetrics(
        float contentExtent,
        float viewportExtent) noexcept
    {
        setLayoutMetrics(contentExtent, viewportExtent, requestedOffset());
    }

    void bind(
        const void* owner,
        MountToken token,
        VoidCallback callback)
    {
        if (owner == nullptr || !callback)
        {
            return;
        }

        for (Listener& listener : m_listeners)
        {
            if (listener.owner == owner)
            {
                listener.token = std::move(token);
                listener.callback = std::move(callback);
                return;
            }
        }

        m_listeners.push_back({
            owner,
            std::move(token),
            std::move(callback),
        });
    }

private:
    friend class ListView;

    [[nodiscard]] float requestedOffset() const noexcept
    {
        return m_pendingOffset.value_or(m_offset);
    }

    void setLayoutMetrics(float contentExtent, float viewportExtent, float offset) noexcept
    {
        m_contentExtent = contentExtent < 0.0f ? 0.0f : contentExtent;
        m_viewportExtent = viewportExtent < 0.0f ? 0.0f : viewportExtent;
        m_hasMetrics = true;
        m_offset = clampOffset(offset);
        m_pendingOffset.reset();
    }

    struct Listener
    {
        const void* owner {};
        MountToken token;
        VoidCallback callback;
    };

    void notifyListeners() noexcept
    {
        for (std::size_t index = 0; index < m_listeners.size();)
        {
            Listener& listener = m_listeners[index];
            if (!listener.token.mounted())
            {
                m_listeners.erase(m_listeners.begin() +
                    static_cast<std::ptrdiff_t>(index));
                continue;
            }

            if (listener.callback)
            {
                invokeUserCallback(
                    "ScrollController.listener",
                    listener.callback);
            }
            ++index;
        }
    }

    [[nodiscard]] float clampOffset(float offset) const noexcept
    {
        if (offset < 0.0f)
        {
            return 0.0f;
        }

        const float maxOffset = maxScrollOffset();
        if (offset > maxOffset)
        {
            return maxOffset;
        }

        return offset;
    }

    float m_offset {};
    float m_contentExtent {};
    float m_viewportExtent {};
    bool m_hasMetrics {};
    std::optional<float> m_pendingOffset;
    std::vector<Listener> m_listeners;
};

struct DialogOptions
{
    std::optional<float> width { 420.0f };
    std::optional<float> height;
    EdgeInsets padding { EdgeInsets::all(22.0f) };
    BoxDecoration decoration {
        Colors::white,
        Border::all(rgb(219, 225, 235), 1.0f),
        8.0f,
    };
    Alignment contentAlignment { Alignments::topLeft };
    Alignment alignment { Alignments::center };
    EdgeInsets margin { EdgeInsets::all(32.0f) };
    Color barrierColor { 0, 0, 0, 0x66 };
    bool barrierDismissible { true };
    bool closeOnEscape { true };
    VoidCallback onClosed;
    DialogClosedCallback onClosedWithResult;
    WidgetObject child;
};

enum class PopoverPlacement
{
    BottomStart,
    BottomEnd,
    TopStart,
    TopEnd,
};

struct PopoverOptions
{
    Rect anchor;
    std::optional<float> width;
    std::optional<float> height;
    std::optional<float> estimatedHeight;
    float gap { 6.0f };
    PopoverPlacement placement { PopoverPlacement::BottomStart };
    EdgeInsets screenPadding { EdgeInsets::all(8.0f) };
    EdgeInsets padding { EdgeInsets::all(4.0f) };
    BoxDecoration decoration {
        Colors::white,
        Border::all(rgb(207, 216, 229), 1.0f),
        6.0f,
    };
    bool dismissOnOutsideTap { true };
    bool closeOnEscape { true };
    VoidCallback onClosed;
    DialogClosedCallback onClosedWithResult;
    WidgetObject child;
};

enum class MessageKind
{
    Info,
    Success,
    Warning,
    Error,
};

struct MessageOptions
{
    MessageKind kind { MessageKind::Info };
    std::string title;
    std::string text;
    float durationSeconds { 3.0f };
    float width {};
    bool closable { true };
    VoidCallback onClosed;
};

// ---- RenderObject.h ----


class Canvas;

class RenderObject
{
public:
    virtual ~RenderObject() = default;

    RenderObject(const RenderObject&) = delete;
    RenderObject& operator=(const RenderObject&) = delete;

    void layout(const BoxConstraints& constraints, Canvas& canvas);
    void paint(Canvas& canvas);
    void markNeedsLayout() noexcept;
    void markNeedsPaint() noexcept;

    [[nodiscard]] const Size& size() const noexcept;
    [[nodiscard]] const BoxConstraints& constraints() const noexcept;
    [[nodiscard]] bool needsLayout() const noexcept;
    [[nodiscard]] bool needsPaint() const noexcept;

protected:
    RenderObject() = default;

    [[nodiscard]] virtual Size performLayout(
        const BoxConstraints& constraints,
        Canvas& canvas);
    virtual void performPaint(Canvas& canvas);

private:
    Size m_size {};
    BoxConstraints m_constraints {};
    bool m_needsLayout { true };
    bool m_needsPaint { true };
};

// ---- Element.h ----



class Canvas;
class RenderObject;

class Element
{
public:
    using RepaintCallback = std::function<void(const DirtyRegion&)>;
    struct WindowActions
    {
        std::function<void()> beginMoveDrag;
        std::function<void()> minimize;
        std::function<void()> toggleMaximizeRestore;
        std::function<void()> close;
        std::function<DialogHandle(DialogOptions)> showDialog;
        std::function<PopoverHandle(PopoverOptions)> showPopover;
        std::function<MessageHandle(MessageOptions)> showMessage;
        std::function<bool(DialogHandle, DialogResult)> closeDialog;
        std::function<bool(PopoverHandle, DialogResult)> closePopover;
        std::function<bool(MessageHandle)> closeMessage;
        std::function<bool(DialogResult)> closeTopDialog;
        std::function<bool(DialogResult)> closeTopPopover;
        std::function<void(Element*, bool)> requestFocus;
        std::function<Element*()> focusedElement;
        std::function<bool()> focusVisible;
        std::function<std::string()> clipboardText;
        std::function<bool(const std::string&)> setClipboardText;
        std::function<void(const Rect&)> setTextInputCursorRect;
        std::function<void(Element*)> requestLayout;
        std::function<void(Element*)> cancelLayout;
        std::function<void(Element*)> requestFrame;
        std::function<void(Element*)> cancelFrame;
        std::function<void(const void*)> invalidateCachedLayer;
        std::function<void(Element*)> cancelImeComposition;
        std::weak_ptr<Window> window;
    };

    explicit Element(
        Widget* widget,
        RepaintCallback repaintCallback = {},
        WindowActions windowActions = {},
        Element* parent = nullptr);
    explicit Element(
        std::unique_ptr<Widget> widget,
        RepaintCallback repaintCallback = {},
        WindowActions windowActions = {},
        Element* parent = nullptr);
    ~Element();

    Element(const Element&) = delete;
    Element& operator=(const Element&) = delete;

    void rebuild();
    void layout(const BoxConstraints& constraints, Canvas& canvas);
    void layoutWithCachedConstraints(Canvas& canvas);
    void paint(Canvas& canvas);
    void paint(Canvas& canvas, const Rect& dirtyRect);
    void paint(Canvas& canvas, const DirtyRegion& dirtyRegion);
    bool dispatchPointerEvent(const PointerEvent& event);
    bool dispatchKeyEvent(const KeyEvent& event);
    bool dispatchFrameEvent(const FrameEvent& event);
    void markNeedsBuild();
    void markNeedsLayout();
    void markNeedsPaint();
    void requestFocus(bool focusVisible = true);
    void clearFocus() const;
    void requestFrame();
    [[nodiscard]] bool hasFocus() const;
    [[nodiscard]] bool hasFocusVisible() const;
    [[nodiscard]] bool focusable() const noexcept;
    [[nodiscard]] std::string clipboardText() const;
    bool setClipboardText(const std::string& text) const;
    void setTextInputCursorRect(const Rect& rect) const;
    void cancelImeComposition();
    void beginWindowDrag() const;
    void minimizeWindow() const;
    void toggleMaximizeRestoreWindow() const;
    void closeWindow() const;
    DialogHandle showDialog(DialogOptions options) const;
    DialogHandle showDialog(WidgetObject child) const;
    DialogHandle showDialog(float width, WidgetObject child) const;
    PopoverHandle showPopover(PopoverOptions options) const;
    MessageHandle showMessage(MessageOptions options) const;
    bool closeDialog(DialogHandle handle) const;
    bool closeDialog(DialogHandle handle, DialogResult result) const;
    bool closeDialog() const;
    bool closeDialog(DialogResult result) const;
    bool closePopover(PopoverHandle handle) const;
    bool closePopover(PopoverHandle handle, DialogResult result) const;
    bool closePopover() const;
    bool closePopover(DialogResult result) const;
    bool closeMessage(MessageHandle handle) const;

    [[nodiscard]] Widget* widget() const noexcept;
    [[nodiscard]] const Size& size() const noexcept;
    [[nodiscard]] const ThemeData* themeData() const noexcept;
    [[nodiscard]] bool needsBuild() const noexcept;
    [[nodiscard]] std::optional<Rect> boundsInWindow() const noexcept;
    void collectFocusableElements(std::vector<Element*>& elements);

private:
    friend class Window;
    friend class Widget;
    friend class BuildContext;
    friend class ListView;

    struct StateStorage
    {
        virtual ~StateStorage() = default;
    };

    template <typename State>
    struct StateValue final : StateStorage
    {
        template <typename... Args>
        explicit StateValue(Args&&... args) : value(std::forward<Args>(args)...) {}

        State value;
    };

    [[nodiscard]] bool canUpdateWith(const Widget* widget) const noexcept;
    [[nodiscard]] bool isRelayoutBoundary() const noexcept;
    void propagateNeedsLayout() noexcept;
    void updateWidget(WidgetPtr widget);
    void setChildren(WidgetList widgets);
    void setGlobalOffset(Point offset) noexcept;
    [[nodiscard]] Rect bounds() const noexcept;
    bool dispatchPointerEventCapture(const PointerEvent& event);
    bool dispatchKeyEventToTree(const KeyEvent& event, bool shortcutsOnly);
    void markRepaintBoundariesDirty() noexcept;
    void requestRepaint(const DirtyRegion& region);
    void clearHover(const PointerEvent& event);

    std::unique_ptr<StateStorage> m_state;
    std::unique_ptr<Widget> m_ownedWidget;
    Widget* m_widget {};
    Element* m_parent {};
    RepaintCallback m_repaintCallback;
    WindowActions m_windowActions;
    std::unique_ptr<RenderObject> m_renderObject;
    std::vector<std::unique_ptr<Element>> m_children;
    Size m_size {};
    BoxConstraints m_constraints {};
    Point m_globalOffset {};
    std::vector<Point> m_childOffsets;
    bool m_usesBuiltChildren {};
    bool m_hasConstraints {};
    bool m_hasLayout {};
    bool m_hovered {};
    bool m_needsBuild { true };
    bool m_needsLayout { true };
    bool m_repaintBoundaryDirty { true };
    bool m_destroying {};
    // Created only for focus saved across a modal's lifetime.
    std::shared_ptr<const int> m_focusLifetime;
};

// ---- BasicWidgets.h ----



using WidgetBuilder = std::function<WidgetObject()>;
using IndexedWidgetBuilder = std::function<WidgetObject(std::size_t index)>;
using PaintCallback = std::function<void(Canvas&, const Size&)>;
using AnimatedWidgetBuilder = std::function<WidgetObject(float value)>;

namespace detail
{
using ListItemKey = std::variant<std::size_t, std::string>;

class VirtualizedItem final : public Widget
{
public:
    VirtualizedItem(ListItemKey key, WidgetObject child);

    [[nodiscard]] WidgetObject build(BuildContext& context) override;
    [[nodiscard]] std::optional<std::size_t>
        reconciliationId() const noexcept override;
    [[nodiscard]] std::optional<std::string_view>
        reconciliationKey() const noexcept override;

private:
    ListItemKey m_key;
    WidgetPtr m_child;
};
}

enum class AnimationStatus
{
    Dismissed,
    Forward,
    Reverse,
    Completed,
    Stopped,
};

enum class Curve
{
    Linear,
    EaseIn,
    EaseOut,
    EaseInOut,
};

class AnimationController
{
public:
    explicit AnimationController(double durationSeconds = 1.0) noexcept;

    [[nodiscard]] double duration() const noexcept;
    void setDuration(double durationSeconds) noexcept;
    [[nodiscard]] float value() const noexcept;
    void setValue(float value) noexcept;
    [[nodiscard]] AnimationStatus status() const noexcept;
    [[nodiscard]] bool isAnimating() const noexcept;

    void reset() noexcept;
    void forward() noexcept;
    void reverse() noexcept;
    void repeat(bool reverse = false) noexcept;
    void stop() noexcept;
    [[nodiscard]] bool tick(const FrameEvent& event) noexcept;

private:
    void start(AnimationStatus status, int direction) noexcept;

    double m_durationSeconds { 1.0 };
    float m_value {};
    AnimationStatus m_status { AnimationStatus::Dismissed };
    int m_direction { 1 };
    bool m_animating {};
    bool m_repeat {};
    bool m_alternate {};
    bool m_hasTimestamp {};
    double m_lastTimestampSeconds {};
};

template <typename T>
struct Tween;

template <>
struct Tween<float>
{
    float begin {};
    float end { 1.0f };

    [[nodiscard]] float transform(float progress) const noexcept;
};

[[nodiscard]] float transformCurve(
    Curve curve,
    float progress) noexcept;

struct TextStyle
{
    Color color { 32, 36, 42, 255 };
    float fontSize { 18.0f };
    std::string fontFamily;
    FontWeight fontWeight { FontWeight::Normal };
};

struct TextOptions
{
    std::string value;
    Color color { 32, 36, 42, 255 };
    float fontSize { 18.0f };
    std::optional<TextStyle> style;
    FontWeight fontWeight { FontWeight::Normal };
};

struct IconData
{
    std::uint32_t codepoint {};
    const char* name {};
    const char* fontFamily {};
};

struct SizedBoxOptions
{
    float width {};
    float height {};
    WidgetObject child;
};

struct PaddingOptions
{
    EdgeInsets padding {};
    WidgetObject child;
};

struct FontIconOptions
{
    IconData icon;
    float size { 20.0f };
    Color color { 32, 36, 42, 255 };
};

struct IconOptions
{
    IconData icon;
    float size { 20.0f };
    Color color { 32, 36, 42, 255 };
};

struct CenterOptions
{
    WidgetObject child;
};

struct ColoredBoxOptions
{
    Color color {};
    WidgetObject child;
};

struct DecoratedBoxOptions
{
    BoxDecoration decoration;
    WidgetObject child;
};

struct CustomPaintOptions
{
    float width {};
    float height {};
    PaintCallback painter;
};

enum class BoxFit
{
    Fill,
    Contain,
    Cover,
    None,
    ScaleDown,
};

struct ImageOptions
{
    std::string path;
    std::optional<float> width;
    std::optional<float> height;
    BoxFit fit { BoxFit::Contain };
    Alignment alignment { Alignments::center };
    float opacity { 1.0f };
};

enum class MainAxisSize
{
    Min,
    Max,
};

struct RowOptions
{
    MainAxisSize mainAxisSize { MainAxisSize::Max };
    WidgetList children;
    float spacing {};
};

struct ExpandedOptions
{
    WidgetObject child;
    int flex { 1 };
};

struct SpacerOptions
{
    int flex { 1 };
};

struct AlignOptions
{
    Alignment alignment { Alignments::center };
    WidgetObject child;
};

struct GestureDetectorOptions
{
    VoidCallback onTap;
    VoidCallback onDown;
    VoidCallback onUp;
    WidgetObject child;
};

struct MouseRegionOptions
{
    VoidCallback onEnter;
    VoidCallback onLeave;
    WidgetObject child;
};

struct TooltipOptions
{
    std::string text;
    WidgetObject child;
    float width { 220.0f };
    float gap { 8.0f };
    PopoverPlacement placement { PopoverPlacement::BottomStart };
};

struct ContextMenuItem
{
    std::string label;
    VoidCallback onSelected;
    bool disabled {};
};

struct ContextMenuOptions
{
    std::vector<ContextMenuItem> items;
    WidgetObject child;
    float width { 180.0f };
    float itemHeight { 34.0f };
};

enum class SplitterOrientation
{
    Horizontal,
    Vertical,
};

struct SplitterStyle
{
    float splitterSize { 6.0f };
    Color splitterColor { 218, 225, 235, 255 };
    Color splitterHoverColor { 190, 203, 222, 255 };
};

struct SplitterOptions
{
    SplitterOrientation orientation { SplitterOrientation::Horizontal };
    WidgetObject first;
    WidgetObject second;
    float firstExtent { 220.0f };
    float minFirstExtent { 120.0f };
    float minSecondExtent { 120.0f };
    DEUI_COMPAT_STYLE_API std::optional<float> splitterSize;
    DEUI_COMPAT_STYLE_API std::optional<Color> splitterColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> splitterHoverColor;
    std::optional<SplitterStyle> style;
};

struct ProgressStyle
{
    Color trackColor { 229, 235, 244, 255 };
    Color fillColor { 42, 112, 246, 255 };
    float borderRadius { 4.0f };
};

struct ProgressBarOptions
{
    float value {};
    float width { 220.0f };
    float height { 8.0f };
    DEUI_COMPAT_STYLE_API std::optional<Color> trackColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> fillColor;
    DEUI_COMPAT_STYLE_API std::optional<float> borderRadius;
    std::optional<ProgressStyle> style;
};

struct SliderStyle
{
    Color trackColor { 229, 235, 244, 255 };
    Color fillColor { 42, 112, 246, 255 };
    Color thumbColor { 255, 255, 255, 255 };
    float trackHeight { 6.0f };
    float thumbSize { 16.0f };
    float draggingThumbSize { 18.0f };
    float thumbBorderWidth { 1.5f };
};

struct SliderOptions
{
    float value {};
    FloatChangedCallback onChanged;
    float width { 240.0f };
    float height { 28.0f };
    DEUI_COMPAT_STYLE_API std::optional<Color> trackColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> fillColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> thumbColor;
    std::optional<SliderStyle> style;
};

struct TitleBarOptions
{
    std::string title;
    WidgetBuilder leading {};
    WidgetBuilder trailing {};
    std::optional<float> captionIconSize {};
    std::optional<float> captionIconStrokeWidth {};
};

namespace detail
{
template <typename... Children>
[[nodiscard]] WidgetList makeChildren(Children&&... children)
{
    WidgetList result;
    result.reserve(sizeof...(children));
    (result.push_back(toWidgetPtr(std::forward<Children>(children))), ...);
    return result;
}
}

template <typename... Widgets>
[[nodiscard]] WidgetList Children(Widgets&&... widgets)
{
    return detail::makeChildren(std::forward<Widgets>(widgets)...);
}

class Text final : public Widget
{
public:
    explicit Text(TextOptions options);
    DEUI_COMPAT_API explicit Text(std::string text);
    DEUI_COMPAT_API Text(std::string text, TextStyle style);
    DEUI_COMPAT_API Text(std::string text, Color color, float fontSize = 18.0f);

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;

private:
    std::string m_text;
    TextStyle m_style;
};

class SizedBox final : public Widget
{
public:
    explicit SizedBox(SizedBoxOptions options);
    DEUI_COMPAT_API SizedBox(
        float width,
        float height,
        WidgetObject child = nullptr);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] bool isRelayoutBoundary() const noexcept override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    float m_width {};
    float m_height {};
    WidgetPtr m_child;
};

class Padding final : public Widget
{
public:
    explicit Padding(PaddingOptions options);
    DEUI_COMPAT_API Padding(
        EdgeInsets padding,
        WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    [[nodiscard]] Point childOffset(
        const Size& size,
        const Size& childSize) const override;

private:
    EdgeInsets m_padding {};
    WidgetPtr m_child;
};

class Center final : public Widget
{
public:
    explicit Center(CenterOptions options);
    DEUI_COMPAT_API explicit Center(WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    [[nodiscard]] Point childOffset(
        const Size& size,
        const Size& childSize) const override;

private:
    WidgetPtr m_child;
};

class ColoredBox final : public Widget
{
public:
    explicit ColoredBox(ColoredBoxOptions options);
    DEUI_COMPAT_API ColoredBox(
        Color color,
        WidgetObject child = nullptr);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    Color m_color {};
    WidgetPtr m_child;
};

class DecoratedBox final : public Widget
{
public:
    explicit DecoratedBox(DecoratedBoxOptions options);
    DEUI_COMPAT_API DecoratedBox(
        BoxDecoration decoration,
        WidgetObject child = nullptr);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    BoxDecoration m_decoration {};
    WidgetPtr m_child;
};

class CustomPaint final : public Widget
{
public:
    explicit CustomPaint(CustomPaintOptions options);
    DEUI_COMPAT_API CustomPaint(
        float width,
        float height,
        PaintCallback painter);

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    float m_width {};
    float m_height {};
    PaintCallback m_painter;
};

class Image final : public Widget
{
public:
    explicit Image(ImageOptions options);
    DEUI_COMPAT_API explicit Image(std::string path);
    DEUI_COMPAT_API Image(
        std::string path,
        float width,
        float height,
        BoxFit fit = BoxFit::Contain);

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;

private:
    std::string m_path;
    std::optional<float> m_width;
    std::optional<float> m_height;
    BoxFit m_fit { BoxFit::Contain };
    Alignment m_alignment { Alignments::center };
    float m_opacity { 1.0f };
};

enum class IconKind
{
    Minimize,
    Maximize,
    Restore,
    Close,
    ChevronLeft,
    ChevronRight,
    ChevronUp,
    ChevronDown,
    Check,
    MoreHorizontal,
    Plus,
};

class IconWidget final : public Widget
{
public:
    IconWidget(
        IconKind kind,
        float size = 16.0f,
        Color color = rgb(36, 41, 47),
        float strokeWidth = 1.6f);

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    IconKind m_kind { IconKind::Minimize };
    float m_size { 16.0f };
    Color m_color { rgb(36, 41, 47) };
    float m_strokeWidth { 1.6f };
};

class FontIcon final : public Widget
{
public:
    explicit FontIcon(FontIconOptions options);
    DEUI_COMPAT_API FontIcon(
        IconData icon,
        float size = 20.0f,
        Color color = rgb(32, 36, 42));

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    IconData m_icon;
    float m_size { 20.0f };
    Color m_color { rgb(32, 36, 42) };
};

class Row final : public Widget
{
public:
    explicit Row(RowOptions options);
    DEUI_COMPAT_API explicit Row(WidgetList children);
    DEUI_COMPAT_API Row(
        MainAxisSize mainAxisSize,
        WidgetList children);

    template <typename... Children>
    explicit Row(Children&&... children)
        : Row(detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    template <typename... Children>
    explicit Row(
        MainAxisSize mainAxisSize,
        Children&&... children)
        : Row(
              mainAxisSize,
              detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    WidgetList m_children;
    MainAxisSize m_mainAxisSize { MainAxisSize::Max };
    float m_spacing {};
};

enum class CrossAxisAlignment
{
    Start,
    Center,
    End,
    Stretch,
};

struct ColumnOptions
{
    MainAxisSize mainAxisSize { MainAxisSize::Max };
    CrossAxisAlignment crossAxisAlignment { CrossAxisAlignment::Center };
    WidgetList children;
    float spacing {};
};

class Column final : public Widget
{
public:
    explicit Column(ColumnOptions options);
    DEUI_COMPAT_API explicit Column(WidgetList children);
    DEUI_COMPAT_API Column(
        MainAxisSize mainAxisSize,
        WidgetList children);
    DEUI_COMPAT_API Column(
        CrossAxisAlignment crossAxisAlignment,
        WidgetList children);
    DEUI_COMPAT_API Column(
        MainAxisSize mainAxisSize,
        CrossAxisAlignment crossAxisAlignment,
        WidgetList children);

    template <typename... Children>
    explicit Column(Children&&... children)
        : Column(detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    template <typename... Children>
    explicit Column(
        MainAxisSize mainAxisSize,
        Children&&... children)
        : Column(
              mainAxisSize,
              detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    template <typename... Children>
    explicit Column(
        CrossAxisAlignment crossAxisAlignment,
        Children&&... children)
        : Column(
              crossAxisAlignment,
              detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    template <typename... Children>
    explicit Column(
        MainAxisSize mainAxisSize,
        CrossAxisAlignment crossAxisAlignment,
        Children&&... children)
        : Column(
              mainAxisSize,
              crossAxisAlignment,
              detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    WidgetList m_children;
    MainAxisSize m_mainAxisSize { MainAxisSize::Max };
    CrossAxisAlignment m_crossAxisAlignment { CrossAxisAlignment::Center };
    float m_spacing {};
};

struct GridOptions
{
    std::size_t columns { 1 };
    float columnGap {};
    float rowGap {};
    EdgeInsets padding {};
    CrossAxisAlignment crossAxisAlignment { CrossAxisAlignment::Stretch };
    WidgetList children;
};

class Grid final : public Widget
{
public:
    explicit Grid(GridOptions options);

    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    [[nodiscard]] BoxConstraints itemConstraints(
        const BoxConstraints& constraints,
        float cellWidth) const noexcept;
    [[nodiscard]] float itemX(
        float cellWidth,
        float itemWidth) const noexcept;

    WidgetList m_children;
    std::size_t m_columns { 1 };
    float m_columnGap {};
    float m_rowGap {};
    EdgeInsets m_padding {};
    CrossAxisAlignment m_crossAxisAlignment { CrossAxisAlignment::Stretch };
};

struct GridViewOptions
{
    ScrollController* controller {};
    std::size_t columns { 1 };
    float columnGap {};
    float rowGap {};
    EdgeInsets padding {};
    CrossAxisAlignment crossAxisAlignment { CrossAxisAlignment::Stretch };
    std::size_t itemCount {};
    IndexedWidgetBuilder itemBuilder;
    std::optional<float> itemExtent;
    float cacheExtent { 200.0f };
    WidgetList children;
    float wheelScrollDelta { 48.0f };
    bool showScrollbar { true };
    float scrollbarThickness { 6.0f };
    float scrollbarMargin { 3.0f };
    float scrollbarMinThumbHeight { 24.0f };
    Color scrollbarTrackColor { Colors::transparent };
    Color scrollbarThumbColor { 92, 106, 128, 0x99 };
};

class GridView final : public StatefulWidget
{
public:
    explicit GridView(GridViewOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    void beforePaintChildren(
        Canvas& canvas,
        const Size& size) override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;
    bool handlePointerEventCapture(const PointerEvent& event) override;
    bool handlePointerEvent(const PointerEvent& event) override;
    [[nodiscard]] std::pair<std::size_t, std::size_t>
        visibleChildRange(std::size_t childCount) const noexcept override;

private:
    [[nodiscard]] bool virtualized() const noexcept;
    [[nodiscard]] std::pair<std::size_t, std::size_t>
        virtualBuildRange(float viewportHeight) const noexcept;
    [[nodiscard]] BoxConstraints itemConstraints(
        const BoxConstraints& constraints,
        float cellWidth) const noexcept;
    [[nodiscard]] float itemX(
        float cellWidth,
        float itemWidth) const noexcept;
    [[nodiscard]] bool needsScrollbar() const noexcept;
    [[nodiscard]] float scrollbarGutter() const noexcept;
    [[nodiscard]] Rect scrollbarTrackRect() const noexcept;
    [[nodiscard]] Rect scrollbarThumbRect() const noexcept;
    [[nodiscard]] float scrollbarThumbHeight(float trackHeight) const noexcept;
    [[nodiscard]] float scrollbarOffsetForThumbY(float y) const noexcept;
    void paintScrollbar(Canvas& canvas, const Size& size) const;
    bool setScrollOffsetFromScrollbar(float offset);
    void clampScrollOffset(float viewportHeight) const noexcept;

    WidgetList m_children;
    ScrollController* m_controller {};
    IndexedWidgetBuilder m_itemBuilder;
    std::size_t m_itemCount {};
    std::optional<float> m_itemExtent;
    float m_cacheExtent { 200.0f };
    std::size_t m_firstBuiltIndex {};
    std::size_t m_lastBuiltIndex {};
    std::size_t m_columns { 1 };
    float m_columnGap {};
    float m_rowGap {};
    EdgeInsets m_padding {};
    CrossAxisAlignment m_crossAxisAlignment { CrossAxisAlignment::Stretch };
    float m_wheelScrollDelta { 48.0f };
    bool m_showScrollbar { true };
    float m_scrollbarThickness { 6.0f };
    float m_scrollbarMargin { 3.0f };
    float m_scrollbarMinThumbHeight { 24.0f };
    Color m_scrollbarTrackColor { Colors::transparent };
    Color m_scrollbarThumbColor { 92, 106, 128, 0x99 };
    mutable Size m_layoutSize {};
    mutable float m_scrollOffset {};
    mutable float m_contentHeight {};
    mutable float m_viewportHeight {};
    mutable std::vector<Size> m_layoutChildSizes;
    mutable std::vector<float> m_layoutRowHeights;
    mutable std::vector<float> m_layoutRowOffsets;
    mutable std::size_t m_firstVisibleChild {};
    mutable std::size_t m_lastVisibleChild {};
    float m_scrollbarDragStartY {};
    float m_scrollbarDragStartOffset {};
    bool m_scrollbarDragging {};
};

struct WrapOptions
{
    float spacing {};
    float runSpacing {};
    EdgeInsets padding {};
    WidgetList children;
};

class Wrap final : public Widget
{
public:
    explicit Wrap(WrapOptions options);

    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    [[nodiscard]] BoxConstraints itemConstraints(
        const BoxConstraints& constraints) const noexcept;

    WidgetList m_children;
    float m_spacing {};
    float m_runSpacing {};
    EdgeInsets m_padding {};
};

struct ListViewOptions
{
    ScrollController* controller {};
    std::size_t itemCount {};
    IndexedWidgetBuilder itemBuilder;
    std::optional<float> itemExtent;
    float cacheExtent { 200.0f };
    WidgetList children;
    EdgeInsets padding {};
    float spacing {};
    CrossAxisAlignment crossAxisAlignment { CrossAxisAlignment::Stretch };
    float wheelScrollDelta { 48.0f };
    bool showScrollbar { true };
    float scrollbarThickness { 6.0f };
    float scrollbarMargin { 3.0f };
    float scrollbarMinThumbHeight { 24.0f };
    Color scrollbarTrackColor { Colors::transparent };
    Color scrollbarThumbColor { 92, 106, 128, 0x99 };
    // Builder rows use their index by default. Return a unique, stable key
    // for each item to preserve the identity of retained rows when they move.
    std::function<std::size_t(std::size_t index)> itemKey;
    // A positive estimate enables lazy variable-height layout. Mutually
    // exclusive with itemExtent. Rows are measured at the viewport width.
    std::optional<float> estimatedItemExtent;
};

struct ListViewItemsOptions
{
    float itemExtent {};
    float spacing {};
    WidgetObject empty;
    std::optional<float> estimatedItemExtent;
};

class ListView final : public StatefulWidget
{
public:
    explicit ListView(ListViewOptions options);
    DEUI_COMPAT_API explicit ListView(WidgetList children);

    // Builds only a window of rows around the viewport. Requires an item
    // builder, a positive finite itemExtent and an empty children list.
    [[nodiscard]] static ListView fixedExtent(ListViewOptions options);

    // Owns a snapshot of values and builds visible rows from the items themselves.
    // Return a unique, stable numeric or text key for each item when rows move.
    // Each row uses its position by default. The empty view replaces an empty list.
    template <typename Item, typename Build, typename Key = std::nullptr_t>
    [[nodiscard]] static WidgetObject items(std::vector<Item> values,
        ListViewItemsOptions options, Build build, Key key = nullptr);
    // Share an immutable snapshot with other views that use the same items.
    template <typename Item, typename Build, typename Key = std::nullptr_t>
    [[nodiscard]] static WidgetObject items(std::shared_ptr<const std::vector<Item>> values,
        ListViewItemsOptions options, Build build, Key key = nullptr);

    template <typename... Children>
    explicit ListView(Children&&... children)
        : ListView(detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    void beforePaintChildren(
        Canvas& canvas,
        const Size& size) override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;
    bool handlePointerEventCapture(const PointerEvent& event) override;
    bool handlePointerEvent(const PointerEvent& event) override;
    [[nodiscard]] std::pair<std::size_t, std::size_t>
        visibleChildRange(std::size_t childCount) const noexcept override;

private:
    struct VariableRows
    {
        void configure(std::size_t count, float estimate, float spacing,
            const BoxConstraints& constraints,
            const std::function<detail::ListItemKey(std::size_t)>& itemKey,
            bool refresh);
        [[nodiscard]] bool measure(std::size_t index, float height) noexcept;
        [[nodiscard]] double offset(std::size_t index) const noexcept;
        [[nodiscard]] std::size_t anchorAt(double pixel) const noexcept;
        [[nodiscard]] detail::ListItemKey keyAt(std::size_t index) const;

        std::vector<detail::ListItemKey> keys;
        std::vector<float> heights; // Negative values denote unmeasured rows.
        std::vector<double> corrections; // Fenwick tree of measured minus estimated heights.
        BoxConstraints itemConstraints {};
        double estimate {};
        double spacing {};
        double topPadding {};
    };

    [[nodiscard]] bool managesChildrenDuringLayout() const noexcept override;
    [[nodiscard]] bool virtualized() const noexcept;
    [[nodiscard]] Size layoutVariableRows(const BoxConstraints& constraints,
        Canvas& canvas, Element& owner) const;
    [[nodiscard]] std::pair<std::size_t, std::size_t>
        virtualBuildRange(float viewportHeight) const noexcept;
    [[nodiscard]] BoxConstraints itemConstraints(
        const BoxConstraints& constraints) const noexcept;
    [[nodiscard]] float itemX(
        float width,
        float itemWidth) const noexcept;
    [[nodiscard]] bool needsScrollbar() const noexcept;
    [[nodiscard]] float scrollbarGutter() const noexcept;
    [[nodiscard]] Rect scrollbarTrackRect() const noexcept;
    [[nodiscard]] Rect scrollbarThumbRect() const noexcept;
    [[nodiscard]] float scrollbarThumbHeight(float trackHeight) const noexcept;
    [[nodiscard]] float scrollbarOffsetForThumbY(float y) const noexcept;
    void paintScrollbar(
        Canvas& canvas,
        const Size& size) const;
    bool setScrollOffsetFromScrollbar(float offset);
    void clampScrollOffset(float viewportHeight) const noexcept;

    WidgetList m_children;
    ScrollController* m_controller {};
    IndexedWidgetBuilder m_itemBuilder;
    std::function<detail::ListItemKey(std::size_t)> m_itemKey;
    std::size_t m_itemCount {};
    std::optional<float> m_itemExtent;
    std::optional<float> m_estimatedItemExtent;
    mutable std::shared_ptr<VariableRows> m_variableRows;
    mutable bool m_refreshVariableRows { true };
    float m_cacheExtent { 200.0f };
    std::size_t m_firstBuiltIndex {};
    std::size_t m_lastBuiltIndex {};
    EdgeInsets m_padding {};
    float m_spacing {};
    CrossAxisAlignment m_crossAxisAlignment { CrossAxisAlignment::Stretch };
    float m_wheelScrollDelta { 48.0f };
    bool m_showScrollbar { true };
    float m_scrollbarThickness { 6.0f };
    float m_scrollbarMargin { 3.0f };
    float m_scrollbarMinThumbHeight { 24.0f };
    Color m_scrollbarTrackColor { Colors::transparent };
    Color m_scrollbarThumbColor { 92, 106, 128, 0x99 };
    mutable Size m_layoutSize {};
    mutable float m_scrollOffset {};
    mutable float m_contentHeight {};
    mutable float m_viewportHeight {};
    mutable std::vector<Size> m_layoutChildSizes;
    mutable std::size_t m_firstVisibleChild {};
    mutable std::size_t m_lastVisibleChild {};
    float m_scrollbarDragStartY {};
    float m_scrollbarDragStartOffset {};
    bool m_scrollbarDragging {};
};

struct ScrollbarStyle
{
    float thickness { 6.0f };
    float margin { 3.0f };
    float minThumbHeight { 24.0f };
    Color trackColor { Colors::transparent };
    Color thumbColor { 92, 106, 128, 0x99 };
    Color dragThumbColor { 42, 112, 246, 0xCC };
};

struct ScrollbarOptions
{
    ScrollController* controller {};
    WidgetObject child;
    bool thumbVisibility { true };
    bool trackVisibility {};
    DEUI_COMPAT_STYLE_API std::optional<float> thickness;
    DEUI_COMPAT_STYLE_API std::optional<float> margin;
    DEUI_COMPAT_STYLE_API std::optional<float> minThumbHeight;
    DEUI_COMPAT_STYLE_API std::optional<Color> trackColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> thumbColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> dragThumbColor;
    std::optional<ScrollbarStyle> style;
};

class Scrollbar final : public StatefulWidget
{
public:
    explicit Scrollbar(ScrollbarOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;
    bool handlePointerEventCapture(const PointerEvent& event) override;

private:
    [[nodiscard]] ScrollbarStyle effectiveStyle() const;
    [[nodiscard]] bool canScroll() const noexcept;
    [[nodiscard]] Rect trackRect() const noexcept;
    [[nodiscard]] Rect thumbRect() const noexcept;
    [[nodiscard]] float thumbHeight(float trackHeight) const noexcept;
    [[nodiscard]] float offsetForThumbY(float y) const noexcept;

    ScrollController* m_controller {};
    WidgetPtr m_child;
    bool m_thumbVisibility { true };
    bool m_trackVisibility {};
    std::optional<ScrollbarStyle> m_style;
    std::optional<float> m_thickness;
    std::optional<float> m_margin;
    std::optional<float> m_minThumbHeight;
    std::optional<Color> m_trackColor;
    std::optional<Color> m_thumbColor;
    std::optional<Color> m_dragThumbColor;
    mutable Size m_size {};
    float m_dragStartY {};
    float m_dragStartOffset {};
    bool m_dragging {};
};

struct PositionedOptions
{
    std::optional<float> left;
    std::optional<float> top;
    std::optional<float> right;
    std::optional<float> bottom;
    std::optional<float> width;
    std::optional<float> height;
    WidgetObject child;
};

class Positioned final : public Widget
{
public:
    explicit Positioned(PositionedOptions options);
    DEUI_COMPAT_API Positioned(float left, float top, WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] const std::optional<float>& left() const noexcept;
    [[nodiscard]] const std::optional<float>& top() const noexcept;
    [[nodiscard]] const std::optional<float>& right() const noexcept;
    [[nodiscard]] const std::optional<float>& bottom() const noexcept;
    [[nodiscard]] const std::optional<float>& width() const noexcept;
    [[nodiscard]] const std::optional<float>& height() const noexcept;
    [[nodiscard]] bool hasHorizontalPosition() const noexcept;
    [[nodiscard]] bool hasVerticalPosition() const noexcept;

private:
    std::optional<float> m_left;
    std::optional<float> m_top;
    std::optional<float> m_right;
    std::optional<float> m_bottom;
    std::optional<float> m_width;
    std::optional<float> m_height;
    WidgetPtr m_child;
};

struct StackOptions
{
    Alignment alignment { Alignments::topLeft };
    WidgetList children;
};

class Stack final : public Widget
{
public:
    explicit Stack(StackOptions options);
    DEUI_COMPAT_API explicit Stack(WidgetList children);

    template <typename... Children>
    explicit Stack(Children&&... children)
        : Stack(detail::makeChildren(std::forward<Children>(children)...))
    {
    }

    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;

private:
    WidgetList m_children;
    Alignment m_alignment { Alignments::topLeft };
};

class Splitter final : public StatefulWidget
{
public:
    explicit Splitter(SplitterOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetList buildChildren(
        BuildContext& context) override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    virtual void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;
    bool handlePointerEventCapture(const PointerEvent& event) override;

private:
    [[nodiscard]] SplitterStyle effectiveStyle() const;
    [[nodiscard]] bool horizontal() const noexcept;
    [[nodiscard]] float availablePrimary(const Size& size) const noexcept;
    [[nodiscard]] float clampedFirstExtent(const Size& size) const noexcept;
    [[nodiscard]] Rect splitterRect(const Size& size) const noexcept;
    [[nodiscard]] Rect splitterHitRect(const Size& size) const noexcept;

    SplitterOrientation m_orientation { SplitterOrientation::Horizontal };
    WidgetPtr m_first;
    WidgetPtr m_second;
    float m_firstExtent { 220.0f };
    float m_minFirstExtent { 120.0f };
    float m_minSecondExtent { 120.0f };
    std::optional<SplitterStyle> m_style;
    std::optional<float> m_splitterSize;
    std::optional<Color> m_splitterColor;
    std::optional<Color> m_splitterHoverColor;
    bool m_dragging {};
    bool m_hovered {};
    float m_dragOffset {};
    mutable Size m_layoutSize {};
};

class Expanded final : public Widget
{
public:
    explicit Expanded(ExpandedOptions options);
    DEUI_COMPAT_API explicit Expanded(
        WidgetObject child,
        int flex = 1);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] int flex() const noexcept;

private:
    WidgetPtr m_child;
    int m_flex { 1 };
};

class Spacer final : public Widget
{
public:
    explicit Spacer(SpacerOptions options) noexcept;
    DEUI_COMPAT_API explicit Spacer(int flex = 1) noexcept;

    [[nodiscard]] int flex() const noexcept;

private:
    int m_flex { 1 };
};

class Align final : public Widget
{
public:
    explicit Align(AlignOptions options);
    DEUI_COMPAT_API Align(
        Alignment alignment,
        WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    [[nodiscard]] Point childOffset(
        const Size& size,
        const Size& childSize) const override;

private:
    Alignment m_alignment { Alignments::center };
    WidgetPtr m_child;
};

struct ContainerOptions;

class Container final : public Widget
{
public:
    DEUI_COMPAT_API Container(
        std::optional<float> width,
        std::optional<float> height,
        BoxDecoration decoration,
        EdgeInsets padding,
        Alignment alignment,
        WidgetObject child);
    explicit Container(ContainerOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] bool isRelayoutBoundary() const noexcept override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool updateRenderObject(RenderObject& renderObject) const override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    [[nodiscard]] Point childOffset(
        const Size& size,
        const Size& childSize) const override;

private:
    std::optional<float> m_width;
    std::optional<float> m_height;
    BoxDecoration m_decoration {};
    EdgeInsets m_padding {};
    Alignment m_alignment { Alignments::topLeft };
    WidgetPtr m_child;
};

class RepaintBoundary final : public Widget
{
public:
    explicit RepaintBoundary(WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] bool isRepaintBoundary() const noexcept override;

private:
    WidgetPtr m_child;
};

class GestureDetector final : public Widget
{
public:
    explicit GestureDetector(GestureDetectorOptions options);
    DEUI_COMPAT_API GestureDetector(
        VoidCallback onTap,
        WidgetObject child);
    DEUI_COMPAT_API GestureDetector(
        VoidCallback onTap,
        VoidCallback onDown,
        VoidCallback onUp,
        WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    void adoptStateFrom(const Widget& previous) override;
    bool handlePointerEvent(const PointerEvent& event) override;

private:
    VoidCallback m_onTap;
    VoidCallback m_onDown;
    VoidCallback m_onUp;
    WidgetPtr m_child;
    bool m_pressed {};
};

class MouseRegion final : public Widget
{
public:
    explicit MouseRegion(MouseRegionOptions options);
    DEUI_COMPAT_API MouseRegion(
        VoidCallback onEnter,
        VoidCallback onLeave,
        WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handlePointerEvent(const PointerEvent& event) override;

private:
    VoidCallback m_onEnter;
    VoidCallback m_onLeave;
    WidgetPtr m_child;
};

class Tooltip final : public StatefulWidget
{
public:
    explicit Tooltip(TooltipOptions options);
    DEUI_COMPAT_API Tooltip(
        std::string text,
        WidgetObject child);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;

private:
    void onUnmount() noexcept override;
    void showTooltip();
    void hideTooltip();

    std::string m_text;
    WidgetPtr m_child;
    float m_width { 220.0f };
    float m_gap { 8.0f };
    PopoverPlacement m_placement { PopoverPlacement::BottomStart };
    PopoverHandle m_handle {};
};

class ContextMenu final : public StatefulWidget
{
public:
    explicit ContextMenu(ContextMenuOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handlePointerEvent(const PointerEvent& event) override;

private:
    void onUnmount() noexcept override;
    [[nodiscard]] WidgetObject buildMenu();
    void closeCurrentMenu(DialogResult result);
    void openMenu(Point localPosition);
    void select(std::size_t index);

    std::vector<ContextMenuItem> m_items;
    WidgetPtr m_child;
    float m_width { 180.0f };
    float m_itemHeight { 34.0f };
    PopoverHandle m_handle {};
};

struct ButtonStyle
{
    float width { 120.0f };
    float height { 42.0f };
    EdgeInsets padding { EdgeInsets::symmetric(18.0f, 10.0f) };
    BoxDecoration decoration {
        rgb(33, 150, 243),
        Border::all(rgb(25, 118, 210), 1.0f),
        8.0f,
    };
    BoxDecoration hoverDecoration {
        rgb(30, 136, 229),
        Border::all(rgb(21, 101, 192), 1.0f),
        8.0f,
    };
    BoxDecoration pressedDecoration {
        rgb(25, 118, 210),
        Border::all(rgb(13, 71, 161), 1.0f),
        8.0f,
    };
    TextStyle textStyle { Colors::white, 16.0f };
    bool focusable { true };
    bool showFocusIndicator { true };
    Color focusLayerColor { 42, 112, 246, 18 };
    Color focusBorderColor { 112, 151, 226, 255 };
    float focusBorderWidth { 2.0f };
};

struct ContainerOptions
{
    std::optional<float> width;
    std::optional<float> height;
    std::optional<Color> color;
    std::optional<BoxDecoration> decoration;
    std::optional<Border> border;
    std::optional<float> borderRadius;
    EdgeInsets padding {};
    Alignment alignment { Alignments::topLeft };
    WidgetObject child;
};

struct ButtonOptions
{
    std::string label;
    WidgetBuilder contentBuilder;
    VoidCallback onTap;
    std::optional<ButtonStyle> style;
    bool enabled { true };
    // The icon accompanies the standard label. A contentBuilder supplies all content.
    std::optional<IconData> icon;
};

struct IconButtonOptions
{
    IconData icon;
    float iconSize { 24.0f };
    std::optional<EdgeInsets> padding;
    Color color { 32, 36, 42, 255 };
    VoidCallback onTap;
    std::optional<Color> backgroundColor;
    std::optional<Color> hoverBackgroundColor;
    std::optional<Color> pressedBackgroundColor;
    std::optional<float> borderRadius;
    ButtonStyle style {
        .width = 40.0f,
        .height = 40.0f,
        .padding = EdgeInsets::all(8.0f),
        .decoration = {
            Colors::transparent,
            Border::all(Colors::transparent, 0.0f),
            8.0f,
        },
        .hoverDecoration = {
            Color { 255, 255, 255, 32 },
            Border::all(Colors::transparent, 0.0f),
            8.0f,
        },
        .pressedDecoration = {
            Color { 255, 255, 255, 56 },
            Border::all(Colors::transparent, 0.0f),
            8.0f,
        },
    };
};

struct TabItem
{
    std::string label;
    bool disabled {};
};

struct MenuItem
{
    std::string label;
    bool disabled {};
};

struct MenuStyle
{
    EdgeInsets itemPadding { EdgeInsets::symmetric(10.0f, 7.0f) };
    TextStyle textStyle { rgb(42, 52, 68), 13.0f };
    TextStyle selectedTextStyle { rgb(25, 75, 188), 13.0f };
    TextStyle disabledTextStyle { rgb(154, 164, 179), 13.0f };
    BoxDecoration itemDecoration {
        Colors::transparent,
        Border::all(Colors::transparent, 1.0f),
        5.0f,
    };
    BoxDecoration itemHoverDecoration {
        rgb(248, 250, 253),
        Border::all(rgb(226, 232, 241), 1.0f),
        5.0f,
    };
    BoxDecoration itemPressedDecoration {
        rgb(236, 242, 250),
        Border::all(rgb(210, 219, 232), 1.0f),
        5.0f,
    };
    BoxDecoration selectedDecoration {
        rgb(235, 242, 255),
        Border::all(rgb(211, 224, 250), 1.0f),
        5.0f,
    };
    BoxDecoration selectedHoverDecoration {
        rgb(224, 235, 255),
        Border::all(rgb(190, 210, 248), 1.0f),
        5.0f,
    };
    BoxDecoration selectedPressedDecoration {
        rgb(210, 226, 255),
        Border::all(rgb(172, 198, 244), 1.0f),
        5.0f,
    };
    BoxDecoration activeDecoration {
        rgb(241, 246, 255),
        Border::all(rgb(202, 218, 248), 1.0f),
        5.0f,
    };
    BoxDecoration activeHoverDecoration {
        rgb(232, 241, 255),
        Border::all(rgb(182, 205, 246), 1.0f),
        5.0f,
    };
    BoxDecoration activePressedDecoration {
        rgb(220, 234, 255),
        Border::all(rgb(162, 192, 242), 1.0f),
        5.0f,
    };
    BoxDecoration selectedActiveDecoration {
        rgb(224, 235, 255),
        Border::all(rgb(172, 198, 244), 1.0f),
        5.0f,
    };
    BoxDecoration selectedActiveHoverDecoration {
        rgb(215, 230, 255),
        Border::all(rgb(152, 184, 240), 1.0f),
        5.0f,
    };
    BoxDecoration selectedActivePressedDecoration {
        rgb(202, 222, 255),
        Border::all(rgb(132, 170, 235), 1.0f),
        5.0f,
    };
    float spacing { 2.0f };
    float scrollbarThickness { 5.0f };
    float scrollbarMargin { 2.0f };
};

struct SelectStyle
{
    EdgeInsets triggerPadding { EdgeInsets::symmetric(12.0f, 8.0f) };
    BoxDecoration triggerDecoration {
        Colors::white,
        Border::all(rgb(205, 214, 226), 1.0f),
        6.0f,
    };
    BoxDecoration triggerHoverDecoration {
        rgb(248, 251, 255),
        Border::all(rgb(42, 112, 246), 1.0f),
        6.0f,
    };
    BoxDecoration triggerPressedDecoration {
        rgb(236, 242, 250),
        Border::all(rgb(42, 112, 246), 1.0f),
        6.0f,
    };
    BoxDecoration disabledTriggerDecoration {
        Colors::white,
        Border::all(rgb(226, 232, 241), 1.0f),
        6.0f,
    };
    TextStyle textStyle { rgb(42, 52, 68), 13.0f };
    TextStyle placeholderTextStyle { rgb(128, 139, 155), 13.0f };
    TextStyle disabledTextStyle { rgb(142, 153, 170), 13.0f };
    Color iconColor { rgb(82, 92, 110) };
    Color disabledIconColor { rgb(154, 164, 179) };
    float iconSize { 16.0f };
    float iconStrokeWidth { 2.0f };
    Color focusLayerColor { 42, 112, 246, 18 };
    Color focusBorderColor { 112, 151, 226, 255 };
    float focusBorderWidth { 2.0f };
};

struct DropdownStyle
{
    EdgeInsets triggerPadding { EdgeInsets::symmetric(12.0f, 8.0f) };
    BoxDecoration triggerDecoration {
        Colors::white,
        Border::all(rgb(205, 214, 226), 1.0f),
        6.0f,
    };
    BoxDecoration triggerHoverDecoration {
        rgb(248, 251, 255),
        Border::all(rgb(42, 112, 246), 1.0f),
        6.0f,
    };
    BoxDecoration triggerPressedDecoration {
        rgb(236, 242, 250),
        Border::all(rgb(42, 112, 246), 1.0f),
        6.0f,
    };
    BoxDecoration disabledTriggerDecoration {
        Colors::white,
        Border::all(rgb(226, 232, 241), 1.0f),
        6.0f,
    };
    TextStyle textStyle { rgb(42, 52, 68), 13.0f };
    TextStyle disabledTextStyle { rgb(142, 153, 170), 13.0f };
    Color iconColor { rgb(82, 92, 110) };
    Color disabledIconColor { rgb(154, 164, 179) };
    float iconSize { 16.0f };
    float iconStrokeWidth { 2.0f };
    Color focusLayerColor { 42, 112, 246, 18 };
    Color focusBorderColor { 112, 151, 226, 255 };
    float focusBorderWidth { 2.0f };
};

struct TabsOptions
{
    std::vector<TabItem> items;
    std::size_t selectedIndex {};
    IndexChangedCallback onChanged;
    float itemWidth { 96.0f };
    float height { 34.0f };
    float gap { 4.0f };
    EdgeInsets padding { EdgeInsets::all(4.0f) };
};

struct SegmentedControlOptions
{
    std::vector<TabItem> items;
    std::size_t selectedIndex {};
    IndexChangedCallback onChanged;
    float itemWidth { 86.0f };
    float height { 32.0f };
    EdgeInsets padding { EdgeInsets::all(3.0f) };
};

struct SelectOptions
{
    std::vector<MenuItem> items;
    std::size_t selectedIndex {};
    std::string placeholder { "Select" };
    IndexChangedCallback onChanged;
    float width { 220.0f };
    float height { 38.0f };
    float itemHeight { 34.0f };
    float maxMenuHeight { 220.0f };
    std::optional<SelectStyle> style;
    std::optional<MenuStyle> menuStyle;
    bool enabled { true };
};

struct DropdownOptions
{
    std::string label { "Menu" };
    std::vector<MenuItem> items;
    IndexChangedCallback onSelected;
    float width { 140.0f };
    float menuWidth { 180.0f };
    float height { 38.0f };
    float itemHeight { 34.0f };
    float maxMenuHeight { 220.0f };
    std::optional<DropdownStyle> style;
    std::optional<MenuStyle> menuStyle;
    bool enabled { true };
};

struct MenuListOptions
{
    std::vector<MenuItem> items;
    std::optional<std::size_t> selectedIndex;
    IndexChangedCallback onSelected;
    float width { 180.0f };
    float itemHeight { 34.0f };
    std::optional<MenuStyle> style;
    bool autofocus { true };
};

struct CheckboxOptions
{
    bool value {};
    BoolChangedCallback onChanged;
    float size { 20.0f };
    Color activeColor { 42, 112, 246, 255 };
    Color borderColor { 179, 190, 207, 255 };
    Color fillColor { Colors::white };
    Color checkColor { Colors::white };
    bool enabled { true };
};

struct SwitchOptions
{
    bool value {};
    BoolChangedCallback onChanged;
    float width { 44.0f };
    float height { 24.0f };
    Color activeTrackColor { 42, 112, 246, 255 };
    Color inactiveTrackColor { 194, 205, 221, 255 };
    Color thumbColor { Colors::white };
    bool enabled { true };
};

struct RadioOptions
{
    bool selected {};
    BoolChangedCallback onChanged;
    float size { 20.0f };
    Color activeColor { 42, 112, 246, 255 };
    Color borderColor { 179, 190, 207, 255 };
    Color fillColor { Colors::white };
    bool enabled { true };
};

struct TextBoxStyle
{
    EdgeInsets padding { EdgeInsets::symmetric(10.0f, 7.0f) };
    TextStyle textStyle { rgb(32, 36, 42), 14.0f };
    TextStyle placeholderStyle { rgb(128, 139, 155), 14.0f };
    BoxDecoration decoration {
        Colors::white,
        Border::all(rgb(205, 214, 226), 1.0f),
        6.0f,
    };
    BoxDecoration focusedDecoration {
        Colors::white,
        Border::all(rgb(112, 151, 226), 2.0f),
        6.0f,
    };
    Color cursorColor { 42, 112, 246, 255 };
    float cursorWidth { 2.0f };
    Color selectionColor { 42, 112, 246, 72 };
    Color focusLayerColor { 42, 112, 246, 14 };
};

struct TextBoxOptions
{
    // A changed value replaces the current text. Repeating the last value
    // allows a rebuild to preserve edits that have not been echoed by the caller.
    std::string value;
    std::string placeholder;
    std::function<void(const std::string&)> onChanged;
    float width { 220.0f };
    float height { 36.0f };
    DEUI_COMPAT_STYLE_API std::optional<EdgeInsets> padding;
    DEUI_COMPAT_STYLE_API std::optional<TextStyle> textStyle;
    DEUI_COMPAT_STYLE_API std::optional<TextStyle> placeholderStyle;
    DEUI_COMPAT_STYLE_API std::optional<BoxDecoration> decoration;
    DEUI_COMPAT_STYLE_API std::optional<BoxDecoration> focusedDecoration;
    DEUI_COMPAT_STYLE_API std::optional<Color> cursorColor;
    DEUI_COMPAT_STYLE_API std::optional<float> cursorWidth;
    DEUI_COMPAT_STYLE_API std::optional<Color> selectionColor;
    DEUI_COMPAT_STYLE_API std::optional<Color> focusLayerColor;
    std::optional<TextBoxStyle> style;
    bool enabled { true };
    bool readOnly {};
    // Plain Enter submits the current text while an editable box has focus.
    std::function<void(const std::string&)> onSubmitted;
    // Change the revision to replace local edits with value even if value is unchanged.
    std::size_t valueRevision {};
};

struct ThemeColorTokens
{
    Color primary { 42, 112, 246, 255 };
    Color primaryHover { 31, 95, 218, 255 };
    Color primaryPressed { 24, 78, 184, 255 };
    Color surface { Colors::white };
    Color surfaceMuted { 248, 250, 253, 255 };
    Color canvas { 244, 247, 251, 255 };
    Color border { 205, 214, 226, 255 };
    Color borderStrong { 112, 151, 226, 255 };
    Color text { 32, 36, 42, 255 };
    Color textMuted { 96, 108, 128, 255 };
    Color textDisabled { 154, 164, 179, 255 };
    Color success { 18, 163, 111, 255 };
    Color warning { 235, 139, 32, 255 };
    Color danger { 225, 83, 69, 255 };
};

struct ThemeTextTokens
{
    TextStyle caption { rgb(96, 108, 128), 12.0f };
    TextStyle body { rgb(32, 36, 42), 14.0f };
    TextStyle title { rgb(36, 41, 47), 16.0f };
    TextStyle heading { rgb(24, 28, 35), 20.0f };
};

struct ThemeRadiusTokens
{
    float small { 4.0f };
    float medium { 6.0f };
    float large { 8.0f };
    float pill { 999.0f };
};

struct ThemeSpacingTokens
{
    float xxs { 2.0f };
    float xs { 4.0f };
    float sm { 6.0f };
    float md { 8.0f };
    float lg { 12.0f };
    float xl { 16.0f };
    float xxl { 24.0f };
};

struct ThemeFocusTokens
{
    Color layerColor { 42, 112, 246, 18 };
    Color borderColor { 112, 151, 226, 255 };
    float borderWidth { 2.0f };
    float borderRadius { 6.0f };
};

struct ThemeComponentStyles
{
    ButtonStyle button {};
    TextBoxStyle textBox {};
    MenuStyle menu {};
    SelectStyle select {};
    DropdownStyle dropdown {};
    SplitterStyle splitter {};
    ProgressStyle progress {};
    SliderStyle slider {};
    ScrollbarStyle scrollbar {};
};

struct ThemeData
{
    Color scaffoldBackgroundColor { Colors::white };
    Color primaryColor { Colors::blue };
    TextStyle bodyTextStyle { rgb(32, 36, 42), 18.0f };
    TextStyle titleTextStyle { rgb(36, 41, 47), 15.0f };
    ThemeColorTokens colors {};
    ThemeTextTokens text {};
    ThemeRadiusTokens radius {};
    ThemeSpacingTokens spacing {};
    ThemeFocusTokens focus {};
    ThemeComponentStyles components {};
};

struct ThemeOptions
{
    ThemeData data {};
    WidgetObject child;
};

struct ScaffoldOptions
{
    WidgetObject appBar;
    WidgetObject body;
    std::optional<Color> backgroundColor;
};

struct ModalBarrierOptions
{
    Color color { 0, 0, 0, 0x66 };
    bool dismissible { true };
    VoidCallback onDismiss;
};

enum class AlertKind
{
    Info,
    Success,
    Warning,
    Error,
};

struct AlertDialogOptions
{
    AlertKind kind { AlertKind::Info };
    std::string title;
    std::string message;
    std::string buttonLabel { "OK" };
    VoidCallback onClose;
};

struct ConfirmDialogOptions
{
    std::string title;
    std::string message;
    std::string confirmLabel { "Confirm" };
    std::string cancelLabel { "Cancel" };
    VoidCallback onConfirm;
    VoidCallback onCancel;
    bool destructive {};
};

namespace detail
{
[[nodiscard]] inline ConfirmDialogOptions makeConfirmDialogOptions(
    std::string title,
    std::string message,
    VoidCallback onConfirm,
    ConfirmDialogLabels labels)
{
    return {
        .title = std::move(title),
        .message = std::move(message),
        .confirmLabel = std::move(labels.confirmLabel),
        .cancelLabel = std::move(labels.cancelLabel),
        .onConfirm = std::move(onConfirm),
        .onCancel = {},
    };
}
}

struct PromptDialogOptions
{
    std::string title;
    std::string message;
    std::string value;
    std::string placeholder;
    std::string confirmLabel { "Confirm" };
    std::string cancelLabel { "Cancel" };
    std::function<void(std::string)> onConfirm;
    VoidCallback onCancel;
};

struct AnimatedBuilderOptions
{
    double durationSeconds { 1.0 };
    Curve curve { Curve::Linear };
    bool autoStart { true };
    bool repeat { true };
    bool reverse {};
    AnimatedWidgetBuilder builder;
};

class Button final : public StatefulWidget
{
public:
    explicit Button(ButtonOptions options);
    DEUI_COMPAT_API Button(
        std::string label,
        VoidCallback onTap);
    DEUI_COMPAT_API Button(
        std::string label,
        VoidCallback onTap,
        ButtonStyle style);
    DEUI_COMPAT_API Button(
        WidgetBuilder contentBuilder,
        VoidCallback onTap);
    DEUI_COMPAT_API Button(
        WidgetBuilder contentBuilder,
        VoidCallback onTap,
        ButtonStyle style);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handlePointerEvent(const PointerEvent& event) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void beforePaintChildren(
        Canvas& canvas,
        const Size& size) override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    [[nodiscard]] BoxDecoration currentDecoration() const;
    [[nodiscard]] bool paintsFocusIndicator() const noexcept;
    [[nodiscard]] WidgetObject buildContent() const;

    std::string m_label;
    WidgetBuilder m_contentBuilder;
    VoidCallback m_onTap;
    ButtonStyle m_style;
    ButtonStyle m_effectiveStyle;
    bool m_hasCustomStyle {};
    bool m_enabled { true };
    std::optional<IconData> m_icon;
    Point m_pressPosition {};
    bool m_hovered {};
    bool m_pressed {};
    bool m_pressCancelled {};
};

class Tabs final : public Widget
{
public:
    explicit Tabs(TabsOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    [[nodiscard]] WidgetObject buildTab(std::size_t index) const;
    [[nodiscard]] ButtonStyle tabStyle(std::size_t index) const;
    [[nodiscard]] std::optional<std::size_t> firstEnabledIndex() const noexcept;
    [[nodiscard]] std::optional<std::size_t> lastEnabledIndex() const noexcept;
    [[nodiscard]] std::optional<std::size_t> nextEnabledIndex(
        int direction) const noexcept;
    void select(std::size_t index) const;

    std::vector<TabItem> m_items;
    std::size_t m_selectedIndex {};
    IndexChangedCallback m_onChanged;
    float m_itemWidth { 96.0f };
    float m_height { 34.0f };
    float m_gap { 4.0f };
    EdgeInsets m_padding { EdgeInsets::all(4.0f) };
};

class SegmentedControl final : public Widget
{
public:
    explicit SegmentedControl(SegmentedControlOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    [[nodiscard]] WidgetObject buildSegment(std::size_t index) const;
    [[nodiscard]] ButtonStyle segmentStyle(std::size_t index) const;
    [[nodiscard]] std::optional<std::size_t> firstEnabledIndex() const noexcept;
    [[nodiscard]] std::optional<std::size_t> lastEnabledIndex() const noexcept;
    [[nodiscard]] std::optional<std::size_t> nextEnabledIndex(
        int direction) const noexcept;
    void select(std::size_t index) const;

    std::vector<TabItem> m_items;
    std::size_t m_selectedIndex {};
    IndexChangedCallback m_onChanged;
    float m_itemWidth { 86.0f };
    float m_height { 32.0f };
    EdgeInsets m_padding { EdgeInsets::all(3.0f) };
};

class MenuList final : public StatefulWidget
{
public:
    explicit MenuList(MenuListOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;

private:
    [[nodiscard]] WidgetObject buildItem(std::size_t index);
    [[nodiscard]] ButtonStyle itemStyle(
        std::size_t index,
        bool disabled) const noexcept;

    [[nodiscard]] std::optional<std::size_t> firstEnabledIndex() const noexcept;
    [[nodiscard]] std::optional<std::size_t> lastEnabledIndex() const noexcept;
    [[nodiscard]] std::optional<std::size_t> nextEnabledIndex(
        int direction) const noexcept;
    void setActiveIndex(std::size_t index);
    bool moveActive(int direction);
    bool selectActive();

    std::vector<MenuItem> m_items;
    std::optional<std::size_t> m_selectedIndex;
    std::optional<std::size_t> m_activeIndex;
    IndexChangedCallback m_onSelected;
    float m_width { 180.0f };
    float m_itemHeight { 34.0f };
    MenuStyle m_style {};
    MenuStyle m_effectiveStyle {};
    bool m_hasCustomStyle {};
    bool m_autofocus { true };
};

class Select final : public StatefulWidget
{
public:
    explicit Select(SelectOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void beforePaintChildren(
        Canvas& canvas,
        const Size& size) override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    void onUnmount() noexcept override;
    [[nodiscard]] std::string selectedLabel() const;
    [[nodiscard]] ButtonStyle triggerStyle() const noexcept;
    [[nodiscard]] ButtonStyle itemStyle(
        std::size_t index,
        bool disabled) const noexcept;
    [[nodiscard]] WidgetObject buildTriggerContent() const;
    [[nodiscard]] WidgetObject buildMenu();
    [[nodiscard]] WidgetObject buildMenuItem(std::size_t index);
    [[nodiscard]] float menuHeight() const noexcept;
    void openMenu();
    void closeMenu(
        DialogResult result,
        bool restoreFocus = true);
    void select(std::size_t index);

    std::vector<MenuItem> m_items;
    std::size_t m_selectedIndex {};
    std::string m_placeholder;
    IndexChangedCallback m_onChanged;
    float m_width { 220.0f };
    float m_height { 38.0f };
    float m_itemHeight { 34.0f };
    float m_maxMenuHeight { 220.0f };
    SelectStyle m_style {};
    SelectStyle m_effectiveStyle {};
    MenuStyle m_menuStyle {};
    MenuStyle m_effectiveMenuStyle {};
    bool m_hasCustomStyle {};
    bool m_hasCustomMenuStyle {};
    bool m_enabled { true };
    bool m_restoreFocusVisible {};
    PopoverHandle m_menuHandle {};
};

class Dropdown final : public StatefulWidget
{
public:
    explicit Dropdown(DropdownOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void beforePaintChildren(
        Canvas& canvas,
        const Size& size) override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    void onUnmount() noexcept override;
    [[nodiscard]] ButtonStyle triggerStyle() const noexcept;
    [[nodiscard]] ButtonStyle itemStyle(bool disabled) const noexcept;
    [[nodiscard]] WidgetObject buildTriggerContent() const;
    [[nodiscard]] WidgetObject buildMenu();
    [[nodiscard]] WidgetObject buildMenuItem(std::size_t index);
    [[nodiscard]] float menuHeight() const noexcept;
    void openMenu();
    void closeMenu(
        DialogResult result,
        bool restoreFocus = true);
    void select(std::size_t index);

    std::string m_label;
    std::vector<MenuItem> m_items;
    IndexChangedCallback m_onSelected;
    float m_width { 140.0f };
    float m_menuWidth { 180.0f };
    float m_height { 38.0f };
    float m_itemHeight { 34.0f };
    float m_maxMenuHeight { 220.0f };
    DropdownStyle m_style {};
    DropdownStyle m_effectiveStyle {};
    MenuStyle m_menuStyle {};
    MenuStyle m_effectiveMenuStyle {};
    bool m_hasCustomStyle {};
    bool m_hasCustomMenuStyle {};
    bool m_enabled { true };
    bool m_restoreFocusVisible {};
    PopoverHandle m_menuHandle {};
};

class Checkbox final : public StatefulWidget
{
public:
    explicit Checkbox(CheckboxOptions options);
    template <typename Binding>
        requires std::is_same_v<std::remove_cvref_t<Binding>, ValueBinding<bool>>
    explicit Checkbox(Binding&& binding, CheckboxOptions options = {})
        : Checkbox(detail::withValueBinding(std::move(options), std::forward<Binding>(binding)))
    {
    }

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool handlePointerEvent(const PointerEvent& event) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    void toggle();

    bool m_value {};
    BoolChangedCallback m_onChanged;
    float m_size {};
    Color m_activeColor {};
    Color m_borderColor {};
    Color m_fillColor {};
    Color m_checkColor {};
    bool m_enabled {};
    bool m_hovered {};
    bool m_pressed {};
};

class Switch final : public StatefulWidget
{
public:
    explicit Switch(SwitchOptions options);
    template <typename Binding>
        requires std::is_same_v<std::remove_cvref_t<Binding>, ValueBinding<bool>>
    explicit Switch(Binding&& binding, SwitchOptions options = {})
        : Switch(detail::withValueBinding(std::move(options), std::forward<Binding>(binding)))
    {
    }

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool handlePointerEvent(const PointerEvent& event) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    void toggle();

    bool m_value {};
    BoolChangedCallback m_onChanged;
    float m_width {};
    float m_height {};
    Color m_activeTrackColor {};
    Color m_inactiveTrackColor {};
    Color m_thumbColor {};
    bool m_enabled {};
    bool m_hovered {};
    bool m_pressed {};
};

class Radio final : public StatefulWidget
{
public:
    explicit Radio(RadioOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool handlePointerEvent(const PointerEvent& event) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    void selectByInput();

    bool m_selected {};
    BoolChangedCallback m_onChanged;
    float m_size {};
    Color m_activeColor {};
    Color m_borderColor {};
    Color m_fillColor {};
    bool m_enabled {};
    bool m_hovered {};
    bool m_pressed {};
};

class AnimatedBuilder final : public StatefulWidget
{
public:
    explicit AnimatedBuilder(AnimatedBuilderOptions options);

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleFrameEvent(const FrameEvent& event) override;

private:
    void startIfNeeded();

    AnimationController m_controller;
    Curve m_curve { Curve::Linear };
    bool m_autoStart { true };
    bool m_repeat { true };
    bool m_reverse {};
    bool m_started {};
    AnimatedWidgetBuilder m_builder;
};

class Progress final : public Widget
{
public:
    explicit Progress(ProgressBarOptions options);

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;

private:
    [[nodiscard]] ProgressStyle effectiveStyle() const;

    float m_value {};
    float m_width {};
    float m_height {};
    std::optional<ProgressStyle> m_style;
    std::optional<Color> m_trackColor;
    std::optional<Color> m_fillColor;
    std::optional<float> m_borderRadius;
};

class Slider final : public StatefulWidget
{
public:
    explicit Slider(SliderOptions options);
    template <typename Binding>
        requires std::is_same_v<std::remove_cvref_t<Binding>, ValueBinding<float>>
    explicit Slider(Binding&& binding, SliderOptions options = {})
        : Slider(detail::withValueBinding(std::move(options), std::forward<Binding>(binding)))
    {
    }

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    bool handlePointerEvent(const PointerEvent& event) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    void afterPaintChildren(
        Canvas& canvas,
        const Size& size) override;

private:
    void updateValueForPoint(Point point);
    bool setValueFromKeyboard(float value);
    [[nodiscard]] SliderStyle effectiveStyle() const;

    float m_value {};
    FloatChangedCallback m_onChanged;
    float m_width {};
    float m_height {};
    std::optional<SliderStyle> m_style;
    std::optional<Color> m_trackColor;
    std::optional<Color> m_fillColor;
    std::optional<Color> m_thumbColor;
    bool m_dragging {};
};

class TextBox final : public StatefulWidget
{
public:
    explicit TextBox(TextBoxOptions options);
    template <typename Binding>
        requires std::is_same_v<std::remove_cvref_t<Binding>, ValueBinding<std::string>>
    explicit TextBox(Binding&& binding, TextBoxOptions options = {})
        : TextBox(detail::withValueBinding(std::move(options), std::forward<Binding>(binding)))
    {
    }

    void adoptStateFrom(const Widget& previous) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    [[nodiscard]] Size layoutChildren(
        const BoxConstraints& constraints,
        Canvas& canvas,
        const std::vector<Element*>& children,
        std::vector<Point>& childOffsets) const override;
    bool handlePointerEventCapture(const PointerEvent& event) override;
    bool handlePointerEvent(const PointerEvent& event) override;
    bool handleKeyEvent(const KeyEvent& event) override;
    bool handleFrameEvent(const FrameEvent& event) override;
    [[nodiscard]] bool focusable() const noexcept override;
    [[nodiscard]] std::optional<Rect> textInputCursorRect(
        const Size& size) const override;

private:
    [[nodiscard]] TextBoxStyle effectiveStyle() const;
    void updateTextMetrics(
        const BoxConstraints& constraints,
        Canvas& canvas) const;
    void invalidateTextMetrics() noexcept;
    void moveCursorTo(std::size_t index, bool extendSelection) noexcept;
    void clearSelection() noexcept;
    void selectAll() noexcept;
    [[nodiscard]] bool hasSelection() const noexcept;
    [[nodiscard]] std::size_t selectionStart() const noexcept;
    [[nodiscard]] std::size_t selectionEnd() const noexcept;
    [[nodiscard]] std::string selectedText() const;
    bool deleteSelection();
    void replaceSelection(std::string text);
    [[nodiscard]] std::string sanitizedSingleLineText(
        std::string text) const;
    bool copySelection() const;
    bool cutSelection();
    bool pasteClipboard();
    void restartCursorBlink();
    [[nodiscard]] bool pointerSelectionThresholdExceeded(
        const Point& point) const noexcept;
    void startComposition();
    void updateComposition(std::string text);
    void commitComposition(std::string text);
    void clearComposition() noexcept;
    [[nodiscard]] bool hasComposition() const noexcept;
    [[nodiscard]] std::string displayText() const;
    [[nodiscard]] std::size_t displayCursorIndex() const noexcept;
    [[nodiscard]] std::size_t displayCompositionStart() const noexcept;
    [[nodiscard]] std::size_t displayCompositionEnd() const noexcept;
    void notifyChanged() const;
    void insertCharacter(char32_t character);
    void erasePreviousCharacter();
    void eraseNextCharacter();
    void moveCursorLeft(bool extendSelection) noexcept;
    void moveCursorRight(bool extendSelection) noexcept;
    void updateCursorForPoint(const Point& point);
    [[nodiscard]] std::size_t cursorIndexForTextX(float x) const;
    [[nodiscard]] float measuredTextWidth(
        std::size_t endIndex) const;
    [[nodiscard]] float estimatedTextWidth(
        std::size_t endIndex) const;
    [[nodiscard]] float estimatedGlyphWidth(
        std::size_t index) const;

    std::string m_suppliedValue;
    std::string m_text;
    std::string m_placeholder;
    std::function<void(const std::string&)> m_onChanged;
    std::function<void(const std::string&)> m_onSubmitted;
    std::size_t m_valueRevision {};
    bool m_enabled { true };
    bool m_readOnly {};
    float m_width {};
    float m_height {};
    std::optional<TextBoxStyle> m_style;
    std::optional<EdgeInsets> m_padding;
    std::optional<TextStyle> m_textStyle;
    std::optional<TextStyle> m_placeholderStyle;
    std::optional<BoxDecoration> m_decoration;
    std::optional<BoxDecoration> m_focusedDecoration;
    std::optional<Color> m_cursorColor;
    std::optional<float> m_cursorWidth;
    std::optional<Color> m_selectionColor;
    std::optional<Color> m_focusLayerColor;
    std::size_t m_cursorIndex {};
    std::size_t m_selectionAnchorIndex {};
    std::string m_compositionText;
    std::size_t m_compositionReplaceStart {};
    std::size_t m_compositionReplaceEnd {};
    bool m_composing {};
    bool m_imeSessionActive {};
    bool m_discardImeComposition {};
    bool m_selectingByPointer {};
    bool m_pointerSelectionDragActive {};
    Point m_pointerSelectionStartPosition {};
    bool m_cursorVisible { true };
    bool m_cursorBlinkInitialized {};
    double m_cursorBlinkTimestamp {};
    mutable bool m_textMetricsValid {};
    mutable float m_measuredContentWidth {};
    mutable float m_measuredLineHeight {};
    mutable std::string m_measuredText;
    mutable std::vector<std::size_t> m_measuredCaretIndices;
    mutable std::vector<float> m_measuredCaretStops;
};

class Theme final : public Widget
{
public:
    explicit Theme(ThemeOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] const ThemeData* themeData() const noexcept override;

private:
    ThemeData m_data {};
    WidgetPtr m_child;
};

class Scaffold final : public Widget
{
public:
    explicit Scaffold(ScaffoldOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;

private:
    WidgetPtr m_appBar;
    WidgetPtr m_body;
    std::optional<Color> m_backgroundColor;
};

class ModalBarrier final : public Widget
{
public:
    explicit ModalBarrier(ModalBarrierOptions options);

    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    bool handlePointerEvent(const PointerEvent& event) override;

private:
    Color m_color { 0, 0, 0, 0x66 };
    bool m_dismissible { true };
    VoidCallback m_onDismiss;
    bool m_pressed {};
};

class MessageToast final : public StatefulWidget
{
public:
    MessageToast(
        MessageHandle handle,
        MessageOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleFrameEvent(const FrameEvent& event) override;

private:
    MessageHandle m_handle {};
    MessageOptions m_options;
    double m_elapsedSeconds {};
};

class Dialog final : public Widget
{
public:
    explicit Dialog(DialogOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    [[nodiscard]] Point childOffset(
        const Size& size,
        const Size& childSize) const override;
    bool handlePointerEvent(const PointerEvent& event) override;

private:
    WidgetPtr m_child;
    std::optional<float> m_width;
    std::optional<float> m_height;
    EdgeInsets m_padding {};
    BoxDecoration m_decoration {};
    Alignment m_alignment { Alignments::topLeft };
};

class AlertDialog final : public Widget
{
public:
    explicit AlertDialog(AlertDialogOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;

private:
    AlertKind m_kind { AlertKind::Info };
    std::string m_title;
    std::string m_message;
    std::string m_buttonLabel;
    VoidCallback m_onClose;
};

class ConfirmDialog final : public Widget
{
public:
    explicit ConfirmDialog(ConfirmDialogOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;

private:
    std::string m_title;
    std::string m_message;
    std::string m_confirmLabel;
    std::string m_cancelLabel;
    VoidCallback m_onConfirm;
    VoidCallback m_onCancel;
    bool m_destructive {};
};

class PromptDialog final : public StatefulWidget
{
public:
    explicit PromptDialog(PromptDialogOptions options);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    bool handleKeyEvent(const KeyEvent& event) override;

private:
    void confirm();
    void cancel();

    std::string m_title;
    std::string m_message;
    std::string m_value;
    std::string m_placeholder;
    std::string m_confirmLabel;
    std::string m_cancelLabel;
    std::function<void(std::string)> m_onConfirm;
    VoidCallback m_onCancel;
};

class TitleBar final : public Widget
{
public:
    explicit TitleBar(TitleBarOptions options);
    DEUI_COMPAT_API explicit TitleBar(std::string title);

    [[nodiscard]] WidgetObject build(
        BuildContext& context) override;
    [[nodiscard]] std::unique_ptr<RenderObject> createRenderObject()
        const override;
    [[nodiscard]] BoxConstraints childConstraints(
        const BoxConstraints& constraints) const override;
    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints,
        const Size& renderSize,
        const Size& childSize) const override;
    bool handlePointerEvent(const PointerEvent& event) override;

private:
    class Slot;

    std::string m_title;
    WidgetBuilder m_leading;
    WidgetBuilder m_trailing;
    std::optional<float> m_captionIconSize;
    std::optional<float> m_captionIconStrokeWidth;
    float m_height { 42.0f };
    BoxDecoration m_decoration {
        rgb(245, 247, 250),
        Border::all(rgb(218, 224, 232), 1.0f),
        0.0f,
    };
};

[[nodiscard]] WidgetObject Icon(
    IconOptions options);
[[nodiscard]] WidgetObject Icon(
    IconKind kind,
    float size = 16.0f,
    Color color = rgb(36, 41, 47),
    float strokeWidth = 1.6f);
[[nodiscard]] WidgetObject Icon(
    IconData icon,
    float size = 20.0f,
    Color color = rgb(32, 36, 42));
[[nodiscard]] WidgetObject IconButton(
    IconButtonOptions options);
[[nodiscard]] const ThemeData& themeOf(BuildContext& context);

// ---- Inline implementation ----
// ---- Widget.cpp ----


inline Path& Path::moveTo(Point point)
{
    m_commands.push_back({
        PathCommandKind::MoveTo,
        { point, {}, {} },
    });
    return *this;
}

inline Path& Path::lineTo(Point point)
{
    m_commands.push_back({
        PathCommandKind::LineTo,
        { point, {}, {} },
    });
    return *this;
}

inline Path& Path::cubicTo(Point control1, Point control2, Point end)
{
    m_commands.push_back({
        PathCommandKind::CubicTo,
        { control1, control2, end },
    });
    return *this;
}

inline Path& Path::quadraticTo(Point control, Point end)
{
    m_commands.push_back({
        PathCommandKind::QuadraticTo,
        { control, end, {} },
    });
    return *this;
}

inline Path& Path::close()
{
    m_commands.push_back({
        PathCommandKind::Close,
        {},
    });
    return *this;
}

inline bool Path::empty() const noexcept
{
    return m_commands.empty();
}

inline const std::vector<PathCommand>& Path::commands() const noexcept
{
    return m_commands;
}

namespace
{
[[nodiscard]] float deuiWidgetLarger(float first, float second) noexcept
{
    if (first > second)
    {
        return first;
    }
    return second;
}
}

inline BuildContext::BuildContext(Element& element) noexcept
    : m_element(&element)
{
}

inline Element& BuildContext::element() const noexcept
{
    return *m_element;
}

template <typename State, typename... Args>
inline State& BuildContext::state(Args&&... args) const
{
    auto& storage = m_element->m_state;
    if (!storage)
    {
        auto initial = std::make_unique<Element::StateValue<State>>(std::forward<Args>(args)...);
        State& value = initial->value;
        storage = std::move(initial);
        return value;
    }
    if (auto* stored = dynamic_cast<Element::StateValue<State>*>(storage.get()))
    {
        return stored->value;
    }
    throw std::logic_error("A widget must use the same BuildContext state type across rebuilds.");
}

inline const ThemeData* BuildContext::themeData() const noexcept
{
    if (m_element == nullptr)
    {
        return nullptr;
    }
    return m_element->themeData();
}

inline void BuildContext::markNeedsBuild() const
{
    m_element->markNeedsBuild();
}

inline Widget::Widget(Widget&&) noexcept
{
}

inline Widget::~Widget()
{
    invalidateMountToken();
}

inline WidgetObject::WidgetObject(std::nullptr_t) noexcept
{
}

inline WidgetObject::WidgetObject(WidgetPtr widget) noexcept
    : m_widget(std::move(widget))
{
}

inline WidgetObject::operator bool() const noexcept
{
    return m_widget != nullptr;
}

inline WidgetPtr WidgetObject::take() && noexcept
{
    return std::move(m_widget);
}

inline WidgetObject Widget::build(BuildContext&)
{
    return nullptr;
}

inline WidgetList Widget::buildChildren(BuildContext&)
{
    return {};
}

inline std::unique_ptr<RenderObject> Widget::createRenderObject() const
{
    return nullptr;
}

inline bool Widget::updateRenderObject(RenderObject&) const
{
    return false;
}

inline std::optional<std::size_t>
Widget::reconciliationId() const noexcept
{
    return std::nullopt;
}

inline std::optional<std::string_view>
Widget::reconciliationKey() const noexcept
{
    return std::nullopt;
}

inline const ThemeData* Widget::themeData() const noexcept
{
    return nullptr;
}

inline void Widget::adoptStateFrom(const Widget&)
{
}

inline void Widget::onUnmount() noexcept
{
}

inline detail::VirtualizedItem::VirtualizedItem(
    ListItemKey key,
    WidgetObject child)
    : m_key(std::move(key)),
      m_child(std::move(child).take())
{
}

inline WidgetObject detail::VirtualizedItem::build(BuildContext&)
{
    return std::move(m_child);
}

inline std::optional<std::size_t>
detail::VirtualizedItem::reconciliationId() const noexcept
{
    if (const auto* key = std::get_if<std::size_t>(&m_key))
    {
        return *key;
    }
    return std::nullopt;
}

inline std::optional<std::string_view>
detail::VirtualizedItem::reconciliationKey() const noexcept
{
    if (const auto* key = std::get_if<std::string>(&m_key))
    {
        return std::string_view(*key);
    }
    return std::nullopt;
}

inline Size Widget::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    Size result {};
    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        child->layout(childConstraints(constraints), canvas);
        const Size& childSize = child->size();
        result.width = deuiWidgetLarger(result.width, childSize.width);
        result.height = deuiWidgetLarger(result.height, childSize.height);
        childOffsets[index] = {};
    }

    return result;
}

inline BoxConstraints Widget::childConstraints(
    const BoxConstraints& constraints) const
{
    return constraints;
}

inline Size Widget::layoutSize(
    const BoxConstraints& constraints,
    const Size& renderSize,
    const Size& childSize) const
{
    if (renderSize.width > 0.0f || renderSize.height > 0.0f)
    {
        return constraints.constrain(renderSize);
    }
    return constraints.constrain(childSize);
}

inline Point Widget::childOffset(const Size&, const Size&) const
{
    return {};
}

inline std::pair<std::size_t, std::size_t> Widget::visibleChildRange(
    std::size_t childCount) const noexcept
{
    return { 0, childCount };
}

inline void Widget::beforePaintChildren(Canvas&, const Size&)
{
}

inline void Widget::afterPaintChildren(Canvas&, const Size&)
{
}

inline bool Widget::handlePointerEventCapture(const PointerEvent&)
{
    return false;
}

inline bool Widget::handlePointerEvent(const PointerEvent&)
{
    return false;
}

inline bool Widget::handleKeyEvent(const KeyEvent&)
{
    return false;
}

inline bool Widget::handleFrameEvent(const FrameEvent&)
{
    return false;
}

inline bool Widget::isRelayoutBoundary() const noexcept
{
    return false;
}

inline bool Widget::isRepaintBoundary() const noexcept
{
    return false;
}

inline bool Widget::focusable() const noexcept
{
    return false;
}

inline std::optional<Rect> Widget::textInputCursorRect(const Size&) const
{
    return std::nullopt;
}

inline void Widget::setState()
{
    if (m_element != nullptr)
    {
        m_element->markNeedsBuild();
    }
}

inline void Widget::markNeedsLayout()
{
    if (m_element != nullptr)
    {
        m_element->markNeedsLayout();
    }
}

inline void Widget::markNeedsPaint()
{
    if (m_element != nullptr)
    {
        m_element->markNeedsPaint();
    }
}

inline void Widget::requestFocus(bool focusVisible)
{
    if (m_element != nullptr)
    {
        m_element->requestFocus(focusVisible);
    }
}

inline void Widget::clearFocus() const
{
    if (m_element != nullptr)
    {
        m_element->clearFocus();
    }
}

inline void Widget::requestFrame()
{
    if (m_element != nullptr)
    {
        m_element->requestFrame();
    }
}

inline bool Widget::hasFocus() const
{
    return m_element != nullptr && m_element->hasFocus();
}

inline bool Widget::hasFocusVisible() const
{
    return m_element != nullptr && m_element->hasFocusVisible();
}

inline std::string Widget::clipboardText() const
{
    if (m_element != nullptr)
    {
        return m_element->clipboardText();
    }
    return {};
}

inline bool Widget::setClipboardText(const std::string& text) const
{
    return m_element != nullptr && m_element->setClipboardText(text);
}

inline void Widget::cancelImeComposition() const
{
    if (m_element != nullptr)
    {
        m_element->cancelImeComposition();
    }
}

inline void Widget::beginWindowDrag()
{
    if (m_element != nullptr)
    {
        m_element->beginWindowDrag();
    }
}

inline void Widget::minimizeWindow()
{
    if (m_element != nullptr)
    {
        m_element->minimizeWindow();
    }
}

inline void Widget::toggleMaximizeRestoreWindow()
{
    if (m_element != nullptr)
    {
        m_element->toggleMaximizeRestoreWindow();
    }
}

inline void Widget::closeWindow()
{
    if (m_element != nullptr)
    {
        m_element->closeWindow();
    }
}

inline DialogHandle Widget::showDialog(DialogOptions options)
{
    if (m_element != nullptr)
    {
        return m_element->showDialog(std::move(options));
    }
    return {};
}

inline DialogHandle Widget::showDialog(WidgetObject child)
{
    if (m_element != nullptr)
    {
        return m_element->showDialog(std::move(child));
    }
    return {};
}

inline DialogHandle Widget::showDialog(
    float width,
    WidgetObject child)
{
    if (m_element != nullptr)
    {
        return m_element->showDialog(
            width,
            std::move(child));
    }
    return {};
}

inline DialogHandle Widget::showAlert(AlertDialogOptions options)
{
    return showDialog(AlertDialog(std::move(options)));
}

inline DialogHandle Widget::showConfirm(ConfirmDialogOptions options)
{
    return showDialog(ConfirmDialog(std::move(options)));
}

inline DialogHandle Widget::showConfirm(
    std::string title,
    std::string message,
    VoidCallback onConfirm,
    ConfirmDialogLabels labels)
{
    return showConfirm(::detail::makeConfirmDialogOptions(
        std::move(title), std::move(message), std::move(onConfirm), std::move(labels)));
}

inline DialogHandle Widget::showPrompt(PromptDialogOptions options)
{
    return showDialog(PromptDialog(std::move(options)));
}

inline PopoverHandle Widget::showPopover(PopoverOptions options)
{
    if (m_element != nullptr)
    {
        return m_element->showPopover(std::move(options));
    }
    return {};
}

inline MessageHandle Widget::showMessage(MessageOptions options)
{
    if (m_element != nullptr)
    {
        return m_element->showMessage(std::move(options));
    }
    return {};
}

inline bool Widget::closeDialog(DialogHandle handle)
{
    if (m_element != nullptr)
    {
        return m_element->closeDialog(handle);
    }
    return false;
}

inline bool Widget::closeDialog(
    DialogHandle handle,
    DialogResult result)
{
    if (m_element != nullptr)
    {
        return m_element->closeDialog(handle, result);
    }
    return false;
}

inline bool Widget::closeDialog()
{
    if (m_element != nullptr)
    {
        return m_element->closeDialog();
    }
    return false;
}

inline bool Widget::closeDialog(DialogResult result)
{
    if (m_element != nullptr)
    {
        return m_element->closeDialog(result);
    }
    return false;
}

inline bool Widget::closePopover(PopoverHandle handle)
{
    if (m_element != nullptr)
    {
        return m_element->closePopover(handle);
    }
    return false;
}

inline bool Widget::closePopover(
    PopoverHandle handle,
    DialogResult result)
{
    if (m_element != nullptr)
    {
        return m_element->closePopover(handle, result);
    }
    return false;
}

inline bool Widget::closePopover()
{
    if (m_element != nullptr)
    {
        return m_element->closePopover();
    }
    return false;
}

inline bool Widget::closePopover(DialogResult result)
{
    if (m_element != nullptr)
    {
        return m_element->closePopover(result);
    }
    return false;
}

inline bool Widget::closeMessage(MessageHandle handle)
{
    if (m_element != nullptr)
    {
        return m_element->closeMessage(handle);
    }
    return false;
}

inline bool Widget::mounted() const noexcept
{
    return m_mountState != nullptr &&
        m_mountState->mounted.load(std::memory_order_acquire);
}

inline MountToken Widget::mountToken() const noexcept
{
    return MountToken(m_mountState);
}

inline std::optional<Rect> Widget::boundsInWindow() const noexcept
{
    if (m_element != nullptr)
    {
        return m_element->boundsInWindow();
    }
    return std::nullopt;
}

inline void Widget::bindElement(Element* element) noexcept
{
    if (element == nullptr)
    {
        if (m_mountState != nullptr)
        {
            m_mountState->cancelProgressTasks();
        }
        onUnmount();
        invalidateMountToken();
    }
    else
    {
        if (m_mountState == nullptr)
        {
            m_mountState = std::make_shared<MountState>();
        }
        m_mountState->mounted.store(true, std::memory_order_release);
    }
    m_element = element;
}

inline void Widget::invalidateMountToken() noexcept
{
    if (m_mountState != nullptr)
    {
        m_mountState->mounted.store(false, std::memory_order_release);
        m_mountState->cancelProgressTasks();
        m_mountState.reset();
    }
    m_submission.reset();
}

// ---- RenderObject.cpp ----


namespace
{
inline bool sameConstraints(
    const BoxConstraints& first,
    const BoxConstraints& second) noexcept
{
    return first.minWidth == second.minWidth &&
        first.maxWidth == second.maxWidth &&
        first.minHeight == second.minHeight &&
        first.maxHeight == second.maxHeight;
}
}

inline void RenderObject::layout(
    const BoxConstraints& constraints,
    Canvas& canvas)
{
    if (!m_needsLayout &&
        sameConstraints(m_constraints, constraints))
    {
        return;
    }

    m_needsLayout = true;
    m_constraints = constraints;
    m_size = constraints.constrain(performLayout(constraints, canvas));
    m_needsLayout = false;
    m_needsPaint = true;
}

inline void RenderObject::paint(Canvas& canvas)
{
    performPaint(canvas);
    m_needsPaint = false;
}

inline void RenderObject::markNeedsLayout() noexcept
{
    m_needsLayout = true;
    m_needsPaint = true;
}

inline void RenderObject::markNeedsPaint() noexcept
{
    m_needsPaint = true;
}

inline const Size& RenderObject::size() const noexcept
{
    return m_size;
}

inline const BoxConstraints& RenderObject::constraints() const noexcept
{
    return m_constraints;
}

inline bool RenderObject::needsLayout() const noexcept
{
    return m_needsLayout;
}

inline bool RenderObject::needsPaint() const noexcept
{
    return m_needsPaint;
}

inline Size RenderObject::performLayout(
    const BoxConstraints& constraints,
    Canvas&)
{
    return constraints.constrain({});
}

inline void RenderObject::performPaint(Canvas&)
{
}

// ---- Element.cpp ----



namespace
{
inline bool sameSize(const Size& first, const Size& second) noexcept
{
    return first.width == second.width &&
        first.height == second.height;
}

inline bool sameRect(const Rect& first, const Rect& second) noexcept
{
    return first.x == second.x &&
        first.y == second.y &&
        first.width == second.width &&
        first.height == second.height;
}

inline bool intersects(const Rect& first, const Rect& second) noexcept
{
    if (first.empty() || second.empty())
    {
        return false;
    }

    return first.x < second.x + second.width &&
        second.x < first.x + first.width &&
        first.y < second.y + second.height &&
        second.y < first.y + first.height;
}

inline bool intersects(
    const Rect& rect,
    const DirtyRegion& region) noexcept
{
    if (region.empty() || !intersects(rect, region.boundingRect()))
    {
        return false;
    }
    if (region.rects().size() == 1)
    {
        return true;
    }
    for (const Rect& dirtyRect : region.rects())
    {
        if (intersects(rect, dirtyRect))
        {
            return true;
        }
    }
    return false;
}

inline bool contains(const Size& size, const Point& point) noexcept
{
    return point.x >= 0.0f &&
        point.y >= 0.0f &&
        point.x <= size.width &&
        point.y <= size.height;
}

PointerEvent translatedEvent(
    const PointerEvent& event,
    const Point& offset) noexcept
{
    return {
        event.type,
        {
            event.position.x - offset.x,
            event.position.y - offset.y,
        },
        event.scrollDeltaY,
    };
}
}

inline Element::Element(
    Widget* widget,
    RepaintCallback repaintCallback,
    WindowActions windowActions,
    Element* parent)
    : m_widget(widget),
      m_parent(parent),
      m_repaintCallback(std::move(repaintCallback)),
      m_windowActions(std::move(windowActions))
{
    if (m_widget == nullptr)
    {
        throw std::invalid_argument("Element requires a Widget.");
    }

    m_widget->bindElement(this);
}

inline Element::Element(
    std::unique_ptr<Widget> widget,
    RepaintCallback repaintCallback,
    WindowActions windowActions,
    Element* parent)
    : m_ownedWidget(std::move(widget)),
      m_widget(m_ownedWidget.get()),
      m_parent(parent),
      m_repaintCallback(std::move(repaintCallback)),
      m_windowActions(std::move(windowActions))
{
    if (m_widget == nullptr)
    {
        throw std::invalid_argument("Element requires a Widget.");
    }

    m_widget->bindElement(this);
}

inline Element::~Element()
{
    m_destroying = true;
    m_focusLifetime.reset();
    if (m_windowActions.cancelLayout)
    {
        m_windowActions.cancelLayout(this);
    }
    if (m_windowActions.cancelFrame)
    {
        m_windowActions.cancelFrame(this);
    }

    if (m_windowActions.focusedElement &&
        m_windowActions.requestFocus &&
        m_windowActions.focusedElement() == this)
    {
        m_windowActions.requestFocus(nullptr, false);
    }

    if (m_widget != nullptr)
    {
        m_widget->bindElement(nullptr);
    }
    if (m_windowActions.invalidateCachedLayer)
    {
        m_windowActions.invalidateCachedLayer(this);
    }
}

inline void Element::rebuild()
{
    if (!m_needsBuild)
    {
        return;
    }

    BuildContext context(*this);
    if (m_renderObject == nullptr ||
        !m_widget->updateRenderObject(*m_renderObject))
    {
        m_renderObject = m_widget->createRenderObject();
    }

    WidgetList children = m_widget->buildChildren(context);
    if (m_widget->managesChildrenDuringLayout())
    {
        m_usesBuiltChildren = true;
        m_needsBuild = false;
        return;
    }
    m_usesBuiltChildren = !children.empty();
    if (children.empty())
    {
        WidgetObject child = m_widget->build(context);
        if (child)
        {
            children.push_back(std::move(child).take());
        }
    }

    setChildren(std::move(children));
    m_needsBuild = false;
}

inline void Element::layout(
    const BoxConstraints& constraints,
    Canvas& canvas)
{
    const bool constraintsChanged =
        !m_hasConstraints || !sameConstraints(m_constraints, constraints);
    if (!m_needsBuild && !m_needsLayout && !constraintsChanged)
    {
        return;
    }

    const bool wasNeedsBuild = m_needsBuild;
    const bool wasNeedsLayout = m_needsLayout || constraintsChanged;
    const Rect oldBounds = bounds();
    m_needsLayout = true;
    m_constraints = constraints;
    m_hasConstraints = true;

    rebuild();

    std::vector<Element*> children;
    if (!m_widget->managesChildrenDuringLayout())
    {
        children.reserve(m_children.size());
        for (const std::unique_ptr<Element>& child : m_children)
        {
            children.push_back(child.get());
        }
    }

    Size childSize = m_widget->layoutChildren(
        constraints,
        canvas,
        children,
        m_childOffsets);

    Size renderSize {};
    if (m_renderObject != nullptr)
    {
        m_renderObject->layout(constraints, canvas);
        renderSize = m_renderObject->size();
    }

    m_size = m_widget->layoutSize(
        constraints,
        renderSize,
        childSize);

    if (m_renderObject != nullptr &&
        !sameSize(m_renderObject->size(), m_size))
    {
        m_renderObject->layout(BoxConstraints::tight(m_size), canvas);
    }

    if (m_children.size() == 1 && !m_usesBuiltChildren)
    {
        if (m_childOffsets.empty())
        {
            m_childOffsets.push_back({});
        }
        m_childOffsets[0] = m_widget->childOffset(m_size, childSize);
    }

    for (std::size_t index = 0; index < m_children.size(); ++index)
    {
        Element* child = m_children[index].get();
        if (child == nullptr)
        {
            continue;
        }

        const Point offset = index < m_childOffsets.size()
            ? m_childOffsets[index]
            : Point {};
        child->setGlobalOffset({
            m_globalOffset.x + offset.x,
            m_globalOffset.y + offset.y,
        });
    }

    if (m_hasLayout &&
        (wasNeedsBuild || wasNeedsLayout) &&
        !sameRect(oldBounds, bounds()))
    {
        DirtyRegion region;
        region.add(oldBounds);
        region.add(bounds());
        requestRepaint(region);
    }
    m_hasLayout = true;
    m_needsLayout = false;

    if (m_widget != nullptr && hasFocus())
    {
        if (std::optional<Rect> cursorRect =
                m_widget->textInputCursorRect(m_size))
        {
            setTextInputCursorRect(*cursorRect);
        }
    }
}

inline void Element::layoutWithCachedConstraints(Canvas& canvas)
{
    if (m_hasConstraints)
    {
        layout(m_constraints, canvas);
    }
}

inline void Element::paint(Canvas& canvas)
{
    paint(canvas, DirtyRegion {});
}

inline void Element::paint(Canvas& canvas, const Rect& dirtyRect)
{
    DirtyRegion dirtyRegion;
    dirtyRegion.add(dirtyRect);
    paint(canvas, dirtyRegion);
}

inline void Element::paint(
    Canvas& canvas,
    const DirtyRegion& dirtyRegion)
{
    if (!dirtyRegion.empty() &&
        m_hasLayout &&
        !intersects(bounds(), dirtyRegion))
    {
        return;
    }

    const bool repaintBoundary =
        m_widget != nullptr &&
        m_widget->isRepaintBoundary() &&
        m_size.width > 0.0f &&
        m_size.height > 0.0f;
    if (repaintBoundary &&
        !m_repaintBoundaryDirty &&
        canvas.drawCachedLayer(this, m_size))
    {
        return;
    }

    const bool cachingBoundary = repaintBoundary &&
        canvas.beginCachedLayer(this, m_size);
    const DirtyRegion emptyDirtyRegion;
    const DirtyRegion& childDirtyRegion = cachingBoundary
        ? emptyDirtyRegion
        : dirtyRegion;

    if (m_renderObject != nullptr)
    {
        m_renderObject->paint(canvas);
    }

    if (m_widget != nullptr)
    {
        m_widget->beforePaintChildren(canvas, m_size);
    }

    const auto visibleRange = m_widget != nullptr
        ? m_widget->visibleChildRange(m_children.size())
        : std::pair<std::size_t, std::size_t> { 0, m_children.size() };
    const std::size_t firstVisible =
        visibleRange.first < m_children.size()
            ? visibleRange.first
            : m_children.size();
    const std::size_t lastVisible =
        visibleRange.second < m_children.size()
            ? visibleRange.second
            : m_children.size();
    for (std::size_t index = firstVisible;
         index < lastVisible;
         ++index)
    {
        Element* child = m_children[index].get();
        if (child == nullptr)
        {
            continue;
        }

        const Point offset = index < m_childOffsets.size()
            ? m_childOffsets[index]
            : Point {};
        canvas.save();
        canvas.translate(offset.x, offset.y);
        child->paint(canvas, childDirtyRegion);
        canvas.restore();
    }

    if (m_widget != nullptr)
    {
        m_widget->afterPaintChildren(canvas, m_size);
    }

    if (cachingBoundary)
    {
        canvas.endCachedLayer();
        m_repaintBoundaryDirty = false;
    }
}

inline bool Element::dispatchPointerEventCapture(const PointerEvent& event)
{
    if (m_widget != nullptr &&
        m_widget->handlePointerEventCapture(event))
    {
        return true;
    }

    for (std::size_t index = m_children.size(); index > 0; --index)
    {
        const std::size_t childIndex = index - 1;
        Element* child = m_children[childIndex].get();
        if (child == nullptr)
        {
            continue;
        }

        const Point offset = childIndex < m_childOffsets.size()
            ? m_childOffsets[childIndex]
            : Point {};
        if (child->dispatchPointerEventCapture(
                translatedEvent(event, offset)))
        {
            return true;
        }
    }

    return false;
}

inline bool Element::dispatchPointerEvent(const PointerEvent& event)
{
    if (m_widget != nullptr &&
        m_widget->handlePointerEventCapture(event))
    {
        return true;
    }

    const bool inside = contains(m_size, event.position);
    if (!inside)
    {
        bool handled {};
        if (event.type == PointerEventType::Move ||
            event.type == PointerEventType::Up ||
            event.type == PointerEventType::Leave)
        {
            for (std::size_t index = m_children.size(); index > 0; --index)
            {
                const std::size_t childIndex = index - 1;
                Element* child = m_children[childIndex].get();
                if (child == nullptr)
                {
                    continue;
                }

                const Point offset = childIndex < m_childOffsets.size()
                    ? m_childOffsets[childIndex]
                    : Point {};
                handled = child->dispatchPointerEventCapture(
                    translatedEvent(event, offset)) || handled;
            }
        }

        if ((event.type == PointerEventType::Move ||
                event.type == PointerEventType::Up) &&
            m_hovered)
        {
            clearHover(event);
        }
        return handled;
    }

    bool handled {};
    if (event.type == PointerEventType::Move && !m_hovered)
    {
        m_hovered = true;
        handled = m_widget != nullptr &&
            m_widget->handlePointerEvent({
                PointerEventType::Enter,
                event.position,
            });
    }

    for (std::size_t index = m_children.size(); index > 0; --index)
    {
        const std::size_t childIndex = index - 1;
        Element* child = m_children[childIndex].get();
        if (child == nullptr)
        {
            continue;
        }

        const Point offset = childIndex < m_childOffsets.size()
            ? m_childOffsets[childIndex]
            : Point {};
        const bool childHandled =
            child->dispatchPointerEvent(translatedEvent(event, offset));
        if (childHandled)
        {
            if (event.type != PointerEventType::Move)
            {
                return true;
            }
            handled = true;
        }
    }

    return handled ||
        (m_widget != nullptr &&
            m_widget->handlePointerEvent(event));
}

inline bool Element::dispatchKeyEvent(const KeyEvent& event)
{
    return dispatchKeyEventToTree(event, false);
}

inline bool Element::dispatchKeyEventToTree(
    const KeyEvent& event,
    bool shortcutsOnly)
{
    rebuild();
    if (m_widget != nullptr && (!shortcutsOnly || !focusable()) &&
        m_widget->handleKeyEvent(event))
    {
        return true;
    }

    for (std::size_t index = m_children.size(); index > 0; --index)
    {
        Element* child = m_children[index - 1].get();
        if (child != nullptr && child->dispatchKeyEventToTree(event, shortcutsOnly))
        {
            return true;
        }
    }

    return false;
}

inline bool Element::dispatchFrameEvent(const FrameEvent& event)
{
    return m_widget != nullptr &&
        m_widget->handleFrameEvent(event);
}

inline void Element::markNeedsBuild()
{
    m_needsBuild = true;
    propagateNeedsLayout();

    DirtyRegion region;
    if (m_hasLayout)
    {
        region.add(bounds());
    }
    requestRepaint(region);
}

inline void Element::markNeedsLayout()
{
    propagateNeedsLayout();

    DirtyRegion region;
    if (m_hasLayout)
    {
        region.add(bounds());
    }
    requestRepaint(region);
}

inline void Element::markNeedsPaint()
{
    if (m_renderObject != nullptr)
    {
        m_renderObject->markNeedsPaint();
    }

    DirtyRegion region;
    if (m_hasLayout)
    {
        region.add(bounds());
    }
    requestRepaint(region);
}

inline void Element::requestFocus(bool focusVisible)
{
    if (m_windowActions.requestFocus)
    {
        m_windowActions.requestFocus(this, focusVisible);
    }
}

inline void Element::clearFocus() const
{
    if (m_windowActions.requestFocus)
    {
        m_windowActions.requestFocus(nullptr, false);
    }
}

inline void Element::requestFrame()
{
    if (m_windowActions.requestFrame)
    {
        m_windowActions.requestFrame(this);
    }
}

inline bool Element::hasFocus() const
{
    return m_windowActions.focusedElement &&
        m_windowActions.focusedElement() == this;
}

inline bool Element::hasFocusVisible() const
{
    return hasFocus() &&
        m_windowActions.focusVisible &&
        m_windowActions.focusVisible();
}

inline bool Element::focusable() const noexcept
{
    return m_widget != nullptr && m_widget->focusable();
}

inline void Element::collectFocusableElements(
    std::vector<Element*>& elements)
{
    rebuild();

    if (focusable())
    {
        elements.push_back(this);
    }

    for (const std::unique_ptr<Element>& child : m_children)
    {
        if (child != nullptr)
        {
            child->collectFocusableElements(elements);
        }
    }
}

inline std::string Element::clipboardText() const
{
    if (m_windowActions.clipboardText)
    {
        return m_windowActions.clipboardText();
    }
    return {};
}

inline bool Element::setClipboardText(const std::string& text) const
{
    return m_windowActions.setClipboardText &&
        m_windowActions.setClipboardText(text);
}

inline void Element::setTextInputCursorRect(const Rect& rect) const
{
    if (m_windowActions.setTextInputCursorRect)
    {
        m_windowActions.setTextInputCursorRect({
            m_globalOffset.x + rect.x,
            m_globalOffset.y + rect.y,
            rect.width,
            rect.height,
        });
    }
}

inline void Element::cancelImeComposition()
{
    if (m_windowActions.cancelImeComposition)
    {
        m_windowActions.cancelImeComposition(this);
    }
}

inline void Element::beginWindowDrag() const
{
    if (m_windowActions.beginMoveDrag)
    {
        m_windowActions.beginMoveDrag();
    }
}

inline void Element::minimizeWindow() const
{
    if (m_windowActions.minimize)
    {
        m_windowActions.minimize();
    }
}

inline void Element::toggleMaximizeRestoreWindow() const
{
    if (m_windowActions.toggleMaximizeRestore)
    {
        m_windowActions.toggleMaximizeRestore();
    }
}

inline void Element::closeWindow() const
{
    if (m_windowActions.close)
    {
        m_windowActions.close();
    }
}

inline DialogHandle Element::showDialog(DialogOptions options) const
{
    if (m_windowActions.showDialog)
    {
        return m_windowActions.showDialog(std::move(options));
    }
    return {};
}

inline DialogHandle Element::showDialog(WidgetObject child) const
{
    DialogOptions options;
    options.child = std::move(child);
    return showDialog(std::move(options));
}

inline DialogHandle Element::showDialog(
    float width,
    WidgetObject child) const
{
    DialogOptions options;
    options.width = width;
    options.child = std::move(child);
    return showDialog(std::move(options));
}

inline PopoverHandle Element::showPopover(PopoverOptions options) const
{
    if (m_windowActions.showPopover)
    {
        return m_windowActions.showPopover(std::move(options));
    }
    return {};
}

inline MessageHandle Element::showMessage(MessageOptions options) const
{
    if (m_windowActions.showMessage)
    {
        return m_windowActions.showMessage(std::move(options));
    }
    return {};
}

inline bool Element::closeDialog(DialogHandle handle) const
{
    if (m_windowActions.closeDialog)
    {
        return m_windowActions.closeDialog(handle, DialogResult::Close);
    }
    return false;
}

inline bool Element::closeDialog(
    DialogHandle handle,
    DialogResult result) const
{
    if (m_windowActions.closeDialog)
    {
        return m_windowActions.closeDialog(handle, result);
    }
    return false;
}

inline bool Element::closeDialog() const
{
    if (m_windowActions.closeTopDialog)
    {
        return m_windowActions.closeTopDialog(DialogResult::Close);
    }
    return false;
}

inline bool Element::closeDialog(DialogResult result) const
{
    if (m_windowActions.closeTopDialog)
    {
        return m_windowActions.closeTopDialog(result);
    }
    return false;
}

inline bool Element::closePopover(PopoverHandle handle) const
{
    if (m_windowActions.closePopover)
    {
        return m_windowActions.closePopover(handle, DialogResult::Close);
    }
    return false;
}

inline bool Element::closePopover(
    PopoverHandle handle,
    DialogResult result) const
{
    if (m_windowActions.closePopover)
    {
        return m_windowActions.closePopover(handle, result);
    }
    return false;
}

inline bool Element::closePopover() const
{
    if (m_windowActions.closeTopPopover)
    {
        return m_windowActions.closeTopPopover(DialogResult::Close);
    }
    return false;
}

inline bool Element::closePopover(DialogResult result) const
{
    if (m_windowActions.closeTopPopover)
    {
        return m_windowActions.closeTopPopover(result);
    }
    return false;
}

inline bool Element::closeMessage(MessageHandle handle) const
{
    if (m_windowActions.closeMessage)
    {
        return m_windowActions.closeMessage(handle);
    }
    return false;
}

inline Widget* Element::widget() const noexcept
{
    return m_widget;
}

inline const Size& Element::size() const noexcept
{
    return m_size;
}

inline const ThemeData* Element::themeData() const noexcept
{
    if (m_widget != nullptr)
    {
        if (const ThemeData* theme = m_widget->themeData())
        {
            return theme;
        }
    }

    if (m_parent != nullptr)
    {
        return m_parent->themeData();
    }

    return nullptr;
}

inline bool Element::needsBuild() const noexcept
{
    return m_needsBuild;
}

inline bool Element::canUpdateWith(const Widget* widget) const noexcept
{
    if (m_widget == nullptr ||
        widget == nullptr ||
        typeid(*m_widget) != typeid(*widget))
    {
        return false;
    }

    const auto currentKey = m_widget->reconciliationKey();
    const auto nextKey = widget->reconciliationKey();
    if (currentKey || nextKey)
    {
        return currentKey == nextKey;
    }
    return m_widget->reconciliationId() == widget->reconciliationId();
}

inline bool Element::isRelayoutBoundary() const noexcept
{
    if (m_parent == nullptr)
    {
        return true;
    }
    if (m_widget != nullptr && m_widget->isRelayoutBoundary())
    {
        return true;
    }
    return m_hasConstraints &&
        m_constraints.minWidth == m_constraints.maxWidth &&
        m_constraints.minHeight == m_constraints.maxHeight;
}

inline void Element::propagateNeedsLayout() noexcept
{
    const bool alreadyNeeded = m_needsLayout;
    m_needsLayout = true;
    if (m_renderObject != nullptr)
    {
        m_renderObject->markNeedsLayout();
    }

    if (alreadyNeeded)
    {
        return;
    }

    if (isRelayoutBoundary())
    {
        if (m_windowActions.requestLayout)
        {
            m_windowActions.requestLayout(this);
        }
        return;
    }

    if (m_parent != nullptr)
    {
        m_parent->propagateNeedsLayout();
    }
}

inline void Element::updateWidget(WidgetPtr widget)
{
    if (widget == nullptr)
    {
        throw std::invalid_argument("Element::updateWidget requires a Widget.");
    }

    if (m_widget != nullptr)
    {
        widget->adoptStateFrom(*m_widget);
    }

    if (m_widget != nullptr)
    {
        m_widget->bindElement(nullptr);
    }

    m_ownedWidget = std::move(widget);
    m_widget = m_ownedWidget.get();
    m_widget->bindElement(this);
    m_needsBuild = true;
    m_repaintBoundaryDirty = true;
    propagateNeedsLayout();
}

inline std::optional<Rect> Element::boundsInWindow() const noexcept
{
    if (!m_hasLayout)
    {
        return std::nullopt;
    }
    return bounds();
}

inline void Element::setChildren(WidgetList widgets)
{
    std::vector<std::unique_ptr<Element>> oldChildren =
        std::move(m_children);
    m_children.clear();
    m_childOffsets.clear();

    m_children.reserve(widgets.size());
    for (std::size_t index = 0; index < widgets.size(); ++index)
    {
        WidgetPtr& widget = widgets[index];
        if (widget != nullptr)
        {
            std::size_t reusableIndex = oldChildren.size();
            if (index < oldChildren.size() &&
                oldChildren[index] != nullptr &&
                oldChildren[index]->canUpdateWith(widget.get()))
            {
                reusableIndex = index;
            }
            else if (widget->reconciliationId() || widget->reconciliationKey())
            {
                for (std::size_t oldIndex = 0;
                     oldIndex < oldChildren.size();
                     ++oldIndex)
                {
                    if (oldChildren[oldIndex] != nullptr &&
                        oldChildren[oldIndex]->canUpdateWith(widget.get()))
                    {
                        reusableIndex = oldIndex;
                        break;
                    }
                }
            }

            if (reusableIndex < oldChildren.size())
            {
                oldChildren[reusableIndex]->updateWidget(std::move(widget));
                m_children.push_back(std::move(oldChildren[reusableIndex]));
            }
            else
            {
                m_children.push_back(
                    std::make_unique<Element>(
                        std::move(widget),
                        m_repaintCallback,
                        m_windowActions,
                        this));
            }
        }
    }

    m_childOffsets.resize(m_children.size());
}

inline void Element::setGlobalOffset(Point offset) noexcept
{
    m_globalOffset = offset;

    for (std::size_t index = 0; index < m_children.size(); ++index)
    {
        Element* child = m_children[index].get();
        if (child == nullptr)
        {
            continue;
        }

        const Point childOffset = index < m_childOffsets.size()
            ? m_childOffsets[index]
            : Point {};
        child->setGlobalOffset({
            m_globalOffset.x + childOffset.x,
            m_globalOffset.y + childOffset.y,
        });
    }
}

inline Rect Element::bounds() const noexcept
{
    return {
        m_globalOffset.x,
        m_globalOffset.y,
        m_size.width,
        m_size.height,
    };
}

inline void Element::markRepaintBoundariesDirty() noexcept
{
    for (Element* element = this;
         element != nullptr;
         element = element->m_parent)
    {
        if (element->m_widget != nullptr &&
            element->m_widget->isRepaintBoundary())
        {
            element->m_repaintBoundaryDirty = true;
        }
    }
}

inline void Element::requestRepaint(const DirtyRegion& region)
{
    if (m_repaintCallback && !region.empty())
    {
        markRepaintBoundariesDirty();
        m_repaintCallback(region);
    }
}

inline void Element::clearHover(const PointerEvent& event)
{
    for (std::size_t index = 0; index < m_children.size(); ++index)
    {
        Element* child = m_children[index].get();
        if (child == nullptr)
        {
            continue;
        }

        const Point offset = index < m_childOffsets.size()
            ? m_childOffsets[index]
            : Point {};
        child->clearHover(translatedEvent(event, offset));
    }

    if (m_hovered && m_widget != nullptr)
    {
        m_widget->handlePointerEvent({
            PointerEventType::Leave,
            event.position,
        });
    }
    m_hovered = false;
}

[[nodiscard]] inline const ThemeData& defaultThemeData()
{
    static const ThemeData data {};
    return data;
}

inline const ThemeData& Widget::currentThemeData() const noexcept
{
    if (m_element != nullptr)
    {
        if (const ThemeData* data = m_element->themeData())
        {
            return *data;
        }
    }
    return defaultThemeData();
}

namespace DeUIDiagnosticDetail
{
inline std::mutex& mutex()
{
    static std::mutex value;
    return value;
}

inline DiagnosticHandler& handler()
{
    static DiagnosticHandler value;
    return value;
}

inline const char* levelName(DiagnosticLevel level) noexcept
{
    switch (level)
    {
    case DiagnosticLevel::Info:
        return "info";

    case DiagnosticLevel::Warning:
        return "warning";

    case DiagnosticLevel::Error:
        return "error";

    default:
        return "diagnostic";
    }
}
}

inline void setDiagnosticHandler(DiagnosticHandler handler)
{
    std::lock_guard<std::mutex> lock(DeUIDiagnosticDetail::mutex());
    DeUIDiagnosticDetail::handler() = std::move(handler);
}

inline void emitDiagnostic(
    DiagnosticLevel level,
    std::string category,
    std::string message) noexcept
{
    try
    {
        DiagnosticHandler handler;
        {
            std::lock_guard<std::mutex> lock(DeUIDiagnosticDetail::mutex());
            handler = DeUIDiagnosticDetail::handler();
        }
        if (handler)
        {
            handler(DiagnosticMessage { level, category, message });
            return;
        }
    }
    catch (...)
    {
    }

    std::fprintf(
        stderr,
        "Weft %s [%s]: %s\n",
        DeUIDiagnosticDetail::levelName(level),
        category.c_str(),
        message.c_str());
}

// ---- BasicWidgets.cpp ----



namespace
{
[[nodiscard]] float shrink(float value, float amount) noexcept
{
    if (value <= amount)
    {
        return 0.0f;
    }
    return value - amount;
}

[[nodiscard]] float centeredOffset(float size, float childSize) noexcept
{
    if (size <= childSize)
    {
        return 0.0f;
    }
    return (size - childSize) * 0.5f;
}

[[nodiscard]] float alignedOffset(
    float size,
    float childSize,
    float alignment) noexcept
{
    if (size <= childSize)
    {
        return 0.0f;
    }
    return (size - childSize) * (alignment + 1.0f) * 0.5f;
}

[[nodiscard]] float fillSize(float maxSize, float childSize) noexcept
{
    if (maxSize == (std::numeric_limits<float>::max)())
    {
        return childSize;
    }
    return maxSize;
}

[[nodiscard]] float larger(float first, float second) noexcept
{
    if (first > second)
    {
        return first;
    }
    return second;
}

[[nodiscard]] float smaller(float first, float second) noexcept
{
    if (first < second)
    {
        return first;
    }
    return second;
}

[[nodiscard]] bool isKeyDown(
    const KeyEvent& event,
    KeyCode key) noexcept
{
    return event.type == KeyEventType::Down && event.key == key;
}

[[nodiscard]] bool isActivationKey(const KeyEvent& event) noexcept
{
    return event.type == KeyEventType::Down &&
        (event.key == KeyCode::Enter || event.key == KeyCode::Space);
}

[[nodiscard]] float normalizedBorderRadius(
    const Rect& rect,
    float radius) noexcept
{
    if (radius <= 0.0f)
    {
        return 0.0f;
    }

    return smaller(radius, smaller(rect.width, rect.height) * 0.5f);
}

void appendRoundedRect(
    Path& path,
    const Rect& rect,
    float radius,
    bool clockwise)
{
    if (rect.empty())
    {
        return;
    }

    const float r = normalizedBorderRadius(rect, radius);
    const float left = rect.x;
    const float top = rect.y;
    const float right = rect.x + rect.width;
    const float bottom = rect.y + rect.height;

    if (r <= 0.0f)
    {
        if (clockwise)
        {
            path.moveTo({ left, top })
                .lineTo({ right, top })
                .lineTo({ right, bottom })
                .lineTo({ left, bottom })
                .close();
        }
        else
        {
            path.moveTo({ left, top })
                .lineTo({ left, bottom })
                .lineTo({ right, bottom })
                .lineTo({ right, top })
                .close();
        }
        return;
    }

    constexpr float kArc = 0.5522847498f;
    const float c = r * kArc;

    if (clockwise)
    {
        path.moveTo({ left + r, top })
            .lineTo({ right - r, top })
            .cubicTo(
                { right - r + c, top },
                { right, top + r - c },
                { right, top + r })
            .lineTo({ right, bottom - r })
            .cubicTo(
                { right, bottom - r + c },
                { right - r + c, bottom },
                { right - r, bottom })
            .lineTo({ left + r, bottom })
            .cubicTo(
                { left + r - c, bottom },
                { left, bottom - r + c },
                { left, bottom - r })
            .lineTo({ left, top + r })
            .cubicTo(
                { left, top + r - c },
                { left + r - c, top },
                { left + r, top })
            .close();
        return;
    }

    path.moveTo({ left + r, top })
        .cubicTo(
            { left + r - c, top },
            { left, top + r - c },
            { left, top + r })
        .lineTo({ left, bottom - r })
        .cubicTo(
            { left, bottom - r + c },
            { left + r - c, bottom },
            { left + r, bottom })
        .lineTo({ right - r, bottom })
        .cubicTo(
            { right - r + c, bottom },
            { right, bottom - r + c },
            { right, bottom - r })
        .lineTo({ right, top + r })
        .cubicTo(
            { right, top + r - c },
            { right - r + c, top },
            { right - r, top })
        .lineTo({ left + r, top })
        .close();
}

void paintRoundedBorder(
    Canvas& canvas,
    const Rect& rect,
    float radius,
    Color color,
    float width)
{
    if (rect.empty() || color.alpha == 0 || width <= 0.0f)
    {
        return;
    }

    Path path;
    appendRoundedRect(path, rect, radius, true);

    const float inset = smaller(width, smaller(rect.width, rect.height) * 0.5f);
    const Rect innerRect {
        rect.x + inset,
        rect.y + inset,
        shrink(rect.width, inset * 2.0f),
        shrink(rect.height, inset * 2.0f),
    };
    if (!innerRect.empty())
    {
        appendRoundedRect(
            path,
            innerRect,
            shrink(radius, inset),
            false);
    }

    canvas.fillPath(path, { color });
}

void paintBoxDecoration(
    Canvas& canvas,
    const Rect& rect,
    const BoxDecoration& decoration)
{
    if (rect.empty())
    {
        return;
    }

    if (decoration.color.alpha > 0)
    {
        canvas.fillRoundedRect(
            rect,
            decoration.borderRadius,
            { decoration.color });
    }

    if (decoration.gradient)
    {
        canvas.fillLinearGradient(rect, *decoration.gradient, decoration.borderRadius);
    }

    if (decoration.border.visible())
    {
        paintRoundedBorder(
            canvas,
            rect,
            decoration.borderRadius,
            decoration.border.side.color,
            decoration.border.side.width);
    }
}

void paintFocusIndicator(
    Canvas& canvas,
    const Rect& rect,
    float radius,
    const ThemeFocusTokens& focus)
{
    if (rect.empty())
    {
        return;
    }

    if (focus.layerColor.alpha > 0)
    {
        canvas.fillRoundedRect(rect, radius, { focus.layerColor });
    }

    paintRoundedBorder(
        canvas,
        rect,
        radius,
        focus.borderColor,
        focus.borderWidth);
}

[[nodiscard]] std::string utf8FromCodepoint(std::uint32_t codepoint)
{
    std::string result;
    if (codepoint <= 0x7F)
    {
        result.push_back(static_cast<char>(codepoint));
    }
    else if (codepoint <= 0x7FF)
    {
        result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else if (codepoint <= 0xFFFF)
    {
        result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        result.push_back(static_cast<char>(
            0x80 | ((codepoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    else if (codepoint <= 0x10FFFF)
    {
        result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        result.push_back(static_cast<char>(
            0x80 | ((codepoint >> 12) & 0x3F)));
        result.push_back(static_cast<char>(
            0x80 | ((codepoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return result;
}

inline void warnResourceLoadFailureOnce(
    const char* resourceKind,
    const std::string& resource,
    const char* reason)
{
    static std::mutex mutex;
    static std::vector<std::string> warnedResources;

    const std::string key =
        std::string(resourceKind == nullptr ? "resource" : resourceKind) +
        ":" + resource + ":" + (reason == nullptr ? "" : reason);
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (const std::string& warnedResource : warnedResources)
        {
            if (warnedResource == key)
            {
                return;
            }
        }
        warnedResources.push_back(key);
    }

    emitDiagnostic(
        DiagnosticLevel::Warning,
        "resource",
        std::string(resourceKind == nullptr ? "resource" : resourceKind) +
            " '" + resource + "' failed to load" +
            (reason == nullptr || reason[0] == '\0'
                ? "."
                : std::string(": ") + reason + "."));
}

inline void warnMissingFontFamilyOnce(
    const std::string& fontFamily,
    const char* iconName)
{
    static std::vector<std::string> warnedFamilies;
    for (const std::string& warnedFamily : warnedFamilies)
    {
        if (warnedFamily == fontFamily)
        {
            return;
        }
    }

    warnedFamilies.push_back(fontFamily);
    emitDiagnostic(
        DiagnosticLevel::Warning,
        "font",
        "font family '" + fontFamily + "' is not registered. "
        "Call app.useMaterialSymbols({ .fontPaths = { ... } }) "
        "before app.run() when using Material Symbols icons such as '" +
            std::string(iconName == nullptr ? "" : iconName) + "'.");
}

[[nodiscard]] float animationClampProgress(float value) noexcept
{
    if (value < 0.0f)
    {
        return 0.0f;
    }
    if (value > 1.0f)
    {
        return 1.0f;
    }
    return value;
}

[[nodiscard]] bool pointInRect(
    const Rect& rect,
    const Point& point) noexcept
{
    return point.x >= rect.x &&
        point.y >= rect.y &&
        point.x <= rect.x + rect.width &&
        point.y <= rect.y + rect.height;
}

[[nodiscard]] bool isUnbounded(float value) noexcept
{
    return value == (std::numeric_limits<float>::max)();
}

[[nodiscard]] bool shouldStretch(
    CrossAxisAlignment alignment,
    const BoxConstraints& constraints) noexcept
{
    return alignment == CrossAxisAlignment::Stretch &&
        !isUnbounded(constraints.maxWidth);
}

[[nodiscard]] BoxConstraints columnChildConstraints(
    const BoxConstraints& constraints,
    CrossAxisAlignment alignment,
    float minHeight,
    float maxHeight) noexcept
{
    if (shouldStretch(alignment, constraints))
    {
        return {
            constraints.maxWidth,
            constraints.maxWidth,
            minHeight,
            maxHeight,
        };
    }

    return {
        0.0f,
        constraints.maxWidth,
        minHeight,
        maxHeight,
    };
}

[[nodiscard]] float columnChildX(
    float width,
    float childWidth,
    CrossAxisAlignment alignment) noexcept
{
    switch (alignment)
    {
    case CrossAxisAlignment::Start:
    case CrossAxisAlignment::Stretch:
        return 0.0f;

    case CrossAxisAlignment::End:
        return shrink(width, childWidth);

    case CrossAxisAlignment::Center:
    default:
        return centeredOffset(width, childWidth);
    }
}

[[nodiscard]] int validFlex(int flex) noexcept
{
    if (flex < 1)
    {
        return 1;
    }
    return flex;
}

[[nodiscard]] BoxDecoration decorationFromOptions(
    const ContainerOptions& options);

[[nodiscard]] int flexOf(const Element* child) noexcept
{
    if (child == nullptr || child->widget() == nullptr)
    {
        return 0;
    }

    if (const auto* expanded =
        dynamic_cast<const Expanded*>(child->widget()))
    {
        return expanded->flex();
    }

    if (const auto* spacer =
        dynamic_cast<const Spacer*>(child->widget()))
    {
        return spacer->flex();
    }

    return 0;
}

[[nodiscard]] const Positioned* positionedOf(const Element* child) noexcept
{
    if (child == nullptr || child->widget() == nullptr)
    {
        return nullptr;
    }

    return dynamic_cast<const Positioned*>(child->widget());
}

[[nodiscard]] BoxConstraints positionedLooseConstraints(
    const Positioned& positioned,
    const BoxConstraints& constraints) noexcept
{
    const float maxWidth = positioned.width().value_or(constraints.maxWidth);
    const float maxHeight = positioned.height().value_or(constraints.maxHeight);
    return {
        positioned.width().value_or(0.0f),
        maxWidth,
        positioned.height().value_or(0.0f),
        maxHeight,
    };
}

[[nodiscard]] BoxConstraints positionedConstraints(
    const Positioned& positioned,
    const Size& stackSize) noexcept
{
    const std::optional<float>& left = positioned.left();
    const std::optional<float>& right = positioned.right();
    const std::optional<float>& top = positioned.top();
    const std::optional<float>& bottom = positioned.bottom();

    const std::optional<float> width = left.has_value() && right.has_value()
        ? std::optional<float>(shrink(stackSize.width, *left + *right))
        : positioned.width();
    const std::optional<float> height = top.has_value() && bottom.has_value()
        ? std::optional<float>(shrink(stackSize.height, *top + *bottom))
        : positioned.height();

    return {
        width.value_or(0.0f),
        width.value_or(stackSize.width),
        height.value_or(0.0f),
        height.value_or(stackSize.height),
    };
}

[[nodiscard]] float positionedX(
    const Positioned* positioned,
    float stackWidth,
    float childWidth,
    Alignment alignment) noexcept
{
    if (positioned == nullptr)
    {
        return alignedOffset(stackWidth, childWidth, alignment.x);
    }
    if (positioned->left().has_value())
    {
        return *positioned->left();
    }
    if (positioned->right().has_value())
    {
        return shrink(stackWidth, childWidth + *positioned->right());
    }
    return alignedOffset(stackWidth, childWidth, alignment.x);
}

[[nodiscard]] float positionedY(
    const Positioned* positioned,
    float stackHeight,
    float childHeight,
    Alignment alignment) noexcept
{
    if (positioned == nullptr)
    {
        return alignedOffset(stackHeight, childHeight, alignment.y);
    }
    if (positioned->top().has_value())
    {
        return *positioned->top();
    }
    if (positioned->bottom().has_value())
    {
        return shrink(stackHeight, childHeight + *positioned->bottom());
    }
    return alignedOffset(stackHeight, childHeight, alignment.y);
}

[[nodiscard]] Size rowSize(
    const BoxConstraints& constraints,
    const Size& contentSize,
    MainAxisSize mainAxisSize) noexcept
{
    return constraints.constrain({
        mainAxisSize == MainAxisSize::Max
            ? fillSize(constraints.maxWidth, contentSize.width)
            : contentSize.width,
        contentSize.height,
    });
}

[[nodiscard]] Size columnSize(
    const BoxConstraints& constraints,
    const Size& contentSize,
    MainAxisSize mainAxisSize) noexcept
{
    return constraints.constrain({
        contentSize.width,
        mainAxisSize == MainAxisSize::Max
            ? fillSize(constraints.maxHeight, contentSize.height)
            : contentSize.height,
    });
}

[[nodiscard]] Size gridSize(
    const BoxConstraints& constraints,
    const Size& contentSize) noexcept
{
    return constraints.constrain({
        fillSize(constraints.maxWidth, contentSize.width),
        contentSize.height,
    });
}

[[nodiscard]] Size wrapSize(
    const BoxConstraints& constraints,
    const Size& contentSize) noexcept
{
    return constraints.constrain({
        fillSize(constraints.maxWidth, contentSize.width),
        contentSize.height,
    });
}

[[nodiscard]] float clampedOpacity(float opacity) noexcept
{
    if (opacity <= 0.0f)
    {
        return 0.0f;
    }
    if (opacity >= 1.0f)
    {
        return 1.0f;
    }
    return opacity;
}

[[nodiscard]] bool validImageSize(Size size) noexcept
{
    return size.width > 0.0f && size.height > 0.0f;
}

[[nodiscard]] Size fittedImageLayoutSize(
    const BoxConstraints& constraints,
    Size intrinsicSize,
    const std::optional<float>& width,
    const std::optional<float>& height) noexcept
{
    if (width.has_value() && height.has_value())
    {
        return constraints.constrain({ *width, *height });
    }

    if (width.has_value())
    {
        const float resolvedHeight = validImageSize(intrinsicSize)
            ? *width * intrinsicSize.height / intrinsicSize.width
            : 0.0f;
        return constraints.constrain({ *width, resolvedHeight });
    }

    if (height.has_value())
    {
        const float resolvedWidth = validImageSize(intrinsicSize)
            ? *height * intrinsicSize.width / intrinsicSize.height
            : 0.0f;
        return constraints.constrain({ resolvedWidth, *height });
    }

    return constraints.constrain(intrinsicSize);
}

[[nodiscard]] Size fittedImagePaintSize(
    Size imageSize,
    Size outputSize,
    BoxFit fit) noexcept
{
    if (!validImageSize(imageSize) || outputSize.width <= 0.0f ||
        outputSize.height <= 0.0f)
    {
        return {};
    }

    if (fit == BoxFit::Fill)
    {
        return outputSize;
    }

    if (fit == BoxFit::None)
    {
        return imageSize;
    }

    const float scaleX = outputSize.width / imageSize.width;
    const float scaleY = outputSize.height / imageSize.height;
    float scale = fit == BoxFit::Cover
        ? larger(scaleX, scaleY)
        : smaller(scaleX, scaleY);
    if (fit == BoxFit::ScaleDown)
    {
        scale = smaller(1.0f, scale);
    }

    return {
        imageSize.width * scale,
        imageSize.height * scale,
    };
}

[[nodiscard]] Rect alignedRect(
    Size containerSize,
    Size contentSize,
    Alignment alignment) noexcept
{
    return {
        alignedOffset(containerSize.width, contentSize.width, alignment.x),
        alignedOffset(containerSize.height, contentSize.height, alignment.y),
        contentSize.width,
        contentSize.height,
    };
}

[[nodiscard]] Size deflatedSize(Size size, EdgeInsets padding) noexcept
{
    return {
        shrink(size.width, padding.horizontal()),
        shrink(size.height, padding.vertical()),
    };
}

[[nodiscard]] ButtonStyle titleBarButtonStyle(
    Color normal,
    Color hover,
    Color pressed,
    Color textColor) noexcept
{
    const Border border {};
    return {
        46.0f,
        41.0f,
        EdgeInsets::all(0.0f),
        BoxDecoration { normal, border, 0.0f },
        BoxDecoration { hover, border, 0.0f },
        BoxDecoration { pressed, border, 0.0f },
        TextStyle { textColor, 16.0f },
        false,
        false,
    };
}

[[nodiscard]] ButtonStyle dialogPrimaryButtonStyle(
    float width,
    Color normal,
    Color hover,
    Color pressed,
    Color textColor = Colors::white) noexcept
{
    return {
        width,
        36.0f,
        EdgeInsets::symmetric(14.0f, 8.0f),
        BoxDecoration { normal, Border::all(normal, 1.0f), 6.0f },
        BoxDecoration { hover, Border::all(hover, 1.0f), 6.0f },
        BoxDecoration { pressed, Border::all(pressed, 1.0f), 6.0f },
        TextStyle { textColor, 14.0f },
    };
}

[[nodiscard]] ButtonStyle dialogSecondaryButtonStyle(float width) noexcept
{
    return {
        width,
        36.0f,
        EdgeInsets::symmetric(14.0f, 8.0f),
        BoxDecoration {
            Colors::white,
            Border::all(rgb(205, 214, 226), 1.0f),
            6.0f,
        },
        BoxDecoration {
            rgb(248, 251, 255),
            Border::all(rgb(190, 202, 220), 1.0f),
            6.0f,
        },
        BoxDecoration {
            rgb(236, 242, 250),
            Border::all(rgb(179, 192, 210), 1.0f),
            6.0f,
        },
        TextStyle { rgb(42, 52, 68), 14.0f },
    };
}

[[nodiscard]] Color alertAccentColor(AlertKind kind) noexcept
{
    switch (kind)
    {
    case AlertKind::Success:
        return rgb(18, 164, 92);
    case AlertKind::Warning:
        return rgb(238, 135, 40);
    case AlertKind::Error:
        return rgb(221, 62, 62);
    case AlertKind::Info:
    default:
        return rgb(42, 112, 246);
    }
}

[[nodiscard]] bool sameRenderColor(
    const Color& first,
    const Color& second) noexcept
{
    return first.red == second.red &&
        first.green == second.green &&
        first.blue == second.blue &&
        first.alpha == second.alpha;
}

[[nodiscard]] bool sameRenderGradient(
    const std::optional<LinearGradient>& first,
    const std::optional<LinearGradient>& second) noexcept
{
    if (!first || !second)
    {
        return first.has_value() == second.has_value();
    }

    return first->start.x == second->start.x && first->start.y == second->start.y &&
        first->end.x == second->end.x && first->end.y == second->end.y &&
        std::equal(first->stops.begin(), first->stops.end(),
            second->stops.begin(), second->stops.end(),
            [](const GradientStop& a, const GradientStop& b) {
                return a.position == b.position && sameRenderColor(a.color, b.color);
            });
}

[[nodiscard]] bool sameRenderDecoration(
    const BoxDecoration& first,
    const BoxDecoration& second) noexcept
{
    return sameRenderColor(first.color, second.color) &&
        sameRenderColor(
            first.border.side.color,
            second.border.side.color) &&
        first.border.side.width == second.border.side.width &&
        first.borderRadius == second.borderRadius &&
        sameRenderGradient(first.gradient, second.gradient);
}

[[nodiscard]] bool sameRenderTextStyle(
    const TextStyle& first,
    const TextStyle& second) noexcept
{
    return sameRenderColor(first.color, second.color) &&
        first.fontSize == second.fontSize &&
        first.fontFamily == second.fontFamily &&
        first.fontWeight == second.fontWeight;
}

[[nodiscard]] bool sameRenderAlignment(
    const Alignment& first,
    const Alignment& second) noexcept
{
    return first.x == second.x && first.y == second.y;
}

class RenderDecoratedBox final : public RenderObject
{
public:
    explicit RenderDecoratedBox(BoxDecoration decoration)
        : m_decoration(std::move(decoration))
    {
    }

    void update(BoxDecoration decoration)
    {
        if (sameRenderDecoration(m_decoration, decoration))
        {
            return;
        }
        m_decoration = std::move(decoration);
        markNeedsPaint();
    }

protected:
    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const Rect rect { 0.0f, 0.0f, paintSize.width, paintSize.height };
        paintBoxDecoration(canvas, rect, m_decoration);
    }

private:
    BoxDecoration m_decoration {};
};

class RenderCustomPaint final : public RenderObject
{
public:
    explicit RenderCustomPaint(PaintCallback painter)
        : m_painter(std::move(painter))
    {
    }

    void update(PaintCallback painter)
    {
        m_painter = std::move(painter);
        markNeedsPaint();
    }

protected:
    void performPaint(Canvas& canvas) override
    {
        if (m_painter)
        {
            m_painter(canvas, size());
        }
    }

private:
    PaintCallback m_painter;
};

class RenderImage final : public RenderObject
{
public:
    RenderImage(
        std::string path,
        std::optional<float> width,
        std::optional<float> height,
        BoxFit fit,
        Alignment alignment,
        float opacity)
        : m_path(std::move(path)),
          m_width(width),
          m_height(height),
          m_fit(fit),
          m_alignment(alignment),
          m_opacity(clampedOpacity(opacity))
    {
    }

    void update(
        std::string path,
        std::optional<float> width,
        std::optional<float> height,
        BoxFit fit,
        Alignment alignment,
        float opacity)
    {
        const bool layoutChanged =
            m_path != path || m_width != width || m_height != height;
        const float nextOpacity = clampedOpacity(opacity);
        const bool paintChanged = layoutChanged ||
            m_fit != fit ||
            !sameRenderAlignment(m_alignment, alignment) ||
            m_opacity != nextOpacity;

        m_path = std::move(path);
        m_width = width;
        m_height = height;
        m_fit = fit;
        m_alignment = alignment;
        m_opacity = nextOpacity;

        if (layoutChanged)
        {
            markNeedsLayout();
        }
        else if (paintChanged)
        {
            markNeedsPaint();
        }
    }

protected:
    [[nodiscard]] Size performLayout(
        const BoxConstraints& constraints,
        Canvas& canvas) override
    {
        return fittedImageLayoutSize(
            constraints,
            canvas.imageSize(m_path),
            m_width,
            m_height);
    }

    void performPaint(Canvas& canvas) override
    {
        if (m_opacity <= 0.0f)
        {
            return;
        }

        const Size intrinsicSize = canvas.imageSize(m_path);
        if (!validImageSize(intrinsicSize))
        {
            return;
        }

        const Size destinationSize =
            fittedImagePaintSize(intrinsicSize, size(), m_fit);
        if (!validImageSize(destinationSize))
        {
            return;
        }

        const Rect destination =
            alignedRect(size(), destinationSize, m_alignment);
        canvas.pushClipRect({ 0.0f, 0.0f, size().width, size().height });
        canvas.drawImage(
            m_path,
            { 0.0f, 0.0f, intrinsicSize.width, intrinsicSize.height },
            destination,
            m_opacity);
        canvas.popClip();
    }

private:
    std::string m_path;
    std::optional<float> m_width;
    std::optional<float> m_height;
    BoxFit m_fit { BoxFit::Contain };
    Alignment m_alignment { Alignments::center };
    float m_opacity { 1.0f };
};

class RenderIcon final : public RenderObject
{
public:
    RenderIcon(
        IconKind kind,
        Color color,
        float strokeWidth)
        : m_kind(kind),
          m_color(color),
          m_strokeWidth(strokeWidth)
    {
    }

    void update(IconKind kind, Color color, float strokeWidth)
    {
        if (m_kind == kind &&
            sameRenderColor(m_color, color) &&
            m_strokeWidth == strokeWidth)
        {
            return;
        }

        m_kind = kind;
        m_color = color;
        m_strokeWidth = strokeWidth;
        markNeedsPaint();
    }

protected:
    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const float iconSize = smaller(paintSize.width, paintSize.height);
        if (iconSize <= 0.0f)
        {
            return;
        }

        const float offsetX = (paintSize.width - iconSize) * 0.5f;
        const float offsetY = (paintSize.height - iconSize) * 0.5f;
        const float padding = iconSize * 0.22f;
        const float left = offsetX + padding;
        const float top = offsetY + padding;
        const float right = offsetX + iconSize - padding;
        const float bottom = offsetY + iconSize - padding;
        const Paint paint { m_color, m_strokeWidth };

        switch (m_kind)
        {
        case IconKind::Minimize:
            canvas.drawLine(
                { left, offsetY + iconSize * 0.62f },
                { right, offsetY + iconSize * 0.62f },
                paint);
            break;

        case IconKind::Maximize:
            canvas.drawRect(
                {
                    left,
                    top,
                    right - left,
                    bottom - top,
                },
                paint);
            break;

        case IconKind::Restore:
            canvas.drawRect(
                {
                    left + iconSize * 0.16f,
                    top,
                    right - left - iconSize * 0.16f,
                    bottom - top - iconSize * 0.16f,
                },
                paint);
            canvas.drawRect(
                {
                    left,
                    top + iconSize * 0.16f,
                    right - left - iconSize * 0.16f,
                    bottom - top - iconSize * 0.16f,
                },
                paint);
            break;

        case IconKind::Close:
            canvas.drawLine({ left, top }, { right, bottom }, paint);
            canvas.drawLine({ right, top }, { left, bottom }, paint);
            break;

        case IconKind::ChevronLeft:
            canvas.drawLine(
                { offsetX + iconSize * 0.62f, offsetY + iconSize * 0.28f },
                { offsetX + iconSize * 0.38f, offsetY + iconSize * 0.5f },
                paint);
            canvas.drawLine(
                { offsetX + iconSize * 0.62f, offsetY + iconSize * 0.72f },
                { offsetX + iconSize * 0.38f, offsetY + iconSize * 0.5f },
                paint);
            break;

        case IconKind::ChevronRight:
            canvas.drawLine(
                { offsetX + iconSize * 0.38f, offsetY + iconSize * 0.28f },
                { offsetX + iconSize * 0.62f, offsetY + iconSize * 0.5f },
                paint);
            canvas.drawLine(
                { offsetX + iconSize * 0.38f, offsetY + iconSize * 0.72f },
                { offsetX + iconSize * 0.62f, offsetY + iconSize * 0.5f },
                paint);
            break;

        case IconKind::ChevronUp:
            canvas.drawLine(
                { offsetX + iconSize * 0.26f, offsetY + iconSize * 0.62f },
                { offsetX + iconSize * 0.5f, offsetY + iconSize * 0.38f },
                paint);
            canvas.drawLine(
                { offsetX + iconSize * 0.74f, offsetY + iconSize * 0.62f },
                { offsetX + iconSize * 0.5f, offsetY + iconSize * 0.38f },
                paint);
            break;

        case IconKind::ChevronDown:
            canvas.drawLine(
                { offsetX + iconSize * 0.26f, offsetY + iconSize * 0.38f },
                { offsetX + iconSize * 0.5f, offsetY + iconSize * 0.62f },
                paint);
            canvas.drawLine(
                { offsetX + iconSize * 0.74f, offsetY + iconSize * 0.38f },
                { offsetX + iconSize * 0.5f, offsetY + iconSize * 0.62f },
                paint);
            break;

        case IconKind::Check:
            canvas.drawLine(
                { left, offsetY + iconSize * 0.54f },
                { offsetX + iconSize * 0.42f, bottom - iconSize * 0.12f },
                paint);
            canvas.drawLine(
                { offsetX + iconSize * 0.42f, bottom - iconSize * 0.12f },
                { right, top + iconSize * 0.12f },
                paint);
            break;

        case IconKind::MoreHorizontal:
            {
                const float radius = larger(1.0f, iconSize * 0.07f);
                const float centerY = offsetY + iconSize * 0.5f;
                canvas.fillRoundedRect(
                    { offsetX + iconSize * 0.28f - radius, centerY - radius, radius * 2.0f, radius * 2.0f },
                    radius,
                    { m_color });
                canvas.fillRoundedRect(
                    { offsetX + iconSize * 0.5f - radius, centerY - radius, radius * 2.0f, radius * 2.0f },
                    radius,
                    { m_color });
                canvas.fillRoundedRect(
                    { offsetX + iconSize * 0.72f - radius, centerY - radius, radius * 2.0f, radius * 2.0f },
                    radius,
                    { m_color });
            }
            break;

        case IconKind::Plus:
            canvas.drawLine(
                { offsetX + iconSize * 0.5f, top },
                { offsetX + iconSize * 0.5f, bottom },
                paint);
            canvas.drawLine(
                { left, offsetY + iconSize * 0.5f },
                { right, offsetY + iconSize * 0.5f },
                paint);
            break;
        }
    }

private:
    IconKind m_kind { IconKind::Minimize };
    Color m_color { rgb(36, 41, 47) };
    float m_strokeWidth { 1.6f };
};

class RenderFontIcon final : public RenderObject
{
public:
    RenderFontIcon(
        IconData icon,
        float size,
        Color color)
        : m_icon(icon),
          m_size(size),
          m_color(color),
          m_glyph(utf8FromCodepoint(icon.codepoint))
    {
    }

    void update(IconData icon, float size, Color color)
    {
        const bool iconChanged =
            m_icon.codepoint != icon.codepoint ||
            m_icon.name != icon.name ||
            m_icon.fontFamily != icon.fontFamily;
        const bool sizeChanged = m_size != size;
        const bool colorChanged = !sameRenderColor(m_color, color);
        if (!iconChanged && !sizeChanged && !colorChanged)
        {
            return;
        }

        m_icon = icon;
        m_size = size;
        m_color = color;
        if (iconChanged)
        {
            m_glyph = utf8FromCodepoint(icon.codepoint);
        }

        if (sizeChanged)
        {
            markNeedsLayout();
        }
        else
        {
            markNeedsPaint();
        }
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_size, m_size });
    }

    void performPaint(Canvas& canvas) override
    {
        const std::string fontFamily =
            m_icon.fontFamily == nullptr ? "" : m_icon.fontFamily;
        if (fontFamily.empty() ||
            m_glyph.empty() ||
            !canvas.hasFontFamily(fontFamily))
        {
            if (!fontFamily.empty())
            {
                warnMissingFontFamilyOnce(fontFamily, m_icon.name);
            }
            paintFallback(canvas);
            return;
        }

        const Size& paintSize = size();
        const float fontSize = smaller(paintSize.width, paintSize.height);
        const Size glyphSize =
            canvas.measureText(m_glyph, fontSize, fontFamily);
        const Point point {
            (paintSize.width - glyphSize.width) * 0.5f,
            (paintSize.height - glyphSize.height) * 0.5f,
        };
        canvas.drawText(
            m_glyph,
            point,
            { m_color },
            fontSize,
            fontFamily);
    }

private:
    void paintFallback(Canvas& canvas)
    {
        const Size& paintSize = size();
        const float iconSize = smaller(paintSize.width, paintSize.height);
        if (iconSize <= 0.0f)
        {
            return;
        }

        const float left = (paintSize.width - iconSize) * 0.5f + 1.0f;
        const float top = (paintSize.height - iconSize) * 0.5f + 1.0f;
        const float extent = iconSize - 2.0f;
        const Paint paint { m_color, larger(1.0f, iconSize * 0.08f) };
        canvas.drawRect({ left, top, extent, extent }, paint);
        canvas.drawLine(
            { left, top + extent },
            { left + extent, top },
            paint);
    }

    IconData m_icon;
    float m_size {};
    Color m_color {};
    std::string m_glyph;
};

class RenderCheckbox final : public RenderObject
{
public:
    RenderCheckbox(
        bool value,
        bool enabled,
        bool hovered,
        bool pressed,
        float controlSize,
        Color activeColor,
        Color borderColor,
        Color fillColor,
        Color checkColor)
        : m_value(value),
          m_enabled(enabled),
          m_hovered(hovered),
          m_pressed(pressed),
          m_controlSize(controlSize),
          m_activeColor(activeColor),
          m_borderColor(borderColor),
          m_fillColor(fillColor),
          m_checkColor(checkColor)
    {
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_controlSize, m_controlSize });
    }

    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const float side = smaller(paintSize.width, paintSize.height);
        if (side <= 0.0f)
        {
            return;
        }

        const float left = (paintSize.width - side) * 0.5f;
        const float top = (paintSize.height - side) * 0.5f;
        const Rect rect { left, top, side, side };
        const float radius = smaller(5.0f, side * 0.25f);
        const Color disabledFill { 244, 247, 251, 255 };
        const Color disabledBorder { 205, 214, 226, 255 };
        const Color hoverFill { 248, 251, 255, 255 };
        const Color pressedFill { 232, 240, 255, 255 };
        const Color fill = !m_enabled
            ? disabledFill
            : m_value
                ? m_activeColor
                : m_pressed
                    ? pressedFill
                    : m_hovered
                        ? hoverFill
                        : m_fillColor;
        const Color border = !m_enabled
            ? disabledBorder
            : m_value
                ? m_activeColor
                : m_borderColor;

        canvas.fillRoundedRect(rect, radius, { fill });
        canvas.drawRoundedRect(rect, radius, { border, 1.2f });

        if (!m_value)
        {
            return;
        }

        const Color check = m_enabled
            ? m_checkColor
            : Color { 148, 160, 178, 255 };
        const Paint paint { check, larger(1.5f, side * 0.12f) };
        canvas.drawLine(
            { left + side * 0.27f, top + side * 0.53f },
            { left + side * 0.43f, top + side * 0.68f },
            paint);
        canvas.drawLine(
            { left + side * 0.43f, top + side * 0.68f },
            { left + side * 0.74f, top + side * 0.34f },
            paint);
    }

private:
    bool m_value {};
    bool m_enabled {};
    bool m_hovered {};
    bool m_pressed {};
    float m_controlSize {};
    Color m_activeColor {};
    Color m_borderColor {};
    Color m_fillColor {};
    Color m_checkColor {};
};

class RenderSwitch final : public RenderObject
{
public:
    RenderSwitch(
        bool value,
        bool enabled,
        bool hovered,
        bool pressed,
        float width,
        float height,
        Color activeTrackColor,
        Color inactiveTrackColor,
        Color thumbColor)
        : m_value(value),
          m_enabled(enabled),
          m_hovered(hovered),
          m_pressed(pressed),
          m_width(width),
          m_height(height),
          m_activeTrackColor(activeTrackColor),
          m_inactiveTrackColor(inactiveTrackColor),
          m_thumbColor(thumbColor)
    {
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_width, m_height });
    }

    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        if (paintSize.width <= 0.0f || paintSize.height <= 0.0f)
        {
            return;
        }

        const Rect track {
            0.0f,
            0.0f,
            paintSize.width,
            paintSize.height,
        };
        const Color disabledTrack { 218, 225, 235, 255 };
        const Color activeHover { 58, 128, 255, 255 };
        const Color activePressed { 32, 96, 224, 255 };
        const Color inactiveHover { 205, 216, 230, 255 };
        const Color inactivePressed { 179, 192, 210, 255 };
        const Color trackColor = !m_enabled
            ? disabledTrack
            : m_value
                ? m_pressed
                    ? activePressed
                    : m_hovered
                        ? activeHover
                        : m_activeTrackColor
                : m_pressed
                    ? inactivePressed
                    : m_hovered
                        ? inactiveHover
                        : m_inactiveTrackColor;
        canvas.fillRoundedRect(
            track,
            paintSize.height * 0.5f,
            { trackColor });

        const float margin = smaller(3.0f, paintSize.height * 0.18f);
        const float thumbSize = shrink(paintSize.height, margin * 2.0f);
        if (thumbSize <= 0.0f)
        {
            return;
        }

        const float thumbLeft = m_value
            ? paintSize.width - margin - thumbSize
            : margin;
        const Color thumbColor = m_enabled
            ? m_thumbColor
            : Color { 248, 250, 253, 255 };
        canvas.fillRoundedRect(
            {
                thumbLeft,
                margin,
                thumbSize,
                thumbSize,
            },
            thumbSize * 0.5f,
            { thumbColor });
    }

private:
    bool m_value {};
    bool m_enabled {};
    bool m_hovered {};
    bool m_pressed {};
    float m_width {};
    float m_height {};
    Color m_activeTrackColor {};
    Color m_inactiveTrackColor {};
    Color m_thumbColor {};
};

class RenderRadio final : public RenderObject
{
public:
    RenderRadio(
        bool selected,
        bool enabled,
        bool hovered,
        bool pressed,
        float controlSize,
        Color activeColor,
        Color borderColor,
        Color fillColor)
        : m_selected(selected),
          m_enabled(enabled),
          m_hovered(hovered),
          m_pressed(pressed),
          m_controlSize(controlSize),
          m_activeColor(activeColor),
          m_borderColor(borderColor),
          m_fillColor(fillColor)
    {
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_controlSize, m_controlSize });
    }

    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const float side = smaller(paintSize.width, paintSize.height);
        if (side <= 0.0f)
        {
            return;
        }

        const float left = (paintSize.width - side) * 0.5f;
        const float top = (paintSize.height - side) * 0.5f;
        const Rect outer { left, top, side, side };
        const Color disabledFill { 244, 247, 251, 255 };
        const Color disabledBorder { 205, 214, 226, 255 };
        const Color hoverFill { 248, 251, 255, 255 };
        const Color pressedFill { 232, 240, 255, 255 };
        const Color fill = !m_enabled
            ? disabledFill
            : m_pressed
                ? pressedFill
                : m_hovered
                    ? hoverFill
                    : m_fillColor;
        const Color border = !m_enabled
            ? disabledBorder
            : m_selected
                ? m_activeColor
                : m_borderColor;

        canvas.fillRoundedRect(outer, side * 0.5f, { fill });
        canvas.drawRoundedRect(
            outer,
            side * 0.5f,
            { border, m_selected ? 1.6f : 1.2f });

        if (!m_selected)
        {
            return;
        }

        const float dotSize = side * 0.48f;
        const float dotLeft = left + (side - dotSize) * 0.5f;
        const float dotTop = top + (side - dotSize) * 0.5f;
        const Color dot = m_enabled
            ? m_activeColor
            : Color { 148, 160, 178, 255 };
        canvas.fillRoundedRect(
            { dotLeft, dotTop, dotSize, dotSize },
            dotSize * 0.5f,
            { dot });
    }

private:
    bool m_selected {};
    bool m_enabled {};
    bool m_hovered {};
    bool m_pressed {};
    float m_controlSize {};
    Color m_activeColor {};
    Color m_borderColor {};
    Color m_fillColor {};
};

class RenderProgressBar final : public RenderObject
{
public:
    RenderProgressBar(
        float value,
        float width,
        float height,
        Color trackColor,
        Color fillColor,
        float borderRadius)
        : m_value(animationClampProgress(value)),
          m_width(larger(1.0f, width)),
          m_height(larger(1.0f, height)),
          m_trackColor(trackColor),
          m_fillColor(fillColor),
          m_borderRadius(borderRadius)
    {
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_width, m_height });
    }

    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const Rect track { 0.0f, 0.0f, paintSize.width, paintSize.height };
        canvas.fillRoundedRect(track, m_borderRadius, { m_trackColor });

        const Rect fill {
            0.0f,
            0.0f,
            paintSize.width * m_value,
            paintSize.height,
        };
        if (!fill.empty())
        {
            canvas.fillRoundedRect(fill, m_borderRadius, { m_fillColor });
        }
    }

private:
    float m_value {};
    float m_width {};
    float m_height {};
    Color m_trackColor {};
    Color m_fillColor {};
    float m_borderRadius {};
};

class RenderSlider final : public RenderObject
{
public:
    RenderSlider(
        float value,
        float width,
        float height,
        SliderStyle style,
        bool dragging)
        : m_value(animationClampProgress(value)),
          m_width(larger(1.0f, width)),
          m_height(larger(1.0f, height)),
          m_style(std::move(style)),
          m_dragging(dragging)
    {
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_width, m_height });
    }

    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const float trackHeight = larger(1.0f, m_style.trackHeight);
        const float trackTop = centeredOffset(paintSize.height, trackHeight);
        const Rect track {
            0.0f,
            trackTop,
            paintSize.width,
            trackHeight,
        };
        canvas.fillRoundedRect(
            track,
            trackHeight * 0.5f,
            { m_style.trackColor });

        const Rect fill {
            0.0f,
            trackTop,
            paintSize.width * m_value,
            trackHeight,
        };
        if (!fill.empty())
        {
            canvas.fillRoundedRect(
                fill,
                trackHeight * 0.5f,
                { m_style.fillColor });
        }

        const float thumbSize = larger(
            1.0f,
            m_dragging
                ? m_style.draggingThumbSize
                : m_style.thumbSize);
        const float thumbX =
            paintSize.width * m_value - thumbSize * 0.5f;
        const Rect thumb {
            larger(0.0f, smaller(paintSize.width - thumbSize, thumbX)),
            centeredOffset(paintSize.height, thumbSize),
            thumbSize,
            thumbSize,
        };
        canvas.fillRoundedRect(
            thumb,
            thumbSize * 0.5f,
            { m_style.thumbColor });
        paintRoundedBorder(
            canvas,
            thumb,
            thumbSize * 0.5f,
            m_style.fillColor,
            m_style.thumbBorderWidth);
    }

private:
    float m_value {};
    float m_width {};
    float m_height {};
    SliderStyle m_style {};
    bool m_dragging {};
};

[[nodiscard]] std::size_t utf8CodePointLength(
    const std::string& text,
    std::size_t index) noexcept
{
    if (index >= text.size())
    {
        return 0;
    }

    const auto value = static_cast<unsigned char>(text[index]);
    if (value < 0x80U)
    {
        return 1;
    }
    if ((value & 0xE0U) == 0xC0U &&
        index + 1 < text.size())
    {
        return 2;
    }
    if ((value & 0xF0U) == 0xE0U &&
        index + 2 < text.size())
    {
        return 3;
    }
    if ((value & 0xF8U) == 0xF0U &&
        index + 3 < text.size())
    {
        return 4;
    }
    return 1;
}

[[nodiscard]] bool isUtf8ContinuationByte(char value) noexcept
{
    const auto byte = static_cast<unsigned char>(value);
    return (byte & 0xC0U) == 0x80U;
}

[[nodiscard]] std::size_t safeUtf8Index(
    const std::string& text,
    std::size_t index) noexcept
{
    if (index >= text.size())
    {
        return text.size();
    }

    while (index > 0 && isUtf8ContinuationByte(text[index]))
    {
        --index;
    }
    return index;
}

[[nodiscard]] std::size_t previousUtf8Index(
    const std::string& text,
    std::size_t index) noexcept
{
    index = safeUtf8Index(text, index);
    if (index == 0)
    {
        return 0;
    }

    --index;
    while (index > 0 && isUtf8ContinuationByte(text[index]))
    {
        --index;
    }
    return index;
}

[[nodiscard]] std::size_t nextUtf8Index(
    const std::string& text,
    std::size_t index) noexcept
{
    index = safeUtf8Index(text, index);
    if (index >= text.size())
    {
        return text.size();
    }

    const std::size_t length = utf8CodePointLength(text, index);
    return safeUtf8Index(text, index + length);
}

[[nodiscard]] bool isEditableCharacter(char32_t character) noexcept
{
    return character >= U' ' &&
        character != 0x7FU &&
        character <= 0x10FFFFU &&
        !(character >= 0xD800U && character <= 0xDFFFU);
}

[[nodiscard]] std::string utf8FromCodePoint(char32_t character)
{
    std::string result;
    if (!isEditableCharacter(character))
    {
        return result;
    }

    if (character <= 0x7FU)
    {
        result.push_back(static_cast<char>(character));
    }
    else if (character <= 0x7FFU)
    {
        result.push_back(static_cast<char>(
            0xC0U | ((character >> 6U) & 0x1FU)));
        result.push_back(static_cast<char>(
            0x80U | (character & 0x3FU)));
    }
    else if (character <= 0xFFFFU)
    {
        result.push_back(static_cast<char>(
            0xE0U | ((character >> 12U) & 0x0FU)));
        result.push_back(static_cast<char>(
            0x80U | ((character >> 6U) & 0x3FU)));
        result.push_back(static_cast<char>(
            0x80U | (character & 0x3FU)));
    }
    else
    {
        result.push_back(static_cast<char>(
            0xF0U | ((character >> 18U) & 0x07U)));
        result.push_back(static_cast<char>(
            0x80U | ((character >> 12U) & 0x3FU)));
        result.push_back(static_cast<char>(
            0x80U | ((character >> 6U) & 0x3FU)));
        result.push_back(static_cast<char>(
            0x80U | (character & 0x3FU)));
    }
    return result;
}

[[nodiscard]] bool isAsciiSpace(const std::string& text) noexcept
{
    return text.size() == 1 &&
        (text[0] == ' ' || text[0] == '\t');
}

[[nodiscard]] Size measureStyledText(
    const std::string& text,
    const TextStyle& style,
    Canvas& canvas)
{
    return canvas.measureText(text, style.fontSize, style.fontFamily, style.fontWeight);
}

[[nodiscard]] float textLineHeight(const TextStyle& style, Canvas& canvas)
{
    const Size measured = measureStyledText("Hg", style, canvas);
    if (measured.height > 0.0f)
    {
        return measured.height;
    }
    return style.fontSize * 1.35f;
}

[[nodiscard]] std::vector<std::string> wrappedTextLines(
    const std::string& text,
    const TextStyle& style,
    float maxWidth,
    Canvas& canvas)
{
    std::vector<std::string> lines;
    if (text.empty())
    {
        return lines;
    }

    if (isUnbounded(maxWidth))
    {
        lines.push_back(text);
        return lines;
    }

    std::string line;
    for (std::size_t index = 0; index < text.size();)
    {
        const std::size_t length = utf8CodePointLength(text, index);
        std::string token = text.substr(index, length);
        index += length;

        if (token == "\n")
        {
            lines.push_back(std::move(line));
            line.clear();
            continue;
        }

        if (line.empty() && isAsciiSpace(token))
        {
            continue;
        }

        const std::string candidate = line + token;
        const Size candidateSize = measureStyledText(candidate, style, canvas);
        if (!line.empty() && candidateSize.width > maxWidth)
        {
            lines.push_back(std::move(line));
            line.clear();
            if (isAsciiSpace(token))
            {
                continue;
            }
        }

        line += token;
    }

    if (!line.empty() || lines.empty())
    {
        lines.push_back(std::move(line));
    }

    return lines;
}

class RenderText final : public RenderObject
{
public:
    RenderText(std::string text, TextStyle style)
        : m_text(std::move(text)),
          m_style(style)
    {
    }

    void update(std::string text, TextStyle style)
    {
        const bool textChanged = m_text != text;
        const bool fontMetricsChanged =
            m_style.fontSize != style.fontSize ||
            m_style.fontFamily != style.fontFamily ||
            m_style.fontWeight != style.fontWeight;
        const bool layoutChanged = textChanged || fontMetricsChanged;
        const bool paintChanged = layoutChanged ||
            !sameRenderColor(m_style.color, style.color);

        m_text = std::move(text);
        m_style = std::move(style);
        if (fontMetricsChanged)
        {
            m_lineHeight = 0.0f;
        }
        if (layoutChanged)
        {
            markNeedsLayout();
        }
        else if (paintChanged)
        {
            markNeedsPaint();
        }
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas& canvas) override
    {
        Size desiredSize {};
        const bool canUseSingleLine =
            !m_text.empty() && m_text.find('\n') == std::string::npos;
        if (canUseSingleLine)
        {
            const Size textSize = measureStyledText(m_text, m_style, canvas);
            if (isUnbounded(constraints.maxWidth) ||
                textSize.width <= constraints.maxWidth)
            {
                m_lines.clear();
                m_lines.push_back(m_text);
                desiredSize.width = textSize.width;
            }
            else
            {
                m_lines = wrappedTextLines(m_text, m_style, constraints.maxWidth, canvas);
            }
        }
        else
        {
            m_lines = wrappedTextLines(m_text, m_style, constraints.maxWidth, canvas);
        }

        if (desiredSize.width <= 0.0f)
        {
            for (const std::string& line : m_lines)
            {
                const Size lineSize = measureStyledText(line, m_style, canvas);
                desiredSize.width = larger(
                    desiredSize.width,
                    lineSize.width);
            }
        }
        if (m_lineHeight <= 0.0f)
        {
            m_lineHeight = textLineHeight(m_style, canvas);
        }
        desiredSize.height = m_lineHeight *
            static_cast<float>(m_lines.size());
        return constraints.constrain(desiredSize);
    }

    void performPaint(Canvas& canvas) override
    {
        canvas.save();
        canvas.pushClipRect({ 0.0f, 0.0f, size().width, size().height });

        float y {};
        for (const std::string& line : m_lines)
        {
            if (y >= size().height)
            {
                break;
            }

            canvas.drawText(
                line,
                { 0.0f, y },
                { m_style.color },
                m_style.fontSize,
                m_style.fontFamily,
                m_style.fontWeight);
            y += m_lineHeight;
        }

        canvas.popClip();
        canvas.restore();
    }

private:
    std::string m_text;
    TextStyle m_style;
    std::vector<std::string> m_lines;
    float m_lineHeight {};
};

class RenderTextBox final : public RenderObject
{
public:
    RenderTextBox(
        std::string text,
        std::string placeholder,
        TextStyle textStyle,
        TextStyle placeholderStyle,
        BoxDecoration decoration,
        BoxDecoration focusedDecoration,
        EdgeInsets padding,
        Color cursorColor,
        float cursorWidth,
        Color selectionColor,
        Color focusLayerColor,
        float width,
        float height,
        std::size_t cursorIndex,
        std::size_t selectionStart,
        std::size_t selectionEnd,
        std::size_t compositionStart,
        std::size_t compositionEnd,
        bool focused,
        bool cursorVisible)
        : m_text(std::move(text)),
          m_placeholder(std::move(placeholder)),
          m_textStyle(textStyle),
          m_placeholderStyle(placeholderStyle),
          m_decoration(decoration),
          m_focusedDecoration(focusedDecoration),
          m_padding(padding),
          m_cursorColor(cursorColor),
          m_cursorWidth(cursorWidth),
          m_selectionColor(selectionColor),
          m_focusLayerColor(focusLayerColor),
          m_width(width),
          m_height(height),
          m_cursorIndex(cursorIndex),
          m_selectionStart(selectionStart),
          m_selectionEnd(selectionEnd),
          m_compositionStart(compositionStart),
          m_compositionEnd(compositionEnd),
          m_focused(focused),
          m_cursorVisible(cursorVisible)
    {
    }

protected:
    Size performLayout(
        const BoxConstraints& constraints,
        Canvas&) override
    {
        return constraints.constrain({ m_width, m_height });
    }

    void performPaint(Canvas& canvas) override
    {
        const Size& paintSize = size();
        const Rect rect { 0.0f, 0.0f, paintSize.width, paintSize.height };
        BoxDecoration decoration =
            m_focused ? m_focusedDecoration : m_decoration;
        const Border border = decoration.border;
        decoration.border = {};
        paintBoxDecoration(canvas, rect, decoration);

        if (m_focused && m_focusLayerColor.alpha > 0)
        {
            canvas.fillRoundedRect(
                rect,
                decoration.borderRadius,
                { m_focusLayerColor });
        }

        if (border.visible())
        {
            paintRoundedBorder(
                canvas,
                rect,
                decoration.borderRadius,
                border.side.color,
                border.side.width);
        }

        const Rect content {
            m_padding.left,
            m_padding.top,
            shrink(paintSize.width, m_padding.horizontal()),
            shrink(paintSize.height, m_padding.vertical()),
        };
        if (content.empty())
        {
            return;
        }

        const bool showingPlaceholder = m_text.empty();
        const std::string& displayText =
            showingPlaceholder ? m_placeholder : m_text;
        const TextStyle& style =
            showingPlaceholder ? m_placeholderStyle : m_textStyle;
        const float lineHeight = textLineHeight(style, canvas);
        const float textY =
            content.y + centeredOffset(content.height, lineHeight);
        float textX = content.x;
        float cursorX = content.x;

        if (!m_text.empty())
        {
            const std::size_t cursorIndex =
                safeUtf8Index(m_text, m_cursorIndex);
            const std::string beforeCursor =
                m_text.substr(0, cursorIndex);
            const float beforeCursorWidth =
                measureStyledText(beforeCursor, m_textStyle, canvas).width;
            const float textOffsetX = beforeCursorWidth > content.width
                ? content.width - beforeCursorWidth
                : 0.0f;
            textX += textOffsetX;
            cursorX += textOffsetX + beforeCursorWidth;
            cursorX = smaller(
                content.x + content.width,
                larger(content.x, cursorX));
        }

        canvas.save();
        canvas.pushClipRect(content);
        if (m_focused &&
            !m_text.empty() &&
            m_selectionEnd > m_selectionStart)
        {
            const std::size_t start =
                safeUtf8Index(m_text, m_selectionStart);
            const std::size_t end =
                safeUtf8Index(m_text, m_selectionEnd);
            if (end > start)
            {
                const float startX = textX +
                    measureStyledText(m_text.substr(0, start), m_textStyle, canvas).width;
                const float endX = textX +
                    measureStyledText(m_text.substr(0, end), m_textStyle, canvas).width;
                const float left = larger(content.x, startX);
                const float right = smaller(content.x + content.width, endX);
                if (right > left)
                {
                    canvas.fillRect(
                        {
                            left,
                            textY,
                            right - left,
                            lineHeight,
                        },
                        { m_selectionColor });
                }
            }
        }
        if (m_focused &&
            !m_text.empty() &&
            m_compositionEnd > m_compositionStart)
        {
            const std::size_t start =
                safeUtf8Index(m_text, m_compositionStart);
            const std::size_t end =
                safeUtf8Index(m_text, m_compositionEnd);
            if (end > start)
            {
                const float startX = textX +
                    measureStyledText(m_text.substr(0, start), m_textStyle, canvas).width;
                const float endX = textX +
                    measureStyledText(m_text.substr(0, end), m_textStyle, canvas).width;
                const float left = larger(content.x, startX);
                const float right = smaller(content.x + content.width, endX);
                if (right > left)
                {
                    canvas.fillRect(
                        {
                            left,
                            textY + lineHeight - 2.0f,
                            right - left,
                            1.0f,
                        },
                        { m_cursorColor });
                }
            }
        }
        if (!displayText.empty())
        {
            canvas.drawText(
                displayText,
                { textX, textY },
                { style.color },
                style.fontSize,
                style.fontFamily,
                style.fontWeight);
        }

        if (m_focused && m_cursorVisible)
        {
            const float cursorWidth = smaller(
                larger(1.0f, m_cursorWidth),
                content.width);
            const float cursorLeft = smaller(
                content.x + content.width - cursorWidth,
                larger(
                    content.x,
                    cursorX - cursorWidth * 0.5f));
            const float cursorTop = textY + 2.0f;
            const float cursorHeight = larger(4.0f, lineHeight - 2.0f);
            canvas.fillRect(
                {
                    cursorLeft,
                    cursorTop,
                    cursorWidth,
                    cursorHeight,
                },
                { m_cursorColor });
        }
        canvas.popClip();
        canvas.restore();
    }

private:
    std::string m_text;
    std::string m_placeholder;
    TextStyle m_textStyle {};
    TextStyle m_placeholderStyle {};
    BoxDecoration m_decoration {};
    BoxDecoration m_focusedDecoration {};
    EdgeInsets m_padding {};
    Color m_cursorColor {};
    float m_cursorWidth {};
    Color m_selectionColor {};
    Color m_focusLayerColor {};
    float m_width {};
    float m_height {};
    std::size_t m_cursorIndex {};
    std::size_t m_selectionStart {};
    std::size_t m_selectionEnd {};
    std::size_t m_compositionStart {};
    std::size_t m_compositionEnd {};
    bool m_focused {};
    bool m_cursorVisible {};
};
}

inline AnimationController::AnimationController(
    double durationSeconds) noexcept
    : m_durationSeconds(durationSeconds <= 0.0 ? 1.0 : durationSeconds)
{
}

inline double AnimationController::duration() const noexcept
{
    return m_durationSeconds;
}

inline void AnimationController::setDuration(
    double durationSeconds) noexcept
{
    m_durationSeconds = durationSeconds <= 0.0 ? 1.0 : durationSeconds;
}

inline float AnimationController::value() const noexcept
{
    return m_value;
}

inline void AnimationController::setValue(float value) noexcept
{
    m_value = animationClampProgress(value);
    m_animating = false;
    m_repeat = false;
    m_alternate = false;
    m_hasTimestamp = false;
    if (m_value <= 0.0f)
    {
        m_status = AnimationStatus::Dismissed;
    }
    else if (m_value >= 1.0f)
    {
        m_status = AnimationStatus::Completed;
    }
    else
    {
        m_status = AnimationStatus::Stopped;
    }
}

inline AnimationStatus AnimationController::status() const noexcept
{
    return m_status;
}

inline bool AnimationController::isAnimating() const noexcept
{
    return m_animating;
}

inline void AnimationController::reset() noexcept
{
    m_value = 0.0f;
    m_status = AnimationStatus::Dismissed;
    m_animating = false;
    m_repeat = false;
    m_alternate = false;
    m_hasTimestamp = false;
}

inline void AnimationController::forward() noexcept
{
    if (m_value >= 1.0f)
    {
        m_value = 0.0f;
    }
    m_repeat = false;
    m_alternate = false;
    start(AnimationStatus::Forward, 1);
}

inline void AnimationController::reverse() noexcept
{
    if (m_value <= 0.0f)
    {
        m_value = 1.0f;
    }
    m_repeat = false;
    m_alternate = false;
    start(AnimationStatus::Reverse, -1);
}

inline void AnimationController::repeat(bool reverse) noexcept
{
    if (m_value >= 1.0f)
    {
        m_value = 0.0f;
    }
    m_repeat = true;
    m_alternate = reverse;
    start(AnimationStatus::Forward, 1);
}

inline void AnimationController::stop() noexcept
{
    m_animating = false;
    m_repeat = false;
    m_alternate = false;
    m_hasTimestamp = false;
    if (m_status == AnimationStatus::Forward ||
        m_status == AnimationStatus::Reverse)
    {
        m_status = AnimationStatus::Stopped;
    }
}

inline bool AnimationController::tick(const FrameEvent& event) noexcept
{
    if (!m_animating)
    {
        return false;
    }

    if (!m_hasTimestamp)
    {
        m_lastTimestampSeconds = event.timestampSeconds;
        m_hasTimestamp = true;
        return false;
    }

    double deltaSeconds =
        event.timestampSeconds - m_lastTimestampSeconds;
    if (deltaSeconds < 0.0)
    {
        deltaSeconds = 0.0;
    }
    m_lastTimestampSeconds = event.timestampSeconds;

    if (deltaSeconds <= 0.0)
    {
        return false;
    }

    const float oldValue = m_value;
    const AnimationStatus oldStatus = m_status;
    const float deltaProgress = static_cast<float>(
        deltaSeconds / m_durationSeconds);
    m_value += deltaProgress * static_cast<float>(m_direction);

    for (int guard = 0;
         guard < 8 && (m_value < 0.0f || m_value > 1.0f);
         ++guard)
    {
        if (m_value > 1.0f)
        {
            const float overflow = m_value - 1.0f;
            if (!m_repeat)
            {
                m_value = 1.0f;
                m_animating = false;
                m_status = AnimationStatus::Completed;
                break;
            }
            if (m_alternate)
            {
                m_direction = -1;
                m_status = AnimationStatus::Reverse;
                m_value = 1.0f - overflow;
            }
            else
            {
                m_value = overflow;
            }
        }
        else if (m_value < 0.0f)
        {
            const float overflow = -m_value;
            if (!m_repeat)
            {
                m_value = 0.0f;
                m_animating = false;
                m_status = AnimationStatus::Dismissed;
                break;
            }
            if (m_alternate)
            {
                m_direction = 1;
                m_status = AnimationStatus::Forward;
                m_value = overflow;
            }
            else
            {
                m_value = 1.0f - overflow;
            }
        }
    }

    m_value = animationClampProgress(m_value);
    return oldValue != m_value || oldStatus != m_status;
}

inline void AnimationController::start(
    AnimationStatus status,
    int direction) noexcept
{
    m_status = status;
    m_direction = direction < 0 ? -1 : 1;
    m_animating = true;
    m_hasTimestamp = false;
}

inline float Tween<float>::transform(float progress) const noexcept
{
    progress = animationClampProgress(progress);
    return begin + (end - begin) * progress;
}

inline float transformCurve(
    Curve curve,
    float progress) noexcept
{
    progress = animationClampProgress(progress);
    switch (curve)
    {
    case Curve::EaseIn:
        return progress * progress;

    case Curve::EaseOut:
        {
            const float inverted = 1.0f - progress;
            return 1.0f - inverted * inverted;
        }

    case Curve::EaseInOut:
        if (progress < 0.5f)
        {
            return 2.0f * progress * progress;
        }
        {
            const float inverted = -2.0f * progress + 2.0f;
            return 1.0f - inverted * inverted * 0.5f;
        }

    case Curve::Linear:
    default:
        return progress;
    }
}

inline Text::Text(std::string text)
    : Text(TextOptions {
          .value = std::move(text),
      })
{
}

inline Text::Text(TextOptions options)
    : m_text(std::move(options.value)),
      m_style(options.style.value_or(
          TextStyle {
              .color = options.color,
              .fontSize = options.fontSize,
              .fontWeight = options.fontWeight,
          }))
{
}

inline Text::Text(std::string text, TextStyle style)
    : Text(TextOptions {
          .value = std::move(text),
          .style = style,
      })
{
}

inline Text::Text(std::string text, Color color, float fontSize)
    : Text(TextOptions {
          .value = std::move(text),
          .color = color,
          .fontSize = fontSize,
      })
{
}

inline std::unique_ptr<RenderObject> Text::createRenderObject() const
{
    return std::make_unique<RenderText>(
        m_text,
        m_style);
}

inline bool Text::updateRenderObject(RenderObject& renderObject) const
{
    auto* text = dynamic_cast<RenderText*>(&renderObject);
    if (text == nullptr)
    {
        return false;
    }
    text->update(m_text, m_style);
    return true;
}

inline SizedBox::SizedBox(SizedBoxOptions options)
    : m_width(options.width),
      m_height(options.height),
      m_child(std::move(options.child).take())
{
}

inline SizedBox::SizedBox(
    float width,
    float height,
    WidgetObject child)
    : SizedBox(SizedBoxOptions {
          .width = width,
          .height = height,
          .child = std::move(child),
      })
{
}

inline WidgetObject SizedBox::build(BuildContext&)
{
    return std::move(m_child);
}

inline bool SizedBox::isRelayoutBoundary() const noexcept
{
    return true;
}

inline BoxConstraints SizedBox::childConstraints(
    const BoxConstraints&) const
{
    return BoxConstraints::tight({ m_width, m_height });
}

inline Size SizedBox::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    return constraints.constrain({ m_width, m_height });
}

inline Padding::Padding(PaddingOptions options)
    : m_padding(options.padding),
      m_child(std::move(options.child).take())
{
}

inline Padding::Padding(
    EdgeInsets padding,
    WidgetObject child)
    : Padding(PaddingOptions {
          .padding = padding,
          .child = std::move(child),
      })
{
}

inline WidgetObject Padding::build(BuildContext&)
{
    return std::move(m_child);
}

inline BoxConstraints Padding::childConstraints(
    const BoxConstraints& constraints) const
{
    const float horizontalPadding = m_padding.horizontal();
    const float verticalPadding = m_padding.vertical();
    return {
        shrink(constraints.minWidth, horizontalPadding),
        shrink(constraints.maxWidth, horizontalPadding),
        shrink(constraints.minHeight, verticalPadding),
        shrink(constraints.maxHeight, verticalPadding),
    };
}

inline Size Padding::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain({
        childSize.width + m_padding.horizontal(),
        childSize.height + m_padding.vertical(),
    });
}

inline Point Padding::childOffset(const Size&, const Size&) const
{
    return { m_padding.left, m_padding.top };
}

inline Center::Center(CenterOptions options)
    : m_child(std::move(options.child).take())
{
}

inline Center::Center(WidgetObject child)
    : Center(CenterOptions {
          .child = std::move(child),
      })
{
}

inline WidgetObject Center::build(BuildContext&)
{
    return std::move(m_child);
}

inline BoxConstraints Center::childConstraints(
    const BoxConstraints& constraints) const
{
    return BoxConstraints::loose({
        constraints.maxWidth,
        constraints.maxHeight,
    });
}

inline Size Center::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain({
        fillSize(constraints.maxWidth, childSize.width),
        fillSize(constraints.maxHeight, childSize.height),
    });
}

inline Point Center::childOffset(
    const Size& size,
    const Size& childSize) const
{
    return {
        centeredOffset(size.width, childSize.width),
        centeredOffset(size.height, childSize.height),
    };
}

inline ColoredBox::ColoredBox(ColoredBoxOptions options)
    : m_color(options.color),
      m_child(std::move(options.child).take())
{
}

inline ColoredBox::ColoredBox(
    Color color,
    WidgetObject child)
    : ColoredBox(ColoredBoxOptions {
          .color = color,
          .child = std::move(child),
      })
{
}

inline WidgetObject ColoredBox::build(BuildContext&)
{
    return std::move(m_child);
}

inline std::unique_ptr<RenderObject> ColoredBox::createRenderObject() const
{
    BoxDecoration decoration;
    decoration.color = m_color;
    return std::make_unique<RenderDecoratedBox>(decoration);
}

inline bool ColoredBox::updateRenderObject(
    RenderObject& renderObject) const
{
    auto* box = dynamic_cast<RenderDecoratedBox*>(&renderObject);
    if (box == nullptr)
    {
        return false;
    }

    BoxDecoration decoration;
    decoration.color = m_color;
    box->update(decoration);
    return true;
}

inline Size ColoredBox::layoutSize(
    const BoxConstraints& constraints,
    const Size& renderSize,
    const Size& childSize) const
{
    if (childSize.width > 0.0f || childSize.height > 0.0f)
    {
        return constraints.constrain(childSize);
    }
    return constraints.constrain(renderSize);
}

inline DecoratedBox::DecoratedBox(DecoratedBoxOptions options)
    : m_decoration(options.decoration),
      m_child(std::move(options.child).take())
{
}

inline DecoratedBox::DecoratedBox(
    BoxDecoration decoration,
    WidgetObject child)
    : DecoratedBox(DecoratedBoxOptions {
          .decoration = decoration,
          .child = std::move(child),
      })
{
}

inline WidgetObject DecoratedBox::build(BuildContext&)
{
    return std::move(m_child);
}

inline std::unique_ptr<RenderObject> DecoratedBox::createRenderObject() const
{
    return std::make_unique<RenderDecoratedBox>(m_decoration);
}

inline bool DecoratedBox::updateRenderObject(
    RenderObject& renderObject) const
{
    auto* box = dynamic_cast<RenderDecoratedBox*>(&renderObject);
    if (box == nullptr)
    {
        return false;
    }
    box->update(m_decoration);
    return true;
}

inline Size DecoratedBox::layoutSize(
    const BoxConstraints& constraints,
    const Size& renderSize,
    const Size& childSize) const
{
    if (childSize.width > 0.0f || childSize.height > 0.0f)
    {
        return constraints.constrain(childSize);
    }
    return constraints.constrain(renderSize);
}

inline CustomPaint::CustomPaint(CustomPaintOptions options)
    : m_width(options.width),
      m_height(options.height),
      m_painter(std::move(options.painter))
{
}

inline CustomPaint::CustomPaint(
    float width,
    float height,
    PaintCallback painter)
    : CustomPaint(CustomPaintOptions {
          .width = width,
          .height = height,
          .painter = std::move(painter),
      })
{
}

inline std::unique_ptr<RenderObject> CustomPaint::createRenderObject() const
{
    return std::make_unique<RenderCustomPaint>(m_painter);
}

inline bool CustomPaint::updateRenderObject(
    RenderObject& renderObject) const
{
    auto* customPaint = dynamic_cast<RenderCustomPaint*>(&renderObject);
    if (customPaint == nullptr)
    {
        return false;
    }
    customPaint->update(m_painter);
    return true;
}

inline Size CustomPaint::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    return constraints.constrain({ m_width, m_height });
}

inline Image::Image(ImageOptions options)
    : m_path(std::move(options.path)),
      m_width(options.width),
      m_height(options.height),
      m_fit(options.fit),
      m_alignment(options.alignment),
      m_opacity(clampedOpacity(options.opacity))
{
}

inline Image::Image(std::string path)
    : Image(ImageOptions {
          .path = std::move(path),
      })
{
}

inline Image::Image(
    std::string path,
    float width,
    float height,
    BoxFit fit)
    : Image(ImageOptions {
          .path = std::move(path),
          .width = width,
          .height = height,
          .fit = fit,
      })
{
}

inline std::unique_ptr<RenderObject> Image::createRenderObject() const
{
    return std::make_unique<RenderImage>(
        m_path,
        m_width,
        m_height,
        m_fit,
        m_alignment,
        m_opacity);
}

inline bool Image::updateRenderObject(RenderObject& renderObject) const
{
    auto* image = dynamic_cast<RenderImage*>(&renderObject);
    if (image == nullptr)
    {
        return false;
    }
    image->update(
        m_path,
        m_width,
        m_height,
        m_fit,
        m_alignment,
        m_opacity);
    return true;
}

inline IconWidget::IconWidget(
    IconKind kind,
    float size,
    Color color,
    float strokeWidth)
    : m_kind(kind),
      m_size(size),
      m_color(color),
      m_strokeWidth(strokeWidth)
{
}

inline std::unique_ptr<RenderObject> IconWidget::createRenderObject() const
{
    return std::make_unique<RenderIcon>(
        m_kind,
        m_color,
        m_strokeWidth);
}

inline bool IconWidget::updateRenderObject(
    RenderObject& renderObject) const
{
    auto* icon = dynamic_cast<RenderIcon*>(&renderObject);
    if (icon == nullptr)
    {
        return false;
    }
    icon->update(m_kind, m_color, m_strokeWidth);
    return true;
}

inline Size IconWidget::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    return constraints.constrain({ m_size, m_size });
}

inline FontIcon::FontIcon(FontIconOptions options)
    : m_icon(options.icon),
      m_size(larger(1.0f, options.size)),
      m_color(options.color)
{
}

inline FontIcon::FontIcon(
    IconData icon,
    float size,
    Color color)
    : FontIcon(FontIconOptions {
          .icon = icon,
          .size = size,
          .color = color,
      })
{
}

inline std::unique_ptr<RenderObject> FontIcon::createRenderObject() const
{
    return std::make_unique<RenderFontIcon>(
        m_icon,
        m_size,
        m_color);
}

inline bool FontIcon::updateRenderObject(
    RenderObject& renderObject) const
{
    auto* icon = dynamic_cast<RenderFontIcon*>(&renderObject);
    if (icon == nullptr)
    {
        return false;
    }
    icon->update(m_icon, m_size, m_color);
    return true;
}

inline Size FontIcon::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    return constraints.constrain({ m_size, m_size });
}

inline Row::Row(RowOptions options)
    : m_children(std::move(options.children)),
      m_mainAxisSize(options.mainAxisSize),
      m_spacing(std::isfinite(options.spacing) && options.spacing > 0.0f
          ? options.spacing : 0.0f)
{
}

inline Row::Row(WidgetList children)
    : Row(RowOptions {
          .children = std::move(children),
      })
{
}

inline Row::Row(
    MainAxisSize mainAxisSize,
    WidgetList children)
    : Row(RowOptions {
          .mainAxisSize = mainAxisSize,
          .children = std::move(children),
      })
{
}

inline WidgetList Row::buildChildren(BuildContext&)
{
    return std::move(m_children);
}

inline Size Row::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    std::vector<Size> childSizes(children.size());
    int totalFlex {};
    float usedWidth = children.empty()
        ? 0.0f
        : m_spacing * static_cast<float>(children.size() - 1);
    float maxHeight {};

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        const int flex = flexOf(child);
        if (flex > 0)
        {
            totalFlex += flex;
            continue;
        }

        child->layout(
            {
                0.0f,
                constraints.maxWidth,
                0.0f,
                constraints.maxHeight,
            },
            canvas);
        childSizes[index] = child->size();
        usedWidth += childSizes[index].width;
        maxHeight = larger(maxHeight, childSizes[index].height);
    }

    const float remainingWidth = isUnbounded(constraints.maxWidth)
        ? 0.0f
        : shrink(constraints.maxWidth, usedWidth);

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        const int flex = flexOf(child);
        if (flex <= 0)
        {
            continue;
        }

        const float width = totalFlex == 0
            ? 0.0f
            : remainingWidth * static_cast<float>(flex) /
                static_cast<float>(totalFlex);
        child->layout(
            {
                width,
                width,
                0.0f,
                constraints.maxHeight,
            },
            canvas);
        childSizes[index] = child->size();
        usedWidth += childSizes[index].width;
        maxHeight = larger(maxHeight, childSizes[index].height);
    }

    const Size finalSize = rowSize(
        constraints,
        { usedWidth, maxHeight },
        m_mainAxisSize);

    float x {};
    for (std::size_t index = 0; index < children.size(); ++index)
    {
        childOffsets[index] = {
            x,
            centeredOffset(finalSize.height, childSizes[index].height),
        };
        x += childSizes[index].width + m_spacing;
    }

    return { usedWidth, maxHeight };
}

inline Size Row::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return rowSize(
        constraints,
        childSize,
        m_mainAxisSize);
}

inline Column::Column(WidgetList children)
    : Column(ColumnOptions {
          .children = std::move(children),
      })
{
}

inline Column::Column(
    MainAxisSize mainAxisSize,
    WidgetList children)
    : Column(ColumnOptions {
          .mainAxisSize = mainAxisSize,
          .children = std::move(children),
      })
{
}

inline Column::Column(
    CrossAxisAlignment crossAxisAlignment,
    WidgetList children)
    : Column(ColumnOptions {
          .crossAxisAlignment = crossAxisAlignment,
          .children = std::move(children),
      })
{
}

inline Column::Column(
    MainAxisSize mainAxisSize,
    CrossAxisAlignment crossAxisAlignment,
    WidgetList children)
    : Column(ColumnOptions {
          .mainAxisSize = mainAxisSize,
          .crossAxisAlignment = crossAxisAlignment,
          .children = std::move(children),
      })
{
}

inline Column::Column(ColumnOptions options)
    : m_children(std::move(options.children)),
      m_mainAxisSize(options.mainAxisSize),
      m_crossAxisAlignment(options.crossAxisAlignment),
      m_spacing(std::isfinite(options.spacing) && options.spacing > 0.0f
          ? options.spacing : 0.0f)
{
}

inline WidgetList Column::buildChildren(BuildContext&)
{
    return std::move(m_children);
}

inline Size Column::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    std::vector<Size> childSizes(children.size());
    int totalFlex {};
    float maxWidth {};
    float usedHeight = children.empty()
        ? 0.0f
        : m_spacing * static_cast<float>(children.size() - 1);

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        const int flex = flexOf(child);
        if (flex > 0)
        {
            totalFlex += flex;
            continue;
        }

        child->layout(
            columnChildConstraints(
                constraints,
                m_crossAxisAlignment,
                0.0f,
                constraints.maxHeight),
            canvas);
        childSizes[index] = child->size();
        maxWidth = larger(maxWidth, childSizes[index].width);
        usedHeight += childSizes[index].height;
    }

    const float remainingHeight = isUnbounded(constraints.maxHeight)
        ? 0.0f
        : shrink(constraints.maxHeight, usedHeight);

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        const int flex = flexOf(child);
        if (flex <= 0)
        {
            continue;
        }

        const float height = totalFlex == 0
            ? 0.0f
            : remainingHeight * static_cast<float>(flex) /
                static_cast<float>(totalFlex);
        child->layout(
            columnChildConstraints(
                constraints,
                m_crossAxisAlignment,
                height,
                height),
            canvas);
        childSizes[index] = child->size();
        maxWidth = larger(maxWidth, childSizes[index].width);
        usedHeight += childSizes[index].height;
    }

    const Size finalSize = columnSize(
        constraints,
        { maxWidth, usedHeight },
        m_mainAxisSize);

    float y {};
    for (std::size_t index = 0; index < children.size(); ++index)
    {
        childOffsets[index] = {
            columnChildX(
                finalSize.width,
                childSizes[index].width,
                m_crossAxisAlignment),
            y,
        };
        y += childSizes[index].height + m_spacing;
    }

    return { maxWidth, usedHeight };
}

inline Size Column::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return columnSize(
        constraints,
        childSize,
        m_mainAxisSize);
}

inline Grid::Grid(GridOptions options)
    : m_children(std::move(options.children)),
      m_columns(options.columns == 0 ? 1 : options.columns),
      m_columnGap(options.columnGap < 0.0f ? 0.0f : options.columnGap),
      m_rowGap(options.rowGap < 0.0f ? 0.0f : options.rowGap),
      m_padding(options.padding),
      m_crossAxisAlignment(options.crossAxisAlignment)
{
}

inline WidgetList Grid::buildChildren(BuildContext&)
{
    return std::move(m_children);
}

inline Size Grid::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    if (children.empty())
    {
        return constraints.constrain({
            m_padding.horizontal(),
            m_padding.vertical(),
        });
    }

    const std::size_t rows =
        (children.size() + m_columns - 1) / m_columns;
    const float totalColumnGap =
        m_columnGap * static_cast<float>(m_columns - 1);
    const bool hasBoundedWidth = !isUnbounded(constraints.maxWidth);
    float cellWidth {};

    if (hasBoundedWidth)
    {
        const float availableWidth =
            shrink(constraints.maxWidth, m_padding.horizontal());
        cellWidth = shrink(availableWidth, totalColumnGap) /
            static_cast<float>(m_columns);
    }

    std::vector<Size> childSizes(children.size());
    std::vector<float> rowHeights(rows);

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        child->layout(itemConstraints(constraints, cellWidth), canvas);
        childSizes[index] = child->size();
        cellWidth = hasBoundedWidth
            ? cellWidth
            : larger(cellWidth, childSizes[index].width);

        const std::size_t row = index / m_columns;
        rowHeights[row] = larger(rowHeights[row], childSizes[index].height);
    }

    const float contentWidth =
        m_padding.horizontal() +
        cellWidth * static_cast<float>(m_columns) +
        totalColumnGap;
    float contentHeight = m_padding.vertical();
    for (std::size_t row = 0; row < rows; ++row)
    {
        contentHeight += rowHeights[row];
        if (row + 1 < rows)
        {
            contentHeight += m_rowGap;
        }
    }

    const Size finalSize = gridSize(
        constraints,
        { contentWidth, contentHeight });
    const float availableFinalWidth =
        shrink(finalSize.width, m_padding.horizontal());
    const float finalCellWidth =
        shrink(availableFinalWidth, totalColumnGap) /
        static_cast<float>(m_columns);

    std::vector<float> rowOffsets(rows);
    float y = m_padding.top;
    for (std::size_t row = 0; row < rows; ++row)
    {
        rowOffsets[row] = y;
        y += rowHeights[row] + m_rowGap;
    }

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        const std::size_t row = index / m_columns;
        const std::size_t column = index % m_columns;
        childOffsets[index] = {
            m_padding.left +
                static_cast<float>(column) * (finalCellWidth + m_columnGap) +
                itemX(finalCellWidth, childSizes[index].width),
            rowOffsets[row],
        };
    }

    return { contentWidth, contentHeight };
}

inline Size Grid::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return gridSize(constraints, childSize);
}

inline BoxConstraints Grid::itemConstraints(
    const BoxConstraints& constraints,
    float cellWidth) const noexcept
{
    if (!isUnbounded(constraints.maxWidth) &&
        m_crossAxisAlignment == CrossAxisAlignment::Stretch)
    {
        return {
            cellWidth,
            cellWidth,
            0.0f,
            constraints.maxHeight,
        };
    }

    return {
        0.0f,
        isUnbounded(constraints.maxWidth)
            ? constraints.maxWidth
            : cellWidth,
        0.0f,
        constraints.maxHeight,
    };
}

inline float Grid::itemX(
    float cellWidth,
    float itemWidth) const noexcept
{
    return columnChildX(
        cellWidth,
        itemWidth,
        m_crossAxisAlignment);
}

inline GridView::GridView(GridViewOptions options)
    : m_children(std::move(options.children)),
      m_controller(options.controller),
      m_itemBuilder(std::move(options.itemBuilder)),
      m_itemCount(options.itemCount),
      m_itemExtent(
          options.itemExtent.has_value() && *options.itemExtent > 0.0f
              ? options.itemExtent
              : std::nullopt),
      m_cacheExtent(options.cacheExtent < 0.0f ? 0.0f : options.cacheExtent),
      m_columns(options.columns == 0 ? 1 : options.columns),
      m_columnGap(options.columnGap < 0.0f ? 0.0f : options.columnGap),
      m_rowGap(options.rowGap < 0.0f ? 0.0f : options.rowGap),
      m_padding(options.padding),
      m_crossAxisAlignment(options.crossAxisAlignment),
      m_wheelScrollDelta(options.wheelScrollDelta),
      m_showScrollbar(options.showScrollbar),
      m_scrollbarThickness(options.scrollbarThickness),
      m_scrollbarMargin(options.scrollbarMargin),
      m_scrollbarMinThumbHeight(options.scrollbarMinThumbHeight),
      m_scrollbarTrackColor(options.scrollbarTrackColor),
      m_scrollbarThumbColor(options.scrollbarThumbColor)
{
}

inline void GridView::adoptStateFrom(const Widget& previous)
{
    const auto* gridView = dynamic_cast<const GridView*>(&previous);
    if (gridView != nullptr && m_controller == nullptr)
    {
        m_scrollOffset = gridView->m_scrollOffset;
    }
    if (gridView != nullptr)
    {
        m_layoutSize = gridView->m_layoutSize;
        m_viewportHeight = gridView->m_viewportHeight;
        m_scrollbarDragStartY = gridView->m_scrollbarDragStartY;
        m_scrollbarDragStartOffset = gridView->m_scrollbarDragStartOffset;
        m_scrollbarDragging = gridView->m_scrollbarDragging;
    }
}

inline bool GridView::virtualized() const noexcept
{
    return m_itemBuilder && m_itemExtent.has_value();
}

inline std::pair<std::size_t, std::size_t>
GridView::virtualBuildRange(float viewportHeight) const noexcept
{
    if (!virtualized() || m_itemCount == 0)
    {
        return { 0, m_itemCount };
    }

    const float rowStride = *m_itemExtent + m_rowGap;
    const std::size_t rowCount =
        (m_itemCount + m_columns - 1) / m_columns;
    const float effectiveViewport = viewportHeight > 0.0f
        ? viewportHeight
        : 800.0f;
    const float firstPixel = larger(
        0.0f,
        m_scrollOffset - m_padding.top - m_cacheExtent);
    const float lastPixel = larger(
        0.0f,
        m_scrollOffset + effectiveViewport - m_padding.top + m_cacheExtent);
    const std::size_t rawFirstRow =
        static_cast<std::size_t>(firstPixel / rowStride);
    const std::size_t rawLastRow =
        static_cast<std::size_t>(lastPixel / rowStride) + 1;
    const std::size_t firstRow = rawFirstRow < rowCount
        ? rawFirstRow
        : rowCount;
    const std::size_t lastRow = rawLastRow < rowCount
        ? rawLastRow
        : rowCount;
    const std::size_t first = firstRow * m_columns;
    const std::size_t rawLast = lastRow * m_columns;
    const std::size_t last = rawLast < m_itemCount
        ? rawLast
        : m_itemCount;
    return { first, last < first ? first : last };
}

inline WidgetList GridView::buildChildren(BuildContext& context)
{
    if (m_controller != nullptr)
    {
        const MountToken token = mountToken();
        m_controller->bind(
            &context.element(),
            token,
            [this, token] {
                if (token.mounted())
                {
                    if (m_controller != nullptr)
                    {
                        m_scrollOffset = m_controller->offset();
                    }
                    virtualized() ? setState() : markNeedsLayout();
                }
            });
    }

    if (m_itemBuilder)
    {
        const auto range = virtualBuildRange(m_viewportHeight);
        m_firstBuiltIndex = range.first;
        m_lastBuiltIndex = range.second;
        WidgetList result;
        result.reserve(range.second - range.first);
        for (std::size_t index = range.first; index < range.second; ++index)
        {
            WidgetObject child = m_itemBuilder(index);
            result.push_back(makeWidget<detail::VirtualizedItem>(
                index,
                std::move(child)));
        }
        return result;
    }

    return std::move(m_children);
}

inline Size GridView::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    if (virtualized())
    {
        const bool hasBoundedWidth = !isUnbounded(constraints.maxWidth);
        const float totalColumnGap =
            m_columnGap * static_cast<float>(m_columns - 1);
        const float availableWidth = hasBoundedWidth
            ? shrink(
                  constraints.maxWidth,
                  m_padding.horizontal() + scrollbarGutter())
            : 0.0f;
        const float cellWidth = hasBoundedWidth
            ? shrink(availableWidth, totalColumnGap) /
                  static_cast<float>(m_columns)
            : 0.0f;
        const std::size_t rowCount = m_itemCount == 0
            ? 0
            : (m_itemCount + m_columns - 1) / m_columns;
        m_contentHeight = m_padding.vertical() +
            static_cast<float>(rowCount) * *m_itemExtent +
            static_cast<float>(rowCount > 0 ? rowCount - 1 : 0) * m_rowGap;

        const float contentWidth = hasBoundedWidth
            ? constraints.maxWidth
            : m_padding.horizontal() + totalColumnGap + scrollbarGutter();
        const float viewportHeight = fillSize(
            constraints.maxHeight,
            m_contentHeight);
        const Size viewportSize = constraints.constrain({
            contentWidth,
            viewportHeight,
        });
        m_viewportHeight = viewportSize.height;
        if (m_controller != nullptr)
        {
            m_controller->setMetrics(m_contentHeight, m_viewportHeight);
            m_scrollOffset = m_controller->offset();
        }
        else
        {
            clampScrollOffset(m_viewportHeight);
        }

        const auto desiredRange = virtualBuildRange(m_viewportHeight);
        if (desiredRange.first != m_firstBuiltIndex ||
            desiredRange.second != m_lastBuiltIndex)
        {
            const_cast<GridView*>(this)->setState();
        }

        BoxConstraints constraintsForItem =
            itemConstraints(constraints, cellWidth);
        constraintsForItem.minHeight = *m_itemExtent;
        constraintsForItem.maxHeight = *m_itemExtent;
        m_layoutChildSizes.assign(children.size(), Size {});
        m_firstVisibleChild = children.size();
        m_lastVisibleChild = 0;
        const float rowStride = *m_itemExtent + m_rowGap;
        for (std::size_t localIndex = 0;
             localIndex < children.size();
             ++localIndex)
        {
            Element* child = children[localIndex];
            if (child == nullptr)
            {
                continue;
            }
            child->layout(constraintsForItem, canvas);
            m_layoutChildSizes[localIndex] = child->size();

            const std::size_t itemIndex = m_firstBuiltIndex + localIndex;
            const std::size_t row = itemIndex / m_columns;
            const std::size_t column = itemIndex % m_columns;
            const float y = m_padding.top +
                static_cast<float>(row) * rowStride - m_scrollOffset;
            childOffsets[localIndex] = {
                m_padding.left +
                    static_cast<float>(column) *
                        (cellWidth + m_columnGap) +
                    itemX(cellWidth, child->size().width),
                y,
            };
            if (y + *m_itemExtent > 0.0f && y < viewportSize.height)
            {
                if (m_firstVisibleChild == children.size())
                {
                    m_firstVisibleChild = localIndex;
                }
                m_lastVisibleChild = localIndex + 1;
            }
        }
        if (m_firstVisibleChild == children.size())
        {
            m_firstVisibleChild = 0;
            m_lastVisibleChild = 0;
        }
        m_layoutSize = viewportSize;
        return viewportSize;
    }

    const bool hasBoundedWidth = !isUnbounded(constraints.maxWidth);
    const float totalColumnGap =
        m_columnGap * static_cast<float>(m_columns - 1);
    float cellWidth {};
    if (hasBoundedWidth)
    {
        const float availableWidth = shrink(
            constraints.maxWidth,
            m_padding.horizontal() + scrollbarGutter());
        cellWidth = shrink(availableWidth, totalColumnGap) /
            static_cast<float>(m_columns);
    }

    const std::size_t rows = children.empty()
        ? 0
        : (children.size() + m_columns - 1) / m_columns;
    m_layoutChildSizes.assign(children.size(), Size {});
    m_layoutRowHeights.assign(rows, 0.0f);

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        child->layout(itemConstraints(constraints, cellWidth), canvas);
        m_layoutChildSizes[index] = child->size();
        if (!hasBoundedWidth)
        {
            cellWidth = larger(
                cellWidth,
                m_layoutChildSizes[index].width);
        }
        const std::size_t row = index / m_columns;
        m_layoutRowHeights[row] = larger(
            m_layoutRowHeights[row],
            m_layoutChildSizes[index].height);
    }

    float contentHeight = m_padding.vertical();
    for (std::size_t row = 0; row < rows; ++row)
    {
        contentHeight += m_layoutRowHeights[row];
        if (row + 1 < rows)
        {
            contentHeight += m_rowGap;
        }
    }
    m_contentHeight = contentHeight;

    const float contentWidth =
        m_padding.horizontal() +
        cellWidth * static_cast<float>(m_columns) +
        totalColumnGap +
        scrollbarGutter();
    const float viewportWidth = hasBoundedWidth
        ? constraints.maxWidth
        : contentWidth;
    const float viewportHeight = fillSize(
        constraints.maxHeight,
        contentHeight);
    const Size viewportSize = constraints.constrain({
        viewportWidth,
        viewportHeight,
    });

    m_viewportHeight = viewportSize.height;
    if (m_controller != nullptr)
    {
        m_controller->setMetrics(m_contentHeight, m_viewportHeight);
        m_scrollOffset = m_controller->offset();
    }
    else
    {
        clampScrollOffset(m_viewportHeight);
    }

    const float availableFinalWidth = shrink(
        viewportSize.width,
        m_padding.horizontal() + scrollbarGutter());
    const float finalCellWidth = shrink(
        availableFinalWidth,
        totalColumnGap) / static_cast<float>(m_columns);
    m_layoutRowOffsets.resize(rows);
    float y = m_padding.top - m_scrollOffset;
    for (std::size_t row = 0; row < rows; ++row)
    {
        m_layoutRowOffsets[row] = y;
        y += m_layoutRowHeights[row] + m_rowGap;
    }

    std::size_t low {};
    std::size_t high = rows;
    while (low < high)
    {
        const std::size_t middle = low + (high - low) / 2;
        const float bottom = m_layoutRowOffsets[middle] +
            m_layoutRowHeights[middle];
        if (bottom <= 0.0f)
        {
            low = middle + 1;
        }
        else
        {
            high = middle;
        }
    }
    std::size_t firstVisibleRow = low;

    low = firstVisibleRow;
    high = rows;
    while (low < high)
    {
        const std::size_t middle = low + (high - low) / 2;
        if (m_layoutRowOffsets[middle] < viewportSize.height)
        {
            low = middle + 1;
        }
        else
        {
            high = middle;
        }
    }
    std::size_t lastVisibleRow = low;
    if (firstVisibleRow > 0)
    {
        --firstVisibleRow;
    }
    if (lastVisibleRow < rows)
    {
        ++lastVisibleRow;
    }
    m_firstVisibleChild = firstVisibleRow * m_columns;
    const std::size_t visibleEnd = lastVisibleRow * m_columns;
    m_lastVisibleChild = visibleEnd < children.size()
        ? visibleEnd
        : children.size();

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        const std::size_t row = index / m_columns;
        const std::size_t column = index % m_columns;
        childOffsets[index] = {
            m_padding.left +
                static_cast<float>(column) *
                    (finalCellWidth + m_columnGap) +
                itemX(
                    finalCellWidth,
                    m_layoutChildSizes[index].width),
            m_layoutRowOffsets[row],
        };
    }

    m_layoutSize = viewportSize;
    return viewportSize;
}

inline Size GridView::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain(childSize);
}

inline void GridView::beforePaintChildren(
    Canvas& canvas,
    const Size& size)
{
    canvas.pushClipRect({ 0.0f, 0.0f, size.width, size.height });
}

inline void GridView::afterPaintChildren(Canvas& canvas, const Size& size)
{
    m_layoutSize = size;
    canvas.popClip();
    paintScrollbar(canvas, size);
}

inline bool GridView::handlePointerEventCapture(const PointerEvent& event)
{
    if (!needsScrollbar())
    {
        m_scrollbarDragging = false;
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Down:
        {
            const Rect track = scrollbarTrackRect();
            const Rect thumb = scrollbarThumbRect();
            if (track.empty() || !pointInRect(track, event.position))
            {
                return false;
            }

            if (pointInRect(thumb, event.position))
            {
                m_scrollbarDragStartY = event.position.y;
                m_scrollbarDragStartOffset = m_scrollOffset;
            }
            else
            {
                (void)setScrollOffsetFromScrollbar(
                    scrollbarOffsetForThumbY(
                        event.position.y - thumb.height * 0.5f));
                m_scrollbarDragStartY = event.position.y;
                m_scrollbarDragStartOffset = m_scrollOffset;
            }
            m_scrollbarDragging = true;
            markNeedsLayout();
            return true;
        }

    case PointerEventType::Move:
        if (!m_scrollbarDragging)
        {
            return false;
        }
        {
            const Rect track = scrollbarTrackRect();
            const float travel =
                shrink(track.height, scrollbarThumbRect().height);
            if (travel > 0.0f)
            {
                const float delta = event.position.y - m_scrollbarDragStartY;
                const float scrollDelta =
                    delta * shrink(m_contentHeight, m_viewportHeight) / travel;
                (void)setScrollOffsetFromScrollbar(
                    m_scrollbarDragStartOffset + scrollDelta);
            }
            return true;
        }

    case PointerEventType::Up:
    case PointerEventType::Leave:
        if (!m_scrollbarDragging)
        {
            return false;
        }
        m_scrollbarDragging = false;
        markNeedsLayout();
        return true;

    case PointerEventType::Scroll:
    case PointerEventType::DoubleClick:
    case PointerEventType::ContextMenu:
    case PointerEventType::Enter:
    default:
        return false;
    }
}

inline bool GridView::handlePointerEvent(const PointerEvent& event)
{
    if (event.type != PointerEventType::Scroll)
    {
        return false;
    }

    const float delta = -event.scrollDeltaY * m_wheelScrollDelta;
    const bool changed = m_controller != nullptr
        ? m_controller->scrollBy(delta)
        : [this, delta] {
              const float oldOffset = m_scrollOffset;
              m_scrollOffset += delta;
              clampScrollOffset(m_viewportHeight);
              return oldOffset != m_scrollOffset;
          }();
    if (!changed)
    {
        return false;
    }

    if (m_controller != nullptr)
    {
        m_scrollOffset = m_controller->offset();
    }
    virtualized() ? setState() : markNeedsLayout();
    return true;
}

inline std::pair<std::size_t, std::size_t>
GridView::visibleChildRange(std::size_t childCount) const noexcept
{
    const std::size_t first = m_firstVisibleChild < childCount
        ? m_firstVisibleChild
        : childCount;
    const std::size_t last = m_lastVisibleChild < childCount
        ? m_lastVisibleChild
        : childCount;
    return { first, last < first ? first : last };
}

inline BoxConstraints GridView::itemConstraints(
    const BoxConstraints& constraints,
    float cellWidth) const noexcept
{
    const float unboundedHeight = (std::numeric_limits<float>::max)();
    if (!isUnbounded(constraints.maxWidth) &&
        m_crossAxisAlignment == CrossAxisAlignment::Stretch)
    {
        return {
            cellWidth,
            cellWidth,
            0.0f,
            unboundedHeight,
        };
    }

    return {
        0.0f,
        isUnbounded(constraints.maxWidth)
            ? constraints.maxWidth
            : cellWidth,
        0.0f,
        unboundedHeight,
    };
}

inline float GridView::itemX(
    float cellWidth,
    float itemWidth) const noexcept
{
    return columnChildX(
        cellWidth,
        itemWidth,
        m_crossAxisAlignment);
}

inline bool GridView::needsScrollbar() const noexcept
{
    return m_showScrollbar &&
        m_scrollbarThickness > 0.0f &&
        m_contentHeight > m_viewportHeight &&
        m_viewportHeight > 0.0f;
}

inline float GridView::scrollbarGutter() const noexcept
{
    if (!m_showScrollbar || m_scrollbarThickness <= 0.0f)
    {
        return 0.0f;
    }
    return m_scrollbarThickness + m_scrollbarMargin * 2.0f;
}

inline Rect GridView::scrollbarTrackRect() const noexcept
{
    const float trackHeight = shrink(
        m_layoutSize.height,
        m_scrollbarMargin * 2.0f);
    const float trackLeft = m_layoutSize.width -
        m_scrollbarMargin -
        m_scrollbarThickness;
    if (trackHeight <= 0.0f || trackLeft < 0.0f)
    {
        return {};
    }
    return {
        trackLeft,
        m_scrollbarMargin,
        m_scrollbarThickness,
        trackHeight,
    };
}

inline float GridView::scrollbarThumbHeight(float trackHeight) const noexcept
{
    if (m_contentHeight <= 0.0f)
    {
        return trackHeight;
    }
    return smaller(
        trackHeight,
        larger(
            m_scrollbarMinThumbHeight,
            trackHeight * m_viewportHeight / m_contentHeight));
}

inline Rect GridView::scrollbarThumbRect() const noexcept
{
    const Rect track = scrollbarTrackRect();
    if (track.empty())
    {
        return {};
    }

    const float height = scrollbarThumbHeight(track.height);
    const float maxOffset = shrink(m_contentHeight, m_viewportHeight);
    const float scrollRatio = maxOffset <= 0.0f
        ? 0.0f
        : m_scrollOffset / maxOffset;
    return {
        track.x,
        track.y + (track.height - height) * scrollRatio,
        track.width,
        height,
    };
}

inline float GridView::scrollbarOffsetForThumbY(float y) const noexcept
{
    const Rect track = scrollbarTrackRect();
    if (track.empty())
    {
        return 0.0f;
    }

    const float height = scrollbarThumbHeight(track.height);
    const float travel = shrink(track.height, height);
    if (travel <= 0.0f)
    {
        return 0.0f;
    }

    return (y - track.y) * shrink(m_contentHeight, m_viewportHeight) / travel;
}

inline void GridView::paintScrollbar(
    Canvas& canvas,
    const Size& size) const
{
    if (!needsScrollbar())
    {
        return;
    }

    const float trackHeight = shrink(
        size.height,
        m_scrollbarMargin * 2.0f);
    const float trackLeft = size.width -
        m_scrollbarMargin -
        m_scrollbarThickness;
    if (trackHeight <= 0.0f || trackLeft < 0.0f)
    {
        return;
    }

    const Rect trackRect {
        trackLeft,
        m_scrollbarMargin,
        m_scrollbarThickness,
        trackHeight,
    };
    const float radius = m_scrollbarThickness * 0.5f;
    if (m_scrollbarTrackColor.alpha > 0)
    {
        canvas.fillRoundedRect(
            trackRect,
            radius,
            { m_scrollbarTrackColor });
    }

    const float rawThumbHeight =
        trackHeight * m_viewportHeight / m_contentHeight;
    const float thumbHeight = smaller(
        trackHeight,
        larger(m_scrollbarMinThumbHeight, rawThumbHeight));
    const float maxOffset = shrink(m_contentHeight, m_viewportHeight);
    const float scrollRatio = maxOffset <= 0.0f
        ? 0.0f
        : m_scrollOffset / maxOffset;
    const float thumbTop =
        m_scrollbarMargin +
        (trackHeight - thumbHeight) * scrollRatio;

    canvas.fillRoundedRect(
        {
            trackLeft,
            thumbTop,
            m_scrollbarThickness,
            thumbHeight,
        },
        radius,
        { m_scrollbarThumbColor });
}

inline bool GridView::setScrollOffsetFromScrollbar(float offset)
{
    const bool changed = m_controller != nullptr
        ? m_controller->jumpTo(offset)
        : [this, offset] {
              const float oldOffset = m_scrollOffset;
              m_scrollOffset = offset;
              clampScrollOffset(m_viewportHeight);
              return oldOffset != m_scrollOffset;
          }();

    if (!changed)
    {
        return false;
    }

    if (m_controller != nullptr)
    {
        m_scrollOffset = m_controller->offset();
    }
    virtualized() ? setState() : markNeedsLayout();
    return true;
}

inline void GridView::clampScrollOffset(
    float viewportHeight) const noexcept
{
    const float maxOffset = shrink(m_contentHeight, viewportHeight);
    if (m_scrollOffset < 0.0f)
    {
        m_scrollOffset = 0.0f;
    }
    if (m_scrollOffset > maxOffset)
    {
        m_scrollOffset = maxOffset;
    }
}

inline Wrap::Wrap(WrapOptions options)
    : m_children(std::move(options.children)),
      m_spacing(options.spacing < 0.0f ? 0.0f : options.spacing),
      m_runSpacing(options.runSpacing < 0.0f ? 0.0f : options.runSpacing),
      m_padding(options.padding)
{
}

inline WidgetList Wrap::buildChildren(BuildContext&)
{
    return std::move(m_children);
}

inline Size Wrap::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    if (children.empty())
    {
        return constraints.constrain({
            m_padding.horizontal(),
            m_padding.vertical(),
        });
    }

    std::vector<Size> childSizes(children.size());
    const float availableWidth = isUnbounded(constraints.maxWidth)
        ? constraints.maxWidth
        : shrink(constraints.maxWidth, m_padding.horizontal());

    float x {};
    float y {};
    float runHeight {};
    float maxRunWidth {};

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        child->layout(itemConstraints(constraints), canvas);
        childSizes[index] = child->size();

        const float nextX = x <= 0.0f
            ? childSizes[index].width
            : x + m_spacing + childSizes[index].width;
        if (!isUnbounded(availableWidth) &&
            x > 0.0f &&
            nextX > availableWidth)
        {
            maxRunWidth = larger(maxRunWidth, x);
            y += runHeight + m_runSpacing;
            x = 0.0f;
            runHeight = 0.0f;
        }

        const float childX = x <= 0.0f ? 0.0f : x + m_spacing;
        childOffsets[index] = {
            m_padding.left + childX,
            m_padding.top + y,
        };
        x = childX + childSizes[index].width;
        runHeight = larger(runHeight, childSizes[index].height);
    }

    maxRunWidth = larger(maxRunWidth, x);
    const Size contentSize {
        m_padding.horizontal() + maxRunWidth,
        m_padding.vertical() + y + runHeight,
    };
    return contentSize;
}

inline Size Wrap::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return wrapSize(constraints, childSize);
}

inline BoxConstraints Wrap::itemConstraints(
    const BoxConstraints& constraints) const noexcept
{
    const float maxWidth = isUnbounded(constraints.maxWidth)
        ? constraints.maxWidth
        : shrink(constraints.maxWidth, m_padding.horizontal());
    return {
        0.0f,
        maxWidth,
        0.0f,
        constraints.maxHeight,
    };
}

inline ListView::ListView(ListViewOptions options)
    : m_children(std::move(options.children)),
      m_controller(options.controller),
      m_itemBuilder(std::move(options.itemBuilder)),
      m_itemCount(options.itemCount),
      m_itemExtent(
          options.itemExtent.has_value() && *options.itemExtent > 0.0f
              ? options.itemExtent
              : std::nullopt),
      m_estimatedItemExtent(options.estimatedItemExtent),
      m_cacheExtent(options.cacheExtent < 0.0f ? 0.0f : options.cacheExtent),
      m_padding(options.padding),
      m_spacing(options.spacing < 0.0f ? 0.0f : options.spacing),
      m_crossAxisAlignment(options.crossAxisAlignment),
      m_wheelScrollDelta(options.wheelScrollDelta),
      m_showScrollbar(options.showScrollbar),
      m_scrollbarThickness(options.scrollbarThickness),
      m_scrollbarMargin(options.scrollbarMargin),
      m_scrollbarMinThumbHeight(options.scrollbarMinThumbHeight),
      m_scrollbarTrackColor(options.scrollbarTrackColor),
      m_scrollbarThumbColor(options.scrollbarThumbColor)
{
    if (m_estimatedItemExtent &&
        (!m_itemBuilder || options.itemExtent || !m_children.empty() ||
            !std::isfinite(*m_estimatedItemExtent) || *m_estimatedItemExtent <= 0.0f))
    {
        throw std::invalid_argument(
            "Variable-height ListView requires itemBuilder and a finite positive estimatedItemExtent, without itemExtent or children.");
    }
    if (options.itemKey)
    {
        m_itemKey = std::move(options.itemKey);
    }
}

inline ListView ListView::fixedExtent(ListViewOptions options)
{
    if (!options.itemBuilder || !options.itemExtent ||
        !std::isfinite(*options.itemExtent) || *options.itemExtent <= 0.0f ||
        !options.children.empty())
    {
        throw std::invalid_argument(
            "ListView::fixedExtent requires itemBuilder, a finite positive itemExtent and no children.");
    }
    return ListView(std::move(options));
}

template <typename Item, typename Build, typename Key>
inline WidgetObject ListView::items(std::vector<Item> values,
    ListViewItemsOptions options, Build build, Key key)
{
    return items(std::make_shared<const std::vector<Item>>(std::move(values)),
        std::move(options), std::move(build), std::move(key));
}

template <typename Item, typename Build, typename Key>
inline WidgetObject ListView::items(std::shared_ptr<const std::vector<Item>> values,
    ListViewItemsOptions options, Build build, Key key)
{
    if (!values)
    {
        throw std::invalid_argument("ListView::items requires an item snapshot.");
    }

    struct Snapshot
    {
        std::shared_ptr<const std::vector<Item>> values;
        Build build;
        Key key;
    };

    const auto snapshot = std::make_shared<Snapshot>(
        std::move(values), std::move(build), std::move(key));
    ListViewOptions listOptions {
        .itemCount = snapshot->values->size(),
        .itemBuilder = [snapshot](std::size_t row) -> WidgetObject {
            return std::invoke(snapshot->build, (*snapshot->values)[row]);
        },
        .itemExtent = options.estimatedItemExtent && options.itemExtent == 0.0f
            ? std::nullopt
            : std::optional<float>(options.itemExtent),
        .spacing = options.spacing,
        .estimatedItemExtent = options.estimatedItemExtent,
    };
    ListView view = options.estimatedItemExtent
        ? ListView(std::move(listOptions))
        : fixedExtent(std::move(listOptions));
    if (snapshot->values->empty() && options.empty)
    {
        return std::move(options.empty);
    }
    if constexpr (!std::is_same_v<Key, std::nullptr_t>)
    {
        view.m_itemKey = [snapshot](std::size_t row) -> detail::ListItemKey {
            const auto& items = *snapshot->values;
            using KeyValue = decltype(std::invoke(snapshot->key, items[row]));
            if constexpr (std::is_convertible_v<KeyValue, std::size_t>)
            {
                return static_cast<std::size_t>(std::invoke(snapshot->key, items[row]));
            }
            else
            {
                return std::string(std::invoke(snapshot->key, items[row]));
            }
        };
    }
    return WidgetObject(std::move(view));
}

inline void ListView::adoptStateFrom(const Widget& previous)
{
    const auto* listView = dynamic_cast<const ListView*>(&previous);
    if (listView == nullptr)
    {
        return;
    }
    if (m_controller == nullptr)
    {
        m_scrollOffset = listView->m_scrollOffset;
    }
    m_layoutSize = listView->m_layoutSize;
    m_viewportHeight = listView->m_viewportHeight;
    m_scrollbarDragStartY = listView->m_scrollbarDragStartY;
    m_scrollbarDragStartOffset = listView->m_scrollbarDragStartOffset;
    m_scrollbarDragging = listView->m_scrollbarDragging;
    if (m_estimatedItemExtent)
    {
        m_variableRows = listView->m_variableRows;
    }
}

inline bool ListView::managesChildrenDuringLayout() const noexcept
{
    return m_estimatedItemExtent.has_value();
}

inline bool ListView::virtualized() const noexcept
{
    return m_itemBuilder && m_itemExtent.has_value();
}

inline std::pair<std::size_t, std::size_t>
ListView::virtualBuildRange(float viewportHeight) const noexcept
{
    if (!virtualized() || m_itemCount == 0)
    {
        return { 0, m_itemCount };
    }

    const float itemStride = *m_itemExtent + m_spacing;
    const float effectiveViewport = viewportHeight > 0.0f
        ? viewportHeight
        : 800.0f;
    const float firstPixel = larger(
        0.0f,
        m_scrollOffset - m_padding.top - m_cacheExtent);
    const float lastPixel = larger(
        0.0f,
        m_scrollOffset + effectiveViewport - m_padding.top + m_cacheExtent);
    const auto rowAt = [itemStride, count = m_itemCount](float pixel) {
        const double row = static_cast<double>(pixel) / itemStride;
        return row < static_cast<double>(count)
            ? static_cast<std::size_t>(row)
            : count;
    };
    const std::size_t first = rowAt(firstPixel);
    const std::size_t lastRow = rowAt(lastPixel);
    const std::size_t last = lastRow < m_itemCount ? lastRow + 1 : m_itemCount;
    return { first, last < first ? first : last };
}

inline ListView::ListView(WidgetList children)
    : ListView(ListViewOptions {
          .children = std::move(children),
      })
{
}

inline WidgetList ListView::buildChildren(BuildContext& context)
{
    if (m_controller != nullptr)
    {
        const MountToken token = mountToken();
        m_controller->bind(
            &context.element(),
            token,
            [this, token] {
                if (token.mounted())
                {
                    if (m_controller != nullptr)
                    {
                        m_scrollOffset = m_controller->offset();
                    }
                    virtualized() ? setState() : markNeedsLayout();
                }
            });
    }

    if (m_estimatedItemExtent)
    {
        m_refreshVariableRows = true;
        return {};
    }

    if (m_itemBuilder)
    {
        const auto range = virtualBuildRange(m_viewportHeight);
        m_firstBuiltIndex = range.first;
        m_lastBuiltIndex = range.second;
        WidgetList result;
        result.reserve(range.second - range.first);
        for (std::size_t index = range.first; index < range.second; ++index)
        {
            WidgetObject child = m_itemBuilder(index);
            result.push_back(makeWidget<detail::VirtualizedItem>(
                m_itemKey ? m_itemKey(index) : detail::ListItemKey(index),
                std::move(child)));
        }
        return result;
    }

    return std::move(m_children);
}

inline void ListView::VariableRows::configure(std::size_t count,
    float rowEstimate, float rowSpacing, const BoxConstraints& constraints,
    const std::function<detail::ListItemKey(std::size_t)>& itemKey, bool refresh)
{
    std::vector<detail::ListItemKey> nextKeys;
    if (refresh && itemKey)
    {
        nextKeys.reserve(count);
        for (std::size_t index = 0; index < count; ++index)
        {
            nextKeys.push_back(itemKey(index));
        }
    }

    const bool changedKeys = refresh && keys != nextKeys;
    const bool changedWidth = !sameConstraints(itemConstraints, constraints);
    if (!changedKeys && !changedWidth && count == heights.size() &&
        rowEstimate == estimate && rowSpacing == spacing)
    {
        return;
    }

    if (changedWidth || changedKeys)
    {
        std::vector<float> nextHeights(count, -1.0f);
        if (!changedWidth && !keys.empty() && !nextKeys.empty())
        {
            std::unordered_map<detail::ListItemKey, float> measuredByKey;
            for (std::size_t index = 0; index < heights.size(); ++index)
            {
                if (heights[index] >= 0.0f)
                {
                    measuredByKey.emplace(keys[index], heights[index]);
                }
            }
            for (std::size_t index = 0; index < nextKeys.size(); ++index)
            {
                if (const auto entry = measuredByKey.find(nextKeys[index]);
                    entry != measuredByKey.end())
                {
                    nextHeights[index] = entry->second;
                }
            }
        }
        heights = std::move(nextHeights);
    }
    else
    {
        heights.resize(count, -1.0f);
    }
    if (changedKeys)
    {
        keys = std::move(nextKeys);
    }

    estimate = rowEstimate;
    spacing = rowSpacing;
    itemConstraints = constraints;
    corrections.assign(count + 1, 0.0);
    for (std::size_t end = 1; end <= count; ++end)
    {
        if (heights[end - 1] >= 0.0f)
        {
            corrections[end] += heights[end - 1] - estimate;
        }
        const auto parent = end + (end & (~end + 1));
        if (parent <= count)
        {
            corrections[parent] += corrections[end];
        }
    }
}

inline bool ListView::VariableRows::measure(std::size_t index, float height) noexcept
{
    const double oldHeight = heights[index] >= 0.0f ? heights[index] : estimate;
    heights[index] = height;
    const double delta = height - oldHeight;
    if (delta == 0.0)
    {
        return false;
    }
    for (std::size_t end = index + 1; end < corrections.size();
         end += end & (~end + 1))
    {
        corrections[end] += delta;
    }
    return true;
}

inline double ListView::VariableRows::offset(std::size_t index) const noexcept
{
    double result = static_cast<double>(index) * (estimate + spacing);
    for (std::size_t end = index; end != 0; end &= end - 1)
    {
        result += corrections[end];
    }
    return result;
}

inline std::size_t ListView::VariableRows::anchorAt(double pixel) const noexcept
{
    // Binary lifting finds the last row start at or before pixel in O(log n).
    std::size_t index = 0;
    double correction = 0.0;
    for (std::size_t step = std::bit_floor(heights.size()); step != 0; step >>= 1)
    {
        const std::size_t next = index + step;
        if (next <= heights.size() &&
            static_cast<double>(next) * (estimate + spacing) +
                correction + corrections[next] <= pixel)
        {
            index = next;
            correction += corrections[next];
        }
    }
    index = (std::min)(index, heights.size() - 1);
    if (index + 1 < heights.size() && pixel >= offset(index + 1) - spacing)
    {
        // The viewport starts in a gap. Anchor the next row's visible edge.
        ++index;
    }
    return index;
}

inline detail::ListItemKey ListView::VariableRows::keyAt(std::size_t index) const
{
    return keys.empty() ? detail::ListItemKey(index) : keys[index];
}

inline Size ListView::layoutVariableRows(const BoxConstraints& constraints,
    Canvas& canvas, Element& owner) const
{
    if (!m_variableRows)
    {
        m_variableRows = std::make_shared<VariableRows>();
    }
    auto& rows = *m_variableRows;
    const bool refresh = m_refreshVariableRows;
    const auto constraintsForItem = itemConstraints(constraints);
    const double requested = m_controller
        ? m_controller->requestedOffset()
        : m_scrollOffset;
    const double requestedOffset = std::isfinite(requested) ? requested : 0.0;
    const double oldPixel = requestedOffset - rows.topPadding;
    const bool preserveAnchor = !rows.heights.empty() && requestedOffset > 0.0 && oldPixel >= 0.0;
    const std::size_t oldIndex = preserveAnchor ? rows.anchorAt(oldPixel) : 0;
    const double oldInset = preserveAnchor ? oldPixel - rows.offset(oldIndex) : 0.0;
    const std::optional<detail::ListItemKey> oldKey =
        preserveAnchor && refresh && !rows.keys.empty()
            ? std::optional(rows.keys[oldIndex]) : std::nullopt;

    rows.configure(m_itemCount, *m_estimatedItemExtent, m_spacing,
        constraintsForItem, m_itemKey, refresh);
    rows.topPadding = m_padding.top;

    const bool wrapHeight = isUnbounded(constraints.maxHeight);
    const double viewportHeight = constraints.maxHeight;
    const double cache = std::isfinite(m_cacheExtent) ? m_cacheExtent : 0.0;
    const auto contentHeight = [&] {
        return m_padding.vertical() + rows.offset(m_itemCount) -
            (m_itemCount != 0 ? rows.spacing : 0.0);
    };
    const auto clampOffset = [&](double offset) {
        return wrapHeight ? 0.0 :
            std::clamp(offset, 0.0, (std::max)(0.0, contentHeight() - viewportHeight));
    };
    double scrollOffset = clampOffset(requestedOffset);

    auto oldChildren = std::move(owner.m_children);
    owner.m_children.clear();
    std::unordered_map<detail::ListItemKey, std::size_t> oldPositions;
    for (std::size_t index = 0; index < oldChildren.size(); ++index)
    {
        const Widget* widget = oldChildren[index]->widget();
        if (const auto id = widget->reconciliationId())
        {
            oldPositions.emplace(*id, index);
        }
        else if (const auto key = widget->reconciliationKey())
        {
            oldPositions.emplace(std::string(*key), index);
        }
    }

    bool heightChanged = false;
    const auto layOutRow = [&](std::size_t index) {
        auto key = rows.keyAt(index);
        const auto match = oldPositions.find(key);
        auto child = match == oldPositions.end()
            ? nullptr : std::move(oldChildren[match->second]);
        if (refresh || !child)
        {
            WidgetPtr widget = makeWidget<detail::VirtualizedItem>(
                std::move(key), m_itemBuilder(index));
            if (child && child->canUpdateWith(widget.get()))
            {
                child->updateWidget(std::move(widget));
            }
            else
            {
                child = std::make_unique<Element>(std::move(widget),
                    owner.m_repaintCallback, owner.m_windowActions, &owner);
            }
        }
        child->layout(constraintsForItem, canvas);
        heightChanged = rows.measure(index, child->size().height) || heightChanged;
        return child;
    };

    std::size_t first = 0;
    std::deque<std::unique_ptr<Element>> measured;
    const bool viewportReachesRows = viewportHeight > 0.0 &&
        (preserveAnchor || scrollOffset + viewportHeight + cache > m_padding.top);
    if (m_itemCount != 0 && (wrapHeight || viewportReachesRows))
    {
        std::size_t anchor = 0;
        double inset = 0.0;
        if (!wrapHeight)
        {
            anchor = rows.anchorAt(scrollOffset - m_padding.top);
            inset = scrollOffset - m_padding.top - rows.offset(anchor);
            if (preserveAnchor)
            {
                anchor = (std::min)(oldIndex, m_itemCount - 1);
                inset = oldInset;
                if (oldKey && !rows.keys.empty())
                {
                    const auto match = std::find(rows.keys.begin(), rows.keys.end(), *oldKey);
                    if (match != rows.keys.end())
                    {
                        anchor = static_cast<std::size_t>(match - rows.keys.begin());
                    }
                    else
                    {
                        inset = 0.0;
                    }
                }
            }
        }

        first = anchor;
        std::size_t pastLast = anchor + 1;
        measured.push_back(layOutRow(anchor));
        while (true)
        {
            // Measurements before the anchor move its absolute offset, while
            // its position inside the viewport stays the same.
            const double gap = anchor + 1 < m_itemCount ? m_spacing : m_padding.bottom;
            scrollOffset = clampOffset(m_padding.top + rows.offset(anchor) +
                (std::min)(inset, rows.heights[anchor] + gap));
            const double firstTop = m_padding.top + rows.offset(first);
            const double bufferStart = scrollOffset - cache;
            if (first > 0 && (firstTop > bufferStart ||
                (refresh && firstTop == bufferStart && m_spacing == 0.0f &&
                    rows.heights[first - 1] == 0.0f)))
            {
                measured.push_front(layOutRow(--first));
            }
            else if (pastLast < m_itemCount && (wrapHeight ||
                m_padding.top + rows.offset(pastLast) < scrollOffset + viewportHeight + cache))
            {
                measured.push_back(layOutRow(pastLast++));
            }
            else
            {
                break;
            }
        }
    }

    // Recalculate the retained interval after clamping at the new content end.
    // Anything measured outside it contributes a height, but need not stay mounted.
    if (!wrapHeight)
    {
        while (!measured.empty() && m_padding.top + rows.offset(first + 1) <= scrollOffset - cache)
        {
            measured.pop_front();
            ++first;
        }
        while (!measured.empty() && m_padding.top + rows.offset(first + measured.size() - 1) >=
            scrollOffset + viewportHeight + cache)
        {
            measured.pop_back();
        }
    }

    m_contentHeight = static_cast<float>(contentHeight());
    float width = constraints.maxWidth;
    if (isUnbounded(width))
    {
        width = 0.0f;
        for (const auto& child : measured)
        {
            width = larger(width, child->size().width);
        }
        width += m_padding.horizontal() + scrollbarGutter();
    }
    const Size viewport = constraints.constrain({
        width, fillSize(constraints.maxHeight, m_contentHeight),
    });
    m_layoutSize = viewport;
    m_viewportHeight = viewport.height;
    m_scrollOffset = static_cast<float>(scrollOffset);
    clampScrollOffset(m_viewportHeight);
    if (m_controller != nullptr)
    {
        // Apply the corrected offset with the new metrics without scheduling
        // another scroll layout or exposing an intermediate clamped offset.
        m_controller->setLayoutMetrics(m_contentHeight, m_viewportHeight, m_scrollOffset);
    }

    auto& offsets = owner.m_childOffsets;
    offsets.clear();
    offsets.reserve(measured.size());
    owner.m_children.reserve(measured.size());
    m_firstVisibleChild = measured.size();
    m_lastVisibleChild = 0;
    const float availableWidth = shrink(
        viewport.width, m_padding.horizontal() + scrollbarGutter());
    double rowY = m_padding.top + rows.offset(first) - m_scrollOffset;
    for (auto& child : measured)
    {
        const std::size_t local = offsets.size();
        const Size size = child->size();
        if (rowY + size.height > 0.0 && rowY < m_viewportHeight)
        {
            m_firstVisibleChild = (std::min)(m_firstVisibleChild, local);
            m_lastVisibleChild = local + 1;
        }
        offsets.push_back({ m_padding.left + itemX(availableWidth, size.width),
            static_cast<float>(rowY) });
        rowY += size.height + rows.spacing;
        owner.m_children.push_back(std::move(child));
    }
    m_refreshVariableRows = false;
    if (heightChanged)
    {
        owner.markNeedsPaint();
    }
    return viewport;
}

inline Size ListView::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    if (m_estimatedItemExtent && m_element != nullptr)
    {
        return layoutVariableRows(constraints, canvas, *m_element);
    }

    childOffsets.clear();
    childOffsets.resize(children.size());

    if (virtualized())
    {
        m_contentHeight = m_padding.vertical() +
            static_cast<float>(m_itemCount) * *m_itemExtent +
            static_cast<float>(m_itemCount > 0 ? m_itemCount - 1 : 0) *
                m_spacing;
        const float viewportWidth = isUnbounded(constraints.maxWidth)
            ? constraints.minWidth
            : constraints.maxWidth;
        const float viewportHeight = fillSize(
            constraints.maxHeight,
            m_contentHeight);
        const Size viewportSize = constraints.constrain({
            viewportWidth,
            viewportHeight,
        });
        m_viewportHeight = viewportSize.height;
        if (m_controller != nullptr)
        {
            m_controller->setMetrics(m_contentHeight, m_viewportHeight);
            m_scrollOffset = m_controller->offset();
        }
        else
        {
            clampScrollOffset(m_viewportHeight);
        }

        const auto desiredRange = virtualBuildRange(m_viewportHeight);
        if (desiredRange.first != m_firstBuiltIndex ||
            desiredRange.second != m_lastBuiltIndex)
        {
            const_cast<ListView*>(this)->setState();
        }

        BoxConstraints constraintsForItem = itemConstraints(constraints);
        constraintsForItem.minHeight = *m_itemExtent;
        constraintsForItem.maxHeight = *m_itemExtent;
        m_layoutChildSizes.assign(children.size(), Size {});
        m_firstVisibleChild = children.size();
        m_lastVisibleChild = 0;
        const float itemStride = *m_itemExtent + m_spacing;
        const float availableWidth = shrink(
            viewportSize.width,
            m_padding.horizontal() + scrollbarGutter());
        for (std::size_t localIndex = 0;
             localIndex < children.size();
             ++localIndex)
        {
            Element* child = children[localIndex];
            if (child == nullptr)
            {
                continue;
            }
            child->layout(constraintsForItem, canvas);
            m_layoutChildSizes[localIndex] = child->size();
            const std::size_t itemIndex = m_firstBuiltIndex + localIndex;
            const float y = m_padding.top +
                static_cast<float>(itemIndex) * itemStride - m_scrollOffset;
            childOffsets[localIndex] = {
                m_padding.left + itemX(availableWidth, child->size().width),
                y,
            };
            if (y + *m_itemExtent > 0.0f && y < viewportSize.height)
            {
                if (m_firstVisibleChild == children.size())
                {
                    m_firstVisibleChild = localIndex;
                }
                m_lastVisibleChild = localIndex + 1;
            }
        }
        if (m_firstVisibleChild == children.size())
        {
            m_firstVisibleChild = 0;
            m_lastVisibleChild = 0;
        }
        m_layoutSize = viewportSize;
        return viewportSize;
    }

    m_layoutChildSizes.assign(children.size(), Size {});
    float maxItemWidth {};
    float contentHeight = m_padding.top + m_padding.bottom;
    const BoxConstraints constraintsForItem = itemConstraints(constraints);

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        child->layout(constraintsForItem, canvas);
        m_layoutChildSizes[index] = child->size();
        maxItemWidth = larger(
            maxItemWidth,
            m_layoutChildSizes[index].width);
        contentHeight += m_layoutChildSizes[index].height;
        if (index + 1 < children.size())
        {
            contentHeight += m_spacing;
        }
    }

    m_contentHeight = contentHeight;

    const float viewportWidth = isUnbounded(constraints.maxWidth)
        ? maxItemWidth + m_padding.horizontal()
        : constraints.maxWidth;
    const float viewportHeight = fillSize(
        constraints.maxHeight,
        m_contentHeight);
    const Size viewportSize = constraints.constrain({
        viewportWidth,
        viewportHeight,
    });
    m_viewportHeight = viewportSize.height;
    if (m_controller != nullptr)
    {
        m_controller->setMetrics(m_contentHeight, m_viewportHeight);
        m_scrollOffset = m_controller->offset();
    }
    else
    {
        clampScrollOffset(m_viewportHeight);
    }

    float y = m_padding.top - m_scrollOffset;
    m_firstVisibleChild = children.size();
    m_lastVisibleChild = 0;
    for (std::size_t index = 0; index < children.size(); ++index)
    {
        const float itemTop = y;
        const float itemBottom = itemTop + m_layoutChildSizes[index].height;
        if (itemBottom > 0.0f && itemTop < viewportSize.height)
        {
            if (m_firstVisibleChild == children.size())
            {
                m_firstVisibleChild = index;
            }
            m_lastVisibleChild = index + 1;
        }
        childOffsets[index] = {
            m_padding.left +
                itemX(
                    shrink(
                        viewportSize.width,
                        m_padding.horizontal() + scrollbarGutter()),
                    m_layoutChildSizes[index].width),
            y,
        };
        y += m_layoutChildSizes[index].height + m_spacing;
    }

    if (m_firstVisibleChild == children.size())
    {
        m_firstVisibleChild = 0;
        m_lastVisibleChild = 0;
    }
    else
    {
        if (m_firstVisibleChild > 0)
        {
            --m_firstVisibleChild;
        }
        if (m_lastVisibleChild < children.size())
        {
            ++m_lastVisibleChild;
        }
    }

    m_layoutSize = viewportSize;
    return viewportSize;
}

inline Size ListView::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain(childSize);
}

inline void ListView::beforePaintChildren(
    Canvas& canvas,
    const Size& size)
{
    canvas.pushClipRect({ 0.0f, 0.0f, size.width, size.height });
}

inline void ListView::afterPaintChildren(Canvas& canvas, const Size& size)
{
    m_layoutSize = size;
    canvas.popClip();
    paintScrollbar(canvas, size);
}

inline bool ListView::handlePointerEventCapture(const PointerEvent& event)
{
    if (!needsScrollbar())
    {
        m_scrollbarDragging = false;
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Down:
        {
            const Rect track = scrollbarTrackRect();
            const Rect thumb = scrollbarThumbRect();
            if (track.empty() || !pointInRect(track, event.position))
            {
                return false;
            }

            if (pointInRect(thumb, event.position))
            {
                m_scrollbarDragStartY = event.position.y;
                m_scrollbarDragStartOffset = m_scrollOffset;
            }
            else
            {
                (void)setScrollOffsetFromScrollbar(
                    scrollbarOffsetForThumbY(
                        event.position.y - thumb.height * 0.5f));
                m_scrollbarDragStartY = event.position.y;
                m_scrollbarDragStartOffset = m_scrollOffset;
            }
            m_scrollbarDragging = true;
            markNeedsLayout();
            return true;
        }

    case PointerEventType::Move:
        if (!m_scrollbarDragging)
        {
            return false;
        }
        {
            const Rect track = scrollbarTrackRect();
            const float travel =
                shrink(track.height, scrollbarThumbRect().height);
            if (travel > 0.0f)
            {
                const float delta = event.position.y - m_scrollbarDragStartY;
                const float scrollDelta =
                    delta * shrink(m_contentHeight, m_viewportHeight) / travel;
                (void)setScrollOffsetFromScrollbar(
                    m_scrollbarDragStartOffset + scrollDelta);
            }
            return true;
        }

    case PointerEventType::Up:
    case PointerEventType::Leave:
        if (!m_scrollbarDragging)
        {
            return false;
        }
        m_scrollbarDragging = false;
        markNeedsLayout();
        return true;

    case PointerEventType::Scroll:
    case PointerEventType::DoubleClick:
    case PointerEventType::ContextMenu:
    case PointerEventType::Enter:
    default:
        return false;
    }
}

inline bool ListView::handlePointerEvent(const PointerEvent& event)
{
    if (event.type != PointerEventType::Scroll)
    {
        return false;
    }

    const float delta = -event.scrollDeltaY * m_wheelScrollDelta;
    const bool changed = m_controller != nullptr
        ? m_controller->scrollBy(delta)
        : [this, delta] {
              const float oldOffset = m_scrollOffset;
              m_scrollOffset += delta;
              clampScrollOffset(m_viewportHeight);
              return oldOffset != m_scrollOffset;
          }();
    if (changed)
    {
        if (m_controller != nullptr)
        {
            m_scrollOffset = m_controller->offset();
        }
        virtualized() ? setState() : markNeedsLayout();
        return true;
    }

    return false;
}

inline std::pair<std::size_t, std::size_t>
ListView::visibleChildRange(std::size_t childCount) const noexcept
{
    const std::size_t first = m_firstVisibleChild < childCount
        ? m_firstVisibleChild
        : childCount;
    const std::size_t last = m_lastVisibleChild < childCount
        ? m_lastVisibleChild
        : childCount;
    return { first, last < first ? first : last };
}

inline BoxConstraints ListView::itemConstraints(
    const BoxConstraints& constraints) const noexcept
{
    const float maxWidth = isUnbounded(constraints.maxWidth)
        ? constraints.maxWidth
        : shrink(
            constraints.maxWidth,
            m_padding.horizontal() + scrollbarGutter());
    if (shouldStretch(m_crossAxisAlignment, { 0.0f, maxWidth, 0.0f, 0.0f }))
    {
        return {
            maxWidth,
            maxWidth,
            0.0f,
            (std::numeric_limits<float>::max)(),
        };
    }

    return {
        0.0f,
        maxWidth,
        0.0f,
        (std::numeric_limits<float>::max)(),
    };
}

inline float ListView::itemX(
    float width,
    float itemWidth) const noexcept
{
    return columnChildX(
        width,
        itemWidth,
        m_crossAxisAlignment);
}

inline bool ListView::needsScrollbar() const noexcept
{
    return m_showScrollbar &&
        m_scrollbarThickness > 0.0f &&
        m_contentHeight > m_viewportHeight &&
        m_viewportHeight > 0.0f;
}

inline float ListView::scrollbarGutter() const noexcept
{
    if (!m_showScrollbar || m_scrollbarThickness <= 0.0f)
    {
        return 0.0f;
    }

    return m_scrollbarThickness + m_scrollbarMargin * 2.0f;
}

inline Rect ListView::scrollbarTrackRect() const noexcept
{
    const float trackHeight = shrink(
        m_layoutSize.height,
        m_scrollbarMargin * 2.0f);
    const float trackLeft = m_layoutSize.width -
        m_scrollbarMargin -
        m_scrollbarThickness;
    if (trackHeight <= 0.0f || trackLeft < 0.0f)
    {
        return {};
    }
    return {
        trackLeft,
        m_scrollbarMargin,
        m_scrollbarThickness,
        trackHeight,
    };
}

inline float ListView::scrollbarThumbHeight(float trackHeight) const noexcept
{
    if (m_contentHeight <= 0.0f)
    {
        return trackHeight;
    }
    return smaller(
        trackHeight,
        larger(
            m_scrollbarMinThumbHeight,
            trackHeight * m_viewportHeight / m_contentHeight));
}

inline Rect ListView::scrollbarThumbRect() const noexcept
{
    const Rect track = scrollbarTrackRect();
    if (track.empty())
    {
        return {};
    }

    const float height = scrollbarThumbHeight(track.height);
    const float maxOffset = shrink(m_contentHeight, m_viewportHeight);
    const float scrollRatio = maxOffset <= 0.0f
        ? 0.0f
        : m_scrollOffset / maxOffset;
    return {
        track.x,
        track.y + (track.height - height) * scrollRatio,
        track.width,
        height,
    };
}

inline float ListView::scrollbarOffsetForThumbY(float y) const noexcept
{
    const Rect track = scrollbarTrackRect();
    if (track.empty())
    {
        return 0.0f;
    }

    const float height = scrollbarThumbHeight(track.height);
    const float travel = shrink(track.height, height);
    if (travel <= 0.0f)
    {
        return 0.0f;
    }

    return (y - track.y) * shrink(m_contentHeight, m_viewportHeight) / travel;
}

inline void ListView::paintScrollbar(
    Canvas& canvas,
    const Size& size) const
{
    if (!needsScrollbar())
    {
        return;
    }

    const float trackHeight = shrink(
        size.height,
        m_scrollbarMargin * 2.0f);
    if (trackHeight <= 0.0f)
    {
        return;
    }

    const float trackLeft = size.width -
        m_scrollbarMargin -
        m_scrollbarThickness;
    if (trackLeft < 0.0f)
    {
        return;
    }

    const Rect trackRect {
        trackLeft,
        m_scrollbarMargin,
        m_scrollbarThickness,
        trackHeight,
    };
    const float radius = m_scrollbarThickness * 0.5f;

    if (m_scrollbarTrackColor.alpha > 0)
    {
        canvas.fillRoundedRect(
            trackRect,
            radius,
            { m_scrollbarTrackColor });
    }

    const float rawThumbHeight =
        trackHeight * m_viewportHeight / m_contentHeight;
    const float thumbHeight = smaller(
        trackHeight,
        larger(m_scrollbarMinThumbHeight, rawThumbHeight));
    const float maxOffset = shrink(m_contentHeight, m_viewportHeight);
    const float scrollRatio = maxOffset <= 0.0f
        ? 0.0f
        : m_scrollOffset / maxOffset;
    const float thumbTop =
        m_scrollbarMargin +
        (trackHeight - thumbHeight) * scrollRatio;

    canvas.fillRoundedRect(
        {
            trackLeft,
            thumbTop,
            m_scrollbarThickness,
            thumbHeight,
        },
        radius,
        { m_scrollbarThumbColor });
}

inline bool ListView::setScrollOffsetFromScrollbar(float offset)
{
    const bool changed = m_controller != nullptr
        ? m_controller->jumpTo(offset)
        : [this, offset] {
              const float oldOffset = m_scrollOffset;
              m_scrollOffset = offset;
              clampScrollOffset(m_viewportHeight);
              return oldOffset != m_scrollOffset;
          }();

    if (!changed)
    {
        return false;
    }

    if (m_controller != nullptr)
    {
        m_scrollOffset = m_controller->offset();
    }
    virtualized() ? setState() : markNeedsLayout();
    return true;
}

inline void ListView::clampScrollOffset(float viewportHeight) const noexcept
{
    const float maxOffset = shrink(m_contentHeight, viewportHeight);
    if (m_scrollOffset < 0.0f)
    {
        m_scrollOffset = 0.0f;
    }
    if (m_scrollOffset > maxOffset)
    {
        m_scrollOffset = maxOffset;
    }
}

inline Scrollbar::Scrollbar(ScrollbarOptions options)
    : m_controller(options.controller),
      m_child(std::move(options.child).take()),
      m_thumbVisibility(options.thumbVisibility),
      m_trackVisibility(options.trackVisibility),
      m_style(options.style),
      m_thickness(options.thickness),
      m_margin(options.margin),
      m_minThumbHeight(options.minThumbHeight),
      m_trackColor(options.trackColor),
      m_thumbColor(options.thumbColor),
      m_dragThumbColor(options.dragThumbColor)
{
}

inline void Scrollbar::adoptStateFrom(const Widget& previous)
{
    const auto* scrollbar = dynamic_cast<const Scrollbar*>(&previous);
    if (scrollbar == nullptr)
    {
        return;
    }

    m_size = scrollbar->m_size;
    m_dragStartY = scrollbar->m_dragStartY;
    m_dragStartOffset = scrollbar->m_dragStartOffset;
    m_dragging = scrollbar->m_dragging;
}

inline WidgetObject Scrollbar::build(BuildContext& context)
{
    if (m_controller != nullptr)
    {
        const MountToken token = mountToken();
        m_controller->bind(
            &context.element(),
            token,
            [this, token] {
                if (token.mounted())
                {
                    markNeedsLayout();
                }
            });
    }
    return std::move(m_child);
}

inline Size Scrollbar::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    m_size = constraints.constrain(childSize);
    return m_size;
}

inline void Scrollbar::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    m_size = size;
    if (!canScroll() || !m_thumbVisibility)
    {
        return;
    }

    const Rect track = trackRect();
    if (track.empty())
    {
        return;
    }

    const ScrollbarStyle style = effectiveStyle();
    const float radius = style.thickness * 0.5f;
    if (m_trackVisibility && style.trackColor.alpha > 0)
    {
        canvas.fillRoundedRect(
            track,
            radius,
            { style.trackColor });
    }

    canvas.fillRoundedRect(
        thumbRect(),
        radius,
        { m_dragging ? style.dragThumbColor : style.thumbColor });
}

inline bool Scrollbar::handlePointerEventCapture(const PointerEvent& event)
{
    if (!canScroll())
    {
        m_dragging = false;
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Down:
        {
            const Rect thumb = thumbRect();
            const Rect track = trackRect();
            if (!pointInRect(track, event.position))
            {
                return false;
            }

            if (pointInRect(thumb, event.position))
            {
                m_dragStartY = event.position.y;
                m_dragStartOffset = m_controller->offset();
            }
            else
            {
                m_controller->jumpTo(
                    offsetForThumbY(
                        event.position.y - thumb.height * 0.5f));
                m_dragStartY = event.position.y;
                m_dragStartOffset = m_controller->offset();
            }
            m_dragging = true;
            markNeedsLayout();
            return true;
        }

    case PointerEventType::Move:
        if (!m_dragging)
        {
            return false;
        }
        {
            const Rect track = trackRect();
            const float travel = shrink(track.height, thumbRect().height);
            if (travel > 0.0f)
            {
                const float delta =
                    event.position.y - m_dragStartY;
                const float scrollDelta =
                    delta * m_controller->maxScrollOffset() / travel;
                m_controller->jumpTo(m_dragStartOffset + scrollDelta);
                markNeedsLayout();
            }
            return true;
        }

    case PointerEventType::Up:
    case PointerEventType::Leave:
        if (!m_dragging)
        {
            return false;
        }
        m_dragging = false;
        markNeedsLayout();
        return true;

    case PointerEventType::Scroll:
    case PointerEventType::DoubleClick:
    case PointerEventType::Enter:
    default:
        return false;
    }
}

inline ScrollbarStyle Scrollbar::effectiveStyle() const
{
    ScrollbarStyle style = m_style.has_value()
        ? *m_style
        : currentThemeData().components.scrollbar;
    if (m_thickness.has_value())
    {
        style.thickness = *m_thickness;
    }
    if (m_margin.has_value())
    {
        style.margin = *m_margin;
    }
    if (m_minThumbHeight.has_value())
    {
        style.minThumbHeight = *m_minThumbHeight;
    }
    if (m_trackColor.has_value())
    {
        style.trackColor = *m_trackColor;
    }
    if (m_thumbColor.has_value())
    {
        style.thumbColor = *m_thumbColor;
    }
    if (m_dragThumbColor.has_value())
    {
        style.dragThumbColor = *m_dragThumbColor;
    }
    return style;
}

inline bool Scrollbar::canScroll() const noexcept
{
    const ScrollbarStyle style = effectiveStyle();
    return m_controller != nullptr &&
        m_controller->canScroll() &&
        m_size.width > 0.0f &&
        m_size.height > 0.0f &&
        style.thickness > 0.0f;
}

inline Rect Scrollbar::trackRect() const noexcept
{
    const ScrollbarStyle style = effectiveStyle();
    const float height = shrink(m_size.height, style.margin * 2.0f);
    return {
        m_size.width - style.margin - style.thickness,
        style.margin,
        style.thickness,
        height,
    };
}

inline Rect Scrollbar::thumbRect() const noexcept
{
    const Rect track = trackRect();
    const float height = thumbHeight(track.height);
    const float maxOffset = m_controller == nullptr
        ? 0.0f
        : m_controller->maxScrollOffset();
    const float scrollRatio = maxOffset <= 0.0f
        ? 0.0f
        : m_controller->offset() / maxOffset;
    return {
        track.x,
        track.y + (track.height - height) * scrollRatio,
        track.width,
        height,
    };
}

inline float Scrollbar::thumbHeight(float trackHeight) const noexcept
{
    if (m_controller == nullptr ||
        m_controller->contentExtent() <= 0.0f)
    {
        return 0.0f;
    }

    const float rawThumbHeight =
        trackHeight *
        m_controller->viewportExtent() /
        m_controller->contentExtent();
    return smaller(
        trackHeight,
        larger(effectiveStyle().minThumbHeight, rawThumbHeight));
}

inline float Scrollbar::offsetForThumbY(float y) const noexcept
{
    const Rect track = trackRect();
    const float height = thumbHeight(track.height);
    const float travel = shrink(track.height, height);
    if (m_controller == nullptr || travel <= 0.0f)
    {
        return 0.0f;
    }

    const float localY = y - track.y;
    const float ratio = localY <= 0.0f
        ? 0.0f
        : localY >= travel
            ? 1.0f
            : localY / travel;
    return ratio * m_controller->maxScrollOffset();
}

inline Positioned::Positioned(PositionedOptions options)
    : m_left(options.left),
      m_top(options.top),
      m_right(options.right),
      m_bottom(options.bottom),
      m_width(options.width),
      m_height(options.height),
      m_child(std::move(options.child).take())
{
}

inline Positioned::Positioned(
    float left,
    float top,
    WidgetObject child)
    : Positioned(PositionedOptions {
          .left = left,
          .top = top,
          .child = std::move(child),
      })
{
}

inline WidgetObject Positioned::build(BuildContext&)
{
    return std::move(m_child);
}

inline const std::optional<float>& Positioned::left() const noexcept
{
    return m_left;
}

inline const std::optional<float>& Positioned::top() const noexcept
{
    return m_top;
}

inline const std::optional<float>& Positioned::right() const noexcept
{
    return m_right;
}

inline const std::optional<float>& Positioned::bottom() const noexcept
{
    return m_bottom;
}

inline const std::optional<float>& Positioned::width() const noexcept
{
    return m_width;
}

inline const std::optional<float>& Positioned::height() const noexcept
{
    return m_height;
}

inline bool Positioned::hasHorizontalPosition() const noexcept
{
    return m_left.has_value() || m_right.has_value() || m_width.has_value();
}

inline bool Positioned::hasVerticalPosition() const noexcept
{
    return m_top.has_value() || m_bottom.has_value() || m_height.has_value();
}

inline Stack::Stack(WidgetList children)
    : Stack(StackOptions {
          .children = std::move(children),
      })
{
}

inline Stack::Stack(StackOptions options)
    : m_children(std::move(options.children)),
      m_alignment(options.alignment)
{
}

inline WidgetList Stack::buildChildren(BuildContext&)
{
    return std::move(m_children);
}

inline Size Stack::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    childOffsets.resize(children.size());

    std::vector<Size> childSizes(children.size());
    float naturalWidth {};
    float naturalHeight {};

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        if (const Positioned* positioned = positionedOf(child))
        {
            child->layout(
                positionedLooseConstraints(*positioned, constraints),
                canvas);
            childSizes[index] = child->size();
            naturalWidth = larger(
                naturalWidth,
                positioned->left().value_or(0.0f) +
                    childSizes[index].width +
                    positioned->right().value_or(0.0f));
            naturalHeight = larger(
                naturalHeight,
                positioned->top().value_or(0.0f) +
                    childSizes[index].height +
                    positioned->bottom().value_or(0.0f));
            continue;
        }

        child->layout(
            {
                0.0f,
                constraints.maxWidth,
                0.0f,
                constraints.maxHeight,
            },
            canvas);
        childSizes[index] = child->size();
        naturalWidth = larger(naturalWidth, childSizes[index].width);
        naturalHeight = larger(naturalHeight, childSizes[index].height);
    }

    const Size stackSize = constraints.constrain({
        isUnbounded(constraints.maxWidth)
            ? naturalWidth
            : constraints.maxWidth,
        isUnbounded(constraints.maxHeight)
            ? naturalHeight
            : constraints.maxHeight,
    });

    for (std::size_t index = 0; index < children.size(); ++index)
    {
        Element* child = children[index];
        if (child == nullptr)
        {
            continue;
        }

        const Positioned* positioned = positionedOf(child);
        if (positioned != nullptr)
        {
            child->layout(
                positionedConstraints(*positioned, stackSize),
                canvas);
            childSizes[index] = child->size();
        }

        childOffsets[index] = {
            positionedX(
                positioned,
                stackSize.width,
                childSizes[index].width,
                m_alignment),
            positionedY(
                positioned,
                stackSize.height,
                childSizes[index].height,
                m_alignment),
        };
    }

    return stackSize;
}

inline Size Stack::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain(childSize);
}

inline Splitter::Splitter(SplitterOptions options)
    : m_orientation(options.orientation),
      m_first(std::move(options.first).take()),
      m_second(std::move(options.second).take()),
      m_firstExtent(larger(1.0f, options.firstExtent)),
      m_minFirstExtent(larger(0.0f, options.minFirstExtent)),
      m_minSecondExtent(larger(0.0f, options.minSecondExtent)),
      m_style(options.style),
      m_splitterSize(options.splitterSize),
      m_splitterColor(options.splitterColor),
      m_splitterHoverColor(options.splitterHoverColor)
{
}

inline void Splitter::adoptStateFrom(const Widget& previous)
{
    const auto* splitter = dynamic_cast<const Splitter*>(&previous);
    if (splitter == nullptr ||
        splitter->m_orientation != m_orientation)
    {
        return;
    }

    m_firstExtent = splitter->m_firstExtent;
    m_dragging = splitter->m_dragging;
    m_hovered = splitter->m_hovered;
    m_dragOffset = splitter->m_dragOffset;
    m_layoutSize = splitter->m_layoutSize;
}

inline WidgetList Splitter::buildChildren(BuildContext&)
{
    WidgetList children;
    children.reserve(2);
    children.push_back(std::move(m_first));
    children.push_back(std::move(m_second));
    return children;
}

inline Size Splitter::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>& children,
    std::vector<Point>& childOffsets) const
{
    const Size size = constraints.constrain({
        isUnbounded(constraints.maxWidth) ? constraints.minWidth : constraints.maxWidth,
        isUnbounded(constraints.maxHeight) ? constraints.minHeight : constraints.maxHeight,
    });
    m_layoutSize = size;
    childOffsets.clear();
    childOffsets.resize(children.size());

    if (children.size() < 2)
    {
        return size;
    }

    const SplitterStyle style = effectiveStyle();
    const float firstExtent = clampedFirstExtent(size);
    if (horizontal())
    {
        children[0]->layout(
            BoxConstraints::tight({ firstExtent, size.height }),
            canvas);
        children[1]->layout(
            BoxConstraints::tight({
                shrink(size.width, firstExtent + style.splitterSize),
                size.height,
            }),
            canvas);
        childOffsets[0] = {};
        childOffsets[1] = { firstExtent + style.splitterSize, 0.0f };
    }
    else
    {
        children[0]->layout(
            BoxConstraints::tight({ size.width, firstExtent }),
            canvas);
        children[1]->layout(
            BoxConstraints::tight({
                size.width,
                shrink(size.height, firstExtent + style.splitterSize),
            }),
            canvas);
        childOffsets[0] = {};
        childOffsets[1] = { 0.0f, firstExtent + style.splitterSize };
    }

    return size;
}

inline Size Splitter::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    m_layoutSize = constraints.constrain({
        isUnbounded(constraints.maxWidth) ? constraints.minWidth : constraints.maxWidth,
        isUnbounded(constraints.maxHeight) ? constraints.minHeight : constraints.maxHeight,
    });
    return m_layoutSize;
}

inline void Splitter::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    const SplitterStyle style = effectiveStyle();
    canvas.fillRoundedRect(
        splitterRect(size),
        style.splitterSize * 0.5f,
        { m_hovered || m_dragging
            ? style.splitterHoverColor
            : style.splitterColor });
}

inline bool Splitter::handlePointerEventCapture(const PointerEvent& event)
{
    const Rect handle = splitterRect(m_layoutSize);
    const Rect hitHandle = splitterHitRect(m_layoutSize);
    switch (event.type)
    {
    case PointerEventType::Down:
        if (!pointInRect(hitHandle, event.position))
        {
            return false;
        }
        m_dragging = true;
        m_dragOffset = horizontal()
            ? event.position.x - clampedFirstExtent(m_layoutSize)
            : event.position.y - clampedFirstExtent(m_layoutSize);
        markNeedsLayout();
        return true;

    case PointerEventType::Move:
        if (m_dragging)
        {
            m_firstExtent = horizontal()
                ? event.position.x - m_dragOffset
                : event.position.y - m_dragOffset;
            m_firstExtent = clampedFirstExtent(m_layoutSize);
            markNeedsLayout();
            return true;
        }
        {
            const bool hovered = pointInRect(hitHandle, event.position);
            if (hovered != m_hovered)
            {
                m_hovered = hovered;
                markNeedsLayout();
            }
        }
        return false;

    case PointerEventType::Up:
    case PointerEventType::Leave:
        if (m_dragging || m_hovered)
        {
            m_dragging = false;
            m_hovered = false;
            markNeedsLayout();
            return true;
        }
        return false;

    case PointerEventType::ContextMenu:
    case PointerEventType::DoubleClick:
    case PointerEventType::Enter:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline SplitterStyle Splitter::effectiveStyle() const
{
    SplitterStyle style = m_style.has_value()
        ? *m_style
        : currentThemeData().components.splitter;
    if (m_splitterSize.has_value())
    {
        style.splitterSize = larger(1.0f, *m_splitterSize);
    }
    else
    {
        style.splitterSize = larger(1.0f, style.splitterSize);
    }
    if (m_splitterColor.has_value())
    {
        style.splitterColor = *m_splitterColor;
    }
    if (m_splitterHoverColor.has_value())
    {
        style.splitterHoverColor = *m_splitterHoverColor;
    }
    return style;
}

inline bool Splitter::horizontal() const noexcept
{
    return m_orientation == SplitterOrientation::Horizontal;
}

inline float Splitter::availablePrimary(const Size& size) const noexcept
{
    const SplitterStyle style = effectiveStyle();
    return horizontal()
        ? shrink(size.width, style.splitterSize)
        : shrink(size.height, style.splitterSize);
}

inline float Splitter::clampedFirstExtent(const Size& size) const noexcept
{
    const float available = availablePrimary(size);
    const float maxFirst = larger(0.0f, available - m_minSecondExtent);
    if (m_firstExtent < m_minFirstExtent)
    {
        return smaller(m_minFirstExtent, maxFirst);
    }
    if (m_firstExtent > maxFirst)
    {
        return maxFirst;
    }
    return m_firstExtent;
}

inline Rect Splitter::splitterRect(const Size& size) const noexcept
{
    const SplitterStyle style = effectiveStyle();
    const float firstExtent = clampedFirstExtent(size);
    return horizontal()
        ? Rect { firstExtent, 0.0f, style.splitterSize, size.height }
        : Rect { 0.0f, firstExtent, size.width, style.splitterSize };
}

inline Rect Splitter::splitterHitRect(const Size& size) const noexcept
{
    constexpr float minHitSize = 12.0f;
    const Rect visual = splitterRect(size);
    if (horizontal())
    {
        const float hitWidth = larger(visual.width, minHitSize);
        const float extra = (hitWidth - visual.width) * 0.5f;
        return {
            visual.x - extra,
            visual.y,
            hitWidth,
            visual.height,
        };
    }

    const float hitHeight = larger(visual.height, minHitSize);
    const float extra = (hitHeight - visual.height) * 0.5f;
    return {
        visual.x,
        visual.y - extra,
        visual.width,
        hitHeight,
    };
}

inline Expanded::Expanded(ExpandedOptions options)
    : m_child(std::move(options.child).take()),
      m_flex(validFlex(options.flex))
{
}

inline Expanded::Expanded(
    WidgetObject child,
    int flex)
    : Expanded(ExpandedOptions {
          .child = std::move(child),
          .flex = flex,
      })
{
}

inline WidgetObject Expanded::build(BuildContext&)
{
    return std::move(m_child);
}

inline int Expanded::flex() const noexcept
{
    return m_flex;
}

inline Spacer::Spacer(SpacerOptions options) noexcept
    : m_flex(validFlex(options.flex))
{
}

inline Spacer::Spacer(int flex) noexcept
    : Spacer(SpacerOptions {
          .flex = flex,
      })
{
}

inline int Spacer::flex() const noexcept
{
    return m_flex;
}

inline Align::Align(AlignOptions options)
    : m_alignment(options.alignment),
      m_child(std::move(options.child).take())
{
}

inline Align::Align(
    Alignment alignment,
    WidgetObject child)
    : Align(AlignOptions {
          .alignment = alignment,
          .child = std::move(child),
      })
{
}

inline WidgetObject Align::build(BuildContext&)
{
    return std::move(m_child);
}

inline BoxConstraints Align::childConstraints(
    const BoxConstraints& constraints) const
{
    return BoxConstraints::loose({
        constraints.maxWidth,
        constraints.maxHeight,
    });
}

inline Size Align::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain({
        fillSize(constraints.maxWidth, childSize.width),
        fillSize(constraints.maxHeight, childSize.height),
    });
}

inline Point Align::childOffset(
    const Size& size,
    const Size& childSize) const
{
    return {
        alignedOffset(size.width, childSize.width, m_alignment.x),
        alignedOffset(size.height, childSize.height, m_alignment.y),
    };
}

inline Container::Container(
    std::optional<float> width,
    std::optional<float> height,
    BoxDecoration decoration,
    EdgeInsets padding,
    Alignment alignment,
    WidgetObject child)
    : Container(ContainerOptions {
          .width = width,
          .height = height,
          .decoration = decoration,
          .padding = padding,
          .alignment = alignment,
          .child = std::move(child),
      })
{
}

inline Container::Container(ContainerOptions options)
    : m_width(options.width),
      m_height(options.height),
      m_decoration(decorationFromOptions(options)),
      m_padding(options.padding),
      m_alignment(options.alignment),
      m_child(std::move(options.child).take())
{
}

inline WidgetObject Container::build(BuildContext&)
{
    return std::move(m_child);
}

inline bool Container::isRelayoutBoundary() const noexcept
{
    return m_width.has_value() && m_height.has_value();
}

inline std::unique_ptr<RenderObject> Container::createRenderObject() const
{
    return std::make_unique<RenderDecoratedBox>(m_decoration);
}

inline bool Container::updateRenderObject(
    RenderObject& renderObject) const
{
    auto* box = dynamic_cast<RenderDecoratedBox*>(&renderObject);
    if (box == nullptr)
    {
        return false;
    }
    box->update(m_decoration);
    return true;
}

inline BoxConstraints Container::childConstraints(
    const BoxConstraints& constraints) const
{
    const Size size = constraints.constrain({
        m_width.value_or(constraints.maxWidth),
        m_height.value_or(constraints.maxHeight),
    });
    return BoxConstraints::loose(
        deflatedSize(size, m_padding));
}

inline Size Container::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain({
        m_width.value_or(childSize.width + m_padding.horizontal()),
        m_height.value_or(childSize.height + m_padding.vertical()),
    });
}

inline Point Container::childOffset(
    const Size& size,
    const Size& childSize) const
{
    const Size contentSize = deflatedSize(size, m_padding);
    return {
        m_padding.left +
            alignedOffset(contentSize.width, childSize.width, m_alignment.x),
        m_padding.top +
            alignedOffset(contentSize.height, childSize.height, m_alignment.y),
    };
}

inline RepaintBoundary::RepaintBoundary(WidgetObject child)
    : m_child(std::move(child).take())
{
}

inline WidgetObject RepaintBoundary::build(BuildContext&)
{
    return std::move(m_child);
}

inline bool RepaintBoundary::isRepaintBoundary() const noexcept
{
    return true;
}

inline GestureDetector::GestureDetector(GestureDetectorOptions options)
    : m_onTap(std::move(options.onTap)),
      m_onDown(std::move(options.onDown)),
      m_onUp(std::move(options.onUp)),
      m_child(std::move(options.child).take())
{
}

inline GestureDetector::GestureDetector(
    VoidCallback onTap,
    WidgetObject child)
    : GestureDetector(GestureDetectorOptions {
          .onTap = std::move(onTap),
          .child = std::move(child),
      })
{
}

inline GestureDetector::GestureDetector(
    VoidCallback onTap,
    VoidCallback onDown,
    VoidCallback onUp,
    WidgetObject child)
    : GestureDetector(GestureDetectorOptions {
          .onTap = std::move(onTap),
          .onDown = std::move(onDown),
          .onUp = std::move(onUp),
          .child = std::move(child),
      })
{
}

inline WidgetObject GestureDetector::build(BuildContext&)
{
    return std::move(m_child);
}

inline void GestureDetector::adoptStateFrom(const Widget& previous)
{
    const auto* gesture = dynamic_cast<const GestureDetector*>(&previous);
    if (gesture == nullptr)
    {
        return;
    }

    m_pressed = gesture->m_pressed;
}

inline bool GestureDetector::handlePointerEvent(const PointerEvent& event)
{
    switch (event.type)
    {
    case PointerEventType::Down:
        m_pressed = true;
        invokeUserCallback("GestureDetector.onDown", m_onDown);
        return true;

    case PointerEventType::Up:
        if (m_pressed)
        {
            invokeUserCallback("GestureDetector.onUp", m_onUp);
        }
        if (m_pressed)
        {
            invokeUserCallback("GestureDetector.onTap", m_onTap);
        }
        m_pressed = false;
        return true;

    case PointerEventType::Leave:
        m_pressed = false;
        return true;

    case PointerEventType::Move:
    case PointerEventType::DoubleClick:
    default:
        return false;
    }
}

inline MouseRegion::MouseRegion(MouseRegionOptions options)
    : m_onEnter(std::move(options.onEnter)),
      m_onLeave(std::move(options.onLeave)),
      m_child(std::move(options.child).take())
{
}

inline MouseRegion::MouseRegion(
    VoidCallback onEnter,
    VoidCallback onLeave,
    WidgetObject child)
    : MouseRegion(MouseRegionOptions {
          .onEnter = std::move(onEnter),
          .onLeave = std::move(onLeave),
          .child = std::move(child),
      })
{
}

inline WidgetObject MouseRegion::build(BuildContext&)
{
    return std::move(m_child);
}

inline bool MouseRegion::handlePointerEvent(const PointerEvent& event)
{
    switch (event.type)
    {
    case PointerEventType::Enter:
        invokeUserCallback("MouseRegion.onEnter", m_onEnter);
        return true;

    case PointerEventType::Leave:
        invokeUserCallback("MouseRegion.onLeave", m_onLeave);
        return true;

    case PointerEventType::Move:
    case PointerEventType::Down:
    case PointerEventType::Up:
    default:
        return false;
    }
}

inline Tooltip::Tooltip(TooltipOptions options)
    : m_text(std::move(options.text)),
      m_child(std::move(options.child).take()),
      m_width(larger(1.0f, options.width)),
      m_gap(larger(0.0f, options.gap)),
      m_placement(options.placement)
{
}

inline Tooltip::Tooltip(
    std::string text,
    WidgetObject child)
    : Tooltip(TooltipOptions {
          .text = std::move(text),
          .child = std::move(child),
      })
{
}

inline WidgetObject Tooltip::build(BuildContext&)
{
    return MouseRegion({
        .onEnter = [this] {
            showTooltip();
        },
        .onLeave = [this] {
            hideTooltip();
        },
        .child = std::move(m_child),
    });
}

inline void Tooltip::onUnmount() noexcept
{
    hideTooltip();
}

inline void Tooltip::showTooltip()
{
    if (m_handle != 0 || m_text.empty())
    {
        return;
    }

    const std::optional<Rect> anchor = boundsInWindow();
    if (!anchor)
    {
        return;
    }

    constexpr float tooltipFontSize = 12.0f;
    constexpr float tooltipHorizontalPadding = 10.0f;
    constexpr float tooltipVerticalPadding = 7.0f;
    constexpr float tooltipLineHeight = tooltipFontSize * 1.35f;
    const float usableWidth = larger(
        1.0f,
        m_width - tooltipHorizontalPadding * 2.0f);
    const std::size_t charsPerLine = static_cast<std::size_t>(
        larger(1.0f, usableWidth / (tooltipFontSize * 0.55f)));
    std::size_t lineCount = 1;
    std::size_t currentLineChars = 0;
    for (const char character : m_text)
    {
        if (character == '\n')
        {
            ++lineCount;
            currentLineChars = 0;
            continue;
        }

        ++currentLineChars;
        if (currentLineChars >= charsPerLine)
        {
            ++lineCount;
            currentLineChars = 0;
        }
    }
    const float estimatedHeight = larger(
        34.0f,
        tooltipVerticalPadding * 2.0f +
            tooltipLineHeight * static_cast<float>(lineCount));

    m_handle = showPopover({
        .anchor = *anchor,
        .width = m_width,
        .estimatedHeight = estimatedHeight,
        .gap = m_gap,
        .placement = m_placement,
        .padding = EdgeInsets::symmetric(10.0f, 7.0f),
        .decoration = BoxDecoration {
            rgb(35, 43, 58),
            Border::all(rgb(35, 43, 58), 1.0f),
            5.0f,
        },
        .dismissOnOutsideTap = false,
        .closeOnEscape = false,
        .onClosed = [this] {
            m_handle = 0;
        },
        .child = Text(
            m_text,
            Colors::white,
            12.0f),
    });
}

inline void Tooltip::hideTooltip()
{
    if (m_handle != 0)
    {
        const PopoverHandle handle = m_handle;
        m_handle = 0;
        (void)closePopover(handle);
    }
}

inline ContextMenu::ContextMenu(ContextMenuOptions options)
    : m_items(std::move(options.items)),
      m_child(std::move(options.child).take()),
      m_width(larger(1.0f, options.width)),
      m_itemHeight(larger(1.0f, options.itemHeight))
{
}

inline WidgetObject ContextMenu::build(BuildContext&)
{
    return std::move(m_child);
}

inline bool ContextMenu::handlePointerEvent(const PointerEvent& event)
{
    if (event.type != PointerEventType::ContextMenu)
    {
        return false;
    }

    openMenu(event.position);
    return true;
}

inline void ContextMenu::onUnmount() noexcept
{
    closeCurrentMenu(DialogResult::Dismiss);
}

inline WidgetObject ContextMenu::buildMenu()
{
    std::vector<MenuItem> items;
    items.reserve(m_items.size());
    for (const ContextMenuItem& item : m_items)
    {
        items.push_back({
            item.label,
            item.disabled,
        });
    }

    return MenuList({
        .items = std::move(items),
        .onSelected = [this](std::size_t index) {
            select(index);
        },
        .width = m_width,
        .itemHeight = m_itemHeight,
    });
}

inline void ContextMenu::closeCurrentMenu(DialogResult result)
{
    if (m_handle == 0)
    {
        return;
    }

    const PopoverHandle handle = m_handle;
    m_handle = 0;
    (void)closePopover(handle, result);
}

inline void ContextMenu::openMenu(Point localPosition)
{
    if (m_items.empty())
    {
        return;
    }

    closeCurrentMenu(DialogResult::Dismiss);
    (void)closePopover(DialogResult::Dismiss);

    const std::optional<Rect> bounds = boundsInWindow();
    if (!bounds)
    {
        return;
    }

    auto handleState = std::make_shared<PopoverHandle>();
    *handleState = showPopover({
        .anchor = {
            bounds->x + localPosition.x,
            bounds->y + localPosition.y,
            1.0f,
            1.0f,
        },
        .width = m_width,
        .height = larger(
            m_itemHeight,
            static_cast<float>(m_items.size()) * m_itemHeight +
                larger(0.0f, static_cast<float>(m_items.size() - 1)) * 2.0f +
                8.0f),
        .onClosed = [this, handleState] {
            if (m_handle == *handleState)
            {
                m_handle = 0;
            }
        },
        .child = buildMenu(),
    });
    m_handle = *handleState;
}

inline void ContextMenu::select(std::size_t index)
{
    if (index >= m_items.size() || m_items[index].disabled)
    {
        return;
    }

    VoidCallback callback = m_items[index].onSelected;
    closeCurrentMenu(DialogResult::Confirm);
    invokeUserCallback("ContextMenu.onSelected", callback);
}

inline Button::Button(ButtonOptions options)
    : m_label(std::move(options.label)),
      m_contentBuilder(std::move(options.contentBuilder)),
      m_onTap(std::move(options.onTap)),
      m_style(options.style.value_or(ButtonStyle {})),
      m_effectiveStyle(m_style),
      m_hasCustomStyle(options.style.has_value()),
      m_enabled(options.enabled),
      m_icon(options.icon)
{
}

inline Button::Button(
    std::string label,
    VoidCallback onTap)
    : Button(ButtonOptions {
          .label = std::move(label),
          .onTap = std::move(onTap),
      })
{
}

inline Button::Button(
    std::string label,
    VoidCallback onTap,
    ButtonStyle style)
    : Button(ButtonOptions {
          .label = std::move(label),
          .onTap = std::move(onTap),
          .style = style,
      })
{
}

inline Button::Button(
    WidgetBuilder contentBuilder,
    VoidCallback onTap)
    : Button(ButtonOptions {
          .contentBuilder = std::move(contentBuilder),
          .onTap = std::move(onTap),
      })
{
}

inline Button::Button(
    WidgetBuilder contentBuilder,
    VoidCallback onTap,
    ButtonStyle style)
    : Button(ButtonOptions {
          .contentBuilder = std::move(contentBuilder),
          .onTap = std::move(onTap),
          .style = style,
      })
{
}

inline void Button::adoptStateFrom(const Widget& previous)
{
    const auto* button = dynamic_cast<const Button*>(&previous);
    if (button == nullptr)
    {
        return;
    }

    if (!m_enabled)
    {
        if (button->hasFocus())
        {
            button->clearFocus();
        }
        return;
    }

    m_pressPosition = button->m_pressPosition;
    m_hovered = button->m_hovered;
    m_pressed = button->m_pressed;
    m_pressCancelled = button->m_pressCancelled;
}

inline WidgetObject Button::build(BuildContext& context)
{
    const auto& theme = themeOf(context);
    m_effectiveStyle = m_hasCustomStyle ? m_style : theme.components.button;
    if (!m_enabled)
    {
        m_effectiveStyle.decoration.color = theme.colors.surfaceMuted;
        m_effectiveStyle.textStyle.color = theme.colors.textDisabled;
    }

    return Container({
        .width = m_effectiveStyle.width,
        .height = m_effectiveStyle.height,
        .decoration = currentDecoration(),
        .padding = m_effectiveStyle.padding,
        .alignment = Alignments::center,
        .child = buildContent(),
    });
}

inline bool Button::handlePointerEvent(const PointerEvent& event)
{
    if (!m_enabled)
    {
        return false;
    }
    switch (event.type)
    {
    case PointerEventType::Enter:
        setState([this] {
            m_hovered = true;
        });
        return true;

    case PointerEventType::Leave:
        setState([this] {
            m_hovered = false;
            m_pressed = false;
        });
        return true;

    case PointerEventType::Down:
        setState([this] {
            m_pressed = true;
            m_pressCancelled = false;
            m_pressPosition = {};
        });
        m_pressPosition = event.position;
        if (focusable())
        {
            requestFocus(false);
        }
        return true;

    case PointerEventType::Up:
        {
            const bool wasPressed = m_pressed;
            const bool wasCancelled = m_pressCancelled;
            setState([this] {
                m_pressed = false;
                m_pressCancelled = false;
            });
            if (wasPressed && !wasCancelled)
            {
                invokeUserCallback("Button.onTap", m_onTap);
            }
            return true;
        }

    case PointerEventType::DoubleClick:
        return true;

    case PointerEventType::Move:
        if (m_pressed && !m_pressCancelled)
        {
            constexpr float dragCancelThreshold = 4.0f;
            const float dx = event.position.x - m_pressPosition.x;
            const float dy = event.position.y - m_pressPosition.y;
            if (dx * dx + dy * dy >
                dragCancelThreshold * dragCancelThreshold)
            {
                setState([this] {
                    m_pressed = false;
                    m_pressCancelled = true;
                });
                return true;
            }
        }
        return false;

    default:
        return false;
    }
}

inline bool Button::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled || !hasFocus() ||
        event.type != KeyEventType::Down ||
        (event.key != KeyCode::Enter &&
            event.key != KeyCode::Space))
    {
        return false;
    }

    invokeUserCallback("Button.onTap", m_onTap);
    return true;
}

inline bool Button::focusable() const noexcept
{
    return m_enabled && m_effectiveStyle.focusable && static_cast<bool>(m_onTap);
}

inline BoxDecoration Button::currentDecoration() const
{
    if (m_pressed)
    {
        return m_effectiveStyle.pressedDecoration;
    }
    if (m_hovered)
    {
        return m_effectiveStyle.hoverDecoration;
    }
    return m_effectiveStyle.decoration;
}

inline bool Button::paintsFocusIndicator() const noexcept
{
    return m_enabled && m_effectiveStyle.showFocusIndicator && hasFocusVisible();
}

inline void Button::beforePaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!paintsFocusIndicator() || m_effectiveStyle.focusLayerColor.alpha == 0)
    {
        return;
    }

    const BoxDecoration decoration = currentDecoration();
    canvas.fillRoundedRect(
        { 0.0f, 0.0f, size.width, size.height },
        decoration.borderRadius,
        { m_effectiveStyle.focusLayerColor });
}

inline void Button::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!paintsFocusIndicator())
    {
        return;
    }

    const BoxDecoration decoration = currentDecoration();
    paintRoundedBorder(
        canvas,
        { 0.0f, 0.0f, size.width, size.height },
        decoration.borderRadius,
        m_effectiveStyle.focusBorderColor,
        m_effectiveStyle.focusBorderWidth);
}

inline WidgetObject Button::buildContent() const
{
    if (m_contentBuilder)
    {
        return m_contentBuilder();
    }

    const auto& style = m_effectiveStyle.textStyle;
    if (!m_icon)
    {
        return Text({.value = m_label, .style = style});
    }

    auto icon = Icon(*m_icon, 18.0f, style.color);
    if (m_label.empty())
    {
        return icon;
    }
    return Row({
        .mainAxisSize = MainAxisSize::Min,
        .children = Children(std::move(icon), Text({.value = m_label, .style = style})),
        .spacing = 6.0f,
    });
}

inline Tabs::Tabs(TabsOptions options)
    : m_items(std::move(options.items)),
      m_selectedIndex(options.selectedIndex),
      m_onChanged(std::move(options.onChanged)),
      m_itemWidth(larger(1.0f, options.itemWidth)),
      m_height(larger(1.0f, options.height)),
      m_gap(options.gap < 0.0f ? 0.0f : options.gap),
      m_padding(options.padding)
{
    if (m_selectedIndex >= m_items.size())
    {
        m_selectedIndex = 0;
    }
}

inline WidgetObject Tabs::build(BuildContext&)
{
    WidgetList children;
    children.reserve(m_items.size() * 2);
    for (std::size_t index = 0; index < m_items.size(); ++index)
    {
        if (index > 0)
        {
            children.push_back(toWidgetPtr(SizedBox(m_gap, 1.0f)));
        }
        children.push_back(toWidgetPtr(buildTab(index)));
    }

    return Container({
        .color = rgb(236, 241, 248),
        .border = Border::all(rgb(218, 225, 235), 1.0f),
        .borderRadius = 8.0f,
        .padding = m_padding,
        .child = Row(std::move(children)),
    });
}

inline WidgetObject Tabs::buildTab(std::size_t index) const
{
    const bool disabled = index < m_items.size() && m_items[index].disabled;
    return Button(
        m_items[index].label,
        disabled
            ? VoidCallback {}
            : VoidCallback([this, index] {
                  select(index);
              }),
        tabStyle(index));
}

inline ButtonStyle Tabs::tabStyle(std::size_t index) const
{
    const bool selected = index == m_selectedIndex;
    const bool disabled = index < m_items.size() && m_items[index].disabled;
    ButtonStyle style;
    if (disabled)
    {
        style = {
            m_itemWidth,
            m_height,
            EdgeInsets::symmetric(14.0f, 8.0f),
            BoxDecoration {
                rgb(232, 237, 245),
                Border::all(rgb(232, 237, 245), 1.0f),
                6.0f,
            },
            BoxDecoration {
                rgb(232, 237, 245),
                Border::all(rgb(232, 237, 245), 1.0f),
                6.0f,
            },
            BoxDecoration {
                rgb(232, 237, 245),
                Border::all(rgb(232, 237, 245), 1.0f),
                6.0f,
            },
            TextStyle { rgb(142, 153, 170), 13.0f },
        };
        style.focusable = false;
        style.showFocusIndicator = false;
        return style;
    }

    if (selected)
    {
        style = {
            m_itemWidth,
            m_height,
            EdgeInsets::symmetric(14.0f, 8.0f),
            BoxDecoration {
                rgb(42, 112, 246),
                Border::all(rgb(42, 112, 246), 1.0f),
                6.0f,
            },
            BoxDecoration {
                rgb(32, 96, 224),
                Border::all(rgb(32, 96, 224), 1.0f),
                6.0f,
            },
            BoxDecoration {
                rgb(25, 75, 188),
                Border::all(rgb(25, 75, 188), 1.0f),
                6.0f,
            },
            TextStyle { Colors::white, 13.0f },
        };
        style.focusable = false;
        style.showFocusIndicator = false;
        return style;
    }

    style = {
        m_itemWidth,
        m_height,
        EdgeInsets::symmetric(14.0f, 8.0f),
        BoxDecoration {
            Colors::transparent,
            Border::all(Colors::transparent, 1.0f),
            6.0f,
        },
        BoxDecoration {
            Colors::white,
            Border::all(rgb(218, 225, 235), 1.0f),
            6.0f,
        },
        BoxDecoration {
            rgb(226, 233, 244),
            Border::all(rgb(205, 215, 230), 1.0f),
            6.0f,
        },
        TextStyle { rgb(65, 76, 94), 13.0f },
    };
    style.focusable = false;
    style.showFocusIndicator = false;
    return style;
}

inline bool Tabs::handleKeyEvent(const KeyEvent& event)
{
    if (!hasFocus() || event.type != KeyEventType::Down)
    {
        return false;
    }

    switch (event.key)
    {
    case KeyCode::Left:
    case KeyCode::Up:
        if (std::optional<std::size_t> index = nextEnabledIndex(-1))
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::Right:
    case KeyCode::Down:
        if (std::optional<std::size_t> index = nextEnabledIndex(1))
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::Home:
        if (std::optional<std::size_t> index = firstEnabledIndex())
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::End:
        if (std::optional<std::size_t> index = lastEnabledIndex())
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::Enter:
    case KeyCode::Space:
        return m_selectedIndex < m_items.size() &&
            !m_items[m_selectedIndex].disabled;

    default:
        return false;
    }
}

inline bool Tabs::focusable() const noexcept
{
    return firstEnabledIndex().has_value();
}

inline void Tabs::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    paintFocusIndicator(
        canvas,
        { 0.0f, 0.0f, size.width, size.height },
        currentThemeData().focus.borderRadius,
        currentThemeData().focus);
}

inline std::optional<std::size_t> Tabs::firstEnabledIndex() const noexcept
{
    for (std::size_t index = 0; index < m_items.size(); ++index)
    {
        if (!m_items[index].disabled)
        {
            return index;
        }
    }
    return std::nullopt;
}

inline std::optional<std::size_t> Tabs::lastEnabledIndex() const noexcept
{
    for (std::size_t index = m_items.size(); index > 0; --index)
    {
        const std::size_t itemIndex = index - 1;
        if (!m_items[itemIndex].disabled)
        {
            return itemIndex;
        }
    }
    return std::nullopt;
}

inline std::optional<std::size_t> Tabs::nextEnabledIndex(
    int direction) const noexcept
{
    if (m_items.empty())
    {
        return std::nullopt;
    }

    std::size_t index = m_selectedIndex < m_items.size()
        ? m_selectedIndex
        : direction < 0
            ? 0
            : m_items.size() - 1;
    for (std::size_t step = 0; step < m_items.size(); ++step)
    {
        if (direction < 0)
        {
            index = index == 0 ? m_items.size() - 1 : index - 1;
        }
        else
        {
            index = (index + 1) % m_items.size();
        }

        if (!m_items[index].disabled)
        {
            return index;
        }
    }
    return std::nullopt;
}

inline void Tabs::select(std::size_t index) const
{
    if (index >= m_items.size() ||
        m_items[index].disabled ||
        index == m_selectedIndex)
    {
        return;
    }

    invokeUserCallback("Tabs.onChanged", m_onChanged, index);
}

inline SegmentedControl::SegmentedControl(SegmentedControlOptions options)
    : m_items(std::move(options.items)),
      m_selectedIndex(options.selectedIndex),
      m_onChanged(std::move(options.onChanged)),
      m_itemWidth(larger(1.0f, options.itemWidth)),
      m_height(larger(1.0f, options.height)),
      m_padding(options.padding)
{
    if (m_selectedIndex >= m_items.size())
    {
        m_selectedIndex = 0;
    }
}

inline WidgetObject SegmentedControl::build(BuildContext&)
{
    WidgetList children;
    children.reserve(m_items.size());
    for (std::size_t index = 0; index < m_items.size(); ++index)
    {
        children.push_back(toWidgetPtr(buildSegment(index)));
    }

    return Container({
        .color = rgb(241, 245, 250),
        .border = Border::all(rgb(210, 219, 232), 1.0f),
        .borderRadius = 8.0f,
        .padding = m_padding,
        .child = Row(std::move(children)),
    });
}

inline WidgetObject SegmentedControl::buildSegment(std::size_t index) const
{
    const bool disabled = index < m_items.size() && m_items[index].disabled;
    return Button(
        m_items[index].label,
        disabled
            ? VoidCallback {}
            : VoidCallback([this, index] {
                  select(index);
              }),
        segmentStyle(index));
}

inline ButtonStyle SegmentedControl::segmentStyle(std::size_t index) const
{
    const bool selected = index == m_selectedIndex;
    const bool disabled = index < m_items.size() && m_items[index].disabled;
    ButtonStyle style;
    if (disabled)
    {
        style = {
            m_itemWidth,
            m_height,
            EdgeInsets::symmetric(12.0f, 7.0f),
            BoxDecoration {
                Colors::transparent,
                Border::all(Colors::transparent, 1.0f),
                5.0f,
            },
            BoxDecoration {
                Colors::transparent,
                Border::all(Colors::transparent, 1.0f),
                5.0f,
            },
            BoxDecoration {
                Colors::transparent,
                Border::all(Colors::transparent, 1.0f),
                5.0f,
            },
            TextStyle { rgb(154, 164, 179), 13.0f },
        };
        style.focusable = false;
        style.showFocusIndicator = false;
        return style;
    }

    if (selected)
    {
        style = {
            m_itemWidth,
            m_height,
            EdgeInsets::symmetric(12.0f, 7.0f),
            BoxDecoration {
                Colors::white,
                Border::all(rgb(205, 215, 230), 1.0f),
                5.0f,
            },
            BoxDecoration {
                Colors::white,
                Border::all(rgb(190, 203, 222), 1.0f),
                5.0f,
            },
            BoxDecoration {
                rgb(232, 238, 248),
                Border::all(rgb(176, 192, 216), 1.0f),
                5.0f,
            },
            TextStyle { rgb(25, 75, 188), 13.0f },
        };
        style.focusable = false;
        style.showFocusIndicator = false;
        return style;
    }

    style = {
        m_itemWidth,
        m_height,
        EdgeInsets::symmetric(12.0f, 7.0f),
        BoxDecoration {
            Colors::transparent,
            Border::all(Colors::transparent, 1.0f),
            5.0f,
        },
        BoxDecoration {
            rgb(248, 250, 253),
            Border::all(rgb(226, 232, 241), 1.0f),
            5.0f,
        },
        BoxDecoration {
            rgb(232, 238, 248),
            Border::all(rgb(205, 215, 230), 1.0f),
            5.0f,
        },
        TextStyle { rgb(65, 76, 94), 13.0f },
    };
    style.focusable = false;
    style.showFocusIndicator = false;
    return style;
}

inline bool SegmentedControl::handleKeyEvent(const KeyEvent& event)
{
    if (!hasFocus() || event.type != KeyEventType::Down)
    {
        return false;
    }

    switch (event.key)
    {
    case KeyCode::Left:
    case KeyCode::Up:
        if (std::optional<std::size_t> index = nextEnabledIndex(-1))
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::Right:
    case KeyCode::Down:
        if (std::optional<std::size_t> index = nextEnabledIndex(1))
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::Home:
        if (std::optional<std::size_t> index = firstEnabledIndex())
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::End:
        if (std::optional<std::size_t> index = lastEnabledIndex())
        {
            select(*index);
            return true;
        }
        return false;

    case KeyCode::Enter:
    case KeyCode::Space:
        return m_selectedIndex < m_items.size() &&
            !m_items[m_selectedIndex].disabled;

    default:
        return false;
    }
}

inline bool SegmentedControl::focusable() const noexcept
{
    return firstEnabledIndex().has_value();
}

inline void SegmentedControl::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    paintFocusIndicator(
        canvas,
        { 0.0f, 0.0f, size.width, size.height },
        currentThemeData().focus.borderRadius,
        currentThemeData().focus);
}

inline std::optional<std::size_t>
SegmentedControl::firstEnabledIndex() const noexcept
{
    for (std::size_t index = 0; index < m_items.size(); ++index)
    {
        if (!m_items[index].disabled)
        {
            return index;
        }
    }
    return std::nullopt;
}

inline std::optional<std::size_t>
SegmentedControl::lastEnabledIndex() const noexcept
{
    for (std::size_t index = m_items.size(); index > 0; --index)
    {
        const std::size_t itemIndex = index - 1;
        if (!m_items[itemIndex].disabled)
        {
            return itemIndex;
        }
    }
    return std::nullopt;
}

inline std::optional<std::size_t> SegmentedControl::nextEnabledIndex(
    int direction) const noexcept
{
    if (m_items.empty())
    {
        return std::nullopt;
    }

    std::size_t index = m_selectedIndex < m_items.size()
        ? m_selectedIndex
        : direction < 0
            ? 0
            : m_items.size() - 1;
    for (std::size_t step = 0; step < m_items.size(); ++step)
    {
        if (direction < 0)
        {
            index = index == 0 ? m_items.size() - 1 : index - 1;
        }
        else
        {
            index = (index + 1) % m_items.size();
        }

        if (!m_items[index].disabled)
        {
            return index;
        }
    }
    return std::nullopt;
}

inline void SegmentedControl::select(std::size_t index) const
{
    if (index >= m_items.size() ||
        m_items[index].disabled ||
        index == m_selectedIndex)
    {
        return;
    }

    invokeUserCallback("SegmentedControl.onChanged", m_onChanged, index);
}

inline MenuList::MenuList(MenuListOptions options)
    : m_items(std::move(options.items)),
      m_selectedIndex(options.selectedIndex),
      m_onSelected(std::move(options.onSelected)),
      m_width(larger(1.0f, options.width)),
      m_itemHeight(larger(1.0f, options.itemHeight)),
      m_style(options.style.value_or(MenuStyle {})),
      m_effectiveStyle(m_style),
      m_hasCustomStyle(options.style.has_value()),
      m_autofocus(options.autofocus)
{
    if (m_selectedIndex.has_value() &&
        (*m_selectedIndex >= m_items.size() ||
            m_items[*m_selectedIndex].disabled))
    {
        m_selectedIndex.reset();
    }

    m_activeIndex = m_selectedIndex.has_value()
        ? m_selectedIndex
        : firstEnabledIndex();
}

inline void MenuList::adoptStateFrom(const Widget& previous)
{
    const auto* menu = dynamic_cast<const MenuList*>(&previous);
    if (menu == nullptr)
    {
        return;
    }

    if (menu->m_activeIndex.has_value() &&
        *menu->m_activeIndex < m_items.size() &&
        !m_items[*menu->m_activeIndex].disabled)
    {
        m_activeIndex = menu->m_activeIndex;
    }
    m_autofocus = menu->m_autofocus;
}

inline WidgetObject MenuList::build(BuildContext& context)
{
    m_effectiveStyle = m_hasCustomStyle
        ? m_style
        : themeOf(context).components.menu;

    if (m_autofocus && !hasFocus())
    {
        m_autofocus = false;
        requestFocus(true);
    }

    return ListView({
        .itemCount = m_items.size(),
        .itemBuilder = [this](std::size_t index) {
            return buildItem(index);
        },
        .spacing = m_effectiveStyle.spacing,
        .crossAxisAlignment = CrossAxisAlignment::Stretch,
        .showScrollbar = true,
        .scrollbarThickness = m_effectiveStyle.scrollbarThickness,
        .scrollbarMargin = m_effectiveStyle.scrollbarMargin,
    });
}

inline bool MenuList::handleKeyEvent(const KeyEvent& event)
{
    if (event.type != KeyEventType::Down)
    {
        return false;
    }

    switch (event.key)
    {
    case KeyCode::Up:
        return moveActive(-1);

    case KeyCode::Down:
        return moveActive(1);

    case KeyCode::Home:
        if (std::optional<std::size_t> index = firstEnabledIndex())
        {
            setActiveIndex(*index);
            return true;
        }
        return false;

    case KeyCode::End:
        if (std::optional<std::size_t> index = lastEnabledIndex())
        {
            setActiveIndex(*index);
            return true;
        }
        return false;

    case KeyCode::Enter:
    case KeyCode::Space:
        return selectActive();

    case KeyCode::Escape:
        return closePopover(DialogResult::Escape);

    case KeyCode::Backspace:
    case KeyCode::Delete:
    case KeyCode::Left:
    case KeyCode::Right:
    case KeyCode::Tab:
    case KeyCode::A:
    case KeyCode::C:
    case KeyCode::V:
    case KeyCode::X:
    case KeyCode::Unknown:
    default:
        return false;
    }
}

inline bool MenuList::focusable() const noexcept
{
    return firstEnabledIndex().has_value();
}

inline WidgetObject MenuList::buildItem(std::size_t index)
{
    const bool disabled = index >= m_items.size() || m_items[index].disabled;
    const std::string label = index < m_items.size()
        ? m_items[index].label
        : std::string {};
    const ButtonStyle style = itemStyle(index, disabled);
    return MouseRegion({
        .onEnter = disabled
            ? VoidCallback {}
            : VoidCallback([this, index] {
                  setActiveIndex(index);
              }),
        .onLeave = VoidCallback {},
        .child = Button(
            [this, label, textStyle = style.textStyle] {
                return Container({
                    .width = m_width,
                    .alignment = Alignments::centerLeft,
                    .child = Text(label, textStyle),
                });
            },
            disabled
                ? VoidCallback {}
                : VoidCallback([this, index] {
                      invokeUserCallback(
                          "MenuList.onSelected",
                          m_onSelected,
                          index);
                  }),
            style),
    });
}

inline ButtonStyle MenuList::itemStyle(
    std::size_t index,
    bool disabled) const noexcept
{
    ButtonStyle style;
    style.width = m_width;
    style.height = m_itemHeight;
    style.padding = m_effectiveStyle.itemPadding;
    style.textStyle = disabled
        ? m_effectiveStyle.disabledTextStyle
        : m_selectedIndex.has_value() && *m_selectedIndex == index
            ? m_effectiveStyle.selectedTextStyle
            : m_effectiveStyle.textStyle;
    style.focusable = false;
    style.showFocusIndicator = false;

    const bool selected =
        m_selectedIndex.has_value() && *m_selectedIndex == index;
    const bool active =
        m_activeIndex.has_value() && *m_activeIndex == index;

    if (disabled)
    {
        style.decoration = m_effectiveStyle.itemDecoration;
        style.hoverDecoration = style.decoration;
        style.pressedDecoration = style.decoration;
        return style;
    }

    if (active)
    {
        style.decoration = selected
            ? m_effectiveStyle.selectedActiveDecoration
            : m_effectiveStyle.activeDecoration;
        style.hoverDecoration = selected
            ? m_effectiveStyle.selectedActiveHoverDecoration
            : m_effectiveStyle.activeHoverDecoration;
        style.pressedDecoration = selected
            ? m_effectiveStyle.selectedActivePressedDecoration
            : m_effectiveStyle.activePressedDecoration;
        return style;
    }

    if (selected)
    {
        style.decoration = m_effectiveStyle.selectedDecoration;
        style.hoverDecoration = m_effectiveStyle.selectedHoverDecoration;
        style.pressedDecoration = m_effectiveStyle.selectedPressedDecoration;
        return style;
    }

    style.decoration = m_effectiveStyle.itemDecoration;
    style.hoverDecoration = m_effectiveStyle.itemHoverDecoration;
    style.pressedDecoration = m_effectiveStyle.itemPressedDecoration;
    return style;
}


inline std::optional<std::size_t> MenuList::firstEnabledIndex() const noexcept
{
    for (std::size_t index = 0; index < m_items.size(); ++index)
    {
        if (!m_items[index].disabled)
        {
            return index;
        }
    }
    return std::nullopt;
}

inline std::optional<std::size_t> MenuList::lastEnabledIndex() const noexcept
{
    for (std::size_t index = m_items.size(); index > 0; --index)
    {
        const std::size_t itemIndex = index - 1;
        if (!m_items[itemIndex].disabled)
        {
            return itemIndex;
        }
    }
    return std::nullopt;
}

inline std::optional<std::size_t> MenuList::nextEnabledIndex(
    int direction) const noexcept
{
    if (m_items.empty())
    {
        return std::nullopt;
    }

    if (!m_activeIndex.has_value() || *m_activeIndex >= m_items.size())
    {
        return direction < 0 ? lastEnabledIndex() : firstEnabledIndex();
    }

    std::size_t index = *m_activeIndex;
    for (std::size_t step = 0; step < m_items.size(); ++step)
    {
        if (direction < 0)
        {
            index = index == 0 ? m_items.size() - 1 : index - 1;
        }
        else
        {
            index = (index + 1) % m_items.size();
        }

        if (!m_items[index].disabled)
        {
            return index;
        }
    }
    return std::nullopt;
}

inline void MenuList::setActiveIndex(std::size_t index)
{
    if (index >= m_items.size() ||
        m_items[index].disabled ||
        (m_activeIndex.has_value() && *m_activeIndex == index))
    {
        return;
    }

    setState([this, index] {
        m_activeIndex = index;
    });
}

inline bool MenuList::moveActive(int direction)
{
    if (std::optional<std::size_t> index = nextEnabledIndex(direction))
    {
        setActiveIndex(*index);
        return true;
    }
    return false;
}

inline bool MenuList::selectActive()
{
    if (!m_activeIndex.has_value() ||
        *m_activeIndex >= m_items.size() ||
        m_items[*m_activeIndex].disabled)
    {
        return false;
    }

    invokeUserCallback("MenuList.onSelected", m_onSelected, *m_activeIndex);
    return true;
}

inline Select::Select(SelectOptions options)
    : m_items(std::move(options.items)),
      m_selectedIndex(options.selectedIndex),
      m_placeholder(std::move(options.placeholder)),
      m_onChanged(std::move(options.onChanged)),
      m_width(larger(1.0f, options.width)),
      m_height(larger(1.0f, options.height)),
      m_itemHeight(larger(1.0f, options.itemHeight)),
      m_maxMenuHeight(larger(m_itemHeight, options.maxMenuHeight)),
      m_style(options.style.value_or(SelectStyle {})),
      m_effectiveStyle(m_style),
      m_menuStyle(options.menuStyle.value_or(MenuStyle {})),
      m_effectiveMenuStyle(m_menuStyle),
      m_hasCustomStyle(options.style.has_value()),
      m_hasCustomMenuStyle(options.menuStyle.has_value()),
      m_enabled(options.enabled)
{
    if (m_selectedIndex >= m_items.size())
    {
        m_selectedIndex = 0;
    }
}

inline void Select::adoptStateFrom(const Widget& previous)
{
    const auto* select = dynamic_cast<const Select*>(&previous);
    if (select == nullptr)
    {
        return;
    }

    m_restoreFocusVisible = select->m_restoreFocusVisible;
}

inline void Select::onUnmount() noexcept
{
    closeMenu(DialogResult::Dismiss, false);
}

inline WidgetObject Select::build(BuildContext& context)
{
    const ThemeData& theme = themeOf(context);
    m_effectiveStyle = m_hasCustomStyle
        ? m_style
        : theme.components.select;
    m_effectiveMenuStyle = m_hasCustomMenuStyle
        ? m_menuStyle
        : theme.components.menu;

    ButtonStyle style = triggerStyle();
    style.focusable = false;
    style.showFocusIndicator = false;
    return Button(
        [this] {
            return buildTriggerContent();
        },
        m_enabled
            ? VoidCallback([this] {
                  openMenu();
              })
            : VoidCallback {},
        style);
}

inline bool Select::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled ||
        m_items.empty() ||
        event.type != KeyEventType::Down)
    {
        return false;
    }

    switch (event.key)
    {
    case KeyCode::Enter:
    case KeyCode::Space:
    case KeyCode::Down:
    case KeyCode::Up:
        openMenu();
        return true;

    case KeyCode::Backspace:
    case KeyCode::Delete:
    case KeyCode::Left:
    case KeyCode::Right:
    case KeyCode::Home:
    case KeyCode::End:
    case KeyCode::Escape:
    case KeyCode::Tab:
    case KeyCode::A:
    case KeyCode::C:
    case KeyCode::V:
    case KeyCode::X:
    case KeyCode::Unknown:
    default:
        return false;
    }
}

inline bool Select::focusable() const noexcept
{
    return m_enabled && !m_items.empty();
}

inline void Select::beforePaintChildren(
    Canvas&,
    const Size&)
{
}

inline void Select::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    const ButtonStyle style = triggerStyle();
    const Rect rect { 0.0f, 0.0f, size.width, size.height };
    if (style.focusLayerColor.alpha > 0)
    {
        canvas.fillRoundedRect(
            rect,
            style.decoration.borderRadius,
            { style.focusLayerColor });
    }
    paintRoundedBorder(
        canvas,
        rect,
        style.decoration.borderRadius,
        style.focusBorderColor,
        style.focusBorderWidth);
}

inline std::string Select::selectedLabel() const
{
    if (m_items.empty() || m_selectedIndex >= m_items.size())
    {
        return m_placeholder;
    }
    return m_items[m_selectedIndex].label;
}

inline ButtonStyle Select::triggerStyle() const noexcept
{
    ButtonStyle style;
    style.width = m_width;
    style.height = m_height;
    style.padding = m_effectiveStyle.triggerPadding;
    style.decoration = m_enabled
        ? m_effectiveStyle.triggerDecoration
        : m_effectiveStyle.disabledTriggerDecoration;
    style.hoverDecoration = m_enabled
        ? m_effectiveStyle.triggerHoverDecoration
        : m_effectiveStyle.disabledTriggerDecoration;
    style.pressedDecoration = m_enabled
        ? m_effectiveStyle.triggerPressedDecoration
        : m_effectiveStyle.disabledTriggerDecoration;
    style.textStyle = m_enabled
        ? m_effectiveStyle.textStyle
        : m_effectiveStyle.disabledTextStyle;
    style.focusLayerColor = m_effectiveStyle.focusLayerColor;
    style.focusBorderColor = m_effectiveStyle.focusBorderColor;
    style.focusBorderWidth = m_effectiveStyle.focusBorderWidth;
    return style;
}

inline ButtonStyle Select::itemStyle(
    std::size_t index,
    bool disabled) const noexcept
{
    const bool selected = index == m_selectedIndex;
    if (disabled)
    {
        return {
            m_width,
            m_itemHeight,
            EdgeInsets::symmetric(10.0f, 7.0f),
            BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
            BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
            BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
            TextStyle { rgb(154, 164, 179), 13.0f },
        };
    }
    if (selected)
    {
        return {
            m_width,
            m_itemHeight,
            EdgeInsets::symmetric(10.0f, 7.0f),
            BoxDecoration { rgb(235, 242, 255), Border::all(rgb(211, 224, 250), 1.0f), 5.0f },
            BoxDecoration { rgb(224, 235, 255), Border::all(rgb(190, 210, 248), 1.0f), 5.0f },
            BoxDecoration { rgb(210, 226, 255), Border::all(rgb(172, 198, 244), 1.0f), 5.0f },
            TextStyle { rgb(25, 75, 188), 13.0f },
        };
    }
    return {
        m_width,
        m_itemHeight,
        EdgeInsets::symmetric(10.0f, 7.0f),
        BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
        BoxDecoration { rgb(248, 250, 253), Border::all(rgb(226, 232, 241), 1.0f), 5.0f },
        BoxDecoration { rgb(236, 242, 250), Border::all(rgb(210, 219, 232), 1.0f), 5.0f },
        TextStyle { rgb(65, 76, 94), 13.0f },
    };
}

inline WidgetObject Select::buildTriggerContent() const
{
    const bool placeholder =
        m_items.empty() || m_selectedIndex >= m_items.size();
    const auto& labelStyle = !m_enabled
        ? m_effectiveStyle.disabledTextStyle
        : placeholder
            ? m_effectiveStyle.placeholderTextStyle
            : m_effectiveStyle.textStyle;
    return Row(
        Text(selectedLabel(), labelStyle),
        Spacer(),
        Icon(
            IconKind::ChevronDown,
            m_effectiveStyle.iconSize,
            m_enabled
                ? m_effectiveStyle.iconColor
                : m_effectiveStyle.disabledIconColor,
            m_effectiveStyle.iconStrokeWidth));
}

inline WidgetObject Select::buildMenu()
{
    const MountToken token = mountToken();
    return MenuList({
        .items = m_items,
        .selectedIndex = std::optional<std::size_t> { m_selectedIndex },
        .onSelected = [this, token](std::size_t index) {
            if (!token.mounted())
            {
                return;
            }
            select(index);
        },
        .width = m_width,
        .itemHeight = m_itemHeight,
        .style = m_effectiveMenuStyle,
    });
}

inline WidgetObject Select::buildMenuItem(std::size_t index)
{
    const bool disabled = index >= m_items.size() || m_items[index].disabled;
    const std::string label = index < m_items.size()
        ? m_items[index].label
        : std::string {};
    const Color labelColor = disabled
        ? rgb(154, 164, 179)
        : index == m_selectedIndex
            ? rgb(25, 75, 188)
            : rgb(42, 52, 68);
    return Button(
        [this, label, labelColor] {
            return Container({
                .width = m_width,
                .alignment = Alignments::centerLeft,
                .child = Text(
                    label,
                    labelColor,
                    13.0f),
            });
        },
        disabled
            ? VoidCallback {}
            : VoidCallback([this, index] {
                  select(index);
              }),
        itemStyle(index, disabled));
}

inline float Select::menuHeight() const noexcept
{
    const float count = static_cast<float>(m_items.size());
    const float contentHeight =
        count * m_itemHeight +
        (count > 1.0f ? (count - 1.0f) * 2.0f : 0.0f);
    return smaller(m_maxMenuHeight, larger(m_itemHeight, contentHeight + 8.0f));
}

inline void Select::openMenu()
{
    if (!m_enabled || m_items.empty())
    {
        return;
    }

    const std::optional<Rect> anchor = boundsInWindow();
    if (!anchor)
    {
        return;
    }

    closeMenu(DialogResult::Dismiss, false);
    m_restoreFocusVisible = hasFocusVisible();
    requestFocus(m_restoreFocusVisible);
    const MountToken token = mountToken();
    auto handleState = std::make_shared<PopoverHandle>();
    *handleState = showPopover({
        .anchor = *anchor,
        .width = m_width,
        .height = menuHeight(),
        .onClosed = [this, token, handleState] {
            if (!token.mounted())
            {
                return;
            }
            if (m_menuHandle != *handleState)
            {
                return;
            }
            m_menuHandle = 0;
            requestFocus(m_restoreFocusVisible);
        },
        .child = buildMenu(),
    });
    m_menuHandle = *handleState;
}

inline void Select::closeMenu(
    DialogResult result,
    bool restoreFocus)
{
    if (m_menuHandle == 0)
    {
        return;
    }

    const PopoverHandle handle = m_menuHandle;
    m_menuHandle = 0;
    (void)closePopover(handle, result);
    if (restoreFocus && mounted())
    {
        requestFocus(m_restoreFocusVisible);
    }
}

inline void Select::select(std::size_t index)
{
    if (index >= m_items.size() ||
        m_items[index].disabled)
    {
        return;
    }

    m_selectedIndex = index;
    closeMenu(DialogResult::Confirm);
    invokeUserCallback("Select.onChanged", m_onChanged, index);
}

inline Dropdown::Dropdown(DropdownOptions options)
    : m_label(std::move(options.label)),
      m_items(std::move(options.items)),
      m_onSelected(std::move(options.onSelected)),
      m_width(larger(1.0f, options.width)),
      m_menuWidth(larger(1.0f, options.menuWidth)),
      m_height(larger(1.0f, options.height)),
      m_itemHeight(larger(1.0f, options.itemHeight)),
      m_maxMenuHeight(larger(m_itemHeight, options.maxMenuHeight)),
      m_style(options.style.value_or(DropdownStyle {})),
      m_effectiveStyle(m_style),
      m_menuStyle(options.menuStyle.value_or(MenuStyle {})),
      m_effectiveMenuStyle(m_menuStyle),
      m_hasCustomStyle(options.style.has_value()),
      m_hasCustomMenuStyle(options.menuStyle.has_value()),
      m_enabled(options.enabled)
{
}

inline void Dropdown::adoptStateFrom(const Widget& previous)
{
    const auto* dropdown = dynamic_cast<const Dropdown*>(&previous);
    if (dropdown == nullptr)
    {
        return;
    }

    m_restoreFocusVisible = dropdown->m_restoreFocusVisible;
}

inline void Dropdown::onUnmount() noexcept
{
    closeMenu(DialogResult::Dismiss, false);
}

inline WidgetObject Dropdown::build(BuildContext& context)
{
    const ThemeData& theme = themeOf(context);
    m_effectiveStyle = m_hasCustomStyle
        ? m_style
        : theme.components.dropdown;
    m_effectiveMenuStyle = m_hasCustomMenuStyle
        ? m_menuStyle
        : theme.components.menu;

    ButtonStyle style = triggerStyle();
    style.focusable = false;
    style.showFocusIndicator = false;
    return Button(
        [this] {
            return buildTriggerContent();
        },
        m_enabled
            ? VoidCallback([this] {
                  openMenu();
              })
            : VoidCallback {},
        style);
}

inline bool Dropdown::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled ||
        m_items.empty() ||
        event.type != KeyEventType::Down)
    {
        return false;
    }

    switch (event.key)
    {
    case KeyCode::Enter:
    case KeyCode::Space:
    case KeyCode::Down:
    case KeyCode::Up:
        openMenu();
        return true;

    case KeyCode::Backspace:
    case KeyCode::Delete:
    case KeyCode::Left:
    case KeyCode::Right:
    case KeyCode::Home:
    case KeyCode::End:
    case KeyCode::Escape:
    case KeyCode::Tab:
    case KeyCode::A:
    case KeyCode::C:
    case KeyCode::V:
    case KeyCode::X:
    case KeyCode::Unknown:
    default:
        return false;
    }
}

inline bool Dropdown::focusable() const noexcept
{
    return m_enabled && !m_items.empty();
}

inline void Dropdown::beforePaintChildren(
    Canvas&,
    const Size&)
{
}

inline void Dropdown::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    const ButtonStyle style = triggerStyle();
    const Rect rect { 0.0f, 0.0f, size.width, size.height };
    if (style.focusLayerColor.alpha > 0)
    {
        canvas.fillRoundedRect(
            rect,
            style.decoration.borderRadius,
            { style.focusLayerColor });
    }
    paintRoundedBorder(
        canvas,
        rect,
        style.decoration.borderRadius,
        style.focusBorderColor,
        style.focusBorderWidth);
}

inline ButtonStyle Dropdown::triggerStyle() const noexcept
{
    ButtonStyle style;
    style.width = m_width;
    style.height = m_height;
    style.padding = m_effectiveStyle.triggerPadding;
    style.decoration = m_enabled
        ? m_effectiveStyle.triggerDecoration
        : m_effectiveStyle.disabledTriggerDecoration;
    style.hoverDecoration = m_enabled
        ? m_effectiveStyle.triggerHoverDecoration
        : m_effectiveStyle.disabledTriggerDecoration;
    style.pressedDecoration = m_enabled
        ? m_effectiveStyle.triggerPressedDecoration
        : m_effectiveStyle.disabledTriggerDecoration;
    style.textStyle = m_enabled
        ? m_effectiveStyle.textStyle
        : m_effectiveStyle.disabledTextStyle;
    style.focusLayerColor = m_effectiveStyle.focusLayerColor;
    style.focusBorderColor = m_effectiveStyle.focusBorderColor;
    style.focusBorderWidth = m_effectiveStyle.focusBorderWidth;
    return style;
}

inline ButtonStyle Dropdown::itemStyle(bool disabled) const noexcept
{
    if (disabled)
    {
        return {
            m_menuWidth,
            m_itemHeight,
            EdgeInsets::symmetric(10.0f, 7.0f),
            BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
            BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
            BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
            TextStyle { rgb(154, 164, 179), 13.0f },
        };
    }
    return {
        m_menuWidth,
        m_itemHeight,
        EdgeInsets::symmetric(10.0f, 7.0f),
        BoxDecoration { Colors::transparent, Border::all(Colors::transparent, 1.0f), 5.0f },
        BoxDecoration { rgb(248, 250, 253), Border::all(rgb(226, 232, 241), 1.0f), 5.0f },
        BoxDecoration { rgb(236, 242, 250), Border::all(rgb(210, 219, 232), 1.0f), 5.0f },
        TextStyle { rgb(65, 76, 94), 13.0f },
    };
}

inline WidgetObject Dropdown::buildTriggerContent() const
{
    const auto& labelStyle = m_enabled
        ? m_effectiveStyle.textStyle
        : m_effectiveStyle.disabledTextStyle;
    return Row(
        Text(m_label, labelStyle),
        Spacer(),
        Icon(
            IconKind::ChevronDown,
            m_effectiveStyle.iconSize,
            m_enabled
                ? m_effectiveStyle.iconColor
                : m_effectiveStyle.disabledIconColor,
            m_effectiveStyle.iconStrokeWidth));
}

inline WidgetObject Dropdown::buildMenu()
{
    const MountToken token = mountToken();
    return MenuList({
        .items = m_items,
        .onSelected = [this, token](std::size_t index) {
            if (!token.mounted())
            {
                return;
            }
            select(index);
        },
        .width = m_menuWidth,
        .itemHeight = m_itemHeight,
        .style = m_effectiveMenuStyle,
    });
}

inline WidgetObject Dropdown::buildMenuItem(std::size_t index)
{
    const bool disabled = index >= m_items.size() || m_items[index].disabled;
    const std::string label = index < m_items.size()
        ? m_items[index].label
        : std::string {};
    const Color labelColor = disabled
        ? rgb(154, 164, 179)
        : rgb(42, 52, 68);
    return Button(
        [this, label, labelColor] {
            return Container({
                .width = m_menuWidth,
                .alignment = Alignments::centerLeft,
                .child = Text(
                    label,
                    labelColor,
                    13.0f),
            });
        },
        disabled
            ? VoidCallback {}
            : VoidCallback([this, index] {
                  select(index);
              }),
        itemStyle(disabled));
}

inline float Dropdown::menuHeight() const noexcept
{
    const float count = static_cast<float>(m_items.size());
    const float contentHeight =
        count * m_itemHeight +
        (count > 1.0f ? (count - 1.0f) * 2.0f : 0.0f);
    return smaller(m_maxMenuHeight, larger(m_itemHeight, contentHeight + 8.0f));
}

inline void Dropdown::openMenu()
{
    if (!m_enabled || m_items.empty())
    {
        return;
    }

    const std::optional<Rect> anchor = boundsInWindow();
    if (!anchor)
    {
        return;
    }

    closeMenu(DialogResult::Dismiss, false);
    m_restoreFocusVisible = hasFocusVisible();
    requestFocus(m_restoreFocusVisible);
    const MountToken token = mountToken();
    auto handleState = std::make_shared<PopoverHandle>();
    *handleState = showPopover({
        .anchor = *anchor,
        .width = m_menuWidth,
        .height = menuHeight(),
        .onClosed = [this, token, handleState] {
            if (!token.mounted())
            {
                return;
            }
            if (m_menuHandle != *handleState)
            {
                return;
            }
            m_menuHandle = 0;
            requestFocus(m_restoreFocusVisible);
        },
        .child = buildMenu(),
    });
    m_menuHandle = *handleState;
}

inline void Dropdown::closeMenu(
    DialogResult result,
    bool restoreFocus)
{
    if (m_menuHandle == 0)
    {
        return;
    }

    const PopoverHandle handle = m_menuHandle;
    m_menuHandle = 0;
    (void)closePopover(handle, result);
    if (restoreFocus && mounted())
    {
        requestFocus(m_restoreFocusVisible);
    }
}

inline void Dropdown::select(std::size_t index)
{
    if (index >= m_items.size() ||
        m_items[index].disabled)
    {
        return;
    }

    closeMenu(DialogResult::Confirm);
    invokeUserCallback("Dropdown.onSelected", m_onSelected, index);
}

inline Checkbox::Checkbox(CheckboxOptions options)
    : m_value(options.value),
      m_onChanged(std::move(options.onChanged)),
      m_size(larger(1.0f, options.size)),
      m_activeColor(options.activeColor),
      m_borderColor(options.borderColor),
      m_fillColor(options.fillColor),
      m_checkColor(options.checkColor),
      m_enabled(options.enabled)
{
}

inline void Checkbox::adoptStateFrom(const Widget& previous)
{
    const auto* checkbox = dynamic_cast<const Checkbox*>(&previous);
    if (checkbox == nullptr)
    {
        return;
    }

    m_hovered = checkbox->m_hovered;
    m_pressed = checkbox->m_pressed;
}

inline std::unique_ptr<RenderObject> Checkbox::createRenderObject() const
{
    return std::make_unique<RenderCheckbox>(
        m_value,
        m_enabled,
        m_hovered,
        m_pressed,
        m_size,
        m_activeColor,
        m_borderColor,
        m_fillColor,
        m_checkColor);
}

inline bool Checkbox::handlePointerEvent(const PointerEvent& event)
{
    if (!m_enabled)
    {
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Enter:
        setState([this] {
            m_hovered = true;
        });
        return true;

    case PointerEventType::Leave:
        setState([this] {
            m_hovered = false;
            m_pressed = false;
        });
        return true;

    case PointerEventType::Down:
        setState([this] {
            m_pressed = true;
        });
        requestFocus(false);
        return true;

    case PointerEventType::Up:
        {
            const bool wasPressed = m_pressed;
            setState([this] {
                m_pressed = false;
            });
            if (wasPressed)
            {
                toggle();
            }
            return true;
        }

    case PointerEventType::DoubleClick:
        return true;

    case PointerEventType::Move:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline bool Checkbox::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled || !hasFocus() || !isActivationKey(event))
    {
        return false;
    }

    toggle();
    return true;
}

inline bool Checkbox::focusable() const noexcept
{
    return m_enabled && static_cast<bool>(m_onChanged);
}

inline void Checkbox::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    const float side = smaller(size.width, size.height);
    const Rect rect {
        (size.width - side) * 0.5f,
        (size.height - side) * 0.5f,
        side,
        side,
    };
    paintFocusIndicator(
        canvas,
        rect,
        smaller(5.0f, side * 0.25f),
        currentThemeData().focus);
}

inline void Checkbox::toggle()
{
    setState([this] {
        m_value = !m_value;
    });
    invokeUserCallback("Checkbox.onChanged", m_onChanged, m_value);
}

inline Switch::Switch(SwitchOptions options)
    : m_value(options.value),
      m_onChanged(std::move(options.onChanged)),
      m_width(larger(1.0f, options.width)),
      m_height(larger(1.0f, options.height)),
      m_activeTrackColor(options.activeTrackColor),
      m_inactiveTrackColor(options.inactiveTrackColor),
      m_thumbColor(options.thumbColor),
      m_enabled(options.enabled)
{
}

inline void Switch::adoptStateFrom(const Widget& previous)
{
    const auto* switchWidget = dynamic_cast<const Switch*>(&previous);
    if (switchWidget == nullptr)
    {
        return;
    }

    m_hovered = switchWidget->m_hovered;
    m_pressed = switchWidget->m_pressed;
}

inline std::unique_ptr<RenderObject> Switch::createRenderObject() const
{
    return std::make_unique<RenderSwitch>(
        m_value,
        m_enabled,
        m_hovered,
        m_pressed,
        m_width,
        m_height,
        m_activeTrackColor,
        m_inactiveTrackColor,
        m_thumbColor);
}

inline bool Switch::handlePointerEvent(const PointerEvent& event)
{
    if (!m_enabled)
    {
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Enter:
        setState([this] {
            m_hovered = true;
        });
        return true;

    case PointerEventType::Leave:
        setState([this] {
            m_hovered = false;
            m_pressed = false;
        });
        return true;

    case PointerEventType::Down:
        setState([this] {
            m_pressed = true;
        });
        requestFocus(false);
        return true;

    case PointerEventType::Up:
        {
            const bool wasPressed = m_pressed;
            setState([this] {
                m_pressed = false;
            });
            if (wasPressed)
            {
                toggle();
            }
            return true;
        }

    case PointerEventType::DoubleClick:
        return true;

    case PointerEventType::Move:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline bool Switch::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled || !hasFocus() || !isActivationKey(event))
    {
        return false;
    }

    toggle();
    return true;
}

inline bool Switch::focusable() const noexcept
{
    return m_enabled && static_cast<bool>(m_onChanged);
}

inline void Switch::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    paintFocusIndicator(
        canvas,
        { 0.0f, 0.0f, size.width, size.height },
        size.height * 0.5f,
        currentThemeData().focus);
}

inline void Switch::toggle()
{
    setState([this] {
        m_value = !m_value;
    });
    invokeUserCallback("Switch.onChanged", m_onChanged, m_value);
}

inline Radio::Radio(RadioOptions options)
    : m_selected(options.selected),
      m_onChanged(std::move(options.onChanged)),
      m_size(larger(1.0f, options.size)),
      m_activeColor(options.activeColor),
      m_borderColor(options.borderColor),
      m_fillColor(options.fillColor),
      m_enabled(options.enabled)
{
}

inline void Radio::adoptStateFrom(const Widget& previous)
{
    const auto* radio = dynamic_cast<const Radio*>(&previous);
    if (radio == nullptr)
    {
        return;
    }

    m_hovered = radio->m_hovered;
    m_pressed = radio->m_pressed;
}

inline std::unique_ptr<RenderObject> Radio::createRenderObject() const
{
    return std::make_unique<RenderRadio>(
        m_selected,
        m_enabled,
        m_hovered,
        m_pressed,
        m_size,
        m_activeColor,
        m_borderColor,
        m_fillColor);
}

inline bool Radio::handlePointerEvent(const PointerEvent& event)
{
    if (!m_enabled)
    {
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Enter:
        setState([this] {
            m_hovered = true;
        });
        return true;

    case PointerEventType::Leave:
        setState([this] {
            m_hovered = false;
            m_pressed = false;
        });
        return true;

    case PointerEventType::Down:
        setState([this] {
            m_pressed = true;
        });
        requestFocus(false);
        return true;

    case PointerEventType::Up:
        {
            const bool wasPressed = m_pressed;
            setState([this] {
                m_pressed = false;
            });
            if (wasPressed)
            {
                selectByInput();
            }
            return true;
        }

    case PointerEventType::DoubleClick:
        return true;

    case PointerEventType::Move:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline bool Radio::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled || !hasFocus() || !isActivationKey(event))
    {
        return false;
    }

    selectByInput();
    return true;
}

inline bool Radio::focusable() const noexcept
{
    return m_enabled && static_cast<bool>(m_onChanged);
}

inline void Radio::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    const float side = smaller(size.width, size.height);
    const Rect rect {
        (size.width - side) * 0.5f,
        (size.height - side) * 0.5f,
        side,
        side,
    };
    paintFocusIndicator(
        canvas,
        rect,
        side * 0.5f,
        currentThemeData().focus);
}

inline void Radio::selectByInput()
{
    if (!m_selected)
    {
        setState([this] {
            m_selected = true;
        });
        invokeUserCallback("Radio.onChanged", m_onChanged, true);
    }
}

inline AnimatedBuilder::AnimatedBuilder(AnimatedBuilderOptions options)
    : m_controller(options.durationSeconds),
      m_curve(options.curve),
      m_autoStart(options.autoStart),
      m_repeat(options.repeat),
      m_reverse(options.reverse),
      m_builder(std::move(options.builder))
{
}

inline WidgetObject AnimatedBuilder::build(BuildContext&)
{
    startIfNeeded();
    if (m_controller.isAnimating())
    {
        requestFrame();
    }
    if (!m_builder)
    {
        return nullptr;
    }
    return m_builder(transformCurve(m_curve, m_controller.value()));
}

inline bool AnimatedBuilder::handleFrameEvent(const FrameEvent& event)
{
    const bool changed = m_controller.tick(event);
    if (changed)
    {
        setState();
    }
    if (m_controller.isAnimating())
    {
        requestFrame();
        return true;
    }
    return changed;
}

inline void AnimatedBuilder::adoptStateFrom(const Widget& previous)
{
    const auto* animated = dynamic_cast<const AnimatedBuilder*>(&previous);
    if (animated == nullptr)
    {
        return;
    }

    if (animated->m_controller.duration() != m_controller.duration() ||
        animated->m_curve != m_curve ||
        animated->m_autoStart != m_autoStart ||
        animated->m_repeat != m_repeat ||
        animated->m_reverse != m_reverse)
    {
        return;
    }

    m_controller = animated->m_controller;
    m_started = animated->m_started;
}

inline void AnimatedBuilder::startIfNeeded()
{
    if (!m_autoStart || m_started)
    {
        return;
    }

    m_started = true;
    if (m_repeat)
    {
        m_controller.repeat(m_reverse);
    }
    else
    {
        m_controller.forward();
    }
    requestFrame();
}

inline Progress::Progress(ProgressBarOptions options)
    : m_value(animationClampProgress(options.value)),
      m_width(larger(1.0f, options.width)),
      m_height(larger(1.0f, options.height)),
      m_style(options.style),
      m_trackColor(options.trackColor),
      m_fillColor(options.fillColor),
      m_borderRadius(options.borderRadius)
{
}

inline std::unique_ptr<RenderObject> Progress::createRenderObject() const
{
    const ProgressStyle style = effectiveStyle();
    return std::make_unique<RenderProgressBar>(
        m_value,
        m_width,
        m_height,
        style.trackColor,
        style.fillColor,
        style.borderRadius);
}

inline ProgressStyle Progress::effectiveStyle() const
{
    ProgressStyle style = m_style.has_value()
        ? *m_style
        : currentThemeData().components.progress;
    if (m_trackColor.has_value())
    {
        style.trackColor = *m_trackColor;
    }
    if (m_fillColor.has_value())
    {
        style.fillColor = *m_fillColor;
    }
    if (m_borderRadius.has_value())
    {
        style.borderRadius = *m_borderRadius;
    }
    return style;
}

inline Slider::Slider(SliderOptions options)
    : m_value(animationClampProgress(options.value)),
      m_onChanged(std::move(options.onChanged)),
      m_width(larger(1.0f, options.width)),
      m_height(larger(1.0f, options.height)),
      m_style(options.style),
      m_trackColor(options.trackColor),
      m_fillColor(options.fillColor),
      m_thumbColor(options.thumbColor)
{
}

inline void Slider::adoptStateFrom(const Widget& previous)
{
    const auto* previousSlider = dynamic_cast<const Slider*>(&previous);
    if (previousSlider == nullptr)
    {
        return;
    }

    m_dragging = previousSlider->m_dragging;
}

inline std::unique_ptr<RenderObject> Slider::createRenderObject() const
{
    return std::make_unique<RenderSlider>(
        m_value,
        m_width,
        m_height,
        effectiveStyle(),
        m_dragging);
}

inline bool Slider::handlePointerEvent(const PointerEvent& event)
{
    switch (event.type)
    {
    case PointerEventType::Down:
        requestFocus(false);
        m_dragging = true;
        updateValueForPoint(event.position);
        return true;

    case PointerEventType::Move:
        if (!m_dragging)
        {
            return false;
        }
        updateValueForPoint(event.position);
        return true;

    case PointerEventType::Up:
    case PointerEventType::Leave:
        if (m_dragging)
        {
            setState([this] {
                m_dragging = false;
            });
            return true;
        }
        return false;

    case PointerEventType::ContextMenu:
    case PointerEventType::DoubleClick:
    case PointerEventType::Enter:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline bool Slider::handleKeyEvent(const KeyEvent& event)
{
    if (!hasFocus() ||
        event.type != KeyEventType::Down ||
        !m_onChanged)
    {
        return false;
    }

    const float step = event.shift ? 0.10f : 0.05f;
    switch (event.key)
    {
    case KeyCode::Left:
    case KeyCode::Down:
        return setValueFromKeyboard(m_value - step);

    case KeyCode::Right:
    case KeyCode::Up:
        return setValueFromKeyboard(m_value + step);

    case KeyCode::Home:
        return setValueFromKeyboard(0.0f);

    case KeyCode::End:
        return setValueFromKeyboard(1.0f);

    default:
        return false;
    }
}

inline bool Slider::focusable() const noexcept
{
    return static_cast<bool>(m_onChanged);
}

inline void Slider::afterPaintChildren(
    Canvas& canvas,
    const Size& size)
{
    if (!hasFocusVisible())
    {
        return;
    }

    paintFocusIndicator(
        canvas,
        { 0.0f, 0.0f, size.width, size.height },
        currentThemeData().focus.borderRadius,
        currentThemeData().focus);
}

inline void Slider::updateValueForPoint(Point point)
{
    const float nextValue = animationClampProgress(point.x / m_width);
    setState([this, nextValue] {
        m_value = nextValue;
    });
    invokeUserCallback("Slider.onChanged", m_onChanged, m_value);
}

inline bool Slider::setValueFromKeyboard(float value)
{
    const float nextValue = animationClampProgress(value);
    if (nextValue == m_value)
    {
        return true;
    }

    setState([this, nextValue] {
        m_value = nextValue;
    });
    invokeUserCallback("Slider.onChanged", m_onChanged, m_value);
    return true;
}

inline SliderStyle Slider::effectiveStyle() const
{
    SliderStyle style = m_style.has_value()
        ? *m_style
        : currentThemeData().components.slider;
    if (m_trackColor.has_value())
    {
        style.trackColor = *m_trackColor;
    }
    if (m_fillColor.has_value())
    {
        style.fillColor = *m_fillColor;
    }
    if (m_thumbColor.has_value())
    {
        style.thumbColor = *m_thumbColor;
    }
    return style;
}

inline TextBox::TextBox(TextBoxOptions options)
    : m_suppliedValue(std::move(options.value)),
      m_text(m_suppliedValue),
      m_placeholder(std::move(options.placeholder)),
      m_onChanged(std::move(options.onChanged)),
      m_onSubmitted(std::move(options.onSubmitted)),
      m_valueRevision(options.valueRevision),
      m_enabled(options.enabled),
      m_readOnly(options.readOnly),
      m_width(options.width),
      m_height(options.height),
      m_style(options.style),
      m_padding(options.padding),
      m_textStyle(options.textStyle),
      m_placeholderStyle(options.placeholderStyle),
      m_decoration(options.decoration),
      m_focusedDecoration(options.focusedDecoration),
      m_cursorColor(options.cursorColor),
      m_cursorWidth(options.cursorWidth),
      m_selectionColor(options.selectionColor),
      m_focusLayerColor(options.focusLayerColor),
      m_cursorIndex(m_text.size()),
      m_selectionAnchorIndex(m_cursorIndex)
{
}

inline void TextBox::adoptStateFrom(const Widget& previous)
{
    const auto* textBox = dynamic_cast<const TextBox*>(&previous);
    if (textBox == nullptr)
    {
        return;
    }

    const bool preserveEditState = m_valueRevision == textBox->m_valueRevision &&
        (m_suppliedValue == textBox->m_suppliedValue || m_suppliedValue == textBox->m_text);
    const bool preserveComposition = preserveEditState && m_enabled && !m_readOnly;

    m_discardImeComposition = textBox->m_discardImeComposition;
    if (preserveEditState)
    {
        if (m_text != textBox->m_text)
        {
            m_text = textBox->m_text;
        }
        m_cursorIndex = safeUtf8Index(m_text, textBox->m_cursorIndex);
        m_selectionAnchorIndex =
            safeUtf8Index(m_text, textBox->m_selectionAnchorIndex);
        m_selectingByPointer = m_enabled && textBox->m_selectingByPointer;
        m_pointerSelectionDragActive = m_enabled && textBox->m_pointerSelectionDragActive;
        m_pointerSelectionStartPosition =
            textBox->m_pointerSelectionStartPosition;
        m_cursorVisible = textBox->m_cursorVisible;
        m_cursorBlinkInitialized = textBox->m_cursorBlinkInitialized;
        m_cursorBlinkTimestamp = textBox->m_cursorBlinkTimestamp;
    }
    else
    {
        m_cursorIndex = textBox->hasFocus()
            ? safeUtf8Index(m_text, textBox->m_cursorIndex)
            : m_text.size();
        m_selectionAnchorIndex = m_cursorIndex;
    }

    if (preserveComposition)
    {
        m_compositionText = textBox->m_compositionText;
        m_compositionReplaceStart = safeUtf8Index(m_text, textBox->m_compositionReplaceStart);
        m_compositionReplaceEnd = safeUtf8Index(m_text, textBox->m_compositionReplaceEnd);
        m_composing = textBox->m_composing;
        m_imeSessionActive = textBox->m_imeSessionActive;
    }
    else
    {
        m_compositionReplaceStart = m_cursorIndex;
        m_compositionReplaceEnd = m_cursorIndex;
        if (textBox->m_imeSessionActive)
        {
            // Late events belong to the superseded composition.
            m_discardImeComposition = true;
            textBox->cancelImeComposition();
        }
    }
    if (!m_enabled && textBox->hasFocus())
    {
        textBox->clearFocus();
    }
    invalidateTextMetrics();
}

inline TextBoxStyle TextBox::effectiveStyle() const
{
    TextBoxStyle style = m_style.has_value()
        ? *m_style
        : currentThemeData().components.textBox;
    if (m_padding.has_value())
    {
        style.padding = *m_padding;
    }
    if (m_textStyle.has_value())
    {
        style.textStyle = *m_textStyle;
    }
    if (m_placeholderStyle.has_value())
    {
        style.placeholderStyle = *m_placeholderStyle;
    }
    if (m_decoration.has_value())
    {
        style.decoration = *m_decoration;
    }
    if (m_focusedDecoration.has_value())
    {
        style.focusedDecoration = *m_focusedDecoration;
    }
    if (m_cursorColor.has_value())
    {
        style.cursorColor = *m_cursorColor;
    }
    if (m_cursorWidth.has_value())
    {
        style.cursorWidth = *m_cursorWidth;
    }
    if (m_selectionColor.has_value())
    {
        style.selectionColor = *m_selectionColor;
    }
    if (m_focusLayerColor.has_value())
    {
        style.focusLayerColor = *m_focusLayerColor;
    }
    if (!m_enabled)
    {
        const auto& colors = currentThemeData().colors;
        style.decoration.color = colors.surfaceMuted;
        style.textStyle.color = colors.textDisabled;
        style.placeholderStyle.color = colors.textDisabled;
    }
    return style;
}

inline std::unique_ptr<RenderObject> TextBox::createRenderObject() const
{
    const TextBoxStyle style = effectiveStyle();
    const std::string textToRender = displayText();
    const std::size_t cursorIndex = displayCursorIndex();
    const bool focused = m_enabled && hasFocus();
    return std::make_unique<RenderTextBox>(
        textToRender,
        m_placeholder,
        style.textStyle,
        style.placeholderStyle,
        style.decoration,
        style.focusedDecoration,
        style.padding,
        style.cursorColor,
        style.cursorWidth,
        style.selectionColor,
        style.focusLayerColor,
        m_width,
        m_height,
        cursorIndex,
        focused && !hasComposition() ? selectionStart() : cursorIndex,
        focused && !hasComposition() ? selectionEnd() : cursorIndex,
        focused ? displayCompositionStart() : cursorIndex,
        focused ? displayCompositionEnd() : cursorIndex,
        focused,
        focused && m_cursorVisible);
}

inline Size TextBox::layoutChildren(
    const BoxConstraints& constraints,
    Canvas& canvas,
    const std::vector<Element*>&,
    std::vector<Point>& childOffsets) const
{
    childOffsets.clear();
    updateTextMetrics(constraints, canvas);
    return {};
}

inline void TextBox::updateTextMetrics(
    const BoxConstraints& constraints,
    Canvas& canvas) const
{
    const TextBoxStyle style = effectiveStyle();
    const Size paintSize = constraints.constrain({ m_width, m_height });
    const float contentWidth = shrink(
        paintSize.width,
        style.padding.horizontal());
    m_measuredText = displayText();
    m_measuredContentWidth = contentWidth;
    m_measuredLineHeight = textLineHeight(
        m_measuredText.empty() ? style.placeholderStyle : style.textStyle, canvas);
    m_measuredCaretIndices.clear();
    m_measuredCaretStops.clear();

    std::size_t index {};
    while (true)
    {
        m_measuredCaretIndices.push_back(index);
        m_measuredCaretStops.push_back(
            index == 0
                ? 0.0f
                : measureStyledText(
                    m_measuredText.substr(0, index), style.textStyle, canvas).width);

        if (index >= m_measuredText.size())
        {
            break;
        }
        index = nextUtf8Index(m_measuredText, index);
    }

    m_textMetricsValid = true;
}

inline void TextBox::invalidateTextMetrics() noexcept
{
    m_textMetricsValid = false;
}

inline bool TextBox::handlePointerEventCapture(const PointerEvent& event)
{
    if (!m_enabled || !m_selectingByPointer)
    {
        return false;
    }

    switch (event.type)
    {
    case PointerEventType::Move:
        if (!m_pointerSelectionDragActive)
        {
            if (!pointerSelectionThresholdExceeded(event.position))
            {
                return true;
            }
            m_pointerSelectionDragActive = true;
        }
        updateCursorForPoint(event.position);
        restartCursorBlink();
        setState();
        return true;

    case PointerEventType::Up:
    case PointerEventType::Leave:
        if (!m_pointerSelectionDragActive &&
            pointerSelectionThresholdExceeded(event.position))
        {
            m_pointerSelectionDragActive = true;
        }
        m_selectingByPointer = false;
        if (m_pointerSelectionDragActive)
        {
            updateCursorForPoint(event.position);
            restartCursorBlink();
            setState();
        }
        m_pointerSelectionDragActive = false;
        return true;

    case PointerEventType::Down:
    case PointerEventType::DoubleClick:
    case PointerEventType::Enter:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline bool TextBox::handlePointerEvent(const PointerEvent& event)
{
    if (!m_enabled)
    {
        return false;
    }
    switch (event.type)
    {
    case PointerEventType::Down:
        requestFocus(false);
        clearComposition();
        updateCursorForPoint(event.position);
        clearSelection();
        m_selectingByPointer = true;
        m_pointerSelectionDragActive = false;
        m_pointerSelectionStartPosition = event.position;
        restartCursorBlink();
        setState();
        return true;

    case PointerEventType::DoubleClick:
        requestFocus(false);
        m_selectingByPointer = false;
        m_pointerSelectionDragActive = false;
        selectAll();
        restartCursorBlink();
        setState();
        return true;

    case PointerEventType::Up:
        m_selectingByPointer = false;
        m_pointerSelectionDragActive = false;
        restartCursorBlink();
        setState();
        return true;

    case PointerEventType::Move:
    case PointerEventType::Enter:
    case PointerEventType::Leave:
    case PointerEventType::Scroll:
    default:
        return false;
    }
}

inline bool TextBox::handleKeyEvent(const KeyEvent& event)
{
    if (!m_enabled)
    {
        return false;
    }
    switch (event.type)
    {
    case KeyEventType::ImeStart:
        if (m_readOnly)
        {
            cancelImeComposition();
            return true;
        }
        m_imeSessionActive = true;
        m_discardImeComposition = false;
        startComposition();
        restartCursorBlink();
        setState();
        return true;

    case KeyEventType::ImeComposition:
        if (m_readOnly || m_discardImeComposition)
        {
            return true;
        }
        m_imeSessionActive = true;
        updateComposition(event.text);
        restartCursorBlink();
        setState();
        return true;

    case KeyEventType::ImeCommit:
        if (m_readOnly || m_discardImeComposition)
        {
            return true;
        }
        commitComposition(event.text);
        notifyChanged();
        restartCursorBlink();
        setState();
        return true;

    case KeyEventType::ImeEnd:
        m_imeSessionActive = false;
        m_discardImeComposition = false;
        clearComposition();
        restartCursorBlink();
        setState();
        return true;

    case KeyEventType::Down:
    case KeyEventType::Character:
        break;
    }

    if (event.type == KeyEventType::Character)
    {
        if (event.control)
        {
            return false;
        }
        if (!isEditableCharacter(event.character))
        {
            return false;
        }

        if (!m_readOnly)
        {
            insertCharacter(event.character);
            notifyChanged();
            restartCursorBlink();
            setState();
        }
        return true;
    }

    if (event.type != KeyEventType::Down)
    {
        return false;
    }

    if (event.control)
    {
        switch (event.key)
        {
        case KeyCode::A:
            selectAll();
            restartCursorBlink();
            setState();
            return true;

        case KeyCode::C:
            (void)copySelection();
            return true;

        case KeyCode::X:
            if (!m_readOnly && cutSelection())
            {
                notifyChanged();
                restartCursorBlink();
                setState();
            }
            return true;

        case KeyCode::V:
            if (!m_readOnly && pasteClipboard())
            {
                notifyChanged();
                restartCursorBlink();
                setState();
            }
            return true;

        case KeyCode::Left:
        case KeyCode::Right:
        case KeyCode::Home:
        case KeyCode::End:
        case KeyCode::Backspace:
        case KeyCode::Delete:
        case KeyCode::Unknown:
        case KeyCode::Enter:
        case KeyCode::Escape:
        case KeyCode::Tab:
        default:
            break;
        }
    }

    switch (event.key)
    {
    case KeyCode::Backspace:
        {
            if (m_readOnly)
            {
                return true;
            }
            const bool removedSelection = deleteSelection();
            if (removedSelection || m_cursorIndex > 0)
            {
                if (!removedSelection)
                {
                    erasePreviousCharacter();
                }
                notifyChanged();
                restartCursorBlink();
                setState();
            }
            return true;
        }

    case KeyCode::Delete:
        {
            if (m_readOnly)
            {
                return true;
            }
            const bool removedSelection = deleteSelection();
            if (removedSelection || m_cursorIndex < m_text.size())
            {
                if (!removedSelection)
                {
                    eraseNextCharacter();
                }
                notifyChanged();
                restartCursorBlink();
                setState();
            }
            return true;
        }

    case KeyCode::Left:
        moveCursorLeft(event.shift);
        restartCursorBlink();
        setState();
        return true;

    case KeyCode::Right:
        moveCursorRight(event.shift);
        restartCursorBlink();
        setState();
        return true;

    case KeyCode::Home:
        moveCursorTo(0, event.shift);
        restartCursorBlink();
        setState();
        return true;

    case KeyCode::End:
        moveCursorTo(m_text.size(), event.shift);
        restartCursorBlink();
        setState();
        return true;

    case KeyCode::Escape:
        clearSelection();
        m_cursorVisible = true;
        m_cursorBlinkInitialized = false;
        clearFocus();
        return true;

    case KeyCode::Enter:
        if (m_readOnly || !m_onSubmitted || event.control || event.shift || !hasFocus())
        {
            return false;
        }
        if (!m_imeSessionActive)
        {
            invokeUserCallback("TextBox.onSubmitted", m_onSubmitted, m_text);
        }
        return true;

    case KeyCode::Unknown:
    case KeyCode::Tab:
    case KeyCode::A:
    case KeyCode::C:
    case KeyCode::V:
    case KeyCode::X:
    default:
        return false;
    }
}

inline bool TextBox::handleFrameEvent(const FrameEvent& event)
{
    constexpr double cursorBlinkIntervalSeconds = 0.5;

    if (!m_enabled || !hasFocus())
    {
        m_cursorVisible = true;
        m_cursorBlinkInitialized = false;
        return false;
    }

    if (!m_cursorBlinkInitialized)
    {
        m_cursorBlinkTimestamp = event.timestampSeconds;
        m_cursorBlinkInitialized = true;
        if (!m_cursorVisible)
        {
            m_cursorVisible = true;
            setState();
        }
        requestFrame();
        return true;
    }

    if (event.timestampSeconds - m_cursorBlinkTimestamp >=
        cursorBlinkIntervalSeconds)
    {
        m_cursorBlinkTimestamp = event.timestampSeconds;
        m_cursorVisible = !m_cursorVisible;
        setState();
    }

    requestFrame();
    return true;
}

inline bool TextBox::focusable() const noexcept
{
    return m_enabled;
}

inline void TextBox::moveCursorTo(
    std::size_t index,
    bool extendSelection) noexcept
{
    m_cursorIndex = safeUtf8Index(m_text, index);
    if (!extendSelection)
    {
        m_selectionAnchorIndex = m_cursorIndex;
    }
}

inline void TextBox::clearSelection() noexcept
{
    m_selectionAnchorIndex = m_cursorIndex;
}

inline void TextBox::selectAll() noexcept
{
    m_selectionAnchorIndex = 0;
    m_cursorIndex = m_text.size();
}

inline bool TextBox::hasSelection() const noexcept
{
    return selectionStart() != selectionEnd();
}

inline std::size_t TextBox::selectionStart() const noexcept
{
    const std::size_t anchor =
        safeUtf8Index(m_text, m_selectionAnchorIndex);
    const std::size_t cursor = safeUtf8Index(m_text, m_cursorIndex);
    return anchor < cursor ? anchor : cursor;
}

inline std::size_t TextBox::selectionEnd() const noexcept
{
    const std::size_t anchor =
        safeUtf8Index(m_text, m_selectionAnchorIndex);
    const std::size_t cursor = safeUtf8Index(m_text, m_cursorIndex);
    return anchor > cursor ? anchor : cursor;
}

inline std::string TextBox::selectedText() const
{
    const std::size_t start = selectionStart();
    const std::size_t end = selectionEnd();
    if (end <= start)
    {
        return {};
    }
    return m_text.substr(start, end - start);
}

inline bool TextBox::deleteSelection()
{
    const std::size_t start = selectionStart();
    const std::size_t end = selectionEnd();
    if (end <= start)
    {
        return false;
    }

    m_text.erase(start, end - start);
    m_cursorIndex = start;
    m_selectionAnchorIndex = start;
    invalidateTextMetrics();
    return true;
}

inline void TextBox::replaceSelection(std::string text)
{
    if (m_composing)
    {
        clearComposition();
    }

    text = sanitizedSingleLineText(std::move(text));
    const std::size_t start = selectionStart();
    const std::size_t end = selectionEnd();
    if (end > start)
    {
        m_text.erase(start, end - start);
        m_cursorIndex = start;
    }
    else
    {
        m_cursorIndex = safeUtf8Index(m_text, m_cursorIndex);
    }

    if (!text.empty())
    {
        m_text.insert(m_cursorIndex, text);
        m_cursorIndex += text.size();
    }
    m_selectionAnchorIndex = m_cursorIndex;
    invalidateTextMetrics();
}

inline std::string TextBox::sanitizedSingleLineText(std::string text) const
{
    std::string result;
    result.reserve(text.size());
    for (char character : text)
    {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x20U || byte == 0x7FU)
        {
            if (character == '\r' ||
                character == '\n' ||
                character == '\t')
            {
                if (!result.empty() && result.back() != ' ')
                {
                    result.push_back(' ');
                }
            }
            continue;
        }
        result.push_back(character);
    }
    return result;
}

inline bool TextBox::copySelection() const
{
    if (!hasSelection())
    {
        return false;
    }
    return setClipboardText(selectedText());
}

inline bool TextBox::cutSelection()
{
    if (!copySelection())
    {
        return false;
    }
    return deleteSelection();
}

inline bool TextBox::pasteClipboard()
{
    std::string text = sanitizedSingleLineText(clipboardText());
    if (text.empty())
    {
        return false;
    }
    replaceSelection(std::move(text));
    return true;
}

inline void TextBox::restartCursorBlink()
{
    m_cursorVisible = true;
    m_cursorBlinkInitialized = false;
    requestFrame();
}

inline bool TextBox::pointerSelectionThresholdExceeded(
    const Point& point) const noexcept
{
    constexpr float dragThreshold = 3.0f;
    const float dx = point.x - m_pointerSelectionStartPosition.x;
    const float dy = point.y - m_pointerSelectionStartPosition.y;
    return dx * dx + dy * dy >= dragThreshold * dragThreshold;
}

inline std::optional<Rect> TextBox::textInputCursorRect(const Size& size) const
{
    if (!m_enabled || m_readOnly || !hasFocus())
    {
        return std::nullopt;
    }

    const TextBoxStyle style = effectiveStyle();
    const float contentWidth = m_textMetricsValid
        ? m_measuredContentWidth
        : shrink(size.width, style.padding.horizontal());
    const float beforeCursorWidth = m_textMetricsValid
        ? measuredTextWidth(displayCursorIndex())
        : estimatedTextWidth(displayCursorIndex());
    const float textOffsetX = beforeCursorWidth > contentWidth
        ? contentWidth - beforeCursorWidth
        : 0.0f;
    const float lineHeight = m_measuredLineHeight > 0.0f
        ? m_measuredLineHeight
        : style.textStyle.fontSize * 1.35f;
    const float contentHeight = shrink(size.height, style.padding.vertical());
    const float cursorWidth = larger(1.0f, style.cursorWidth);
    const float cursorX = smaller(
        style.padding.left + contentWidth,
        larger(
            style.padding.left,
            style.padding.left + textOffsetX + beforeCursorWidth));
    const float cursorY =
        style.padding.top + centeredOffset(contentHeight, lineHeight);

    return Rect {
        cursorX,
        cursorY,
        cursorWidth,
        lineHeight,
    };
}

inline void TextBox::startComposition()
{
    if (!m_composing)
    {
        m_compositionReplaceStart = selectionStart();
        m_compositionReplaceEnd = selectionEnd();
    }
    m_composing = true;
    m_compositionText.clear();
    m_cursorIndex = m_compositionReplaceStart;
    m_selectionAnchorIndex = m_cursorIndex;
    invalidateTextMetrics();
}

inline void TextBox::updateComposition(std::string text)
{
    if (!m_composing)
    {
        startComposition();
    }
    m_compositionText = sanitizedSingleLineText(std::move(text));
    m_cursorIndex = m_compositionReplaceStart;
    m_selectionAnchorIndex = m_cursorIndex;
    invalidateTextMetrics();
}

inline void TextBox::commitComposition(std::string text)
{
    text = sanitizedSingleLineText(std::move(text));
    if (m_composing)
    {
        const std::size_t start =
            safeUtf8Index(m_text, m_compositionReplaceStart);
        const std::size_t end =
            safeUtf8Index(m_text, m_compositionReplaceEnd);
        if (end > start)
        {
            m_text.erase(start, end - start);
        }
        if (!text.empty())
        {
            m_text.insert(start, text);
        }
        m_cursorIndex = start + text.size();
        m_selectionAnchorIndex = m_cursorIndex;
        clearComposition();
        invalidateTextMetrics();
        return;
    }

    replaceSelection(std::move(text));
}

inline void TextBox::clearComposition() noexcept
{
    if (!m_composing && m_compositionText.empty())
    {
        return;
    }

    m_composing = false;
    m_compositionText.clear();
    m_compositionReplaceStart = m_cursorIndex;
    m_compositionReplaceEnd = m_cursorIndex;
    invalidateTextMetrics();
}

inline bool TextBox::hasComposition() const noexcept
{
    return m_composing && !m_compositionText.empty();
}

inline std::string TextBox::displayText() const
{
    if (!m_composing)
    {
        return m_text;
    }

    const std::size_t start =
        safeUtf8Index(m_text, m_compositionReplaceStart);
    const std::size_t end =
        safeUtf8Index(m_text, m_compositionReplaceEnd);
    return m_text.substr(0, start) +
        m_compositionText +
        m_text.substr(end);
}

inline std::size_t TextBox::displayCursorIndex() const noexcept
{
    if (!m_composing)
    {
        return m_cursorIndex;
    }
    return safeUtf8Index(m_text, m_compositionReplaceStart) +
        m_compositionText.size();
}

inline std::size_t TextBox::displayCompositionStart() const noexcept
{
    if (!m_composing || m_compositionText.empty())
    {
        return displayCursorIndex();
    }
    return safeUtf8Index(m_text, m_compositionReplaceStart);
}

inline std::size_t TextBox::displayCompositionEnd() const noexcept
{
    if (!m_composing || m_compositionText.empty())
    {
        return displayCursorIndex();
    }
    return displayCompositionStart() + m_compositionText.size();
}

inline void TextBox::notifyChanged() const
{
    invokeUserCallback("TextBox.onChanged", m_onChanged, m_text);
}

inline void TextBox::insertCharacter(char32_t character)
{
    const std::string encoded = utf8FromCodePoint(character);
    if (encoded.empty())
    {
        return;
    }

    replaceSelection(encoded);
}

inline void TextBox::erasePreviousCharacter()
{
    m_cursorIndex = safeUtf8Index(m_text, m_cursorIndex);
    if (m_cursorIndex == 0)
    {
        return;
    }

    const std::size_t previousIndex =
        previousUtf8Index(m_text, m_cursorIndex);
    m_text.erase(previousIndex, m_cursorIndex - previousIndex);
    m_cursorIndex = previousIndex;
    invalidateTextMetrics();
}

inline void TextBox::eraseNextCharacter()
{
    m_cursorIndex = safeUtf8Index(m_text, m_cursorIndex);
    if (m_cursorIndex >= m_text.size())
    {
        return;
    }

    const std::size_t nextIndex = nextUtf8Index(m_text, m_cursorIndex);
    m_text.erase(m_cursorIndex, nextIndex - m_cursorIndex);
    invalidateTextMetrics();
}

inline void TextBox::moveCursorLeft(bool extendSelection) noexcept
{
    if (!extendSelection && hasSelection())
    {
        moveCursorTo(selectionStart(), false);
        return;
    }
    moveCursorTo(previousUtf8Index(m_text, m_cursorIndex), extendSelection);
}

inline void TextBox::moveCursorRight(bool extendSelection) noexcept
{
    if (!extendSelection && hasSelection())
    {
        moveCursorTo(selectionEnd(), false);
        return;
    }
    moveCursorTo(nextUtf8Index(m_text, m_cursorIndex), extendSelection);
}

inline void TextBox::updateCursorForPoint(const Point& point)
{
    if (m_text.empty())
    {
        m_cursorIndex = 0;
        return;
    }

    const TextBoxStyle style = effectiveStyle();
    const bool hasMeasuredMetrics =
        m_textMetricsValid &&
        m_measuredText == m_text &&
        !m_measuredCaretStops.empty();
    const float contentWidth = hasMeasuredMetrics
        ? m_measuredContentWidth
        : shrink(m_width, style.padding.horizontal());
    const float beforeCursorWidth = hasMeasuredMetrics
        ? measuredTextWidth(m_cursorIndex)
        : estimatedTextWidth(m_cursorIndex);
    const float textOffsetX = beforeCursorWidth > contentWidth
        ? contentWidth - beforeCursorWidth
        : 0.0f;
    const float localTextX = point.x - style.padding.left - textOffsetX;
    m_cursorIndex = cursorIndexForTextX(localTextX);
}

inline std::size_t TextBox::cursorIndexForTextX(float x) const
{
    if (x <= 0.0f)
    {
        return 0;
    }

    if (m_textMetricsValid &&
        m_measuredText == m_text &&
        m_measuredCaretStops.size() == m_measuredCaretIndices.size() &&
        m_measuredCaretStops.size() > 1)
    {
        for (std::size_t index = 1;
             index < m_measuredCaretStops.size();
             ++index)
        {
            const float midpoint =
                (m_measuredCaretStops[index - 1] +
                    m_measuredCaretStops[index]) *
                0.5f;
            if (x < midpoint)
            {
                return m_measuredCaretIndices[index - 1];
            }
        }
        return m_text.size();
    }

    float currentX {};
    std::size_t index {};
    while (index < m_text.size())
    {
        const float width = estimatedGlyphWidth(index);
        if (x < currentX + width * 0.5f)
        {
            return index;
        }

        currentX += width;
        index = nextUtf8Index(m_text, index);
    }

    return m_text.size();
}

inline float TextBox::measuredTextWidth(std::size_t endIndex) const
{
    if (!m_textMetricsValid ||
        m_measuredText != m_text ||
        m_measuredCaretStops.size() != m_measuredCaretIndices.size())
    {
        return estimatedTextWidth(endIndex);
    }

    endIndex = safeUtf8Index(m_text, endIndex);
    for (std::size_t index = 0;
         index < m_measuredCaretIndices.size();
         ++index)
    {
        if (m_measuredCaretIndices[index] == endIndex)
        {
            return m_measuredCaretStops[index];
        }
    }
    return m_measuredCaretStops.empty()
        ? 0.0f
        : m_measuredCaretStops.back();
}

inline float TextBox::estimatedTextWidth(std::size_t endIndex) const
{
    float width {};
    std::size_t index {};
    endIndex = safeUtf8Index(m_text, endIndex);
    while (index < endIndex)
    {
        width += estimatedGlyphWidth(index);
        index = nextUtf8Index(m_text, index);
    }
    return width;
}

inline float TextBox::estimatedGlyphWidth(std::size_t index) const
{
    if (index >= m_text.size())
    {
        return 0.0f;
    }

    const float fontSize = effectiveStyle().textStyle.fontSize;
    const auto byte = static_cast<unsigned char>(m_text[index]);
    if (byte < 0x80U)
    {
        const char character = m_text[index];
        if (character == ' ' ||
            character == '.' ||
            character == ',' ||
            character == '\'' ||
            character == '`' ||
            character == '!' ||
            character == '|' ||
            character == 'i' ||
            character == 'l')
        {
            return fontSize * 0.35f;
        }
        if (character == 'W' ||
            character == 'M' ||
            character == '@' ||
            character == '#')
        {
            return fontSize * 0.85f;
        }
        return fontSize * 0.56f;
    }

    const std::size_t length = utf8CodePointLength(m_text, index);
    if (length >= 3)
    {
        return fontSize;
    }
    return fontSize * 0.72f;
}

inline Theme::Theme(ThemeOptions options)
    : m_data(options.data),
      m_child(std::move(options.child).take())
{
}

inline WidgetObject Theme::build(BuildContext&)
{
    return std::move(m_child);
}

inline const ThemeData* Theme::themeData() const noexcept
{
    return &m_data;
}

inline Scaffold::Scaffold(ScaffoldOptions options)
    : m_appBar(std::move(options.appBar).take()),
      m_body(std::move(options.body).take()),
      m_backgroundColor(options.backgroundColor)
{
}

inline WidgetObject Scaffold::build(BuildContext& context)
{
    const ThemeData& theme = themeOf(context);
    const Color backgroundColor =
        m_backgroundColor.value_or(theme.scaffoldBackgroundColor);

    WidgetList children;
    if (m_appBar != nullptr)
    {
        children.push_back(std::move(m_appBar));
    }

    children.push_back(
        toWidgetPtr(
            Expanded(
                Container({
                    .color = backgroundColor,
                    .child = std::move(m_body),
                }))));

    return Column({
        .crossAxisAlignment = CrossAxisAlignment::Stretch,
        .children = std::move(children),
    });
}

inline ModalBarrier::ModalBarrier(ModalBarrierOptions options)
    : m_color(options.color),
      m_dismissible(options.dismissible),
      m_onDismiss(std::move(options.onDismiss))
{
}

inline std::unique_ptr<RenderObject> ModalBarrier::createRenderObject() const
{
    BoxDecoration decoration;
    decoration.color = m_color;
    return std::make_unique<RenderDecoratedBox>(decoration);
}

inline Size ModalBarrier::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    return constraints.constrain({
        fillSize(constraints.maxWidth, 0.0f),
        fillSize(constraints.maxHeight, 0.0f),
    });
}

inline bool ModalBarrier::handlePointerEvent(const PointerEvent& event)
{
    switch (event.type)
    {
    case PointerEventType::Down:
        m_pressed = true;
        return true;

    case PointerEventType::Up:
        {
            const bool wasPressed = m_pressed;
            m_pressed = false;
            if (wasPressed && m_dismissible && m_onDismiss)
            {
                m_onDismiss();
            }
            return true;
        }

    case PointerEventType::Leave:
        m_pressed = false;
        return true;

    case PointerEventType::Move:
    case PointerEventType::DoubleClick:
    case PointerEventType::Enter:
    default:
        return true;
    }
}

inline MessageToast::MessageToast(
    MessageHandle handle,
    MessageOptions options)
    : m_handle(handle),
      m_options(std::move(options))
{
}

[[nodiscard]] inline std::size_t utf8DisplayLength(
    const std::string& text) noexcept
{
    std::size_t result {};
    for (std::size_t index = 0; index < text.size();)
    {
        const std::size_t length = utf8CodePointLength(text, index);
        index += length == 0 ? 1 : length;
        ++result;
    }
    return result;
}

[[nodiscard]] inline std::string snackBarMessageText(
    const MessageOptions& options)
{
    if (!options.title.empty() && !options.text.empty())
    {
        return options.title + "  " + options.text;
    }
    if (!options.text.empty())
    {
        return options.text;
    }
    if (!options.title.empty())
    {
        return options.title;
    }
    return "Message";
}

[[nodiscard]] inline float resolvedSnackBarWidth(
    const MessageOptions& options)
{
    if (options.width > 0.0f)
    {
        return larger(120.0f, options.width);
    }

    const std::string text = snackBarMessageText(options);
    const float estimatedTextWidth =
        static_cast<float>(utf8DisplayLength(text)) * 7.5f;
    const float actionWidth = options.closable ? 42.0f : 0.0f;
    return smaller(
        420.0f,
        larger(176.0f, estimatedTextWidth + actionWidth + 34.0f));
}

inline WidgetObject MessageToast::build(BuildContext&)
{
    if (m_options.durationSeconds > 0.0f)
    {
        requestFrame();
    }

    const std::string message = snackBarMessageText(m_options);
    ButtonStyle actionStyle;
    actionStyle.width = 28.0f;
    actionStyle.height = 28.0f;
    actionStyle.padding = EdgeInsets::all(0.0f);
    actionStyle.decoration = BoxDecoration {
        Colors::transparent,
        Border::all(Colors::transparent, 0.0f),
        14.0f,
    };
    actionStyle.hoverDecoration = BoxDecoration {
        rgba(255, 255, 255, 18),
        Border::all(Colors::transparent, 0.0f),
        14.0f,
    };
    actionStyle.pressedDecoration = BoxDecoration {
        rgba(255, 255, 255, 28),
        Border::all(Colors::transparent, 0.0f),
        14.0f,
    };
    actionStyle.focusable = false;
    actionStyle.showFocusIndicator = false;

    WidgetObject closeButton = m_options.closable
        ? WidgetObject(Button(
              [] {
                  return Icon(
                      IconKind::Close,
                      13.0f,
                      Color { 255, 255, 255, 190 },
                      1.8f);
              },
              [this] {
                  (void)closeMessage(m_handle);
              },
              actionStyle))
        : WidgetObject(SizedBox(1.0f, 1.0f));

    return Container({
        .width = resolvedSnackBarWidth(m_options),
        .decoration = BoxDecoration {
            rgb(50, 50, 50),
            Border::all(Colors::transparent, 0.0f),
            4.0f,
        },
        .padding = EdgeInsets::symmetric(16.0f, 8.0f),
        .child = Row(
            Expanded(Text(
                message,
                Color { 255, 255, 255, 222 },
                13.0f)),
            m_options.closable
                ? WidgetObject(SizedBox(12.0f, 1.0f))
                : WidgetObject(SizedBox(1.0f, 1.0f)),
            std::move(closeButton)),
    });
}

inline bool MessageToast::handleFrameEvent(const FrameEvent& event)
{
    if (m_options.durationSeconds <= 0.0f)
    {
        return false;
    }

    m_elapsedSeconds += event.deltaSeconds;
    if (m_elapsedSeconds >= m_options.durationSeconds)
    {
        (void)closeMessage(m_handle);
        return true;
    }

    requestFrame();
    return true;
}

inline Dialog::Dialog(DialogOptions options)
    : m_child(std::move(options.child).take()),
      m_width(options.width),
      m_height(options.height),
      m_padding(options.padding),
      m_decoration(options.decoration),
      m_alignment(options.contentAlignment)
{
}

inline WidgetObject Dialog::build(BuildContext&)
{
    return std::move(m_child);
}

inline std::unique_ptr<RenderObject> Dialog::createRenderObject() const
{
    return std::make_unique<RenderDecoratedBox>(m_decoration);
}

inline BoxConstraints Dialog::childConstraints(
    const BoxConstraints& constraints) const
{
    const float outerWidth = m_width.value_or(
        isUnbounded(constraints.maxWidth)
            ? 420.0f
            : smaller(420.0f, constraints.maxWidth));
    const float outerHeight = m_height.has_value()
        ? smaller(*m_height, constraints.maxHeight)
        : (std::numeric_limits<float>::max)();
    const Size contentLimit = deflatedSize({
        outerWidth,
        outerHeight,
    }, m_padding);

    return BoxConstraints::loose(contentLimit);
}

inline Size Dialog::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size& childSize) const
{
    return constraints.constrain({
        m_width.value_or(childSize.width + m_padding.horizontal()),
        m_height.value_or(childSize.height + m_padding.vertical()),
    });
}

inline Point Dialog::childOffset(
    const Size& size,
    const Size& childSize) const
{
    const Size contentSize = deflatedSize(size, m_padding);
    return {
        m_padding.left +
            alignedOffset(contentSize.width, childSize.width, m_alignment.x),
        m_padding.top +
            alignedOffset(contentSize.height, childSize.height, m_alignment.y),
    };
}

inline bool Dialog::handlePointerEvent(const PointerEvent&)
{
    return true;
}

inline AlertDialog::AlertDialog(AlertDialogOptions options)
    : m_kind(options.kind),
      m_title(std::move(options.title)),
      m_message(std::move(options.message)),
      m_buttonLabel(std::move(options.buttonLabel)),
      m_onClose(std::move(options.onClose))
{
}

inline WidgetObject AlertDialog::build(BuildContext&)
{
    const Color accent = alertAccentColor(m_kind);
    VoidCallback onClose = m_onClose;
    return Column(
        CrossAxisAlignment::Stretch,
        Row(
            Container({
                .width = 10.0f,
                .height = 10.0f,
                .color = accent,
                .borderRadius = 5.0f,
            }),
            SizedBox(10.0f, 1.0f),
            Expanded(Text(
                m_title,
                rgb(24, 31, 43),
                18.0f))),
        SizedBox(1.0f, 12.0f),
        Text(
            m_message,
            rgb(82, 92, 110),
            14.0f),
        SizedBox(1.0f, 22.0f),
        Row(
            Spacer(),
            Button(
                m_buttonLabel,
                [this, onClose] {
                    (void)closeDialog(DialogResult::Close);
                    invokeUserCallback("AlertDialog.onClose", onClose);
                },
                dialogPrimaryButtonStyle(
                    86.0f,
                    accent,
                    accent,
                    accent))));
}

inline bool AlertDialog::handleKeyEvent(const KeyEvent& event)
{
    if (event.type != KeyEventType::Down)
    {
        return false;
    }

    if (event.key != KeyCode::Enter &&
        event.key != KeyCode::Escape)
    {
        return false;
    }

    VoidCallback onClose = m_onClose;
    (void)closeDialog(
        event.key == KeyCode::Escape
            ? DialogResult::Escape
            : DialogResult::Close);
    invokeUserCallback("AlertDialog.onClose", onClose);
    return true;
}

inline ConfirmDialog::ConfirmDialog(ConfirmDialogOptions options)
    : m_title(std::move(options.title)),
      m_message(std::move(options.message)),
      m_confirmLabel(std::move(options.confirmLabel)),
      m_cancelLabel(std::move(options.cancelLabel)),
      m_onConfirm(std::move(options.onConfirm)),
      m_onCancel(std::move(options.onCancel)),
      m_destructive(options.destructive)
{
}

inline WidgetObject ConfirmDialog::build(BuildContext&)
{
    const Color confirmColor = m_destructive
        ? rgb(221, 62, 62)
        : rgb(42, 112, 246);
    const Color confirmHover = m_destructive
        ? rgb(198, 48, 48)
        : rgb(32, 96, 224);
    const Color confirmPressed = m_destructive
        ? rgb(172, 38, 38)
        : rgb(25, 75, 188);
    VoidCallback onCancel = m_onCancel;
    VoidCallback onConfirm = m_onConfirm;

    return Column(
        CrossAxisAlignment::Stretch,
        Text(
            m_title,
            rgb(24, 31, 43),
            18.0f),
        SizedBox(1.0f, 12.0f),
        Text(
            m_message,
            rgb(82, 92, 110),
            14.0f),
        SizedBox(1.0f, 24.0f),
        Row(
            Spacer(),
            Button(
                m_cancelLabel,
                [this, onCancel] {
                    (void)closeDialog(DialogResult::Cancel);
                    invokeUserCallback("ConfirmDialog.onCancel", onCancel);
                },
                dialogSecondaryButtonStyle(88.0f)),
            SizedBox(10.0f, 1.0f),
            Button(
                m_confirmLabel,
                [this, onConfirm] {
                    (void)closeDialog(DialogResult::Confirm);
                    invokeUserCallback("ConfirmDialog.onConfirm", onConfirm);
                },
                dialogPrimaryButtonStyle(
                    104.0f,
                    confirmColor,
                    confirmHover,
                    confirmPressed))));
}

inline bool ConfirmDialog::handleKeyEvent(const KeyEvent& event)
{
    if (event.type != KeyEventType::Down)
    {
        return false;
    }

    if (event.key == KeyCode::Enter && !m_destructive)
    {
        VoidCallback onConfirm = m_onConfirm;
        (void)closeDialog(DialogResult::Confirm);
        invokeUserCallback("ConfirmDialog.onConfirm", onConfirm);
        return true;
    }

    if (event.key == KeyCode::Escape)
    {
        VoidCallback onCancel = m_onCancel;
        (void)closeDialog(DialogResult::Cancel);
        invokeUserCallback("ConfirmDialog.onCancel", onCancel);
        return true;
    }

    return false;
}

inline PromptDialog::PromptDialog(PromptDialogOptions options)
    : m_title(std::move(options.title)),
      m_message(std::move(options.message)),
      m_value(std::move(options.value)),
      m_placeholder(std::move(options.placeholder)),
      m_confirmLabel(std::move(options.confirmLabel)),
      m_cancelLabel(std::move(options.cancelLabel)),
      m_onConfirm(std::move(options.onConfirm)),
      m_onCancel(std::move(options.onCancel))
{
}

inline WidgetObject PromptDialog::build(BuildContext&)
{
    return Column(
        CrossAxisAlignment::Stretch,
        Text(
            m_title,
            rgb(24, 31, 43),
            18.0f),
        SizedBox(1.0f, 10.0f),
        Text(
            m_message,
            rgb(82, 92, 110),
            14.0f),
        SizedBox(1.0f, 18.0f),
        TextBox({
            .value = m_value,
            .placeholder = m_placeholder,
            .onChanged = [this](const std::string& value) {
                m_value = value;
            },
            .width = 360.0f,
        }),
        SizedBox(1.0f, 24.0f),
        Row(
            Spacer(),
            Button(
                m_cancelLabel,
                [this] {
                    cancel();
                },
                dialogSecondaryButtonStyle(88.0f)),
            SizedBox(10.0f, 1.0f),
            Button(
                m_confirmLabel,
                [this] {
                    confirm();
                },
                dialogPrimaryButtonStyle(
                    104.0f,
                    rgb(42, 112, 246),
                    rgb(32, 96, 224),
                    rgb(25, 75, 188)))));
}

inline bool PromptDialog::handleKeyEvent(const KeyEvent& event)
{
    if (event.type != KeyEventType::Down)
    {
        return false;
    }

    if (event.key == KeyCode::Enter)
    {
        confirm();
        return true;
    }

    if (event.key == KeyCode::Escape)
    {
        cancel();
        return true;
    }

    return false;
}

inline void PromptDialog::confirm()
{
    std::function<void(std::string)> onConfirm = m_onConfirm;
    std::string value = m_value;
    (void)closeDialog(DialogResult::Confirm);
    invokeUserCallback("PromptDialog.onConfirm", onConfirm, std::move(value));
}

inline void PromptDialog::cancel()
{
    VoidCallback onCancel = m_onCancel;
    (void)closeDialog(DialogResult::Cancel);
    invokeUserCallback("PromptDialog.onCancel", onCancel);
}

class TitleBar::Slot final : public Widget
{
public:
    explicit Slot(WidgetObject child) : m_child(std::move(child)) {}

    WidgetObject build(BuildContext&) override { return std::move(m_child); }

    void beforePaintChildren(Canvas& canvas, const Size& size) override
    {
        canvas.pushClipRect({ 0.0f, 0.0f, size.width, size.height });
    }

    void afterPaintChildren(Canvas& canvas, const Size&) override
    {
        canvas.popClip();
    }

    bool handlePointerEvent(const PointerEvent& event) override
    {
        // Child controls receive the event first. Unhandled slot clicks
        // should not become window dragging or maximizing gestures.
        return event.type == PointerEventType::Down ||
            event.type == PointerEventType::DoubleClick;
    }

private:
    WidgetObject m_child;
};

inline TitleBar::TitleBar(TitleBarOptions options)
    : m_title(std::move(options.title)),
      m_leading(std::move(options.leading)),
      m_trailing(std::move(options.trailing)),
      m_captionIconSize(options.captionIconSize),
      m_captionIconStrokeWidth(options.captionIconStrokeWidth)
{
}

inline TitleBar::TitleBar(std::string title)
    : TitleBar(TitleBarOptions {
          .title = std::move(title),
      })
{
}

inline WidgetObject TitleBar::build(BuildContext&)
{
    const Color foreground = rgb(36, 41, 47);
    const Color closeForeground = rgb(196, 43, 43);
    const ButtonStyle buttonStyle = titleBarButtonStyle(
        rgb(245, 247, 250),
        rgb(229, 232, 236),
        rgb(213, 218, 224),
        foreground);
    const ButtonStyle closeStyle = titleBarButtonStyle(
        rgb(245, 247, 250),
        rgb(255, 232, 232),
        rgb(255, 210, 210),
        closeForeground);

    const float minimizeIconSize = m_captionIconSize.value_or(15.0f);
    const float otherIconSize = m_captionIconSize.value_or(14.0f);
    const float minimizeStrokeWidth = m_captionIconStrokeWidth.value_or(1.7f);
    const float maximizeStrokeWidth = m_captionIconStrokeWidth.value_or(1.5f);
    const float closeStrokeWidth = m_captionIconStrokeWidth.value_or(1.8f);
    auto buttons = Row(
        Expanded(Button(
            [foreground, minimizeIconSize, minimizeStrokeWidth] {
                return Icon(IconKind::Minimize, minimizeIconSize, foreground, minimizeStrokeWidth);
            },
            [this] { minimizeWindow(); },
            buttonStyle)),
        Expanded(Button(
            [foreground, otherIconSize, maximizeStrokeWidth] {
                return Icon(IconKind::Maximize, otherIconSize, foreground, maximizeStrokeWidth);
            },
            [this] { toggleMaximizeRestoreWindow(); },
            buttonStyle)),
        Expanded(Button(
            [closeForeground, otherIconSize, closeStrokeWidth] {
                return Icon(IconKind::Close, otherIconSize, closeForeground, closeStrokeWidth);
            },
            [this] { closeWindow(); },
            closeStyle)));

    WidgetObject caption = Text(m_title, TextStyle { foreground, 15.0f });
    if (auto leading = m_leading ? m_leading() : WidgetObject {}; leading)
    {
        caption = Row(
            Padding(EdgeInsets { .right = 8.0f }, Slot(std::move(leading))),
            Expanded(std::move(caption)));
    }
    caption = Padding(EdgeInsets::symmetric(14.0f, 0.0f), std::move(caption));
    if (auto trailing = m_trailing ? m_trailing() : WidgetObject {}; trailing)
    {
        caption = Row(
            Expanded(std::move(caption)),
            Padding(EdgeInsets { .right = 6.0f }, Slot(std::move(trailing))));
    }

    return Padding(
        EdgeInsets::all(m_decoration.border.side.width),
        Row(
            Expanded(std::move(caption)),
            Container({
                .width = buttonStyle.width * 2.0f + closeStyle.width,
                .child = std::move(buttons),
            })));
}

inline std::unique_ptr<RenderObject> TitleBar::createRenderObject() const
{
    return std::make_unique<RenderDecoratedBox>(m_decoration);
}

inline BoxConstraints TitleBar::childConstraints(
    const BoxConstraints& constraints) const
{
    const float width = isUnbounded(constraints.maxWidth)
        ? constraints.minWidth
        : constraints.maxWidth;
    return BoxConstraints::tight(constraints.constrain({ width, m_height }));
}

inline Size TitleBar::layoutSize(
    const BoxConstraints& constraints,
    const Size&,
    const Size&) const
{
    const float width = isUnbounded(constraints.maxWidth)
        ? constraints.minWidth
        : constraints.maxWidth;
    return constraints.constrain({ width, m_height });
}

inline bool TitleBar::handlePointerEvent(const PointerEvent& event)
{
    if (event.type == PointerEventType::DoubleClick)
    {
        toggleMaximizeRestoreWindow();
        return true;
    }

    if (event.type == PointerEventType::Down)
    {
        beginWindowDrag();
        return true;
    }

    return false;
}

inline WidgetObject Icon(
    IconOptions options)
{
    return Icon(
        options.icon,
        options.size,
        options.color);
}

inline WidgetObject Icon(
    IconKind kind,
    float size,
    Color color,
    float strokeWidth)
{
    return makeWidget<IconWidget>(
        kind,
        size,
        color,
        strokeWidth);
}

inline WidgetObject Icon(
    IconData iconData,
    float size,
    Color color)
{
    return makeWidget<FontIcon>(
        iconData,
        size,
        color);
}

inline WidgetObject IconButton(IconButtonOptions options)
{
    const IconData icon = options.icon;
    const float iconSize = options.iconSize;
    const Color color = options.color;
    ButtonStyle style = options.style;
    if (options.padding)
    {
        style.padding = *options.padding;
    }
    if (options.borderRadius)
    {
        const float radius = larger(0.0f, *options.borderRadius);
        style.decoration.borderRadius = radius;
        style.hoverDecoration.borderRadius = radius;
        style.pressedDecoration.borderRadius = radius;
    }
    if (options.backgroundColor)
    {
        style.decoration.color = *options.backgroundColor;
        style.hoverDecoration.color =
            options.hoverBackgroundColor.value_or(*options.backgroundColor);
        style.pressedDecoration.color =
            options.pressedBackgroundColor.value_or(*options.backgroundColor);
    }
    else
    {
        if (options.hoverBackgroundColor)
        {
            style.hoverDecoration.color = *options.hoverBackgroundColor;
        }
        if (options.pressedBackgroundColor)
        {
            style.pressedDecoration.color = *options.pressedBackgroundColor;
        }
    }
    return makeWidget<Button>(
        [icon, iconSize, color] {
            return Icon(icon, iconSize, color);
        },
        std::move(options.onTap),
        style);
}

namespace
{
inline BoxDecoration decorationFromOptions(const ContainerOptions& options)
{
    BoxDecoration decoration = options.decoration.value_or(BoxDecoration {});
    if (options.color.has_value())
    {
        decoration.color = *options.color;
    }
    if (options.border.has_value())
    {
        decoration.border = *options.border;
    }
    if (options.borderRadius.has_value())
    {
        decoration.borderRadius = *options.borderRadius;
    }
    return decoration;
}
}

inline const ThemeData& themeOf(BuildContext& context)
{
    if (const ThemeData* data = context.themeData())
    {
        return *data;
    }
    return defaultThemeData();
}


// ---- Application.h ----



class Window;
class RenderSurface;

enum class WindowState
{
    Normal,
    Maximized,
    Minimized
};

struct WindowOptions
{
    std::string title;
    int width { 1000 };
    int height { 700 };
    WindowState state { WindowState::Normal };
};

struct MaterialSymbolsOptions
{
    std::vector<std::string> fontPaths;
};

namespace detail
{
class UiDispatchState
{
public:
    void post(VoidCallback callback);
    void setWakeWindow(Window* window) noexcept;
    [[nodiscard]] std::vector<VoidCallback> takeCallbacks();
    [[nodiscard]] bool accepting() const noexcept;
    void stop() noexcept;

private:
    mutable std::mutex m_mutex;
    std::vector<VoidCallback> m_callbacks;
    Window* m_wakeWindow {};
    bool m_wakePending {};
    bool m_accepting { true };
};

[[nodiscard]] std::weak_ptr<UiDispatchState> currentUiDispatch() noexcept;

inline void postToUi(const std::weak_ptr<UiDispatchState>& dispatch, VoidCallback callback)
{
    if (auto state = dispatch.lock())
    {
        state->post(std::move(callback));
    }
}
}

class Application
{
public:
    Application();
    Application(std::string title, int width, int height);
    Application(
        std::string title,
        int width,
        int height,
        std::unique_ptr<RenderBackend> renderBackend);
    virtual ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    static Application* current() noexcept;

    std::shared_ptr<Window> createWindow();
    std::shared_ptr<Window> createWindow(WindowOptions options);
    [[nodiscard]] std::vector<std::shared_ptr<Window>> windows() const;

    // The window owns the root and destroys it when the content is replaced or closed.
    int run(WidgetObject rootWidget);
    // Borrowed roots must stay alive for the duration of the run.
    int run(Widget* rootWidget);
    void quit(int exitCode = 0) noexcept;
    void post(VoidCallback callback);

    void setWindowState(WindowState state) noexcept;
    [[nodiscard]] FontRegistry& fonts();
    [[nodiscard]] const FontRegistry& fonts() const;
    bool useMaterialSymbols(std::string fontPath);
    bool useMaterialSymbols(MaterialSymbolsOptions options);

    [[nodiscard]] const std::string& windowTitle() const noexcept;
    [[nodiscard]] int windowWidth() const noexcept;
    [[nodiscard]] int windowHeight() const noexcept;
    [[nodiscard]] WindowState windowState() const noexcept;

protected:
    Application(
        std::string title,
        int width,
        int height,
        std::unique_ptr<RenderBackend> renderBackend,
        std::function<std::unique_ptr<PlatformApplication>()> createPlatformApplication);
    virtual bool onInit() = 0;
    virtual void onUninit() noexcept = 0;

private:
    friend class Window;
    friend std::weak_ptr<detail::UiDispatchState> detail::currentUiDispatch() noexcept;

    int run(Widget* borrowedRoot, WidgetObject ownedRoot);
    void onWindowDestroyed(Window* window) noexcept;
    void dispatchPostedCallbacks();
    std::unique_ptr<RenderSurface> createRenderSurface(
        NativeWindowHandle nativeWindow);

    static std::mutex s_currentMutex;
    static Application* s_current;

    std::unique_ptr<RenderBackend> m_renderBackend;
    std::unique_ptr<PlatformApplication> m_platformApplication;
    std::vector<std::shared_ptr<Window>> m_windows;
    std::vector<std::shared_ptr<Window>> m_retiredWindows;
    std::atomic<std::shared_ptr<detail::UiDispatchState>> m_uiDispatch {
        std::make_shared<detail::UiDispatchState>()
    };
    std::string m_windowTitle;
    int m_windowWidth {};
    int m_windowHeight {};
    WindowState m_windowState { WindowState::Normal };
    std::optional<int> m_pendingExitCode;
    bool m_running {};
};

// ---- Window.h ----



class Application;
class Element;
class RenderSurface;
class Widget;

class Window : public std::enable_shared_from_this<Window>
{
public:
    virtual ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // During widget dispatch, the latest replacement is installed after dispatch.
    // A borrowed widget must remain alive through installation and while mounted.
    void setContent(Widget* content);
    void setContent(WidgetObject content);
    // Post to this window's UI thread and discard the callback if the window closes first.
    void post(VoidCallback callback);
    DialogHandle showDialog(DialogOptions options);
    DialogHandle showDialog(WidgetObject child);
    DialogHandle showDialog(float width, WidgetObject child);
    DialogHandle showAlert(AlertDialogOptions options);
    DialogHandle showConfirm(ConfirmDialogOptions options);
    DialogHandle showConfirm(
        std::string title,
        std::string message,
        VoidCallback onConfirm,
        ConfirmDialogLabels labels = {});
    DialogHandle showPrompt(PromptDialogOptions options);
    PopoverHandle showPopover(PopoverOptions options);
    MessageHandle showMessage(MessageOptions options);
    bool closeDialog(DialogHandle handle);
    bool closeDialog(DialogHandle handle, DialogResult result);
    bool closeDialog();
    bool closeDialog(DialogResult result);
    bool closePopover(PopoverHandle handle);
    bool closePopover(PopoverHandle handle, DialogResult result);
    bool closePopover();
    bool closePopover(DialogResult result);
    bool closeMessage(MessageHandle handle);

    virtual void show() = 0;
    virtual void close() noexcept = 0;
    virtual void invalidate() noexcept = 0;
    virtual void invalidateRect(const Rect& rect) noexcept = 0;
    virtual void requestFrame() noexcept = 0;
    virtual void beginMoveDrag() noexcept = 0;
    virtual void minimize() noexcept = 0;
    virtual void toggleMaximizeRestore() noexcept = 0;

    virtual void setTitle(const std::string& title) = 0;
    [[nodiscard]] virtual std::string clipboardText() const;
    virtual bool setClipboardText(const std::string& text);
    virtual void setTextInputCursorRect(const Rect& rect);

protected:
    explicit Window(Application* application);
    virtual void cancelNativeImeComposition() noexcept {}

    class NativeDispatch
    {
    public:
        explicit NativeDispatch(Window& window) noexcept;
        ~NativeDispatch();

        NativeDispatch(const NativeDispatch&) = delete;
        NativeDispatch& operator=(const NativeDispatch&) = delete;

    private:
        Window& m_window;
        std::shared_ptr<Window> m_keepAlive;
    };

    [[nodiscard]] Application* application() const noexcept;
    void dispatchPostedCallbacks();
    void createRenderSurface(NativeWindowHandle nativeWindow);
    void paint(const DirtyRegion& dirtyRegion);
    [[nodiscard]] unsigned frameRetryDelayMilliseconds() const noexcept;
    void resize(int width, int height);
    bool dispatchPointerEvent(const PointerEvent& event);
    bool dispatchKeyEvent(const KeyEvent& event);
    void dispatchFrame(double timestampSeconds);
    bool closeDialogOnEscape();
    bool moveFocus(bool reverse);
    void requestRepaint(const DirtyRegion& region);
    void invalidateRegion(const DirtyRegion& region) noexcept;
    void releaseRenderSurface() noexcept;
    void onDestroyed() noexcept;

private:
    friend class Application;
    friend class detail::UiDispatchState;
    virtual void wakeUiThread() noexcept = 0;
    virtual bool tryWakeUiThread() noexcept
    {
        wakeUiThread();
        return true;
    }
    void clearContent() noexcept;

    class ContentDispatch
    {
    public:
        enum class Kind { Widget, Input };

        explicit ContentDispatch(Window& window, Kind kind = Kind::Widget) noexcept;
        ~ContentDispatch() noexcept;

        ContentDispatch(const ContentDispatch&) = delete;
        ContentDispatch& operator=(const ContentDispatch&) = delete;

    private:
        Window& m_window;
        NativeDispatch m_keepAlive;
        Kind m_kind;
    };

    struct ContentUpdate
    {
        Widget* borrowed {};
        WidgetPtr owned;
    };

    void queueContent(ContentUpdate content);
    void applyPendingContent();

    struct SavedFocus
    {
        Element* element {};
        std::weak_ptr<const int> lifetime;
        bool visible {};

        [[nodiscard]] Element* get() const noexcept
        {
            return lifetime.expired() ? nullptr : element;
        }
    };

    struct OverlayEntry
    {
        DialogHandle handle {};
        bool closeOnEscape { true };
        bool pendingClose {};
        DialogResult pendingCloseResult { DialogResult::Close };
        VoidCallback onClosed;
        DialogClosedCallback onClosedWithResult;
        std::unique_ptr<Element> element;
        SavedFocus previousFocus;
        bool modal {};
        bool blocksPointerRoot {};
        std::optional<Rect> pointerBlockRect;
    };

    struct MessageEntry
    {
        MessageHandle handle {};
        MessageOptions options;
    };

    [[nodiscard]] Element::WindowActions windowActions(DialogHandle owner = 0);
    [[nodiscard]] std::unique_ptr<Element> createElement(Widget* widget);
    [[nodiscard]] std::unique_ptr<Element> createElement(WidgetPtr widget, DialogHandle owner = 0);
    [[nodiscard]] WidgetPtr buildDialogOverlay(
        DialogHandle handle,
        DialogOptions options);
    [[nodiscard]] WidgetPtr buildPopoverOverlay(
        PopoverHandle handle,
        PopoverOptions options);
    [[nodiscard]] WidgetPtr buildMessageOverlay();
    [[nodiscard]] bool closeDialogImmediately(
        DialogHandle handle,
        DialogResult result);
    void rebuildMessageOverlay();
    void flushPendingDialogCloses();
    void requestElementLayout(Element* element);
    void cancelElementLayout(Element* element) noexcept;
    void flushPendingLayouts(Canvas& canvas);
    void requestElementFrame(Element* element);
    void cancelElementFrame(Element* element) noexcept;
    void requestFocus(Element* element, bool focusVisible = true) noexcept;
    [[nodiscard]] Element* focusedElement() const noexcept;
    [[nodiscard]] bool canFocus(const Element* element) const noexcept;
    [[nodiscard]] static bool isInFocusScope(const Element* element, const Element* scope) noexcept;
    bool dispatchKeyDown(const KeyEvent& event);
    bool dispatchTextInput(const KeyEvent& event);
    void cancelImeComposition(Element* owner) noexcept;

    Application* m_application {};
    std::atomic<std::shared_ptr<detail::UiDispatchState>> m_uiDispatch;
    std::size_t m_nativeDispatchDepth {};
    bool m_clearContentOnDispatchExit {};
    bool m_releaseSurfaceOnDispatchExit {};
    bool m_destroyed {};
    std::optional<ContentUpdate> m_pendingContent;
    std::size_t m_contentDispatchDepth {};
    std::unique_ptr<RenderSurface> m_renderSurface;
    std::unique_ptr<Element> m_rootElement;
    std::vector<OverlayEntry> m_overlays;
    std::vector<MessageEntry> m_messages;
    std::unique_ptr<Element> m_messageElement;
    Size m_size {};
    DirtyRegion m_pendingDirtyRegion;
    DialogHandle m_nextDialogHandle { 1 };
    std::size_t m_eventDispatchDepth {};
    Element* m_focusedElement {};
    bool m_focusVisible {};
    Element* m_imeElement {};
    bool m_cancelledImeSession {};
    std::vector<Element*> m_layoutElements;
    std::vector<Element*> m_dispatchingLayoutElements;
    std::vector<Element*> m_frameElements;
    std::vector<Element*> m_dispatchingFrameElements;
    bool m_trackedByApplication {};
    double m_lastFrameTimestampSeconds {};
    bool m_hasFrameTimestamp {};
};

namespace EventBus
{
namespace detail
{
struct Listener
{
    std::uint64_t id {};
    std::function<void(const void*)> callback;
};

struct State
{
    std::mutex mutex;
    std::uint64_t nextId { 1 };
    std::unordered_map<
        std::type_index,
        std::vector<std::shared_ptr<Listener>>> listeners;
};

inline State& state()
{
    static State instance;
    return instance;
}

inline std::uint64_t addListener(
    std::type_index type,
    std::function<void(const void*)> callback)
{
    State& bus = state();
    std::lock_guard<std::mutex> lock(bus.mutex);
    const std::uint64_t id = bus.nextId++;
    bus.listeners[type].push_back(std::make_shared<Listener>(Listener {
        id,
        std::move(callback),
    }));
    return id;
}

inline void removeListener(
    std::type_index type,
    std::uint64_t id)
{
    State& bus = state();
    std::lock_guard<std::mutex> lock(bus.mutex);
    auto iterator = bus.listeners.find(type);
    if (iterator == bus.listeners.end())
    {
        return;
    }

    std::vector<std::shared_ptr<Listener>>& listeners = iterator->second;
    for (auto listener = listeners.begin();
         listener != listeners.end();
         ++listener)
    {
        if (*listener != nullptr && (*listener)->id == id)
        {
            listeners.erase(listener);
            break;
        }
    }

    if (listeners.empty())
    {
        bus.listeners.erase(iterator);
    }
}

inline std::vector<std::shared_ptr<Listener>> listenersFor(
    std::type_index type)
{
    State& bus = state();
    std::lock_guard<std::mutex> lock(bus.mutex);
    std::vector<std::shared_ptr<Listener>> listeners;
    auto iterator = bus.listeners.find(type);
    if (iterator == bus.listeners.end())
    {
        return listeners;
    }

    listeners = iterator->second;
    return listeners;
}

}

class Subscription
{
public:
    Subscription() = default;

    Subscription(
        std::type_index type,
        std::uint64_t id)
        : m_type(type),
          m_id(id),
          m_active(true)
    {
    }

    ~Subscription()
    {
        cancel();
    }

    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;

    Subscription(Subscription&& other) noexcept
        : m_type(other.m_type),
          m_id(other.m_id),
          m_active(other.m_active)
    {
        other.m_active = false;
    }

    Subscription& operator=(Subscription&& other) noexcept
    {
        if (this != &other)
        {
            cancel();
            m_type = other.m_type;
            m_id = other.m_id;
            m_active = other.m_active;
            other.m_active = false;
        }
        return *this;
    }

    void cancel() noexcept
    {
        if (!m_active)
        {
            return;
        }

        detail::removeListener(m_type, m_id);
        m_active = false;
    }

    [[nodiscard]] bool active() const noexcept
    {
        return m_active;
    }

private:
    std::type_index m_type { typeid(void) };
    std::uint64_t m_id {};
    bool m_active {};
};

template <typename Event, typename Callback>
[[nodiscard]] Subscription listen(Callback callback)
{
    const std::type_index type { typeid(Event) };
    const std::uint64_t id = detail::addListener(
        type,
        [callback = std::move(callback)](const void* payload) mutable {
            callback(*static_cast<const Event*>(payload));
        });
    return Subscription(type, id);
}

template <typename Event>
void publish(const Event& event)
{
    const std::type_index type { typeid(Event) };
    std::vector<std::shared_ptr<detail::Listener>> listeners =
        detail::listenersFor(type);
    for (const std::shared_ptr<detail::Listener>& listener : listeners)
    {
        if (listener == nullptr || !listener->callback)
        {
            continue;
        }
        invokeUserCallback(
            "EventBus.listener",
            listener->callback,
            &event);
    }
}

template <typename Event>
void post(Event event)
{
    ::detail::postToUi(::detail::currentUiDispatch(),
        [event = std::move(event)]() mutable {
            publish<Event>(event);
        });
}
}

namespace Async
{
namespace detail
{
template <typename T>
struct FutureState
{
    const std::weak_ptr<::detail::UiDispatchState> dispatch { ::detail::currentUiDispatch() };
    std::mutex mutex;
    bool ready {};
    std::optional<T> value;
    std::exception_ptr error;
    std::vector<std::function<void(const T&)>> continuations;
    std::vector<std::function<void(std::exception_ptr)>> errorContinuations;
};

template <>
struct FutureState<void>
{
    const std::weak_ptr<::detail::UiDispatchState> dispatch { ::detail::currentUiDispatch() };
    std::mutex mutex;
    bool ready {};
    std::exception_ptr error;
    std::vector<VoidCallback> continuations;
    std::vector<std::function<void(std::exception_ptr)>> errorContinuations;
};
}

template <typename T>
class Future
{
public:
    Future()
        : m_state(std::make_shared<detail::FutureState<T>>())
    {
    }

    explicit Future(std::shared_ptr<detail::FutureState<T>> state)
        : m_state(std::move(state))
    {
    }

    template <typename Callback>
    Future thenUi(Callback callback) const
    {
        if (m_state == nullptr)
        {
            return *this;
        }

        std::function<void(const T&)> continuation =
            [callback = std::move(callback)](const T& value) mutable {
                callback(value);
            };
        bool postNow {};
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            if (!m_state->ready)
            {
                m_state->continuations.push_back(std::move(continuation));
                return *this;
            }
            postNow = !m_state->error;
        }

        if (postNow)
        {
            ::detail::postToUi(m_state->dispatch,
                [state = m_state,
                 continuation = std::move(continuation)]() mutable {
                    if (state->value.has_value())
                    {
                        invokeUserCallback(
                            "Async.Future.thenUi",
                            continuation,
                            *state->value);
                    }
                });
        }
        return *this;
    }

    template <typename Callback>
    Future catchUi(Callback callback) const
    {
        if (m_state == nullptr)
        {
            return *this;
        }

        std::function<void(std::exception_ptr)> continuation =
            [callback = std::move(callback)](
                std::exception_ptr error) mutable {
                callback(error);
            };
        std::exception_ptr error;
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            if (!m_state->ready)
            {
                m_state->errorContinuations.push_back(
                    std::move(continuation));
                return *this;
            }
            error = m_state->error;
        }

        if (error)
        {
            ::detail::postToUi(m_state->dispatch,
                [continuation = std::move(continuation), error]() mutable {
                    invokeUserCallback(
                        "Async.Future.catchUi",
                        continuation,
                        error);
                });
        }
        return *this;
    }

    [[nodiscard]] bool ready() const
    {
        if (m_state == nullptr)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(m_state->mutex);
        return m_state->ready;
    }

    [[nodiscard]] bool hasError() const
    {
        if (m_state == nullptr)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(m_state->mutex);
        return static_cast<bool>(m_state->error);
    }

    [[nodiscard]] std::shared_ptr<detail::FutureState<T>> state() const
    {
        return m_state;
    }

private:
    std::shared_ptr<detail::FutureState<T>> m_state;
};

template <>
class Future<void>
{
public:
    Future()
        : m_state(std::make_shared<detail::FutureState<void>>())
    {
    }

    explicit Future(std::shared_ptr<detail::FutureState<void>> state)
        : m_state(std::move(state))
    {
    }

    template <typename Callback>
    Future thenUi(Callback callback) const
    {
        if (m_state == nullptr)
        {
            return *this;
        }

        VoidCallback continuation = std::move(callback);
        bool postNow {};
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            if (!m_state->ready)
            {
                m_state->continuations.push_back(std::move(continuation));
                return *this;
            }
            postNow = !m_state->error;
        }

        if (postNow)
        {
            ::detail::postToUi(m_state->dispatch,
                [continuation = std::move(continuation)]() mutable {
                    invokeUserCallback(
                        "Async.Future.thenUi",
                        continuation);
                });
        }
        return *this;
    }

    template <typename Callback>
    Future catchUi(Callback callback) const
    {
        if (m_state == nullptr)
        {
            return *this;
        }

        std::function<void(std::exception_ptr)> continuation =
            [callback = std::move(callback)](
                std::exception_ptr error) mutable {
                callback(error);
            };
        std::exception_ptr error;
        {
            std::lock_guard<std::mutex> lock(m_state->mutex);
            if (!m_state->ready)
            {
                m_state->errorContinuations.push_back(
                    std::move(continuation));
                return *this;
            }
            error = m_state->error;
        }

        if (error)
        {
            ::detail::postToUi(m_state->dispatch,
                [continuation = std::move(continuation), error]() mutable {
                    invokeUserCallback(
                        "Async.Future.catchUi",
                        continuation,
                        error);
                });
        }
        return *this;
    }

    [[nodiscard]] bool ready() const
    {
        if (m_state == nullptr)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(m_state->mutex);
        return m_state->ready;
    }

    [[nodiscard]] bool hasError() const
    {
        if (m_state == nullptr)
        {
            return false;
        }

        std::lock_guard<std::mutex> lock(m_state->mutex);
        return static_cast<bool>(m_state->error);
    }

    [[nodiscard]] std::shared_ptr<detail::FutureState<void>> state() const
    {
        return m_state;
    }

private:
    std::shared_ptr<detail::FutureState<void>> m_state;
};

template <typename Worker>
[[nodiscard]] auto run(Worker worker)
{
    using WorkerType = std::decay_t<Worker>;
    using Result = std::decay_t<std::invoke_result_t<WorkerType&>>;

    Future<Result> future;
    auto state = future.state();

    std::thread(
        [state, worker = WorkerType(std::move(worker))]() mutable {
            if constexpr (std::is_void_v<Result>)
            {
                std::vector<VoidCallback> continuations;
                std::vector<std::function<void(std::exception_ptr)>>
                    errorContinuations;
                std::exception_ptr error;
                try
                {
                    worker();
                }
                catch (...)
                {
                    error = std::current_exception();
                }

                {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    state->ready = true;
                    state->error = error;
                    continuations.swap(state->continuations);
                    errorContinuations.swap(state->errorContinuations);
                }

                if (error)
                {
                    for (auto& callback : errorContinuations)
                    {
                        ::detail::postToUi(state->dispatch,
                            [callback = std::move(callback), error]() mutable {
                                invokeUserCallback(
                                    "Async.run.catchUi",
                                    callback,
                                    error);
                            });
                    }
                }
                else
                {
                    for (auto& callback : continuations)
                    {
                        ::detail::postToUi(state->dispatch,
                            [callback = std::move(callback)]() mutable {
                                invokeUserCallback(
                                    "Async.run.thenUi",
                                    callback);
                            });
                    }
                }
            }
            else
            {
                std::vector<std::function<void(const Result&)>>
                    continuations;
                std::vector<std::function<void(std::exception_ptr)>>
                    errorContinuations;
                std::exception_ptr error;
                std::optional<Result> value;
                try
                {
                    value.emplace(worker());
                }
                catch (...)
                {
                    error = std::current_exception();
                }

                {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    state->ready = true;
                    state->error = error;
                    if (value.has_value())
                    {
                        state->value.emplace(std::move(*value));
                    }
                    continuations.swap(state->continuations);
                    errorContinuations.swap(state->errorContinuations);
                }

                if (error)
                {
                    for (auto& callback : errorContinuations)
                    {
                        ::detail::postToUi(state->dispatch,
                            [callback = std::move(callback), error]() mutable {
                                invokeUserCallback(
                                    "Async.run.catchUi",
                                    callback,
                                    error);
                            });
                    }
                }
                else
                {
                    for (auto& callback : continuations)
                    {
                        ::detail::postToUi(state->dispatch,
                            [state, callback = std::move(callback)]() mutable {
                                invokeUserCallback(
                                    "Async.run.thenUi",
                                    callback,
                                    *state->value);
                            });
                    }
                }
            }
        })
        .detach();

    return future;
}
}

template <typename Progress, typename Worker>
inline void Widget::runWithProgress(
    CancellationToken cancellation,
    Worker worker,
    std::function<void(const Progress&)> onProgress,
    std::function<void(std::exception_ptr)> onError,
    VoidCallback onDone) const
{
    const auto parent = cancellation.m_state.lock();
    if (!parent || !mounted())
    {
        return;
    }

    auto state = std::make_shared<CancellationState>();
    parent->link(state);
    startProgressTask<Progress>(std::move(state), std::move(worker),
        std::move(onProgress), std::move(onError), std::move(onDone));
}

template <typename Progress, typename Worker>
inline void Widget::startProgressTask(
    std::shared_ptr<CancellationState> state,
    Worker worker,
    std::function<void(const Progress&)> onProgress,
    std::function<void(std::exception_ptr)> onError,
    VoidCallback onDone) const
{
    const auto lifetime = mountToken();
    if (m_element == nullptr || !lifetime.mounted())
    {
        state->cancel();
        return;
    }
    if (state->cancelled.load(std::memory_order_acquire))
    {
        return;
    }

    const auto post = [window = m_element->m_windowActions.window, lifetime, state](VoidCallback callback) {
        const auto owner = window.lock();
        if (owner && lifetime.mounted() && !state->cancelled.load(std::memory_order_acquire))
        {
            owner->post([lifetime, state, callback = std::move(callback)] {
                if (lifetime.mounted() && !state->cancelled.load(std::memory_order_acquire))
                {
                    callback();
                }
            });
        }
    };
    const auto onFailure = [post, onError = std::move(onError)](std::exception_ptr error) {
        if (onError)
        {
            post([onError, error] { onError(error); });
        }
    };

    try
    {
        auto& tasks = m_mountState->progressTasks;
        std::erase_if(tasks, [](const auto& task) { return task.expired(); });
        tasks.push_back(state);

        Async::run([worker = std::move(worker),
                    progress = std::make_shared<std::function<void(const Progress&)>>(std::move(onProgress)),
                    post, lifetime, cancellation = CancellationToken(state), onDone = std::move(onDone)]() mutable {
            if (lifetime.mounted() && cancellation.active())
            {
                worker(cancellation, [post, progress](Progress value) {
                    if (*progress)
                    {
                        post([progress, value = std::move(value)] { (*progress)(value); });
                    }
                });
                if (onDone)
                {
                    post(std::move(onDone));
                }
            }
        }).catchUi(onFailure);
    }
    catch (...)
    {
        onFailure(std::current_exception());
    }
}

inline AsyncSubmission::AsyncSubmission(Widget& owner, MountToken lifetime,
    std::shared_ptr<State> state, VoidCallback submit)
    : m_owner(&owner), m_lifetime(std::move(lifetime)), m_state(std::move(state)),
      m_submit(std::make_shared<const VoidCallback>(std::move(submit)))
{
}

inline bool AsyncSubmission::pending() const noexcept
{
    return m_lifetime.mounted() && m_state->pending;
}

inline const std::string& AsyncSubmission::error() const noexcept
{
    return m_state->error;
}

inline void AsyncSubmission::submit() const
{
    // Input or validation may close and destroy the widget that owns this handle.
    const auto submit = m_submit;
    (*submit)();
}

inline WidgetObject AsyncSubmission::button(ButtonOptions options, std::string busyLabel) const
{
    const bool busy = pending();
    options.enabled = options.enabled && !busy;
    if (busy && !busyLabel.empty())
    {
        options.label = std::move(busyLabel);
    }
    options.onTap = [submission = *this] { submission.submit(); };
    return Button(std::move(options));
}

inline WidgetObject AsyncSubmission::textBox(ValueBinding<std::string> binding, TextBoxOptions options) const
{
    options.enabled = options.enabled && !pending();
    options.onSubmitted = [submission = *this](const std::string&) { submission.submit(); };
    binding.onChanged = [owner = m_owner, lifetime = m_lifetime, state = m_state,
                            changed = std::move(binding.onChanged)](const std::string& value) {
        if (!lifetime.mounted() || state->pending)
        {
            return;
        }
        if (!state->error.empty())
        {
            state->error.clear();
            owner->setState();
        }
        if (changed)
        {
            changed(value);
        }
    };
    return TextBox(std::move(binding), std::move(options));
}

template <typename Input, typename Result>
inline AsyncSubmission Widget::asyncSubmit(AsyncSubmitOptions<Input, Result> options)
{
    if (!options.input || !options.worker)
    {
        throw std::invalid_argument("asyncSubmit requires an input callback and a worker.");
    }
    if (!m_submission)
    {
        m_submission = std::make_shared<AsyncSubmission::State>();
    }

    const auto lifetime = mountToken();
    const auto state = m_submission;
    const auto finish = [this, lifetime, state](std::string error = {}) {
        if (lifetime.mounted())
        {
            state->pending = false;
            state->error = std::move(error);
            setState();
        }
    };
    return AsyncSubmission(*this, lifetime, state,
        [this, lifetime, state, finish, options = std::move(options)] {
            if (!lifetime.mounted() || state->pending || m_element->m_windowActions.window.expired())
            {
                return;
            }
            const auto fail = [finish, errorMessage = options.errorMessage](std::exception_ptr error) {
                std::string message;
                if (errorMessage)
                {
                    VoidCallback describe = [&] { message = errorMessage(error); };
                    invokeUserCallback("asyncSubmit.errorMessage", describe);
                }
                finish(message.empty() ? "Submission failed." : std::move(message));
            };
            state->pending = true;
            try
            {
                auto input = std::make_shared<const Input>(options.input());
                if (lifetime.mounted() && options.validate)
                {
                    auto error = options.validate(*input);
                    if (!error.empty())
                    {
                        finish(std::move(error));
                        return;
                    }
                }
                if (!lifetime.mounted())
                {
                    return;
                }
                state->error.clear();
                setState();
                runTask<Result>({
                    .worker = [input = std::move(input), worker = options.worker](CancellationToken token) {
                        return worker(*input, token);
                    },
                    .onDone = [finish, onDone = options.onDone](const auto&... result) {
                        finish();
                        if (onDone)
                        {
                            onDone(result...);
                        }
                    },
                    .onError = fail,
                });
            }
            catch (...)
            {
                if (lifetime.mounted())
                {
                    fail(std::current_exception());
                }
            }
        });
}

// ---- Application and Window inline implementation ----
namespace
{
void validateWindowSize(int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        throw std::invalid_argument("Application window size must be positive.");
    }
}

inline bool registerMaterialSymbolFontPath(
    FontRegistry& fonts,
    const std::string& path)
{
    if (path.empty())
    {
        return false;
    }
    return fonts.registerFontFile(path);
}

inline bool hasMaterialSymbolFamily(FontRegistry& fonts)
{
    return fonts.hasFamily("Material Symbols Outlined") ||
        fonts.hasFamily("Material Symbols Rounded") ||
        fonts.hasFamily("Material Symbols Sharp");
}

[[nodiscard]] float clampPopoverCoordinate(
    float value,
    float panelExtent,
    float minimum,
    float maximum) noexcept
{
    const float maxValue = larger(minimum, maximum - panelExtent);
    if (value < minimum)
    {
        return minimum;
    }
    if (value > maxValue)
    {
        return maxValue;
    }
    return value;
}

[[nodiscard]] float resolvedPopoverWidth(const PopoverOptions& options) noexcept
{
    return larger(1.0f, options.width.value_or(options.anchor.width));
}

[[nodiscard]] float resolvedPopoverHeight(
    const PopoverOptions& options) noexcept
{
    const std::optional<float> resolvedHeight = options.height.has_value()
        ? options.height
        : options.estimatedHeight;
    return resolvedHeight.has_value()
        ? larger(1.0f, *resolvedHeight)
        : 0.0f;
}

[[nodiscard]] bool popoverStartsAtBottom(
    PopoverPlacement placement) noexcept
{
    return placement == PopoverPlacement::BottomStart ||
        placement == PopoverPlacement::BottomEnd;
}

[[nodiscard]] bool popoverAlignsToEnd(
    PopoverPlacement placement) noexcept
{
    return placement == PopoverPlacement::BottomEnd ||
        placement == PopoverPlacement::TopEnd;
}

[[nodiscard]] float resolvedPopoverLeft(
    const PopoverOptions& options,
    const Size& windowSize,
    float panelWidth) noexcept
{
    const float rawLeft = popoverAlignsToEnd(options.placement)
        ? options.anchor.x + options.anchor.width - panelWidth
        : options.anchor.x;
    return clampPopoverCoordinate(
        rawLeft,
        panelWidth,
        options.screenPadding.left,
        windowSize.width - options.screenPadding.right);
}

[[nodiscard]] float resolvedPopoverTop(
    const PopoverOptions& options,
    const Size& windowSize,
    float panelHeight) noexcept
{
    const float below = options.anchor.y + options.anchor.height + options.gap;
    const float above = options.anchor.y - options.gap - panelHeight;
    const bool wantsBottom = popoverStartsAtBottom(options.placement);
    const float bottomLimit = windowSize.height - options.screenPadding.bottom;
    float rawTop = wantsBottom ? below : above;

    if (panelHeight > 0.0f)
    {
        if (wantsBottom &&
            rawTop + panelHeight > bottomLimit &&
            above >= options.screenPadding.top)
        {
            rawTop = above;
        }
        else if (!wantsBottom &&
            rawTop < options.screenPadding.top &&
            below + panelHeight <= bottomLimit)
        {
            rawTop = below;
        }
    }

    return clampPopoverCoordinate(
        rawTop,
        panelHeight,
        options.screenPadding.top,
        bottomLimit);
}
}

inline void detail::UiDispatchState::post(VoidCallback callback)
{
    if (!callback)
    {
        return;
    }

    std::lock_guard lock(m_mutex);
    if (m_accepting)
    {
        m_callbacks.push_back(std::move(callback));
        if (!m_wakePending && m_wakeWindow != nullptr)
        {
            m_wakePending = m_wakeWindow->tryWakeUiThread();
        }
    }
}

inline void detail::UiDispatchState::setWakeWindow(Window* window) noexcept
{
    std::lock_guard lock(m_mutex);
    if (m_accepting)
    {
        m_wakeWindow = window;
        m_wakePending = m_wakeWindow != nullptr && m_wakeWindow->tryWakeUiThread();
    }
}

inline std::vector<VoidCallback> detail::UiDispatchState::takeCallbacks()
{
    std::vector<VoidCallback> callbacks;
    std::lock_guard lock(m_mutex);
    m_wakePending = false;
    callbacks.swap(m_callbacks);
    return callbacks;
}

inline bool detail::UiDispatchState::accepting() const noexcept
{
    std::lock_guard lock(m_mutex);
    return m_accepting;
}

inline void detail::UiDispatchState::stop() noexcept
{
    std::vector<VoidCallback> discarded;
    {
        std::lock_guard lock(m_mutex);
        m_accepting = false;
        m_wakeWindow = nullptr;
        m_wakePending = false;
        discarded.swap(m_callbacks);
    }
}

inline std::mutex Application::s_currentMutex;
inline Application* Application::s_current = nullptr;

inline std::weak_ptr<detail::UiDispatchState> detail::currentUiDispatch() noexcept
{
    std::lock_guard lock(Application::s_currentMutex);
    if (Application::s_current == nullptr)
    {
        return {};
    }
    return Application::s_current->m_uiDispatch.load();
}

inline Application::Application()
    : Application("Weft Demo", 1000, 700)
{
}

inline Application::Application(std::string title, int width, int height)
    : Application(std::move(title), width, height, nullptr)
{
}

inline Application::Application(
    std::string title,
    int width,
    int height,
    std::unique_ptr<RenderBackend> renderBackend)
    : Application(
          std::move(title),
          width,
          height,
          std::move(renderBackend),
          createDefaultPlatformApplication)
{
}

inline Application::Application(
    std::string title,
    int width,
    int height,
    std::unique_ptr<RenderBackend> renderBackend,
    std::function<std::unique_ptr<PlatformApplication>()> createPlatformApplication)
    : m_renderBackend(std::move(renderBackend)),
      m_windowTitle(std::move(title)),
      m_windowWidth(width),
      m_windowHeight(height)
{
    std::lock_guard lock(s_currentMutex);
    if (s_current != nullptr)
    {
        throw std::logic_error("Only one Application can exist at a time.");
    }
    validateWindowSize(m_windowWidth, m_windowHeight);

    m_platformApplication = createPlatformApplication();
    if (m_platformApplication == nullptr)
    {
        throw std::logic_error("Default platform application factory returned null.");
    }

    if (m_renderBackend == nullptr)
    {
        m_renderBackend = createDefaultRenderBackend();
    }
    if (m_renderBackend == nullptr)
    {
        throw std::logic_error("Default render backend factory returned null.");
    }

    s_current = this;
}

inline Application::~Application()
{
    m_uiDispatch.load()->stop();
    for (const std::shared_ptr<Window>& window : m_windows)
    {
        if (window != nullptr)
        {
            window->m_trackedByApplication = false;
            window->m_application = nullptr;
            window->m_uiDispatch.store(nullptr);
            window->close();
            window->clearContent();
        }
    }
    m_windows.clear();
    m_retiredWindows.clear();
    m_platformApplication.reset();

    std::lock_guard lock(s_currentMutex);
    s_current = nullptr;
}

inline Application* Application::current() noexcept
{
    std::lock_guard lock(s_currentMutex);
    return s_current;
}

inline std::shared_ptr<Window> Application::createWindow()
{
    return createWindow({
        .title = m_windowTitle,
        .width = m_windowWidth,
        .height = m_windowHeight,
        .state = m_windowState,
    });
}

inline std::shared_ptr<Window> Application::createWindow(
    WindowOptions options)
{
    if (options.title.empty())
    {
        options.title = m_windowTitle;
    }
    validateWindowSize(options.width, options.height);
    auto window = m_platformApplication->createWindow(*this, options);
    if (window == nullptr)
    {
        throw std::logic_error("Platform application returned a null Window.");
    }
    window->m_trackedByApplication = true;
    m_windows.push_back(window);
    if (m_windows.size() == 1)
    {
        m_uiDispatch.load()->setWakeWindow(window.get());
    }

    return window;
}

inline std::vector<std::shared_ptr<Window>> Application::windows() const
{
    return m_windows;
}

inline void Application::post(VoidCallback callback)
{
    m_uiDispatch.load()->post(std::move(callback));
}

inline void Application::dispatchPostedCallbacks()
{
    std::erase_if(m_retiredWindows, [](const auto& window) {
        return window->m_nativeDispatchDepth == 0 && window->m_renderSurface == nullptr;
    });
    const auto dispatch = m_uiDispatch.load();
    for (VoidCallback& callback : dispatch->takeCallbacks())
    {
        if (!dispatch->accepting())
        {
            break;
        }

        invokeUserCallback("Application.post", callback);
    }
}

inline int Application::run(WidgetObject rootWidget)
{
    return run(nullptr, std::move(rootWidget));
}

inline int Application::run(Widget* rootWidget)
{
    return run(rootWidget, {});
}

inline int Application::run(Widget* borrowedRoot, WidgetObject ownedRoot)
{
    if (borrowedRoot == nullptr && !ownedRoot)
    {
        throw std::invalid_argument("Application::run requires a Widget.");
    }

    if (auto exitCode = std::exchange(m_pendingExitCode, std::nullopt))
    {
        return *exitCode;
    }

    if (!m_uiDispatch.load()->accepting())
    {
        auto dispatch = std::make_shared<detail::UiDispatchState>();
        m_uiDispatch.store(dispatch);
        for (const auto& window : m_windows)
        {
            window->m_uiDispatch.store(dispatch);
        }
        if (!m_windows.empty())
        {
            dispatch->setWakeWindow(m_windows.front().get());
        }
    }

    std::shared_ptr<Window> mainWindow;
    if (m_windows.empty())
    {
        mainWindow = createWindow();
    }
    else
    {
        mainWindow = m_windows.front();
    }

    bool initialized = false;
    const auto finishRun = [&]() noexcept {
        m_running = false;
        m_uiDispatch.load()->stop();
        if (initialized)
        {
            onUninit();
        }
        m_pendingExitCode.reset();
        mainWindow->clearContent();
        m_retiredWindows.clear();
    };

    int exitCode = -1;
    try
    {
        if (ownedRoot)
        {
            mainWindow->setContent(std::move(ownedRoot));
        }
        else
        {
            mainWindow->setContent(borrowedRoot);
        }
        initialized = onInit();
        if (initialized)
        {
            // Native show/paint can call application code that closes a window.
            const auto windowsToShow = m_windows;
            for (const auto& window : windowsToShow)
            {
                if (m_pendingExitCode)
                {
                    break;
                }
                window->show();
            }
            exitCode = 0;
            if (m_pendingExitCode)
            {
                exitCode = *m_pendingExitCode;
            }
            else if (!m_windows.empty())
            {
                m_running = true;
                exitCode = m_platformApplication->run();
            }
        }
    }
    catch (...)
    {
        finishRun();
        throw;
    }

    finishRun();
    return exitCode;
}

inline void Application::quit(int exitCode) noexcept
{
    m_uiDispatch.load()->stop();
    if (m_running)
    {
        m_platformApplication->quit(exitCode);
    }
    else
    {
        m_pendingExitCode = exitCode;
    }
}

inline void Application::setWindowState(WindowState state) noexcept
{
    m_windowState = state;
}

inline FontRegistry& Application::fonts()
{
    return m_renderBackend->fonts();
}

inline const FontRegistry& Application::fonts() const
{
    return m_renderBackend->fonts();
}

inline bool Application::useMaterialSymbols(std::string fontPath)
{
    return useMaterialSymbols(MaterialSymbolsOptions {
        .fontPaths = {
            std::move(fontPath),
        },
    });
}

inline bool Application::useMaterialSymbols(
    MaterialSymbolsOptions options)
{
    FontRegistry& registry = fonts();
    if (options.fontPaths.empty())
    {
        emitDiagnostic(
            DiagnosticLevel::Warning,
            "font",
            "useMaterialSymbols was called without font paths.");
        return false;
    }

    bool registered {};
    for (const std::string& fontPath : options.fontPaths)
    {
        registered = registerMaterialSymbolFontPath(registry, fontPath) ||
            registered;
    }
    const bool hasFamily = hasMaterialSymbolFamily(registry);
    if (registered && !hasFamily)
    {
        emitDiagnostic(
            DiagnosticLevel::Warning,
            "font",
            "Material Symbols font files were registered, but no "
            "Material Symbols family was found.");
    }
    return registered && hasFamily;
}

inline const std::string& Application::windowTitle() const noexcept
{
    return m_windowTitle;
}

inline int Application::windowWidth() const noexcept
{
    return m_windowWidth;
}

inline int Application::windowHeight() const noexcept
{
    return m_windowHeight;
}

inline WindowState Application::windowState() const noexcept
{
    return m_windowState;
}

inline void Application::onWindowDestroyed(Window* window) noexcept
{
    if (window == nullptr)
    {
        return;
    }

    for (std::size_t index = 0; index < m_windows.size(); ++index)
    {
        if (m_windows[index].get() == window)
        {
            m_retiredWindows.push_back(std::move(m_windows[index]));
            m_windows.erase(
                m_windows.begin() + static_cast<std::ptrdiff_t>(index));
            break;
        }
    }

    if (m_windows.empty())
    {
        if (m_running)
        {
            quit();
        }
        else
        {
            m_uiDispatch.load()->stop();
        }
    }
    else
    {
        m_uiDispatch.load()->setWakeWindow(m_windows.front().get());
    }
}

inline std::unique_ptr<RenderSurface> Application::createRenderSurface(
    NativeWindowHandle nativeWindow)
{
    return m_renderBackend->createSurface(nativeWindow);
}

inline Window::Window(Application* application)
    : m_application(application),
      m_uiDispatch(application == nullptr ? nullptr : application->m_uiDispatch.load())
{
}

inline Window::NativeDispatch::NativeDispatch(Window& window) noexcept
    : m_window(window), m_keepAlive(window.weak_from_this().lock())
{
    ++m_window.m_nativeDispatchDepth;
}

inline Window::NativeDispatch::~NativeDispatch()
{
    if (--m_window.m_nativeDispatchDepth == 0)
    {
        const bool releaseSurface = std::exchange(m_window.m_releaseSurfaceOnDispatchExit, false);
        if ((releaseSurface || m_window.m_renderSurface == nullptr) &&
            std::exchange(m_window.m_clearContentOnDispatchExit, false))
        {
            m_window.clearContent();
        }
        if (releaseSurface)
        {
            m_window.m_renderSurface.reset();
        }
    }
}

inline Window::ContentDispatch::ContentDispatch(Window& window, Kind kind) noexcept
    : m_window(window), m_keepAlive(window), m_kind(kind)
{
    ++m_window.m_contentDispatchDepth;
    if (m_kind == Kind::Input)
    {
        ++m_window.m_eventDispatchDepth;
    }
}

inline Window::ContentDispatch::~ContentDispatch() noexcept
{
    const auto reportFailure = [](const char* message) noexcept {
        try
        {
            emitDiagnostic(DiagnosticLevel::Error, "window", message);
        }
        catch (...)
        {
        }
    };

    if (m_kind == Kind::Input && --m_window.m_eventDispatchDepth == 0 && !m_window.m_destroyed)
    {
        try
        {
            m_window.flushPendingDialogCloses();
        }
        catch (...)
        {
            reportFailure("Could not close a pending dialog.");
        }
    }
    if (--m_window.m_contentDispatchDepth == 0 && m_window.m_pendingContent && !m_window.m_destroyed)
    {
        try
        {
            m_window.applyPendingContent();
        }
        catch (...)
        {
            reportFailure("Could not install pending window content.");
        }
    }
}

inline Window::~Window()
{
    m_destroyed = true;
    m_pendingContent.reset();
    clearContent();
}

inline void Window::clearContent() noexcept
{
    m_focusedElement = nullptr;
    m_focusVisible = false;
    m_cancelledImeSession = m_cancelledImeSession || m_imeElement != nullptr;
    m_imeElement = nullptr;

    // Unmount callbacks may ask the window to close overlays and messages.
    // Detach every tree before invoking those callbacks.
    auto root = std::move(m_rootElement);
    auto message = std::move(m_messageElement);
    std::vector<MessageEntry> messages;
    std::vector<OverlayEntry> overlays;
    messages.swap(m_messages);
    overlays.swap(m_overlays);
}

inline std::string Window::clipboardText() const
{
    return {};
}

inline bool Window::setClipboardText(const std::string&)
{
    return false;
}

inline void Window::setTextInputCursorRect(const Rect&)
{
}

inline void Window::dispatchPostedCallbacks()
{
    if (m_application != nullptr)
    {
        m_application->dispatchPostedCallbacks();
    }
}

inline void Window::post(VoidCallback callback)
{
    if (!callback)
    {
        return;
    }

    if (auto dispatch = m_uiDispatch.load())
    {
        dispatch->post([owner = weak_from_this(), origin = std::weak_ptr(dispatch),
                        callback = std::move(callback)] {
            const auto window = owner.lock();
            const auto queue = origin.lock();
            if (window && queue && window->m_uiDispatch.load() == queue)
            {
                const ContentDispatch contentDispatch(*window);
                callback();
            }
        });
    }
}

inline Element::WindowActions Window::windowActions(DialogHandle owner)
{
    return {
        [this] {
            beginMoveDrag();
        },
        [this] {
            minimize();
        },
        [this] {
            toggleMaximizeRestore();
        },
        [this] {
            close();
        },
        [this](DialogOptions options) {
            return showDialog(std::move(options));
        },
        [this](PopoverOptions options) {
            return showPopover(std::move(options));
        },
        [this](MessageOptions options) {
            return showMessage(std::move(options));
        },
        [this](DialogHandle handle, DialogResult result) {
            return closeDialog(handle, result);
        },
        [this](PopoverHandle handle, DialogResult result) {
            return closePopover(handle, result);
        },
        [this](MessageHandle handle) {
            return closeMessage(handle);
        },
        [this, owner](DialogResult result) {
            return owner != 0 ? closeDialog(owner, result) : closeDialog(result);
        },
        [this, owner](DialogResult result) {
            return owner != 0 ? closePopover(owner, result) : closePopover(result);
        },
        [this](Element* element, bool focusVisible) {
            requestFocus(element, focusVisible);
        },
        [this] {
            return focusedElement();
        },
        [this] {
            return m_focusVisible;
        },
        [this] {
            return clipboardText();
        },
        [this](const std::string& text) {
            return setClipboardText(text);
        },
        [this](const Rect& rect) {
            setTextInputCursorRect(rect);
        },
        [this](Element* element) {
            requestElementLayout(element);
        },
        [this](Element* element) {
            cancelElementLayout(element);
        },
        [this](Element* element) {
            requestElementFrame(element);
        },
        [this](Element* element) {
            cancelElementFrame(element);
        },
        [this](const void* key) {
            if (m_renderSurface != nullptr)
            {
                m_renderSurface->invalidateCachedLayer(key);
            }
        },
        [this](Element* owner) {
            cancelImeComposition(owner);
        },
        weak_from_this(),
    };
}

inline std::unique_ptr<Element> Window::createElement(Widget* widget)
{
    return std::make_unique<Element>(
        widget,
        [this](const DirtyRegion& region) {
            requestRepaint(region);
        },
        windowActions());
}

inline std::unique_ptr<Element> Window::createElement(WidgetPtr widget, DialogHandle owner)
{
    return std::make_unique<Element>(
        std::move(widget),
        [this](const DirtyRegion& region) {
            requestRepaint(region);
        },
        windowActions(owner));
}

inline WidgetPtr Window::buildDialogOverlay(
    DialogHandle handle,
    DialogOptions options)
{
    const Color barrierColor = options.barrierColor;
    const bool barrierDismissible = options.barrierDismissible;
    const EdgeInsets margin = options.margin;
    const Alignment alignment = options.alignment;

    WidgetList children;
    children.reserve(2);
    children.push_back(
        toWidgetPtr(
            Positioned({
                .left = 0.0f,
                .top = 0.0f,
                .right = 0.0f,
                .bottom = 0.0f,
                .child = ModalBarrier({
                    .color = barrierColor,
                    .dismissible = barrierDismissible,
                    .onDismiss = barrierDismissible
                        ? VoidCallback([this, handle] {
                              (void)closeDialog(
                                  handle,
                                  DialogResult::Dismiss);
                          })
                        : VoidCallback {},
                }),
            })));

    WidgetObject panel = Dialog(std::move(options));
    WidgetObject alignedPanel = Align(alignment, std::move(panel));
    children.push_back(
        toWidgetPtr(
            Positioned({
                .left = 0.0f,
                .top = 0.0f,
                .right = 0.0f,
                .bottom = 0.0f,
                .child = Padding(margin, std::move(alignedPanel)),
            })));

    return makeWidget<Stack>(
        StackOptions {
            .children = std::move(children),
        });
}

inline WidgetPtr Window::buildPopoverOverlay(
    PopoverHandle handle,
    PopoverOptions options)
{
    const float panelWidth = resolvedPopoverWidth(options);
    const float panelHeight = resolvedPopoverHeight(options);
    const float left = resolvedPopoverLeft(options, m_size, panelWidth);
    const float top = resolvedPopoverTop(options, m_size, panelHeight);
    const std::optional<float> height = options.height;
    const bool dismissOnOutsideTap = options.dismissOnOutsideTap;

    WidgetList children;
    children.reserve(dismissOnOutsideTap ? 2 : 1);
    if (dismissOnOutsideTap)
    {
        children.push_back(
            toWidgetPtr(
                Positioned({
                    .left = 0.0f,
                    .top = 0.0f,
                    .right = 0.0f,
                    .bottom = 0.0f,
                    .child = GestureDetector({
                        .onTap = [this, handle] {
                            (void)closePopover(
                                handle,
                                DialogResult::Dismiss);
                        },
                        .child = Container({
                            .color = Colors::transparent,
                        }),
                    }),
                })));
    }

    WidgetObject panel = Container({
        .width = panelWidth,
        .height = height,
        .decoration = options.decoration,
        .padding = options.padding,
        .child = std::move(options.child),
    });

    children.push_back(
        toWidgetPtr(
            Positioned({
                .left = left,
                .top = top,
                .width = panelWidth,
                .height = height,
                .child = std::move(panel),
            })));

    return makeWidget<Stack>(
        StackOptions {
            .children = std::move(children),
        });
}

inline WidgetPtr Window::buildMessageOverlay()
{
    if (m_messages.empty())
    {
        return nullptr;
    }

    MessageEntry& entry = m_messages.back();
    const float screenPadding = 18.0f;
    const float overlayWidth = smaller(
        resolvedSnackBarWidth(entry.options),
        larger(1.0f, shrink(m_size.width, screenPadding * 2.0f)));
    const float left = larger(
        screenPadding,
        (m_size.width - overlayWidth) * 0.5f);

    return makeWidget<Stack>(
        Positioned({
            .left = left,
            .bottom = 24.0f,
            .width = overlayWidth,
            .child = MessageToast(
                entry.handle,
                entry.options),
        }));
}

inline void Window::setContent(Widget* content)
{
    queueContent({.borrowed = content, .owned = {}});
}

inline void Window::setContent(WidgetObject content)
{
    queueContent({.owned = std::move(content).take()});
}

inline void Window::queueContent(ContentUpdate content)
{
    if (m_destroyed)
    {
        return;
    }

    if (content.borrowed != nullptr && m_pendingContent &&
        m_pendingContent->owned.get() == content.borrowed)
    {
        // Preserve ownership when the latest request points to the pending widget.
        content.owned = std::move(m_pendingContent->owned);
        content.borrowed = nullptr;
    }
    // Release a superseded widget only after the newer request is stored.
    (void)std::exchange(m_pendingContent, std::move(content));
    if (m_contentDispatchDepth == 0)
    {
        applyPendingContent();
    }
}

inline void Window::applyPendingContent()
{
    const ContentDispatch dispatch(*this);
    while (m_pendingContent)
    {
        auto request = std::exchange(m_pendingContent, std::nullopt);
        if (request->borrowed != nullptr && m_rootElement != nullptr &&
            m_rootElement->m_ownedWidget.get() == request->borrowed)
        {
            // The existing root owns this pointer and is already mounted.
            continue;
        }
        cancelImeComposition(m_imeElement);
        clearContent();
        if (m_destroyed)
        {
            return;
        }
        if (m_pendingContent)
        {
            // An unmount callback requested a newer replacement.
            continue;
        }
        if (request->owned)
        {
            m_rootElement = createElement(std::move(request->owned));
        }
        else if (request->borrowed != nullptr)
        {
            m_rootElement = createElement(request->borrowed);
        }
        invalidate();
    }
}

inline DialogHandle Window::showDialog(DialogOptions options)
{
    const ContentDispatch dispatch(*this);
    if (!options.child)
    {
        throw std::invalid_argument("Window::showDialog requires a child.");
    }

    const DialogHandle handle = m_nextDialogHandle++;
    if (m_nextDialogHandle == 0)
    {
        m_nextDialogHandle = 1;
    }

    OverlayEntry entry;
    entry.handle = handle;
    entry.closeOnEscape = options.closeOnEscape;
    entry.onClosed = std::move(options.onClosed);
    entry.onClosedWithResult = std::move(options.onClosedWithResult);
    entry.modal = true;
    entry.blocksPointerRoot = true;
    entry.element = createElement(
        buildDialogOverlay(
            handle,
            std::move(options)),
        handle);

    if (m_focusedElement != nullptr)
    {
        if (!m_focusedElement->m_focusLifetime)
        {
            m_focusedElement->m_focusLifetime = std::make_shared<const int>(0);
        }
        entry.previousFocus = {
            m_focusedElement,
            m_focusedElement->m_focusLifetime,
            m_focusVisible,
        };
    }

    m_overlays.push_back(std::move(entry));
    requestFocus(nullptr, false);
    if (m_focusedElement == nullptr)
    {
        (void)moveFocus(false);
    }
    invalidate();
    return handle;
}

inline DialogHandle Window::showDialog(WidgetObject child)
{
    DialogOptions options;
    options.child = std::move(child);
    return showDialog(std::move(options));
}

inline DialogHandle Window::showDialog(
    float width,
    WidgetObject child)
{
    DialogOptions options;
    options.width = width;
    options.child = std::move(child);
    return showDialog(std::move(options));
}

inline DialogHandle Window::showAlert(AlertDialogOptions options)
{
    return showDialog(AlertDialog(std::move(options)));
}

inline DialogHandle Window::showConfirm(ConfirmDialogOptions options)
{
    return showDialog(ConfirmDialog(std::move(options)));
}

inline DialogHandle Window::showConfirm(
    std::string title,
    std::string message,
    VoidCallback onConfirm,
    ConfirmDialogLabels labels)
{
    return showConfirm(::detail::makeConfirmDialogOptions(
        std::move(title), std::move(message), std::move(onConfirm), std::move(labels)));
}

inline DialogHandle Window::showPrompt(PromptDialogOptions options)
{
    return showDialog(PromptDialog(std::move(options)));
}

inline PopoverHandle Window::showPopover(PopoverOptions options)
{
    if (!options.child)
    {
        throw std::invalid_argument("Window::showPopover requires a child.");
    }

    const PopoverHandle handle = m_nextDialogHandle++;
    if (m_nextDialogHandle == 0)
    {
        m_nextDialogHandle = 1;
    }

    OverlayEntry entry;
    const float panelWidth = resolvedPopoverWidth(options);
    const float panelHeight = resolvedPopoverHeight(options);
    if (options.dismissOnOutsideTap)
    {
        entry.blocksPointerRoot = true;
    }
    else if (panelHeight > 0.0f)
    {
        entry.pointerBlockRect = {
            resolvedPopoverLeft(options, m_size, panelWidth),
            resolvedPopoverTop(options, m_size, panelHeight),
            panelWidth,
            panelHeight,
        };
    }
    entry.handle = handle;
    entry.closeOnEscape = options.closeOnEscape;
    entry.onClosed = std::move(options.onClosed);
    entry.onClosedWithResult = std::move(options.onClosedWithResult);
    entry.element = createElement(
        buildPopoverOverlay(
            handle,
            std::move(options)),
        handle);

    m_overlays.push_back(std::move(entry));
    invalidate();
    return handle;
}

inline MessageHandle Window::showMessage(MessageOptions options)
{
    const MessageHandle handle = m_nextDialogHandle++;
    if (m_nextDialogHandle == 0)
    {
        m_nextDialogHandle = 1;
    }

    m_messages.clear();
    m_messages.push_back({
        handle,
        std::move(options),
    });
    rebuildMessageOverlay();
    invalidate();
    return handle;
}

inline bool Window::closeDialog(DialogHandle handle)
{
    return closeDialog(handle, DialogResult::Close);
}

inline bool Window::closeDialog(
    DialogHandle handle,
    DialogResult result)
{
    for (std::size_t index = 0; index < m_overlays.size(); ++index)
    {
        if (m_overlays[index].handle != handle)
        {
            continue;
        }

        if (m_eventDispatchDepth > 0)
        {
            m_overlays[index].pendingClose = true;
            m_overlays[index].pendingCloseResult = result;
            invalidate();
            return true;
        }

        return closeDialogImmediately(handle, result);
    }

    return false;
}

inline bool Window::closeDialog()
{
    return closeDialog(DialogResult::Close);
}

inline bool Window::closeDialog(DialogResult result)
{
    for (std::size_t index = m_overlays.size(); index > 0; --index)
    {
        const OverlayEntry& overlay = m_overlays[index - 1];
        if (!overlay.pendingClose)
        {
            return closeDialog(overlay.handle, result);
        }
    }

    return false;
}

inline bool Window::closePopover(PopoverHandle handle)
{
    return closePopover(handle, DialogResult::Close);
}

inline bool Window::closePopover(
    PopoverHandle handle,
    DialogResult result)
{
    return closeDialog(handle, result);
}

inline bool Window::closePopover()
{
    return closePopover(DialogResult::Close);
}

inline bool Window::closePopover(DialogResult result)
{
    return closeDialog(result);
}

inline bool Window::closeMessage(MessageHandle handle)
{
    for (std::size_t index = 0; index < m_messages.size(); ++index)
    {
        if (m_messages[index].handle != handle)
        {
            continue;
        }

        VoidCallback onClosed = std::move(m_messages[index].options.onClosed);
        m_messages.erase(
            m_messages.begin() + static_cast<std::ptrdiff_t>(index));
        rebuildMessageOverlay();
        invalidate();
        invokeUserCallback("Message.onClosed", onClosed);
        return true;
    }
    return false;
}

inline void Window::rebuildMessageOverlay()
{
    m_messageElement = m_messages.empty()
        ? nullptr
        : createElement(buildMessageOverlay());
}

inline bool Window::closeDialogOnEscape()
{
    for (std::size_t index = m_overlays.size(); index > 0; --index)
    {
        const OverlayEntry& overlay = m_overlays[index - 1];
        if (!overlay.pendingClose && overlay.closeOnEscape)
        {
            return closeDialog(overlay.handle, DialogResult::Escape);
        }
        if (overlay.modal)
        {
            return false;
        }
    }

    return false;
}

inline bool Window::closeDialogImmediately(
    DialogHandle handle,
    DialogResult result)
{
    const ContentDispatch dispatch(*this);
    for (std::size_t index = 0; index < m_overlays.size(); ++index)
    {
        if (m_overlays[index].handle != handle)
        {
            continue;
        }

        Element* scope = m_overlays[index].element.get();
        bool restoreFocus = m_overlays[index].modal;
        if (restoreFocus)
        {
            for (std::size_t next = index + 1; next < m_overlays.size(); ++next)
            {
                OverlayEntry& overlay = m_overlays[next];
                if (overlay.modal)
                {
                    restoreFocus = false;
                    if (isInFocusScope(overlay.previousFocus.get(), scope))
                    {
                        overlay.previousFocus = m_overlays[index].previousFocus;
                    }
                }
            }
        }
        OverlayEntry closing = std::move(m_overlays[index]);
        m_overlays.erase(m_overlays.begin() + static_cast<std::ptrdiff_t>(index));
        if (restoreFocus || isInFocusScope(m_focusedElement, scope))
        {
            requestFocus(nullptr, false);
        }
        if (restoreFocus && m_focusedElement == nullptr)
        {
            if (Element* previous = closing.previousFocus.get();
                previous != nullptr && previous->focusable() && canFocus(previous))
            {
                requestFocus(previous, closing.previousFocus.visible);
            }
            else if (std::any_of(m_overlays.begin(), m_overlays.end(), [](const OverlayEntry& overlay) {
                         return overlay.modal && !overlay.pendingClose;
                     }))
            {
                (void)moveFocus(false);
            }
        }
        invalidate();
        invokeUserCallback("Dialog.onClosed", closing.onClosed);
        invokeUserCallback(
            "Dialog.onClosedWithResult",
            closing.onClosedWithResult,
            result);
        return true;
    }

    return false;
}

inline void Window::flushPendingDialogCloses()
{
    for (std::size_t index = 0; index < m_overlays.size();)
    {
        if (!m_overlays[index].pendingClose)
        {
            ++index;
            continue;
        }

        const DialogHandle handle = m_overlays[index].handle;
        const DialogResult result = m_overlays[index].pendingCloseResult;
        (void)closeDialogImmediately(handle, result);
    }
}

inline Application* Window::application() const noexcept
{
    return m_application;
}

inline void Window::createRenderSurface(NativeWindowHandle nativeWindow)
{
    if (m_application == nullptr)
    {
        throw std::logic_error("Window has no Application.");
    }

    m_renderSurface = m_application->createRenderSurface(nativeWindow);
    if (m_renderSurface == nullptr)
    {
        throw std::logic_error("Render backend returned a null surface.");
    }
}

inline void Window::paint(const DirtyRegion& dirtyRegion)
{
    const ContentDispatch contentDispatch(*this);
    if (m_renderSurface == nullptr)
    {
        return;
    }

    RenderSurface& surface = *m_renderSurface;
    DirtyRegion effectiveDirtyRegion = dirtyRegion;
    if (effectiveDirtyRegion.empty() || surface.needsFullRepaint())
    {
        effectiveDirtyRegion.clear();
        effectiveDirtyRegion.add(
            { 0.0f, 0.0f, m_size.width, m_size.height });
    }

    Canvas& canvas = surface.beginFrame(effectiveDirtyRegion);
    if (!surface.frameReady())
    {
        surface.endFrame();
        return;
    }

    try
    {
        for (const Rect& dirtyRect : effectiveDirtyRegion.rects())
        {
            canvas.fillRect(dirtyRect, { { 248, 249, 252, 255 } });
        }

        if (m_rootElement != nullptr)
        {
            m_rootElement->layout(BoxConstraints::loose(m_size), canvas);
        }

        for (OverlayEntry& overlay : m_overlays)
        {
            if (overlay.element != nullptr)
            {
                overlay.element->layout(BoxConstraints::loose(m_size), canvas);
            }
        }

        if (m_messageElement != nullptr)
        {
            m_messageElement->layout(BoxConstraints::loose(m_size), canvas);
        }

        flushPendingLayouts(canvas);

        if (m_rootElement != nullptr)
        {
            m_rootElement->paint(canvas, effectiveDirtyRegion);
        }

        for (OverlayEntry& overlay : m_overlays)
        {
            if (overlay.element != nullptr)
            {
                overlay.element->paint(canvas, effectiveDirtyRegion);
            }
        }

        if (m_messageElement != nullptr)
        {
            m_messageElement->paint(canvas, effectiveDirtyRegion);
        }
    }
    catch (...)
    {
        surface.abortFrame();
        throw;
    }
    surface.endFrame();
    m_pendingDirtyRegion.clear();
}

inline unsigned Window::frameRetryDelayMilliseconds() const noexcept
{
    return m_renderSurface == nullptr ? 0 : m_renderSurface->frameRetryDelayMilliseconds();
}

inline void Window::resize(int width, int height)
{
    const float devicePixelRatio = m_renderSurface == nullptr
        ? 1.0f
        : m_renderSurface->getDevicePixelRatio();

    m_size = {
        static_cast<float>(width) / devicePixelRatio,
        static_cast<float>(height) / devicePixelRatio,
    };

    if (m_renderSurface != nullptr)
    {
        m_renderSurface->resize(width, height);
    }
}

inline bool Window::dispatchPointerEvent(const PointerEvent& event)
{
    const ContentDispatch dispatch(*this, ContentDispatch::Kind::Input);
    Element* focusedBeforeDown = nullptr;
    bool clearFocusAfterDispatch {};
    if (event.type == PointerEventType::Down &&
        m_focusedElement != nullptr)
    {
        focusedBeforeDown = m_focusedElement;
        clearFocusAfterDispatch = true;
        if (const std::optional<Rect> bounds =
                focusedBeforeDown->boundsInWindow())
        {
            clearFocusAfterDispatch = !pointInRect(*bounds, event.position);
        }
    }

    bool handled {};
    bool overlayBlocksRoot {};

    const auto overlayBlocksPointer = [this, &event](
        const OverlayEntry& overlay) noexcept {
        if (overlay.blocksPointerRoot)
        {
            return true;
        }
        return overlay.pointerBlockRect.has_value() &&
            pointInRect(*overlay.pointerBlockRect, event.position);
    };

    if (m_messageElement != nullptr &&
        m_messageElement->dispatchPointerEvent(event))
    {
        handled = true;
    }

    for (std::size_t index = m_overlays.size(); index > 0; --index)
    {
        if (handled)
        {
            break;
        }

        Element* overlay = m_overlays[index - 1].element.get();
        if (overlay != nullptr &&
            overlay->dispatchPointerEvent(event))
        {
            handled = true;
            overlayBlocksRoot = true;
            break;
        }

        if (overlayBlocksPointer(m_overlays[index - 1]))
        {
            overlayBlocksRoot = true;
            break;
        }
    }

    if (overlayBlocksRoot && m_rootElement != nullptr)
    {
        m_rootElement->clearHover(event);
    }

    if (!handled && !overlayBlocksRoot && m_rootElement != nullptr)
    {
        handled = m_rootElement->dispatchPointerEvent(event);
    }

    if (clearFocusAfterDispatch &&
        m_focusedElement == focusedBeforeDown)
    {
        requestFocus(nullptr, false);
    }

    return handled || overlayBlocksRoot;
}

inline bool Window::dispatchKeyEvent(const KeyEvent& event)
{
    const ContentDispatch dispatch(*this, ContentDispatch::Kind::Input);
    return event.type == KeyEventType::Down
        ? dispatchKeyDown(event)
        : dispatchTextInput(event);
}

inline bool Window::dispatchKeyDown(const KeyEvent& event)
{
    if (event.key == KeyCode::Tab)
    {
        return moveFocus(event.shift);
    }

    const auto dispatchFromFocus = [this, &event](const Element* scope) {
        if (!isInFocusScope(m_focusedElement, scope))
        {
            return false;
        }
        for (Element* element = m_focusedElement; element != nullptr; element = element->m_parent)
        {
            if (element->widget()->handleKeyEvent(event))
            {
                return true;
            }
        }
        return false;
    };

    const bool escape = event.key == KeyCode::Escape;
    const bool popupNavigation = !event.control &&
        (escape || event.key == KeyCode::Enter || event.key == KeyCode::Space ||
            event.key == KeyCode::Up || event.key == KeyCode::Down ||
            event.key == KeyCode::Home || event.key == KeyCode::End);
    for (std::size_t index = m_overlays.size(); index > 0; --index)
    {
        const OverlayEntry& overlay = m_overlays[index - 1];
        Element* scope = overlay.element.get();
        const DialogHandle handle = overlay.handle;
        const bool dismissOnEscape = overlay.closeOnEscape;
        if (overlay.pendingClose || scope == nullptr)
        {
            if (overlay.modal)
            {
                return true;
            }
            continue;
        }

        if (overlay.modal)
        {
            if (escape)
            {
                if (dismissOnEscape && !scope->dispatchKeyEventToTree(event, true))
                {
                    (void)closeDialog(handle, DialogResult::Escape);
                }
            }
            else if (!dispatchFromFocus(scope) &&
                     m_focusedElement == nullptr && event.key == KeyCode::Enter)
            {
                (void)scope->dispatchKeyEventToTree(event, true);
            }
            return true;
        }

        if (isInFocusScope(m_focusedElement, scope))
        {
            if (dispatchFromFocus(scope))
            {
                return true;
            }
        }
        else if (popupNavigation && (overlay.blocksPointerRoot || dismissOnEscape) &&
                 scope->dispatchKeyEvent(event))
        {
            return true;
        }
        if (escape && dismissOnEscape)
        {
            return closePopover(handle, DialogResult::Escape);
        }
    }

    return m_focusedElement != nullptr && canFocus(m_focusedElement) &&
        m_focusedElement->widget()->handleKeyEvent(event);
}

inline bool Window::dispatchTextInput(const KeyEvent& event)
{
    if (event.type == KeyEventType::ImeStart)
    {
        m_imeElement = m_focusedElement;
        m_cancelledImeSession = m_imeElement == nullptr;
    }
    else if (event.type != KeyEventType::Character)
    {
        if (m_cancelledImeSession)
        {
            if (event.type == KeyEventType::ImeEnd)
            {
                m_cancelledImeSession = false;
            }
            return true;
        }
        if (event.type == KeyEventType::ImeEnd)
        {
            m_imeElement = nullptr;
        }
        else
        {
            m_imeElement = m_focusedElement;
            m_cancelledImeSession = m_imeElement == nullptr;
        }
    }

    if (m_cancelledImeSession && event.type != KeyEventType::Character)
    {
        return true;
    }

    return m_focusedElement != nullptr && canFocus(m_focusedElement) &&
        m_focusedElement->widget()->handleKeyEvent(event);
}

inline void Window::cancelImeComposition(Element* owner) noexcept
{
    if (owner != nullptr && m_imeElement == owner)
    {
        // The native IME can deliver composition messages during cancellation.
        m_imeElement = nullptr;
        m_cancelledImeSession = true;
        cancelNativeImeComposition();
    }
}

inline bool Window::moveFocus(bool reverse)
{
    std::vector<Element*> focusableElements;
    bool modal {};
    for (std::size_t index = m_overlays.size(); index > 0; --index)
    {
        const OverlayEntry& overlay = m_overlays[index - 1];
        modal = overlay.modal;
        if (!overlay.pendingClose && overlay.element != nullptr)
        {
            overlay.element->collectFocusableElements(focusableElements);
        }
        if (modal || !focusableElements.empty())
        {
            break;
        }
    }
    if (!modal && focusableElements.empty() && m_rootElement != nullptr)
    {
        m_rootElement->collectFocusableElements(focusableElements);
    }

    if (focusableElements.empty())
    {
        return modal;
    }

    std::size_t nextIndex = reverse
        ? focusableElements.size() - 1
        : 0;
    for (std::size_t index = 0;
         index < focusableElements.size();
         ++index)
    {
        if (focusableElements[index] != m_focusedElement)
        {
            continue;
        }

        nextIndex = reverse
            ? (index == 0 ? focusableElements.size() - 1 : index - 1)
            : (index + 1) % focusableElements.size();
        break;
    }

    requestFocus(focusableElements[nextIndex]);
    return true;
}

inline void Window::requestElementLayout(Element* element)
{
    if (element == nullptr)
    {
        return;
    }

    for (Element* pending : m_layoutElements)
    {
        if (pending == element)
        {
            return;
        }
    }
    for (Element* dispatching : m_dispatchingLayoutElements)
    {
        if (dispatching == element)
        {
            return;
        }
    }
    m_layoutElements.push_back(element);
}

inline void Window::cancelElementLayout(Element* element) noexcept
{
    if (element == nullptr)
    {
        return;
    }
    for (Element*& pending : m_layoutElements)
    {
        if (pending == element)
        {
            pending = nullptr;
        }
    }
    for (Element*& dispatching : m_dispatchingLayoutElements)
    {
        if (dispatching == element)
        {
            dispatching = nullptr;
        }
    }
}

inline void Window::flushPendingLayouts(Canvas& canvas)
{
    while (!m_dispatchingLayoutElements.empty() || !m_layoutElements.empty())
    {
        if (m_dispatchingLayoutElements.empty())
        {
            m_dispatchingLayoutElements.swap(m_layoutElements);
        }
        for (Element*& element : m_dispatchingLayoutElements)
        {
            if (element != nullptr)
            {
                element->layoutWithCachedConstraints(canvas);
                element = nullptr;
            }
        }
        m_dispatchingLayoutElements.clear();
    }
}

inline void Window::requestElementFrame(Element* element)
{
    if (element == nullptr)
    {
        return;
    }

    for (Element* requestedElement : m_frameElements)
    {
        if (requestedElement == element)
        {
            requestFrame();
            return;
        }
    }

    m_frameElements.push_back(element);
    requestFrame();
}

inline void Window::cancelElementFrame(Element* element) noexcept
{
    if (element == nullptr)
    {
        return;
    }

    for (std::size_t index = 0; index < m_frameElements.size();)
    {
        if (m_frameElements[index] == element)
        {
            m_frameElements.erase(
                m_frameElements.begin() +
                static_cast<std::ptrdiff_t>(index));
            continue;
        }
        ++index;
    }

    for (Element*& dispatchingElement : m_dispatchingFrameElements)
    {
        if (dispatchingElement == element)
        {
            dispatchingElement = nullptr;
        }
    }
}

inline void Window::dispatchFrame(double timestampSeconds)
{
    const ContentDispatch dispatch(*this);
    if (m_frameElements.empty())
    {
        return;
    }

    double deltaSeconds {};
    if (m_hasFrameTimestamp)
    {
        deltaSeconds = timestampSeconds - m_lastFrameTimestampSeconds;
        if (deltaSeconds < 0.0)
        {
            deltaSeconds = 0.0;
        }
    }
    m_lastFrameTimestampSeconds = timestampSeconds;
    m_hasFrameTimestamp = true;

    const FrameEvent event {
        timestampSeconds,
        deltaSeconds,
    };

    m_dispatchingFrameElements = std::move(m_frameElements);
    m_frameElements.clear();
    for (Element* element : m_dispatchingFrameElements)
    {
        if (element != nullptr)
        {
            (void)element->dispatchFrameEvent(event);
        }
    }
    m_dispatchingFrameElements.clear();
}

inline void Window::requestFocus(
    Element* element,
    bool focusVisible) noexcept
{
    if (element != nullptr && !canFocus(element))
    {
        return;
    }
    const bool nextFocusVisible = element != nullptr && focusVisible;
    if (m_focusedElement == element &&
        m_focusVisible == nextFocusVisible)
    {
        return;
    }

    Element* oldFocusedElement = m_focusedElement;
    const bool oldFocusVisible = m_focusVisible;
    const bool endComposition = oldFocusedElement != nullptr &&
        oldFocusedElement != element && m_imeElement == oldFocusedElement;
    m_focusedElement = element;
    m_focusVisible = nextFocusVisible;
    if (endComposition)
    {
        cancelImeComposition(oldFocusedElement);
    }

    if (oldFocusedElement != nullptr &&
        oldFocusedElement != m_focusedElement && !oldFocusedElement->m_destroying)
    {
        oldFocusedElement->markNeedsBuild();
    }
    if (m_focusedElement != nullptr)
    {
        m_focusedElement->markNeedsBuild();
        if (oldFocusedElement != m_focusedElement ||
            oldFocusVisible != m_focusVisible)
        {
            requestElementFrame(m_focusedElement);
        }
    }
    if (endComposition && !oldFocusedElement->m_destroying)
    {
        VoidCallback notify = [oldFocusedElement] {
            (void)oldFocusedElement->widget()->handleKeyEvent({.type = KeyEventType::ImeEnd, .text = {}});
        };
        invokeUserCallback("Window.endImeComposition", notify);
    }
}

inline Element* Window::focusedElement() const noexcept
{
    return m_focusedElement;
}

inline bool Window::isInFocusScope(const Element* element, const Element* scope) noexcept
{
    for (; element != nullptr; element = element->m_parent)
    {
        if (element == scope)
        {
            return true;
        }
    }
    return false;
}

inline bool Window::canFocus(const Element* element) const noexcept
{
    if (element->m_destroying)
    {
        return false;
    }
    for (std::size_t index = m_overlays.size(); index > 0; --index)
    {
        const OverlayEntry& overlay = m_overlays[index - 1];
        if (!overlay.pendingClose && isInFocusScope(element, overlay.element.get()))
        {
            return true;
        }
        if (overlay.modal)
        {
            return false;
        }
    }
    return isInFocusScope(element, m_rootElement.get()) ||
        isInFocusScope(element, m_messageElement.get());
}

inline void Window::requestRepaint(const DirtyRegion& region)
{
    if (region.empty())
    {
        invalidate();
        return;
    }

    for (const Rect& rect : region.rects())
    {
        m_pendingDirtyRegion.add(rect);
    }
    invalidateRegion(region);
}

inline void Window::invalidateRegion(const DirtyRegion& region) noexcept
{
    if (region.empty())
    {
        invalidate();
        return;
    }

    for (const Rect& rect : region.rects())
    {
        invalidateRect(rect);
    }
}

inline void Window::releaseRenderSurface() noexcept
{
    if (m_nativeDispatchDepth == 0)
    {
        m_renderSurface.reset();
    }
    else
    {
        m_releaseSurfaceOnDispatchExit = true;
    }
}

inline void Window::onDestroyed() noexcept
{
    m_destroyed = true;
    m_pendingContent.reset();
    m_uiDispatch.store(nullptr);
    if (m_trackedByApplication && m_application != nullptr)
    {
        Application* application = m_application;
        m_trackedByApplication = false;
        m_application = nullptr;
        application->onWindowDestroyed(this);
    }
    if (m_nativeDispatchDepth == 0)
    {
        clearContent();
    }
    else
    {
        m_clearContentOnDispatchExit = true;
    }
}
