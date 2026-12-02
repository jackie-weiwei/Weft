#pragma once

#include "../../weft.h"

#if !defined(UI_WINDOWS) && !defined(_WIN32)
#error "The Weft Win32 backend requires Windows."
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <imm.h>
#include <dwmapi.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <system_error>
#include <type_traits>

#pragma comment(lib, "imm32.lib")
#pragma comment(lib, "dwmapi.lib")

// ---- Platform\Win32\Win32Application.h ----




struct Win32IconOptions
{
    std::uint16_t resourceId {};
    std::uint16_t smallResourceId {};
};

class Win32Application final : public PlatformApplication
{
public:
    explicit Win32Application(Win32IconOptions icon = {});
    ~Win32Application() override;

    std::shared_ptr<Window> createWindow(
        Application& application,
        const WindowOptions& options) override;
    int run() override;
    void quit(int exitCode = 0) noexcept override;

    [[nodiscard]] HINSTANCE instanceHandle() const noexcept;

private:
    friend class Win32Window;

    void registerWindowClass();

    HINSTANCE m_instance {};
    Win32IconOptions m_icon {};
    ATOM m_windowClassAtom {};
};


// ---- Platform\Win32\Win32Window.h ----




class Application;
class Win32Application;

class Win32Window final : public Window
{
public:
    Win32Window(
        Application& application,
        Win32Application& platformApplication,
        const WindowOptions& options);
    ~Win32Window() override;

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

    static const wchar_t* className() noexcept;
    static LRESULT CALLBACK staticWindowProc(
        HWND window,
        UINT message,
        WPARAM wParam,
        LPARAM lParam);

private:
    struct IconDeleter
    {
        void operator()(HICON icon) const noexcept { DestroyIcon(icon); }
    };
    using OwnedIcon = std::unique_ptr<std::remove_pointer_t<HICON>, IconDeleter>;

    void create();
    void updateDwmFrame() noexcept;
    void updateWindowIcons() noexcept;
    void paint();
    void startRenderRetryTimer() noexcept;
    void stopRenderRetryTimer() noexcept;
    void resizeToClientSize();
    void stopFrameTimer() noexcept;
    void beginPendingMoveDrag() noexcept;
    void continuePendingMoveDrag() noexcept;
    void cancelPendingMoveDrag() noexcept;
    void startSystemMoveDrag() noexcept;
    void restoreFromMaximizedForMoveDrag() noexcept;
    [[nodiscard]] Point pointerPosition(LPARAM lParam) const noexcept;
    [[nodiscard]] Point currentPointerPosition() const noexcept;
    [[nodiscard]] Point wheelPointerPosition(LPARAM lParam) const noexcept;
    [[nodiscard]] bool cursorInsideClient() const noexcept;
    void startMouseLeaveTracking() noexcept;
    void stopMouseLeaveTracking() noexcept;
    [[nodiscard]] int logicalToPhysical(float value) const noexcept;
    [[nodiscard]] float physicalToLogical(int value) const noexcept;
    [[nodiscard]] RECT logicalToPhysicalRect(const Rect& rect) const noexcept;
    [[nodiscard]] Rect physicalToLogicalRect(const RECT& rect) const noexcept;
    void updateImeCursorRect() noexcept;
    void cancelNativeImeComposition() noexcept override;
    LRESULT hitTest(POINT screenPoint) const noexcept;
    void updateMaximizedBounds(MINMAXINFO& minMaxInfo) const noexcept;
    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void handleMessageException(UINT message, const char* description) noexcept;
    void wakeUiThread() noexcept override;
    bool tryWakeUiThread() noexcept override;

    Win32Application* m_platformApplication {};
    std::string m_title;
    int m_width {};
    int m_height {};
    WindowState m_initialState { WindowState::Normal };
    UINT m_dpi { USER_DEFAULT_SCREEN_DPI };
    HWND m_handle {};
    OwnedIcon m_largeIcon;
    OwnedIcon m_smallIcon;
    POINT m_moveDragStartScreenPoint {};
    bool m_moveDragPending {};
    Rect m_textInputCursorRect {};
    bool m_frameTimerActive {};
    bool m_renderRetryTimerActive {};
    bool m_painting {};
    bool m_repaintAfterPaint {};
    bool m_mouseLeaveTracking {};
};


inline std::unique_ptr<PlatformApplication> createDefaultPlatformApplication()
{
    return std::make_unique<Win32Application>();
}





