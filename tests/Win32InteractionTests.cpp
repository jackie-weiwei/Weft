#define DEUI_D2D_TESTING
#include "weft_win32.h"

#include <atomic>
#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace
{
constexpr auto testWindowTitle = "Weft Direct2D interaction regression";
constexpr auto nativeWindowTitle = L"Weft Direct2D interaction regression";
constexpr auto injectedPaintException = "Injected CustomPaint exception";
constexpr auto injectedLayoutException = "Injected layout exception";
std::atomic<bool> renderError {};
bool paintExceptionReported {};
bool layoutExceptionReported {};

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

class OwnedRootProbe final : public Widget
{
public:
    OwnedRootProbe(bool& paintedWithDirect2D, bool& destroyed)
        : m_paintedWithDirect2D(paintedWithDirect2D), m_destroyed(destroyed) {}

    ~OwnedRootProbe() override { m_destroyed = true; }

    WidgetObject build(BuildContext&) override
    {
        return CustomPaint({
            .width = 20.0f,
            .height = 20.0f,
            .painter = [this](Canvas& canvas, const Size&) {
                m_paintedWithDirect2D = dynamic_cast<Direct2DCanvas*>(&canvas) != nullptr;
            },
        });
    }

private:
    bool& m_paintedWithDirect2D;
    bool& m_destroyed;
};

void testWin32AppOwnsItsRootAndDefaultsToDirect2D()
{
    Win32App app({.window = {.title = "Weft owned root regression", .width = 480, .height = 320}});
    bool paintedWithDirect2D {};
    bool rootDestroyed {};
    bool releasedOnReplacement {};
    app.post([&] {
        auto mainWindow = app.windows().front();
        mainWindow->setContent(Text({.value = "Replacement"}));
        releasedOnReplacement = rootDestroyed;
        mainWindow->close();
    });
    const int status = app.run(makeWidget<OwnedRootProbe>(paintedWithDirect2D, rootDestroyed));
    expect(status == 0 && paintedWithDirect2D, "Win32App should start and paint with Direct2D by default");
    expect(releasedOnReplacement, "an owned startup root should be released when the window replaces it");
}

template<typename Predicate>
bool waitForNativeMessages(Predicate complete, DWORD timeoutMilliseconds = 3000)
{
    const ULONGLONG deadline = GetTickCount64() + timeoutMilliseconds;
    while (!complete())
    {
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline)
        {
            return false;
        }

        MSG message {};
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                PostQuitMessage(static_cast<int>(message.wParam));
                return false;
            }
            DispatchMessageW(&message);
            continue;
        }

        const auto remaining = static_cast<DWORD>(deadline - now);
        expect(MsgWaitForMultipleObjectsEx(0, nullptr, remaining, QS_ALLINPUT,
            MWMO_INPUTAVAILABLE) != WAIT_FAILED, "Waiting for native paint or retry messages should succeed");
    }
    return true;
}

struct RenderProbe
{
    explicit RenderProbe(HWND nativeWindow) : window(nativeWindow)
    {
        active = this;
        deuiDirect2D::faultInjection = {
            .createTarget = [](HWND window) noexcept -> HRESULT {
                if (active->window != window)
                {
                    return S_OK;
                }
                ++active->createAttempts;
                if (active->createFailuresRemaining == 0)
                {
                    return S_OK;
                }
                --active->createFailuresRemaining;
                return E_ABORT;
            },
            .endDraw = [](HWND window, HRESULT result) noexcept -> HRESULT {
                if (active->window != window || FAILED(result))
                {
                    return result;
                }
                if (active->deviceLossesRemaining != 0)
                {
                    --active->deviceLossesRemaining;
                    return D2DERR_RECREATE_TARGET;
                }
                ++active->successfulDraws;
                return result;
            },
        };
    }

    ~RenderProbe()
    {
        deuiDirect2D::faultInjection = {};
        active = nullptr;
    }

    RenderProbe(const RenderProbe&) = delete;
    RenderProbe& operator=(const RenderProbe&) = delete;

    static inline thread_local RenderProbe* active {};
    HWND window;
    unsigned createAttempts {};
    unsigned createFailuresRemaining {};
    unsigned deviceLossesRemaining {};
    unsigned successfulDraws {};
};