namespace
{
[[noreturn]] void throwLastErrorWin32Application(const char* operation)
{
    throw std::system_error(
        static_cast<int>(GetLastError()),
        std::system_category(),
        operation);
}

inline void enableDpiAwareness() noexcept
{
    if (SetProcessDpiAwarenessContext(
            DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
    {
        return;
    }

    if (GetLastError() == ERROR_ACCESS_DENIED)
    {
        return;
    }

    SetProcessDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
}
}

inline Win32Application::Win32Application(Win32IconOptions icon)
    : m_instance(GetModuleHandleW(nullptr)), m_icon(icon)
{
    enableDpiAwareness();

    if (m_instance == nullptr)
    {
        throwLastErrorWin32Application("GetModuleHandleW");
    }

    registerWindowClass();
}

inline Win32Application::~Win32Application()
{
    if (m_windowClassAtom != 0)
    {
        UnregisterClassW(Win32Window::className(), m_instance);
    }
}

inline std::shared_ptr<Window> Win32Application::createWindow(
    Application& application,
    const WindowOptions& options)
{
    return std::make_shared<Win32Window>(application, *this, options);
}

inline int Win32Application::run()
{
    MSG message {};
    while (true)
    {
        const BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result == -1)
        {
            throwLastErrorWin32Application("GetMessageW");
        }

        if (result == 0)
        {
            return static_cast<int>(message.wParam);
        }

        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

inline void Win32Application::quit(int exitCode) noexcept
{
    PostQuitMessage(exitCode);
}

inline HINSTANCE Win32Application::instanceHandle() const noexcept
{
    return m_instance;
}

inline void Win32Application::registerWindowClass()
{
    WNDCLASSEXW windowClass {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    windowClass.lpfnWndProc = Win32Window::staticWindowProc;
    windowClass.hInstance = m_instance;
    windowClass.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    windowClass.lpszClassName = Win32Window::className();
    windowClass.hIconSm = windowClass.hIcon;

    m_windowClassAtom = RegisterClassExW(&windowClass);
    if (m_windowClassAtom == 0)
    {
        throwLastErrorWin32Application("RegisterClassExW");
    }
}







inline std::wstring win32Utf8ToWideString(const std::string& utf8)
{
    if (utf8.empty())
    {
        return {};
    }

    int wideLen = MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        nullptr,
        0
    );

    if (wideLen <= 0)
    {
        return {};
    }

    std::wstring wide;
    wide.resize(wideLen);

    MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        wide.data(),
        wideLen
    );

    return wide;
}

inline std::string win32WideStringToUtf8(const wchar_t* wide)
{
    if (wide == nullptr || *wide == L'\0')
    {
        return {};
    }

    const int wideLen = lstrlenW(wide);
    const int utf8Len = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide,
        wideLen,
        nullptr,
        0,
        nullptr,
        nullptr);
    if (utf8Len <= 0)
    {
        return {};
    }

    std::string utf8;
    utf8.resize(static_cast<std::size_t>(utf8Len));
    WideCharToMultiByte(
        CP_UTF8,
        0,
        wide,
        wideLen,
        utf8.data(),
        utf8Len,
        nullptr,
        nullptr);
    return utf8;
}

inline std::string win32WideRangeToUtf8(
    const wchar_t* wide,
    int wideLength)
{
    if (wide == nullptr || wideLength <= 0)
    {
        return {};
    }

    const int utf8Len = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide,
        wideLength,
        nullptr,
        0,
        nullptr,
        nullptr);
    if (utf8Len <= 0)
    {
        return {};
    }

    std::string utf8;
    utf8.resize(static_cast<std::size_t>(utf8Len));
    WideCharToMultiByte(
        CP_UTF8,
        0,
        wide,
        wideLength,
        utf8.data(),
        utf8Len,
        nullptr,
        nullptr);
    return utf8;
}

namespace
{
[[noreturn]] void throwLastErrorWin32Window(const char* operation)
{
    throw std::system_error(
        static_cast<int>(GetLastError()),
        std::system_category(),
        operation);
}

inline int showCommand(WindowState state) noexcept
{
    switch (state)
    {
    case WindowState::Maximized:
        return SW_MAXIMIZE;
    case WindowState::Minimized:
        return SW_MINIMIZE;
    case WindowState::Normal:
    default:
        return SW_SHOWNORMAL;
    }
}

inline constexpr UINT_PTR frameTimerId = 1;
inline constexpr UINT_PTR renderRetryTimerId = 2;
inline constexpr UINT frameTimerIntervalMilliseconds = 42;
inline constexpr UINT wmDeuiDispatch = WM_APP + 0x512;

inline double frameTimestampSeconds() noexcept
{
    return static_cast<double>(GetTickCount64()) / 1000.0;
}

UINT systemDpi() noexcept
{
    const UINT dpi = GetDpiForSystem();
    return dpi == 0 ? USER_DEFAULT_SCREEN_DPI : dpi;
}

inline KeyCode keyCodeFromVirtualKey(WPARAM virtualKey) noexcept
{
    switch (virtualKey)
    {
    case VK_BACK:
        return KeyCode::Backspace;
    case VK_DELETE:
        return KeyCode::Delete;
    case VK_LEFT:
        return KeyCode::Left;
    case VK_RIGHT:
        return KeyCode::Right;
    case VK_UP:
        return KeyCode::Up;
    case VK_DOWN:
        return KeyCode::Down;
    case VK_HOME:
        return KeyCode::Home;
    case VK_END:
        return KeyCode::End;
    case VK_RETURN:
        return KeyCode::Enter;
    case VK_ESCAPE:
        return KeyCode::Escape;
    case VK_TAB:
        return KeyCode::Tab;
    case VK_SPACE:
        return KeyCode::Space;
    case 'A':
        return KeyCode::A;
    case 'C':
        return KeyCode::C;
    case 'V':
        return KeyCode::V;
    case 'X':
        return KeyCode::X;
    default:
        return KeyCode::Unknown;
    }
}

inline bool virtualKeyDown(int virtualKey) noexcept
{
    return (GetKeyState(virtualKey) & 0x8000) != 0;
}

inline std::string imeCompositionString(HWND window, DWORD index)
{
    HIMC context = ImmGetContext(window);
    if (context == nullptr)
    {
        return {};
    }

    std::string result;
    const LONG byteLength = ImmGetCompositionStringW(
        context,
        index,
        nullptr,
        0);
    if (byteLength > 0)
    {
        std::wstring wide;
        wide.resize(static_cast<std::size_t>(byteLength) /
            sizeof(wchar_t));
        const LONG copied = ImmGetCompositionStringW(
            context,
            index,
            wide.data(),
            byteLength);
        if (copied > 0)
        {
            result = win32WideRangeToUtf8(
                wide.data(),
                static_cast<int>(copied / sizeof(wchar_t)));
        }
    }

    ImmReleaseContext(window, context);
    return result;
}

inline int resizeBorderThickness(HWND window) noexcept
{
    const UINT dpi = GetDpiForWindow(window);
    return GetSystemMetricsForDpi(SM_CXFRAME, dpi) +
        GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

inline int clampInt(int value, int minValue, int maxValue) noexcept
{
    if (maxValue < minValue)
    {
        return minValue;
    }
    if (value < minValue)
    {
        return minValue;
    }
    if (value > maxValue)
    {
        return maxValue;
    }
    return value;
}

inline bool getMonitorWorkRect(HMONITOR monitor, RECT& workRect) noexcept
{
    if (monitor == nullptr)
    {
        return false;
    }

    MONITORINFO monitorInfo {};
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (!GetMonitorInfo(monitor, &monitorInfo))
    {
        return false;
    }

    workRect = monitorInfo.rcWork;
    return true;
}

inline bool getMonitorWorkRect(HWND window, RECT& workRect) noexcept
{
    return getMonitorWorkRect(
        MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST),
        workRect);
}

inline RECT centeredRectInPrimaryWorkArea(int width, int height) noexcept
{
    RECT workRect {};
    if (!getMonitorWorkRect(
            MonitorFromPoint(POINT {}, MONITOR_DEFAULTTOPRIMARY),
            workRect))
    {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &workRect, 0);
    }

    const int workWidth = workRect.right - workRect.left;
    const int workHeight = workRect.bottom - workRect.top;
    const int left = clampInt(
        workRect.left + (workWidth - width) / 2,
        workRect.left,
        workRect.right - width);
    const int top = clampInt(
        workRect.top + (workHeight - height) / 2,
        workRect.top,
        workRect.bottom - height);

    return {
        left,
        top,
        left + width,
        top + height,
    };
}
}

inline Win32Window::Win32Window(
    Application& application,
    Win32Application& platformApplication,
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

inline Win32Window::~Win32Window()
{
    close();
}

inline void Win32Window::show()
{
    if (m_handle == nullptr)
    {
        return;
    }

    ShowWindow(m_handle, showCommand(m_initialState));
    UpdateWindow(m_handle);
}

inline void Win32Window::close() noexcept
{
    if (m_handle != nullptr)
    {
        stopFrameTimer();
        DestroyWindow(m_handle);
    }
}

inline void Win32Window::invalidate() noexcept
{
    if (m_handle != nullptr)
    {
        InvalidateRect(m_handle, nullptr, FALSE);
    }
}

inline void Win32Window::invalidateRect(const Rect& rect) noexcept
{
    if (m_handle == nullptr ||
        rect.width <= 0.0f ||
        rect.height <= 0.0f)
    {
        invalidate();
        return;
    }

    RECT nativeRect = logicalToPhysicalRect(rect);
    InvalidateRect(m_handle, &nativeRect, FALSE);
}

inline void Win32Window::requestFrame() noexcept
{
    if (m_handle == nullptr || m_frameTimerActive)
    {
        return;
    }

    if (SetTimer(
            m_handle,
            frameTimerId,
            frameTimerIntervalMilliseconds,
            nullptr) != 0)
    {
        m_frameTimerActive = true;
    }
}

inline void Win32Window::wakeUiThread() noexcept
{
    (void)tryWakeUiThread();
}

inline bool Win32Window::tryWakeUiThread() noexcept
{
    return m_handle != nullptr && PostMessageW(m_handle, wmDeuiDispatch, 0, 0);
}

inline void Win32Window::beginMoveDrag() noexcept
{
    if (m_handle == nullptr)
    {
        return;
    }

    beginPendingMoveDrag();
}

inline void Win32Window::minimize() noexcept
{
    if (m_handle != nullptr)
    {
        ShowWindow(m_handle, SW_MINIMIZE);
    }
}

inline void Win32Window::toggleMaximizeRestore() noexcept
{
    if (m_handle == nullptr)
    {
        return;
    }

    ShowWindow(
        m_handle,
        IsZoomed(m_handle) ? SW_RESTORE : SW_MAXIMIZE);
}

inline void Win32Window::setTitle(const std::string& title)
{
    if (m_handle == nullptr)
    {
        return;
    }

    const std::wstring wideTitle = win32Utf8ToWideString(title);
    if (!SetWindowTextW(m_handle, wideTitle.c_str()))
    {
        throwLastErrorWin32Window("SetWindowTextW");
    }
}

inline std::string Win32Window::clipboardText() const
{
    if (m_handle == nullptr || !OpenClipboard(m_handle))
    {
        return {};
    }

    std::string result;
    const HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data != nullptr)
    {
        const auto* text = static_cast<const wchar_t*>(GlobalLock(data));
        if (text != nullptr)
        {
            result = win32WideStringToUtf8(text);
            GlobalUnlock(data);
        }
    }

    CloseClipboard();
    return result;
}