struct EditorSaveProbe
{
    std::promise<void> entered;
    std::promise<bool> cancelled;
    std::atomic<unsigned> attempts {};
    std::atomic<bool> releaseFailure {};
    bool failFirstAttempt {};
    bool pending {};
    unsigned validatedSubmissions {};
    unsigned errors {};
    std::string error;
};

class TestSaveEditor final : public StatefulWidget
{
public:
    TestSaveEditor(std::shared_ptr<EditorSaveProbe> probe, std::function<void(int)> commit,
        bool waitForCancel)
        : m_probe(std::move(probe)), m_commit(std::move(commit)), m_waitForCancel(waitForCancel) {}

    WidgetObject build(BuildContext& context) override
    {
        auto& draft = context.state<std::string>("edit");
        const auto submission = asyncSubmit<std::string, int>({
            .input = [&draft] { return draft; },
            .validate = [probe = m_probe](const std::string& value) -> std::string {
                ++probe->validatedSubmissions;
                return value.size() < 5 ? "Enter at least five characters" : "";
            },
            .worker = [probe = m_probe, waitForCancel = m_waitForCancel](
                          const std::string& value, CancellationToken token) {
                const auto length = static_cast<int>(value.size());
                if (probe->attempts.fetch_add(1) == 0)
                {
                    probe->entered.set_value();
                    if (waitForCancel)
                    {
                        probe->cancelled.set_value(!token.waitFor(std::chrono::seconds(5)));
                    }
                    else if (probe->failFirstAttempt)
                    {
                        while (!probe->releaseFailure)
                        {
                            if (!token.waitFor(std::chrono::milliseconds(5)))
                            {
                                return length;
                            }
                        }
                        throw std::runtime_error("Save failed, retry");
                    }
                }
                return length;
            },
            .onDone = [this](int length) {
                m_commit(length);
                closeDialog(DialogResult::Confirm);
            },
            .errorMessage = [probe = m_probe](std::exception_ptr error) -> std::string {
                ++probe->errors;
                try
                {
                    std::rethrow_exception(error);
                }
                catch (const std::runtime_error& failure)
                {
                    return failure.what();
                }
            },
        });
        m_probe->pending = submission.pending();
        m_probe->error = submission.error();
        return Column({
            .crossAxisAlignment = CrossAxisAlignment::Start,
            .children = Children(
                submission.textBox(bind(draft), {.width = 160.0f}),
                submission.button({.label = "Save"}, "Saving")),
        });
    }

private:
    std::shared_ptr<EditorSaveProbe> m_probe;
    std::function<void(int)> m_commit;
    bool m_waitForCancel;
};

class TestPage final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        return Column(ColumnOptions {
            .children = Children(
                CustomPaint(CustomPaintOptions {
                    .width = 10.0f,
                    .height = 10.0f,
                    .painter = [this](Canvas& canvas, const Size& size) {
                        paintedWithDirect2D = dynamic_cast<Direct2DCanvas*>(&canvas) != nullptr;
                        canvas.fillRect({0.0f, 0.0f, size.width, size.height}, {Colors::black});
                        if (std::exchange(throwInNextPaint, false))
                        {
                            ++failedPaints;
                            canvas.pushClipRect({0.0f, 0.0f, size.width, size.height});
                            throw std::runtime_error(injectedPaintException);
                        }
                        ++completedPaints;
                    },
                }),
                TextBox(TextBoxOptions {
                    .value = value,
                    .onChanged = [this](const std::string& next) {
                        ++changes;
                        setValue(next);
                    },
                })),
        });
    }

    Size layoutChildren(const BoxConstraints& constraints, Canvas& canvas,
        const std::vector<Element*>& children, std::vector<Point>& childOffsets) const override
    {
        if (std::exchange(throwInNextLayout, false))
        {
            ++failedLayouts;
            throw std::runtime_error(injectedLayoutException);
        }
        const Size size = Widget::layoutChildren(constraints, canvas, children, childOffsets);
        ++completedLayouts;
        return size;
    }

    void setValue(std::string next)
    {
        setState([&] { value = std::move(next); });
    }

    void openDialog()
    {
        showDialog(DialogOptions {
            .onClosedWithResult = [this](DialogResult result) { dialogResult = result; },
            .child = Text(TextOptions {.value = "Modal"}),
        });
    }

    void openDestructiveConfirmation()
    {
        dialogResult.reset();
        showDialog(DialogOptions {
            .onClosedWithResult = [this](DialogResult result) { dialogResult = result; },
            .child = ConfirmDialog(ConfirmDialogOptions {
                .title = "Confirm test action",
                .onConfirm = [this] { ++confirmations; },
                .onCancel = [this] { ++cancellations; },
                .destructive = true,
            }),
        });
    }

    void openSaveEditor(std::shared_ptr<EditorSaveProbe> probe, bool waitForCancel)
    {
        dialogResult.reset();
        showDialog({
            .width = 240.0f,
            .height = 100.0f,
            .padding = {},
            .alignment = Alignments::topLeft,
            .margin = {},
            .onClosedWithResult = [this](DialogResult result) { dialogResult = result; },
            .child = TestSaveEditor(std::move(probe), [this](int length) {
                setValue(std::to_string(length));
                ++saveCommits;
            }, waitForCancel),
        });
    }

    bool isMounted() const noexcept { return mounted(); }
    void clearTextFocus() { clearFocus(); }

    std::string value {"draft"};
    unsigned changes {};
    unsigned confirmations {};
    unsigned cancellations {};
    unsigned saveCommits {};
    unsigned failedPaints {};
    unsigned completedPaints {};
    mutable unsigned failedLayouts {};
    mutable unsigned completedLayouts {};
    bool paintedWithDirect2D {};
    bool throwInNextPaint {};
    mutable bool throwInNextLayout {};
    std::optional<DialogResult> dialogResult;
};