inline bool Win32Window::setClipboardText(const std::string& text)
{
    if (m_handle == nullptr || !OpenClipboard(m_handle))
    {
        return false;
    }

    bool success {};
    if (EmptyClipboard())
    {
        const std::wstring wideText = win32Utf8ToWideString(text);
        const std::size_t byteSize =
            (wideText.size() + 1U) * sizeof(wchar_t);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, byteSize);
        if (memory != nullptr)
        {
            void* locked = GlobalLock(memory);
            if (locked != nullptr)
            {
                std::memcpy(locked, wideText.c_str(), byteSize);
                GlobalUnlock(memory);

                if (SetClipboardData(CF_UNICODETEXT, memory) != nullptr)
                {
                    success = true;
                    memory = nullptr;
                }
            }

            if (memory != nullptr)
            {
                GlobalFree(memory);
            }
        }
    }

    CloseClipboard();
    return success;
}

inline void Win32Window::setTextInputCursorRect(const Rect& rect)
{
    m_textInputCursorRect = rect;
    updateImeCursorRect();
}

inline void Win32Window::cancelNativeImeComposition() noexcept
{
    const HWND window = m_handle;
    if (window != nullptr)
    {
        if (HIMC context = ImmGetContext(window))
        {
            ImmNotifyIME(context, NI_COMPOSITIONSTR, CPS_CANCEL, 0);
            ImmReleaseContext(window, context);
        }
    }
}

inline const wchar_t* Win32Window::className() noexcept
{
    return L"DeUI.Window";
}