class TestApplication final : public Application
{
public:
    explicit TestApplication(TestPage& page)
        : Application(testWindowTitle + std::to_string(GetCurrentProcessId()), 480, 320,
            createWin32RenderBackend(Win32RenderBackend::Direct2D)),
          m_page(page)
    {
    }

    void verify()
    {
        const int exitCode = run(&m_page);
        if (m_failure)
        {
            std::rethrow_exception(m_failure);
        }
        expect(exitCode == 0, "Direct2D message loop should exit successfully");
        expect(m_exercised, "The background post should wake the native message loop");
        expect(!m_page.isMounted(), "Closing the native window should unmount the page");
        expect(!renderError.load(), "Direct2D should complete rendering without diagnostics");
    }

private:
    bool onInit() override
    {
        m_poster = std::jthread([this] {
            post([this] {
                const auto activeWindows = windows();
                try
                {
                    expect(!activeWindows.empty(), "The native window should still be open");
                    exercise();
                    m_exercised = true;
                }
                catch (...)
                {
                    m_failure = std::current_exception();
                }
                if (!activeWindows.empty())
                {
                    activeWindows.front()->close();
                }
                else
                {
                    quit(1);
                }
            });
        });
        return true;
    }

    void onUninit() noexcept override
    {
        if (m_poster.joinable())
        {
            m_poster.join();
        }
    }

    void exercise()
    {
        const auto title = nativeWindowTitle + std::to_wstring(GetCurrentProcessId());
        const HWND nativeWindow = FindWindowW(Win32Window::className(), title.c_str());
        DWORD processId {};
        expect(nativeWindow && GetWindowThreadProcessId(nativeWindow, &processId) == GetCurrentThreadId() &&
            processId == GetCurrentProcessId(), "The callback should run on its native window's UI thread");
        expect(m_page.paintedWithDirect2D, "The page should have painted through Direct2D");
        exerciseNativeFrame(nativeWindow);

        SendMessageW(nativeWindow, WM_KEYDOWN, VK_TAB, 0);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_END, 0);
        SendMessageW(nativeWindow, WM_CHAR, L'1', 0);
        expect(m_page.value == "draft1", "The root TextBox should accept typed input");
        UpdateWindow(nativeWindow);

        m_page.setValue("updated");
        UpdateWindow(nativeWindow);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_END, 0);
        SendMessageW(nativeWindow, WM_CHAR, L'2', 0);
        expect(m_page.value == "updated2", "An external update should win while the TextBox is focused");

        m_page.openDialog();
        UpdateWindow(nativeWindow);
        const unsigned changesBeforeModal = m_page.changes;
        SendMessageW(nativeWindow, WM_CHAR, L'3', 0);
        expect(m_page.changes == changesBeforeModal, "A modal should block typing in the background");
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_ESCAPE, 0);
        expect(m_page.dialogResult == DialogResult::Escape, "Escape should dismiss the native modal");
        UpdateWindow(nativeWindow);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_END, 0);
        SendMessageW(nativeWindow, WM_CHAR, L'4', 0);
        expect(m_page.value == "updated24", "Closing the modal should restore the prior text focus");

        m_page.openDestructiveConfirmation();
        UpdateWindow(nativeWindow);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_RETURN, 0);
        expect(m_page.dialogResult == DialogResult::Cancel && m_page.cancellations == 1 &&
            m_page.confirmations == 0, "Enter on the initially focused Cancel must not confirm");

        m_page.clearTextFocus();
        UpdateWindow(nativeWindow);
        exerciseRenderRecovery(nativeWindow);
        exerciseSaveEditor(nativeWindow);
    }

    static void exerciseNativeFrame(HWND nativeWindow)
    {
        expect((GetWindowLongPtrW(nativeWindow, GWL_STYLE) & WS_THICKFRAME) != 0,
            "The native window should retain a resizable frame for the compositor");

        RECT windowBounds {}, clientBounds {};
        expect(GetWindowRect(nativeWindow, &windowBounds) && GetClientRect(nativeWindow, &clientBounds),
            "The restored native window and client bounds should be measurable");
        const auto dpi = static_cast<int>(GetDpiForWindow(nativeWindow));
        const auto width = windowBounds.right - windowBounds.left;
        const auto height = windowBounds.bottom - windowBounds.top;
        expect(width == MulDiv(480, dpi, USER_DEFAULT_SCREEN_DPI) &&
            height == MulDiv(320, dpi, USER_DEFAULT_SCREEN_DPI) &&
            clientBounds.right == width && clientBounds.bottom == height,
            "The custom window client should fill the requested size with its native frame enabled");

        const LPARAM leftEdge = MAKELPARAM(windowBounds.left + 1, windowBounds.top + height / 2);
        expect(SendMessageW(nativeWindow, WM_NCHITTEST, 0, leftEdge) == HTLEFT,
            "The restored window should keep its resize hit target");

        ShowWindow(nativeWindow, SW_MAXIMIZE);
        expect(IsZoomed(nativeWindow), "The native window should maximize normally");

        const HMONITOR monitor = MonitorFromWindow(nativeWindow, MONITOR_DEFAULTTONEAREST);
        MONITORINFO monitorInfo {};
        monitorInfo.cbSize = sizeof(monitorInfo);
        POINT clientOrigin {};
        expect(GetMonitorInfoW(monitor, &monitorInfo) &&
                GetClientRect(nativeWindow, &clientBounds) &&
                ClientToScreen(nativeWindow, &clientOrigin),
            "The maximized client and monitor work area should be measurable");
        const RECT& work = monitorInfo.rcWork;
        expect(clientOrigin.x == work.left && clientOrigin.y == work.top &&
                clientBounds.right == work.right - work.left &&
                clientBounds.bottom == work.bottom - work.top,
            "The maximized client should fit the work area inside the native resize frame");

        ShowWindow(nativeWindow, SW_RESTORE);
        RECT restored {};
        expect(!IsZoomed(nativeWindow) && GetWindowRect(nativeWindow, &restored) &&
                EqualRect(&restored, &windowBounds),
            "Restoring the native window should return it to its initial bounds");
    }

    void exerciseSaveEditor(HWND nativeWindow)
    {
        constexpr int textBoxCenterY = 18;
        constexpr int saveButtonCenterY = 56;
        const auto clickEditorControl = [&](int logicalY) {
            const auto dpi = GetDpiForWindow(nativeWindow);
            const LPARAM point = MAKELPARAM(MulDiv(40, dpi, USER_DEFAULT_SCREEN_DPI),
                MulDiv(logicalY, dpi, USER_DEFAULT_SCREEN_DPI));
            SendMessageW(nativeWindow, WM_LBUTTONDOWN, MK_LBUTTON, point);
            SendMessageW(nativeWindow, WM_LBUTTONUP, 0, point);
        };
        const auto openEditor = [&](const std::shared_ptr<EditorSaveProbe>& probe, bool waitForCancel) {
            m_page.openSaveEditor(probe, waitForCancel);
            UpdateWindow(nativeWindow);
            clickEditorControl(textBoxCenterY);
            SendMessageW(nativeWindow, WM_KEYDOWN, VK_END, 0);
        };

        const auto retried = std::make_shared<EditorSaveProbe>();
        retried->failFirstAttempt = true;
        auto failedWorkerEntered = retried->entered.get_future();
        openEditor(retried, false);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_RETURN, 0);
        UpdateWindow(nativeWindow);
        expect(retried->error == "Enter at least five characters" && !retried->pending &&
            retried->attempts == 0, "A validation error should leave the editor open and skip the worker");

        SendMessageW(nativeWindow, WM_CHAR, L'9', 0);
        UpdateWindow(nativeWindow);
        expect(retried->error.empty(), "Editing the field should clear the validation error");
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_RETURN, 0);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_RETURN, 0);
        clickEditorControl(saveButtonCenterY);
        expect(failedWorkerEntered.wait_for(std::chrono::seconds(2)) == std::future_status::ready,
            "Enter should start the save worker");
        UpdateWindow(nativeWindow);
        expect(retried->pending && retried->error.empty() && retried->attempts == 1 &&
            retried->validatedSubmissions == 2,
            "Repeated Enter and clicking Save during a pending request should start one worker");
        clickEditorControl(textBoxCenterY);
        SendMessageW(nativeWindow, WM_CHAR, L'0', 0);

        retried->releaseFailure = true;
        expect(waitForNativeMessages([&] { return retried->error == "Save failed, retry" && !retried->pending; }),
            "A failed save should show its error and restore the editor controls");
        expect(!m_page.dialogResult && m_page.saveCommits == 0 && retried->errors == 1,
            "A failed save should leave the editor open without committing a result");

        clickEditorControl(saveButtonCenterY);
        expect(waitForNativeMessages([&] { return m_page.dialogResult.has_value(); }),
            "The save button should retry using the draft from Enter");
        expect(m_page.dialogResult == DialogResult::Confirm && m_page.saveCommits == 1 &&
            m_page.value == "5" && retried->attempts == 2 && retried->errors == 1,
            "A retry should commit the unchanged draft before closing itself");

        UpdateWindow(nativeWindow);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_END, 0);
        SendMessageW(nativeWindow, WM_CHAR, L'6', 0);
        expect(m_page.value == "56", "Closing the save modal should restore focus to the parent TextBox");

        const auto cancelled = std::make_shared<EditorSaveProbe>();
        auto entered = cancelled->entered.get_future();
        auto stopped = cancelled->cancelled.get_future();
        openEditor(cancelled, true);
        SendMessageW(nativeWindow, WM_CHAR, L'9', 0);
        UpdateWindow(nativeWindow);
        clickEditorControl(saveButtonCenterY);
        expect(entered.wait_for(std::chrono::seconds(2)) == std::future_status::ready,
            "The Save button should start its worker before Escape");
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_ESCAPE, 0);
        expect(m_page.dialogResult == DialogResult::Escape, "Escape should close the saving editor");
        expect(stopped.wait_for(std::chrono::seconds(2)) == std::future_status::ready && stopped.get(),
            "Closing the editor should cancel the waiting worker");
        expect(!waitForNativeMessages([&] { return m_page.saveCommits != 1 || cancelled->errors != 0; }, 100)
                && m_page.value == "56",
            "The closed editor's late result should leave the parent untouched");
    }

    void exerciseRenderRecovery(HWND nativeWindow)
    {
        RenderProbe probe(nativeWindow);
        probe.createFailuresRemaining = 2;
        probe.deviceLossesRemaining = 2;
        expect(InvalidateRect(nativeWindow, nullptr, FALSE) != 0,
            "The native window should accept the initial render invalidation");
        UpdateWindow(nativeWindow);

        // The first request starts the failure sequence. Only native messages drive the remaining paints.
        const bool recovered = waitForNativeMessages([&] { return probe.successfulDraws != 0; });
        if (!recovered)
        {
            std::cerr << "Direct2D recreation attempts: " << probe.createAttempts << ", remaining create failures: "
                << probe.createFailuresRemaining << ", remaining present failures: " << probe.deviceLossesRemaining << '\n';
        }
        expect(recovered, "Direct2D should repaint automatically after repeated target failures");
        expect(probe.createFailuresRemaining == 0 && probe.deviceLossesRemaining == 0 &&
            probe.createAttempts == 4, "Direct2D should recreate its target after each loss and transient failure");

        const auto attemptsBeforeExhaustion = probe.createAttempts;
        const auto drawsBeforeExhaustion = probe.successfulDraws;
        probe.createFailuresRemaining = 5;
        probe.deviceLossesRemaining = 1;
        expect(InvalidateRect(nativeWindow, nullptr, FALSE) != 0,
            "The native window should accept the persistent failure invalidation");
        UpdateWindow(nativeWindow);
        expect(waitForNativeMessages([&] { return probe.createAttempts >= attemptsBeforeExhaustion + 4; }),
            "Direct2D should consume its retry budget when recovery keeps failing");
        expect(!waitForNativeMessages([&] { return probe.createAttempts > attemptsBeforeExhaustion + 4; }, 600),
            "Direct2D should stop retrying automatically after the retry budget runs out");
        expect(probe.createFailuresRemaining == 1 && probe.successfulDraws == drawsBeforeExhaustion,
            "The persistent failure should leave the window waiting for a new repaint request");
        probe.createFailuresRemaining = 0;
        expect(InvalidateRect(nativeWindow, nullptr, FALSE) != 0,
            "The native window should accept a fresh repaint after retry exhaustion");
        UpdateWindow(nativeWindow);
        expect(probe.successfulDraws > drawsBeforeExhaustion,
            "Direct2D should render when a new repaint arrives after the target becomes available");

        const auto completedBeforeException = m_page.completedPaints;
        m_page.throwInNextPaint = true;
        expect(InvalidateRect(nativeWindow, nullptr, FALSE) != 0,
            "The native window should accept the throwing paint invalidation");
        UpdateWindow(nativeWindow);
        expect(m_page.failedPaints == 1 && paintExceptionReported,
            "The native paint path should report the custom painter exception");

        const auto drawsBeforeRecovery = probe.successfulDraws;
        expect(waitForNativeMessages([&] {
            return m_page.completedPaints > completedBeforeException && probe.successfulDraws > drawsBeforeRecovery;
        }), "Direct2D should complete a healthy frame after the custom painter throws");

        exerciseLayoutRecovery(nativeWindow, probe);

        SendMessageW(nativeWindow, WM_KEYDOWN, VK_TAB, 0);
        SendMessageW(nativeWindow, WM_KEYDOWN, VK_END, 0);
        SendMessageW(nativeWindow, WM_CHAR, L'5', 0);
        expect(m_page.value == "updated245", "The native window should still process keyboard input after render recovery");
    }

    void exerciseLayoutRecovery(HWND nativeWindow, const RenderProbe& probe)
    {
        const auto layoutsBeforeFailure = m_page.completedLayouts;
        const auto drawsBeforeFailure = probe.successfulDraws;
        m_page.throwInNextLayout = true;
        RECT nativeBounds {};
        expect(GetWindowRect(nativeWindow, &nativeBounds) != 0, "The native test window should have valid bounds");
        expect(SetWindowPos(nativeWindow, nullptr, 0, 0, nativeBounds.right - nativeBounds.left + 32,
            nativeBounds.bottom - nativeBounds.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) != 0,
            "Resizing the test window should succeed and invalidate the root layout");
        UpdateWindow(nativeWindow);
        expect(m_page.failedLayouts == 1 && layoutExceptionReported,
            "The native paint path should isolate and report a layout exception during resize");
        expect(waitForNativeMessages([&] {
            return m_page.completedLayouts > layoutsBeforeFailure && probe.successfulDraws > drawsBeforeFailure;
        }), "The retry should rerun layout with the resized constraints and complete a healthy frame");
    }

    TestPage& m_page;
    std::exception_ptr m_failure;
    bool m_exercised {};
    std::jthread m_poster;
};
}

int main()
{
    try
    {
        setDiagnosticHandler([](const DiagnosticMessage& message) {
            if (message.level != DiagnosticLevel::Error || message.category != "render")
            {
                return;
            }
            if (message.message.find(injectedPaintException) != std::string::npos)
            {
                paintExceptionReported = true;
                return;
            }
            if (message.message.find(injectedLayoutException) != std::string::npos)
            {
                layoutExceptionReported = true;
                return;
            }
            // The probe deliberately returns E_ABORT and D2DERR_RECREATE_TARGET.
            if (RenderProbe::active && (message.message.find("0x80004004") != std::string::npos ||
                message.message.find("0x8899000C") != std::string::npos))
            {
                return;
            }
            renderError.store(true);
            std::cerr << message.message << '\n';
        });
        testWin32AppOwnsItsRootAndDefaultsToDirect2D();
        TestPage page;
        TestApplication application(page);
        application.verify();
        std::cout << "Passed Win32 Direct2D interaction regression\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Win32 interaction regression failed: " << error.what() << '\n';
        return 1;
    }
}