inline LRESULT CALLBACK Win32Window::staticWindowProc(
    HWND window,
    UINT message,
    WPARAM wParam,
    LPARAM lParam)
{
    Win32Window* instance = reinterpret_cast<Win32Window*>(
        GetWindowLongPtr(window, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        instance = static_cast<Win32Window*>(create->lpCreateParams);
        instance->m_handle = window;
        SetWindowLongPtr(
            window,
            GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(instance));
    }

    if (instance != nullptr)
    {
        NativeDispatch dispatch(*instance);
        try
        {
            return instance->handleMessage(message, wParam, lParam);
        }
        catch (const std::exception& error)
        {
            instance->handleMessageException(message, error.what());
        }
        catch (...)
        {
            instance->handleMessageException(message, "Unknown C++ exception.");
        }
        return message == WM_CREATE ? -1 : 0;
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

inline void Win32Window::create()
{
    constexpr DWORD windowStyle = WS_OVERLAPPEDWINDOW & ~WS_CAPTION;

    const std::wstring title = win32Utf8ToWideString(m_title);
    m_dpi = systemDpi();
    const int windowWidth = logicalToPhysical(static_cast<float>(m_width));
    const int windowHeight = logicalToPhysical(static_cast<float>(m_height));
    const RECT windowRect =
        centeredRectInPrimaryWorkArea(windowWidth, windowHeight);

    m_handle = CreateWindowExW(
        0,
        className(),
        title.c_str(),
        windowStyle,
        windowRect.left,
        windowRect.top,
        windowWidth,
        windowHeight,
        nullptr,
        nullptr,
        m_platformApplication->instanceHandle(),
        this);

    if (m_handle == nullptr)
    {
        throwLastErrorWin32Window("CreateWindowExW");
    }
    m_dpi = GetDpiForWindow(m_handle);
    if (m_dpi == 0)
    {
        m_dpi = systemDpi();
    }

    updateDwmFrame();

    try
    {
        SetWindowPos(
            m_handle,
            nullptr,
            0,
            0,
            0,
            0,
            SWP_FRAMECHANGED |
                SWP_NOMOVE |
                SWP_NOSIZE |
                SWP_NOZORDER |
                SWP_NOOWNERZORDER |
                SWP_NOACTIVATE);
        createRenderSurface(m_handle);
        resizeToClientSize();
        updateWindowIcons();
    }
    catch (...)
    {
        close();
        throw;
    }
}

inline void Win32Window::updateDwmFrame() noexcept
{
    // Keep the frame composition needed for the native shadow while using
    // the entire window as the client area for custom chrome.
    const MARGINS margins { 0, 0, 0, 1 };
    DwmExtendFrameIntoClientArea(m_handle, &margins);
}

inline void Win32Window::updateWindowIcons() noexcept
{
    const auto& options = m_platformApplication->m_icon;
    if (options.resourceId == 0 && options.smallResourceId == 0)
    {
        return;
    }

    const auto load = [this](std::uint16_t id, int widthMetric, int heightMetric) -> OwnedIcon {
        if (id == 0)
        {
            return {};
        }
        return OwnedIcon(static_cast<HICON>(LoadImageW(
            m_platformApplication->instanceHandle(),
            MAKEINTRESOURCEW(id),
            IMAGE_ICON,
            GetSystemMetricsForDpi(widthMetric, m_dpi),
            GetSystemMetricsForDpi(heightMetric, m_dpi),
            LR_DEFAULTCOLOR)));
    };

    if (auto largeIcon = load(options.resourceId, SM_CXICON, SM_CYICON))
    {
        SendMessageW(m_handle, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(largeIcon.get()));
        m_largeIcon = std::move(largeIcon);
    }

    auto smallIcon = load(options.smallResourceId, SM_CXSMICON, SM_CYSMICON);
    if (smallIcon == nullptr && options.smallResourceId != options.resourceId)
    {
        smallIcon = load(options.resourceId, SM_CXSMICON, SM_CYSMICON);
    }
    if (smallIcon)
    {
        SendMessageW(m_handle, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon.get()));
        m_smallIcon = std::move(smallIcon);
    }
}

inline void Win32Window::paint()
{
    if (m_painting)
    {
        if (GetUpdateRect(m_handle, nullptr, FALSE))
        {
            ValidateRect(m_handle, nullptr);
            m_repaintAfterPaint = true;
        }
        return;
    }
    if (m_renderRetryTimerActive)
    {
        // The timer invalidates the full window after the backoff delay.
        ValidateRect(m_handle, nullptr);
        return;
    }
    m_painting = true;
    struct PaintScope
    {
        Win32Window& window;
        ~PaintScope()
        {
            window.m_painting = false;
            if (std::exchange(window.m_repaintAfterPaint, false) && !window.m_renderRetryTimerActive)
            {
                window.invalidate();
            }
        }
    } painting { *this };

    DirtyRegion dirtyRegion;
    HRGN nativeRegion = CreateRectRgn(0, 0, 0, 0);
    if (nativeRegion != nullptr)
    {
        try
        {
            if (GetUpdateRgn(m_handle, nativeRegion, FALSE) != ERROR)
            {
                const DWORD dataSize = GetRegionData(nativeRegion, 0, nullptr);
                if (dataSize > 0)
                {
                    std::vector<unsigned char> buffer(dataSize);
                    auto* regionData =
                        reinterpret_cast<RGNDATA*>(buffer.data());
                    if (GetRegionData(
                            nativeRegion,
                            dataSize,
                            regionData) == dataSize)
                    {
                        const auto* rects = reinterpret_cast<const RECT*>(
                            regionData->Buffer);
                        for (DWORD index = 0;
                             index < regionData->rdh.nCount;
                             ++index)
                        {
                            dirtyRegion.add(
                                physicalToLogicalRect(rects[index]));
                        }
                    }
                }
            }
        }
        catch (...)
        {
            DeleteObject(nativeRegion);
            throw;
        }
        DeleteObject(nativeRegion);
    }

    if (dirtyRegion.empty())
    {
        RECT clientRect {};
        GetClientRect(m_handle, &clientRect);
        dirtyRegion.add(physicalToLogicalRect(clientRect));
    }

    Window::paint(dirtyRegion);
    startRenderRetryTimer();
}

inline void Win32Window::startRenderRetryTimer() noexcept
{
    if (m_handle != nullptr && !m_renderRetryTimerActive)
    {
        const unsigned delay = frameRetryDelayMilliseconds();
        if (delay != 0)
        {
            m_renderRetryTimerActive = SetTimer(m_handle, renderRetryTimerId, delay, nullptr) != 0;
        }
    }
}

inline void Win32Window::stopRenderRetryTimer() noexcept
{
    if (m_handle != nullptr && m_renderRetryTimerActive)
    {
        KillTimer(m_handle, renderRetryTimerId);
    }
    m_renderRetryTimerActive = false;
}

inline void Win32Window::handleMessageException(UINT message, const char* description) noexcept
{
    const bool painting = message == WM_PAINT;
    if (painting && m_handle != nullptr)
    {
        // An exception can also occur while reading the update region, before BeginPaint.
        ValidateRect(m_handle, nullptr);
        startRenderRetryTimer();
    }
    try
    {
        emitDiagnostic(DiagnosticLevel::Error, painting ? "render" : "win32", description);
    }
    catch (...)
    {
        std::fprintf(stderr, "Weft Win32 callback failed: %s\n", description);
    }
}

inline void Win32Window::resizeToClientSize()
{
    RECT clientRect {};
    if (m_handle != nullptr && GetClientRect(m_handle, &clientRect))
    {
        resize(
            clientRect.right - clientRect.left,
            clientRect.bottom - clientRect.top);
    }
}

inline void Win32Window::stopFrameTimer() noexcept
{
    if (m_handle != nullptr && m_frameTimerActive)
    {
        KillTimer(m_handle, frameTimerId);
    }
    m_frameTimerActive = false;
}

inline void Win32Window::beginPendingMoveDrag() noexcept
{
    if (!GetCursorPos(&m_moveDragStartScreenPoint))
    {
        startSystemMoveDrag();
        return;
    }

    m_moveDragPending = true;
}

inline void Win32Window::continuePendingMoveDrag() noexcept
{
    if (!m_moveDragPending || m_handle == nullptr)
    {
        return;
    }

    POINT cursor {};
    if (!GetCursorPos(&cursor))
    {
        cancelPendingMoveDrag();
        return;
    }

    const int dx = cursor.x - m_moveDragStartScreenPoint.x;
    const int dy = cursor.y - m_moveDragStartScreenPoint.y;
    if (dx == 0 && dy == 0)
    {
        return;
    }

    cancelPendingMoveDrag();
    if (IsZoomed(m_handle))
    {
        restoreFromMaximizedForMoveDrag();
    }
    startSystemMoveDrag();
}

inline void Win32Window::cancelPendingMoveDrag() noexcept
{
    m_moveDragPending = false;
}

inline void Win32Window::startSystemMoveDrag() noexcept
{
    if (m_handle == nullptr)
    {
        return;
    }

    ReleaseCapture();
    SendMessage(m_handle, WM_NCLBUTTONDOWN, HTCAPTION, 0);
}

inline void Win32Window::restoreFromMaximizedForMoveDrag() noexcept
{
    POINT cursor {};
    RECT maximizedRect {};
    WINDOWPLACEMENT placement {};
    placement.length = sizeof(placement);

    if (!GetCursorPos(&cursor) ||
        !GetWindowRect(m_handle, &maximizedRect) ||
        !GetWindowPlacement(m_handle, &placement))
    {
        ShowWindow(m_handle, SW_RESTORE);
        return;
    }

    const int maximizedWidth = maximizedRect.right - maximizedRect.left;
    const int restoredWidth =
        placement.rcNormalPosition.right - placement.rcNormalPosition.left;
    const int restoredHeight =
        placement.rcNormalPosition.bottom - placement.rcNormalPosition.top;
    if (maximizedWidth <= 0 ||
        restoredWidth <= 0 ||
        restoredHeight <= 0)
    {
        ShowWindow(m_handle, SW_RESTORE);
        return;
    }

    const int cursorOffsetX = cursor.x - maximizedRect.left;
    const int cursorOffsetY = cursor.y - maximizedRect.top;
    int restoredLeft = cursor.x - static_cast<int>(
        static_cast<long long>(cursorOffsetX) * restoredWidth /
        maximizedWidth);
    int restoredTop = cursor.y - cursorOffsetY;

    RECT workRect {};
    if (getMonitorWorkRect(m_handle, workRect))
    {
        restoredLeft = clampInt(
            restoredLeft,
            workRect.left,
            workRect.right - restoredWidth);
        restoredTop = clampInt(
            restoredTop,
            workRect.top,
            workRect.bottom - restoredHeight);
    }

    ShowWindow(m_handle, SW_RESTORE);
    SetWindowPos(
        m_handle,
        nullptr,
        restoredLeft,
        restoredTop,
        restoredWidth,
        restoredHeight,
        SWP_NOZORDER | SWP_NOACTIVATE);
}

inline Point Win32Window::pointerPosition(LPARAM lParam) const noexcept
{
    return {
        physicalToLogical(GET_X_LPARAM(lParam)),
        physicalToLogical(GET_Y_LPARAM(lParam)),
    };
}

inline Point Win32Window::currentPointerPosition() const noexcept
{
    POINT point {};
    if (!GetCursorPos(&point))
    {
        return {};
    }

    if (m_handle != nullptr)
    {
        ScreenToClient(m_handle, &point);
    }

    return {
        physicalToLogical(point.x),
        physicalToLogical(point.y),
    };
}

inline Point Win32Window::wheelPointerPosition(LPARAM lParam) const noexcept
{
    POINT point {
        GET_X_LPARAM(lParam),
        GET_Y_LPARAM(lParam),
    };
    if (m_handle != nullptr)
    {
        ScreenToClient(m_handle, &point);
    }

    return {
        physicalToLogical(point.x),
        physicalToLogical(point.y),
    };
}

inline bool Win32Window::cursorInsideClient() const noexcept
{
    if (m_handle == nullptr)
    {
        return false;
    }

    POINT point {};
    RECT clientRect {};
    if (!GetCursorPos(&point) ||
        !ScreenToClient(m_handle, &point) ||
        !GetClientRect(m_handle, &clientRect))
    {
        return false;
    }

    return point.x >= clientRect.left &&
        point.x < clientRect.right &&
        point.y >= clientRect.top &&
        point.y < clientRect.bottom;
}

inline void Win32Window::startMouseLeaveTracking() noexcept
{
    if (m_handle == nullptr || m_mouseLeaveTracking)
    {
        return;
    }

    TRACKMOUSEEVENT track {};
    track.cbSize = sizeof(track);
    track.dwFlags = TME_LEAVE;
    track.hwndTrack = m_handle;
    if (TrackMouseEvent(&track))
    {
        m_mouseLeaveTracking = true;
    }
}

inline void Win32Window::stopMouseLeaveTracking() noexcept
{
    m_mouseLeaveTracking = false;
}

inline int Win32Window::logicalToPhysical(float value) const noexcept
{
    const float dpi = static_cast<float>(
        m_dpi == 0 ? USER_DEFAULT_SCREEN_DPI : m_dpi);
    return static_cast<int>(
        std::lround(value * dpi / USER_DEFAULT_SCREEN_DPI));
}

inline float Win32Window::physicalToLogical(int value) const noexcept
{
    const float dpi = static_cast<float>(
        m_dpi == 0 ? USER_DEFAULT_SCREEN_DPI : m_dpi);
    return static_cast<float>(value) * USER_DEFAULT_SCREEN_DPI / dpi;
}

inline RECT Win32Window::logicalToPhysicalRect(const Rect& rect) const noexcept
{
    const float dpi = static_cast<float>(
        m_dpi == 0 ? USER_DEFAULT_SCREEN_DPI : m_dpi);
    const float scale = dpi / USER_DEFAULT_SCREEN_DPI;

    return {
        static_cast<LONG>(std::floor(rect.x * scale)),
        static_cast<LONG>(std::floor(rect.y * scale)),
        static_cast<LONG>(std::ceil((rect.x + rect.width) * scale)),
        static_cast<LONG>(std::ceil((rect.y + rect.height) * scale)),
    };
}

inline Rect Win32Window::physicalToLogicalRect(const RECT& rect) const noexcept
{
    const float left = physicalToLogical(rect.left);
    const float top = physicalToLogical(rect.top);
    const float right = physicalToLogical(rect.right);
    const float bottom = physicalToLogical(rect.bottom);

    return {
        left,
        top,
        right - left,
        bottom - top,
    };
}

inline void Win32Window::updateImeCursorRect() noexcept
{
    if (m_handle == nullptr)
    {
        return;
    }

    HIMC context = ImmGetContext(m_handle);
    if (context == nullptr)
    {
        return;
    }

    const int x = logicalToPhysical(m_textInputCursorRect.x);
    const int y = logicalToPhysical(
        m_textInputCursorRect.y + m_textInputCursorRect.height);
    CANDIDATEFORM candidate {};
    candidate.dwIndex = 0;
    candidate.dwStyle = CFS_CANDIDATEPOS;
    candidate.ptCurrentPos = { x, y };
    ImmSetCandidateWindow(context, &candidate);

    COMPOSITIONFORM composition {};
    composition.dwStyle = CFS_POINT;
    composition.ptCurrentPos = { x, y };
    ImmSetCompositionWindow(context, &composition);

    ImmReleaseContext(m_handle, context);
}

inline LRESULT Win32Window::hitTest(POINT screenPoint) const noexcept
{
    if (m_handle == nullptr || IsZoomed(m_handle))
    {
        return HTCLIENT;
    }

    RECT windowRect {};
    if (!GetWindowRect(m_handle, &windowRect))
    {
        return HTCLIENT;
    }

    const int border = resizeBorderThickness(m_handle);
    const bool onLeft =
        screenPoint.x >= windowRect.left &&
        screenPoint.x < windowRect.left + border;
    const bool onRight =
        screenPoint.x <= windowRect.right &&
        screenPoint.x > windowRect.right - border;
    const bool onTop =
        screenPoint.y >= windowRect.top &&
        screenPoint.y < windowRect.top + border;
    const bool onBottom =
        screenPoint.y <= windowRect.bottom &&
        screenPoint.y > windowRect.bottom - border;

    if (onTop && onLeft)
    {
        return HTTOPLEFT;
    }
    if (onTop && onRight)
    {
        return HTTOPRIGHT;
    }
    if (onBottom && onLeft)
    {
        return HTBOTTOMLEFT;
    }
    if (onBottom && onRight)
    {
        return HTBOTTOMRIGHT;
    }
    if (onLeft)
    {
        return HTLEFT;
    }
    if (onRight)
    {
        return HTRIGHT;
    }
    if (onTop)
    {
        return HTTOP;
    }
    if (onBottom)
    {
        return HTBOTTOM;
    }

    return HTCLIENT;
}

inline void Win32Window::updateMaximizedBounds(
    MINMAXINFO& minMaxInfo) const noexcept
{
    const HMONITOR monitor = MonitorFromWindow(
        m_handle,
        MONITOR_DEFAULTTONEAREST);
    if (monitor == nullptr)
    {
        return;
    }

    MONITORINFO monitorInfo {};
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (!GetMonitorInfo(monitor, &monitorInfo))
    {
        return;
    }

    const RECT& monitorRect = monitorInfo.rcMonitor;
    const RECT& workRect = monitorInfo.rcWork;

    minMaxInfo.ptMaxPosition.x =
        workRect.left - monitorRect.left;
    minMaxInfo.ptMaxPosition.y =
        workRect.top - monitorRect.top;
    minMaxInfo.ptMaxSize.x =
        workRect.right - workRect.left;
    minMaxInfo.ptMaxSize.y =
        workRect.bottom - workRect.top;
}

inline LRESULT Win32Window::handleMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case wmDeuiDispatch:
        dispatchPostedCallbacks();
        return 0;

    case WM_CLOSE:
        close();
        return 0;

    case WM_NCCALCSIZE:
        // Keep the custom client geometry, leaving WM_NCPAINT to the system
        // so that DWM can still draw the window shadow.
        if (IsZoomed(m_handle))
        {
            // A maximized resizable HWND extends beyond the monitor work area.
            // Keep its invisible resize frame outside the custom client surface.
            RECT& client = wParam
                ? reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0]
                : *reinterpret_cast<RECT*>(lParam);
            const HMONITOR monitor = MonitorFromRect(&client, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info {};
            info.cbSize = sizeof(info);
            RECT workClient {};
            if (GetMonitorInfoW(monitor, &info) && IntersectRect(&workClient, &client, &info.rcWork))
            {
                client = workClient;
            }
        }
        return 0;

    case WM_NCACTIVATE:
        return DefWindowProcW(m_handle, message, wParam, IsIconic(m_handle) ? lParam : -1);

    case WM_DWMCOMPOSITIONCHANGED:
        updateDwmFrame();
        return 0;

    case WM_NCHITTEST:
        return hitTest({
            GET_X_LPARAM(lParam),
            GET_Y_LPARAM(lParam),
        });

    case WM_DPICHANGED:
        {
            const UINT previousDpi = m_dpi;
            m_dpi = LOWORD(wParam);
            const auto* suggestedRect = reinterpret_cast<const RECT*>(lParam);
            if (suggestedRect != nullptr)
            {
                SetWindowPos(
                    m_handle,
                    nullptr,
                    suggestedRect->left,
                    suggestedRect->top,
                    suggestedRect->right - suggestedRect->left,
                    suggestedRect->bottom - suggestedRect->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            resizeToClientSize();
            if (m_dpi != previousDpi)
            {
                updateWindowIcons();
            }
            invalidate();
            return 0;
        }

    case WM_PAINT:
        paint();
        return 0;

    case WM_GETMINMAXINFO:
        updateMaximizedBounds(
            *reinterpret_cast<MINMAXINFO*>(lParam));
        return 0;

    case WM_SIZE:
        resize(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_TIMER:
        if (wParam == renderRetryTimerId)
        {
            if (m_renderRetryTimerActive)
            {
                stopRenderRetryTimer();
                invalidate();
            }
            return 0;
        }
        if (wParam == frameTimerId)
        {
            stopFrameTimer();
            dispatchFrame(frameTimestampSeconds());
            return 0;
        }
        return DefWindowProcW(m_handle, message, wParam, lParam);

    case WM_LBUTTONDOWN:
        SetFocus(m_handle);
        SetCapture(m_handle);
        startMouseLeaveTracking();
        dispatchPointerEvent({
            PointerEventType::Down,
            pointerPosition(lParam),
        });
        return 0;

    case WM_LBUTTONUP:
        cancelPendingMoveDrag();
        dispatchPointerEvent({
            PointerEventType::Up,
            pointerPosition(lParam),
        });
        if (GetCapture() == m_handle)
        {
            ReleaseCapture();
        }
        return 0;

    case WM_LBUTTONDBLCLK:
        SetFocus(m_handle);
        dispatchPointerEvent({
            PointerEventType::DoubleClick,
            pointerPosition(lParam),
        });
        return 0;

    case WM_RBUTTONUP:
        SetFocus(m_handle);
        dispatchPointerEvent({
            PointerEventType::ContextMenu,
            pointerPosition(lParam),
        });
        return 0;

    case WM_IME_STARTCOMPOSITION:
        updateImeCursorRect();
        dispatchKeyEvent({
            KeyEventType::ImeStart,
        });
        return 0;

    case WM_IME_COMPOSITION:
        {
            bool handled {};
            if ((lParam & GCS_RESULTSTR) != 0)
            {
                const std::string result =
                    imeCompositionString(m_handle, GCS_RESULTSTR);
                if (!result.empty())
                {
                    handled = dispatchKeyEvent({
                        KeyEventType::ImeCommit,
                        KeyCode::Unknown,
                        {},
                        false,
                        false,
                        result,
                    }) || handled;
                }
            }

            if ((lParam & GCS_COMPSTR) != 0)
            {
                const std::string composition =
                    imeCompositionString(m_handle, GCS_COMPSTR);
                handled = dispatchKeyEvent({
                    KeyEventType::ImeComposition,
                    KeyCode::Unknown,
                    {},
                    false,
                    false,
                    composition,
                }) || handled;
                updateImeCursorRect();
            }

            return handled
                ? 0
                : DefWindowProcW(m_handle, message, wParam, lParam);
        }

    case WM_IME_ENDCOMPOSITION:
        dispatchKeyEvent({
            KeyEventType::ImeEnd,
        });
        return 0;

    case WM_KEYDOWN:
        if (dispatchKeyEvent({
                KeyEventType::Down,
                keyCodeFromVirtualKey(wParam),
                {},
                virtualKeyDown(VK_SHIFT),
                virtualKeyDown(VK_CONTROL),
            }))
        {
            return 0;
        }
        if (wParam == VK_ESCAPE && closeDialogOnEscape())
        {
            return 0;
        }
        return DefWindowProcW(m_handle, message, wParam, lParam);

    case WM_CHAR:
        if (wParam >= 0x20U && wParam != 0x7FU)
        {
            if (dispatchKeyEvent({
                    KeyEventType::Character,
                    KeyCode::Unknown,
                    static_cast<char32_t>(wParam),
                    virtualKeyDown(VK_SHIFT),
                    virtualKeyDown(VK_CONTROL),
                }))
            {
                return 0;
            }
        }
        return DefWindowProcW(m_handle, message, wParam, lParam);

    case WM_MOUSEWHEEL:
        dispatchPointerEvent({
            PointerEventType::Scroll,
            wheelPointerPosition(lParam),
            static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) /
                static_cast<float>(WHEEL_DELTA),
        });
        return 0;

    case WM_MOUSEMOVE:
        {
        if (GetCapture() != m_handle)
        {
            startMouseLeaveTracking();
        }
        const bool hadPendingMoveDrag = m_moveDragPending;
        continuePendingMoveDrag();
        if (hadPendingMoveDrag &&
            !m_moveDragPending &&
            GetCapture() != m_handle)
        {
            return 0;
        }
        dispatchPointerEvent({
            PointerEventType::Move,
            pointerPosition(lParam),
        });
        return 0;
        }

    case WM_MOUSELEAVE:
        stopMouseLeaveTracking();
        if (GetCapture() != m_handle)
        {
            dispatchPointerEvent({
                PointerEventType::Leave,
                currentPointerPosition(),
            });
        }
        return 0;

    case WM_CAPTURECHANGED:
        cancelPendingMoveDrag();
        if (reinterpret_cast<HWND>(lParam) != m_handle &&
            !cursorInsideClient())
        {
            dispatchPointerEvent({
                PointerEventType::Leave,
                currentPointerPosition(),
            });
            stopMouseLeaveTracking();
        }
        return 0;

    case WM_DESTROY:
        stopMouseLeaveTracking();
        onDestroyed();
        return 0;

    case WM_NCDESTROY:
        {
            const HWND window = m_handle;
            stopFrameTimer();
            stopRenderRetryTimer();
            releaseRenderSurface();
            SetWindowLongPtr(window, GWLP_USERDATA, 0);
            m_handle = nullptr;
            const LRESULT result = DefWindowProcW(window, message, wParam, lParam);
            m_smallIcon.reset();
            m_largeIcon.reset();
            return result;
        }

    default:
        return DefWindowProcW(m_handle, message, wParam, lParam);
    }
}
