#include "weft_win32.h"

#include <atomic>
#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

namespace
{
using namespace std::chrono_literals;

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

class TestApplication final : public Application
{
public:
    TestApplication()
        : Application("Weft async lifecycle tests", 360, 220,
              createWin32RenderBackend(Win32RenderBackend::Direct2D))
    {
    }

    std::function<bool()> initialize;

protected:
    bool onInit() override { return initialize(); }
    void onUninit() noexcept override {}
};

class TestRoot final : public StatelessWidget
{
public:
    using Widget::runTask;
    using Widget::runWithProgress;

    WidgetObject build(BuildContext&) override
    {
        return Text(TextOptions { .value = "Async lifecycle" });
    }

    [[nodiscard]] bool isMounted() const noexcept { return mounted(); }
    int unmountCount {};

protected:
    void onUnmount() noexcept override { ++unmountCount; }
};

struct ReentrantCallbackRelease
{
    Application& app;
    bool& released;

    ~ReentrantCallbackRelease()
    {
        app.post([] {});
        released = true;
    }
};

struct StateObservation
{
    int value {};
    std::function<void(int)> change;
};

class StatefulChild final : public StatefulWidget
{
public:
    StatefulChild(StateObservation& observation, std::size_t id, int initial)
        : m_observation(observation), m_id(id), m_initial(initial) {}

    std::optional<std::size_t> reconciliationId() const noexcept override { return m_id; }

    WidgetObject build(BuildContext& context) override
    {
        struct State
        {
            explicit State(int initial) : value(initial) {}
            State(const State&) = delete;
            int value;
        };
        auto& state = context.state<State>(m_initial);
        m_observation.value = state.value;
        m_observation.change = bindState(state.value);
        return nullptr;
    }

private:
    StateObservation& m_observation;
    std::size_t m_id;
    int m_initial;
};

class StateParent final : public StatefulWidget
{
public:
    explicit StateParent(StateObservation& observation) : m_observation(observation) {}

    void rebuildChild(std::size_t id, int initial)
    {
        setState([&] { m_id = id; m_initial = initial; });
    }

    WidgetObject build(BuildContext&) override
    {
        return StatefulChild(m_observation, m_id, m_initial);
    }

private:
    StateObservation& m_observation;
    std::size_t m_id { 1 };
    int m_initial { 2 };
};

void testElementStateAndBindingsAcrossRebuilds()
{
    StateObservation observation;
    StateParent parent(observation);
    DWriteFontRegistry fonts;
    Direct2DCanvas canvas(fonts);
    Element root(&parent);
    const auto constraints = BoxConstraints::tight({100.0f, 80.0f});

    root.layout(constraints, canvas);
    expect(observation.value == 2, "first build should initialize the state");
    const auto firstBinding = observation.change;
    firstBinding(7);

    parent.rebuildChild(1, 10);
    root.layout(constraints, canvas);
    expect(observation.value == 7, "the next widget instance should keep the same element state");
    firstBinding(19);

    parent.rebuildChild(1, 11);
    root.layout(constraints, canvas);
    expect(observation.value == 7, "a binding from the replaced widget should no longer write");

    parent.rebuildChild(2, 12);
    root.layout(constraints, canvas);
    expect(observation.value == 12, "a different element identity should start with fresh state");
}

void testLastWindowCloseDiscardsPendingCallbacks()
{
    TestApplication app;
    std::shared_ptr<Window> retainedWindow;
    bool wasMountedWhileClosing {};
    bool callbackRanAfterClose {};
    bool pendingCallbackReleased {};
    {
        TestRoot root;
        app.initialize = [&] {
            retainedWindow = app.windows().front();
            app.post([&] {
                auto probe = std::make_shared<ReentrantCallbackRelease>(app, pendingCallbackReleased);
                app.post([&, probe = std::move(probe)] { callbackRanAfterClose = true; });
                retainedWindow->showMessage({ .text = "Pending toast", .durationSeconds = 60 });
                retainedWindow->close();
                wasMountedWhileClosing = root.isMounted();
            });
            app.post([&] { callbackRanAfterClose = true; });
            return true;
        };
        expect(app.run(&root) == 0, "last window should close with exit code zero");
        expect(wasMountedWhileClosing, "native dispatch must keep its tree alive until the callback returns");
        expect(!callbackRanAfterClose, "closing the last window must discard queued callbacks");
        expect(pendingCallbackReleased, "queued captures must be released outside the dispatch lock");
        expect(!root.isMounted() && root.unmountCount == 1,
            "a retained window must release the borrowed root before run returns");
    }
    retainedWindow.reset();
}

void testClosingPrimaryRetargetsOffThreadPosts()
{
    TestRoot root;
    TestApplication app;
    std::promise<void> primaryClosed;
    auto primaryClosedSignal = primaryClosed.get_future();
    std::jthread worker;
    const auto uiThread = std::this_thread::get_id();
    bool deliveredOnUi {};
    bool closedWindowPostRan {};
    app.initialize = [&] {
        const auto first = app.windows().front();
        const auto second = app.createWindow();
        second->setContent(Text(TextOptions { .value = "Remaining window" }));
        worker = std::jthread([&, first, second] {
            primaryClosedSignal.wait();
            first->post([&] { closedWindowPostRan = true; });
            app.post([&, second] {
                deliveredOnUi = std::this_thread::get_id() == uiThread;
                second->close();
            });
        });
        app.post([&, first] {
            first->close();
            primaryClosed.set_value();
        });
        first->post([&] { closedWindowPostRan = true; });
        return true;
    };
    expect(app.run(&root) == 0, "remaining window should close after the off-thread post");
    worker.join();
    expect(deliveredOnUi, "closing the wake window must retarget posts to the surviving window");
    expect(!closedWindowPostRan, "pending and new posts for a closed window must be discarded");
}

void testWindowPostDefersContentReplacement()
{
    TestRoot original;
    TestRoot replacement;
    TestApplication app;
    bool contentStableDuringCallback {};
    bool replacementInstalledForNextCallback {};
    app.initialize = [&] {
        const auto window = app.windows().front();
        window->post([&, window] {
            window->setContent(&replacement);
            contentStableDuringCallback = original.isMounted() && !replacement.isMounted();
        });
        window->post([&, window] {
            replacementInstalledForNextCallback = replacement.isMounted() && !original.isMounted();
            window->close();
        });
        return true;
    };

    expect(app.run(&original) == 0, "the second posted callback should close the window");
    expect(contentStableDuringCallback && replacementInstalledForNextCallback,
        "a posted callback must keep its old content until it returns and install the replacement before the next post");
    expect(original.unmountCount == 1 && replacement.unmountCount == 1,
        "both borrowed roots must be unmounted once");
}

void testWidgetTaskReportsProgressAndErrorsOnUi()
{
    TestRoot root;
    TestApplication app;
    CancellationSource cancellation;
    const auto uiThread = std::this_thread::get_id();
    std::vector<int> progress;
    bool ranOffUi {};
    bool receivedErrorOnUi {};
    bool allProgressOnUi { true };
    bool completed {};

    app.initialize = [&] {
        const auto window = app.windows().front();
        cancellation = root.runWithProgress<int>({
            .worker = [&, uiThread](CancellationToken token, const auto& report) {
                ranOffUi = std::this_thread::get_id() != uiThread && token.active();
                report(25);
                report(50);
                throw std::runtime_error("task failed");
            },
            .onProgress = [&](int value) {
                allProgressOnUi &= std::this_thread::get_id() == uiThread;
                progress.push_back(value);
            },
            .onDone = [&] { completed = true; },
            .onError = [&, window](std::exception_ptr error) {
                try
                {
                    std::rethrow_exception(error);
                }
                catch (const std::runtime_error& exception)
                {
                    receivedErrorOnUi = std::string_view(exception.what()) == "task failed" &&
                        std::this_thread::get_id() == uiThread;
                }
                catch (...)
                {
                }
                window->close();
            },
        });
        return true;
    };

    expect(app.run(&root) == 0, "the error callback should run and close the task window");
    expect(ranOffUi && allProgressOnUi && receivedErrorOnUi && !completed &&
        progress == std::vector<int> {25, 50},
        "worker reports and exceptions must reach the originating UI in order");
}

void testNamedTaskOptionsRequireWorker()
{
    const auto rejectsMissingWorker = [](auto&& start) {
        try
        {
            start();
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    TestRoot root;
    CancellationSource source;
    expect(rejectsMissingWorker([&] { root.runTask<int>({}); }) &&
        rejectsMissingWorker([&] { (void)root.runWithProgress<int>({}); }) &&
        rejectsMissingWorker([&] { root.runWithProgress<int>(source.token(), {}); }),
        "named task options should reject an empty worker");
}

void testOneShotTaskDeliversItsResultOnceOnUi()
{
    TestRoot root;
    TestApplication app;
    const auto uiThread = std::this_thread::get_id();
    bool savedOffUi {};
    bool receivedResult {};
    bool finishedOnUi {};
    int results {};
    app.initialize = [&] {
        const auto window = app.windows().front();
        root.runTask<std::unique_ptr<int>>({
            .worker = [&](CancellationToken token) {
                savedOffUi = token.active() && std::this_thread::get_id() != uiThread;
                return std::make_unique<int>(42);
            },
            .onDone = [&, window](const std::unique_ptr<int>& result) {
                ++results;
                receivedResult = result && *result == 42 && std::this_thread::get_id() == uiThread;
                root.runTask({
                    .worker = [](CancellationToken) {},
                    .onDone = [&, window] {
                        finishedOnUi = std::this_thread::get_id() == uiThread;
                        window->close();
                    },
                    .onError = [window](std::exception_ptr) { window->close(); },
                });
            },
            .onError = [window](std::exception_ptr) { window->close(); },
        });
        return true;
    };

    expect(app.run(&root) == 0 && savedOffUi && receivedResult && finishedOnUi && results == 1,
        "a move-only result and a void completion should each reach the owning UI once");
}

void testOneShotTaskDeliversOnlyErrorOnFailure()
{
    TestRoot root;
    TestApplication app;
    const auto uiThread = std::this_thread::get_id();
    bool completed {};
    bool failedOnUi {};
    app.initialize = [&] {
        const auto window = app.windows().front();
        root.runTask<int>({
            .worker = [](CancellationToken) -> int { throw std::runtime_error("save failed"); },
            .onDone = [&, window](int) {
                completed = true;
                window->close();
            },
            .onError = [&, window](std::exception_ptr error) {
                try
                {
                    std::rethrow_exception(error);
                }
                catch (const std::runtime_error& exception)
                {
                    failedOnUi = std::string_view(exception.what()) == "save failed" &&
                        std::this_thread::get_id() == uiThread;
                }
                window->close();
            },
        });
        return true;
    };

    expect(app.run(&root) == 0 && failedOnUi && !completed,
        "a failed save should deliver the original exception on its UI thread");
}

void testOneShotTaskStopsWhenItsWidgetIsRemoved()
{
    TestRoot root;
    TestRoot replacement;
    TestApplication app;
    struct WaitSignals
    {
        std::promise<void> started;
        std::promise<bool> elapsed;
    };
    auto signals = std::make_shared<WaitSignals>();
    auto started = signals->started.get_future();
    auto elapsed = signals->elapsed.get_future();
    bool removedWhileSaving {};
    bool stoppedWhileWindowWasOpen {};
    bool delivered {};
    app.initialize = [&] {
        const auto window = app.windows().front();
        root.runTask<int>({
            .worker = [signals](CancellationToken token) {
                signals->started.set_value();
                signals->elapsed.set_value(token.waitFor(5s));
                return 42;
            },
            .onDone = [&](int) { delivered = true; },
            .onError = [&](std::exception_ptr) { delivered = true; },
        });
        window->post([&, window] {
            removedWhileSaving = started.wait_for(1s) == std::future_status::ready;
            window->setContent(&replacement);
        });
        window->post([&, window] {
            stoppedWhileWindowWasOpen = replacement.isMounted() &&
                elapsed.wait_for(1s) == std::future_status::ready && !elapsed.get();
            window->close();
        });
        return true;
    };

    expect(app.run(&root) == 0 && removedWhileSaving && stoppedWhileWindowWasOpen && !delivered,
        "removing a save widget should wake its worker and suppress delivery while the window stays open");
}

void testWidgetTaskCompletesOnUiAfterLastReport()
{
    TestRoot root;
    TestApplication app;
    CancellationSource task;
    const auto uiThread = std::this_thread::get_id();
    std::vector<int> delivery;
    bool completedOnUi {};

    app.initialize = [&] {
        const auto window = app.windows().front();
        task = root.runWithProgress<int>({
            .worker = [](CancellationToken, const auto& report) {
                report(25);
                report(50);
            },
            .onProgress = [&](int value) { delivery.push_back(value); },
            .onDone = [&, window] {
                completedOnUi = std::this_thread::get_id() == uiThread;
                delivery.push_back(-1);
                window->close();
            },
            .onError = [window](std::exception_ptr) { window->close(); },
        });
        return true;
    };

    expect(app.run(&root) == 0, "the completion callback should close the window");
    expect(completedOnUi && delivery == std::vector<int> {25, 50, -1},
        "a normal worker return should complete once on UI after progress below 100");
}

void testWidgetUnmountStopsWorkersWithAndWithoutExternalSource()
{
    struct WaitSignals
    {
        std::promise<void> started;
        std::promise<bool> elapsed;
    };
    const auto ownedSignals = std::make_shared<WaitSignals>();
    const auto sharedSignals = std::make_shared<WaitSignals>();
    auto ownedStarted = ownedSignals->started.get_future();
    auto sharedStarted = sharedSignals->started.get_future();
    auto ownedElapsed = ownedSignals->elapsed.get_future();
    auto sharedElapsed = sharedSignals->elapsed.get_future();
    const auto wait = [](const std::shared_ptr<WaitSignals>& signals) {
        return [signals](CancellationToken token, const auto&) {
            signals->started.set_value();
            signals->elapsed.set_value(token.waitFor(5s));
        };
    };

    TestRoot root;
    TestApplication app;
    CancellationSource task;
    CancellationSource external;
    bool bothStarted {};
    bool completed {};
    app.initialize = [&] {
        task = root.runWithProgress<int>(wait(ownedSignals), {}, {}, [&] { completed = true; });
        root.runWithProgress<int>(external.token(), {
            .worker = wait(sharedSignals),
            .onDone = [&] { completed = true; },
        });
        const auto window = app.windows().front();
        window->post([&, window] {
            bothStarted = ownedStarted.wait_for(1s) == std::future_status::ready &&
                sharedStarted.wait_for(1s) == std::future_status::ready;
            window->close();
        });
        return true;
    };

    expect(app.run(&root) == 0 && bothStarted, "both workers should run before the widget unmounts");
    expect(task.cancelled() && !external.cancelled(),
        "unmount should cancel the widget task without cancelling its caller's shared source");
    expect(ownedElapsed.wait_for(1s) == std::future_status::ready && !ownedElapsed.get() &&
        sharedElapsed.wait_for(1s) == std::future_status::ready && !sharedElapsed.get(),
        "unmount should wake workers waiting on either kind of task token");
    expect(!completed, "unmount cancellation should suppress completion");
}

void testCancellationInterruptsWait()
{
    CancellationSource source;
    const auto token = source.token();
    expect(token.waitFor(0ms), "an active token should finish a zero-length wait");

    std::promise<void> starting;
    std::promise<bool> elapsed;
    auto started = starting.get_future();
    auto result = elapsed.get_future();
    const std::jthread worker([&] {
        starting.set_value();
        elapsed.set_value(token.waitFor(5s));
    });
    started.wait();
    expect(result.wait_for(10ms) == std::future_status::timeout,
        "the delay should still be pending before cancellation");
    source.cancel();
    expect(result.wait_for(1s) == std::future_status::ready && !result.get(),
        "cancellation should wake the worker before the delay expires");
    expect(!token.waitFor(0ms), "an already cancelled token should stop a new wait");
}

void testWidgetTaskDiscardsAlreadyQueuedProgress()
{
    TestRoot closedRoot;
    TestRoot cancelledRoot;
    TestApplication app;
    CancellationSource closedWindowTask;
    CancellationSource cancelledTask;
    const auto closedReport = std::make_shared<std::promise<void>>();
    const auto cancelledReport = std::make_shared<std::promise<void>>();
    bool closedWindowProgressRan {};
    bool cancelledProgressRan {};
    bool closedWindowCompletionRan {};
    bool cancelledCompletionRan {};
    bool bothReportsQueued {};

    app.initialize = [&] {
        const auto first = app.windows().front();
        const auto second = app.createWindow();
        second->setContent(&cancelledRoot);
        const auto closedSignal = closedReport->get_future();
        const auto cancelledSignal = cancelledReport->get_future();

        first->post([&, first] {
            cancelledTask.cancel();
            first->close();
        });
        closedRoot.runWithProgress<int>(closedWindowTask.token(),
            [closedReport](CancellationToken, const auto& report) {
                report(25);
                closedReport->set_value();
            },
            [&](int) { closedWindowProgressRan = true; }, {},
            [&] { closedWindowCompletionRan = true; });
        cancelledRoot.runWithProgress<int>(cancelledTask.token(),
            [cancelledReport](CancellationToken, const auto& report) {
                report(25);
                cancelledReport->set_value();
            },
            [&](int) { cancelledProgressRan = true; }, {},
            [&] { cancelledCompletionRan = true; });

        bothReportsQueued = closedSignal.wait_for(3s) == std::future_status::ready &&
            cancelledSignal.wait_for(3s) == std::future_status::ready;
        second->post([second] { second->close(); });
        return true;
    };

    expect(app.run(&closedRoot) == 0, "the second window should close after both reports are skipped");
    expect(bothReportsQueued && !closedWindowProgressRan && !cancelledProgressRan &&
        !closedWindowCompletionRan && !cancelledCompletionRan,
        "window close and task cancellation must discard progress and completion queued to the UI");
}

struct ContinuationReleased
{
    ~ContinuationReleased() { released.set_value(); }
    std::promise<void> released;
};

void testOldFutureDoesNotPostIntoNewApplication()
{
    auto hits = std::make_shared<std::atomic<int>>(0);
    std::promise<void> releaseWork;
    const auto workSignal = releaseWork.get_future().share();
    std::future<void> released;
    Async::Future<int> oldFuture;
    {
        TestRoot root;
        TestApplication app;
        app.initialize = [&] {
            oldFuture = Async::run([workSignal] {
                workSignal.wait();
                return 42;
            });
            auto probe = std::make_shared<ContinuationReleased>();
            released = probe->released.get_future();
            oldFuture.thenUi([hits, probe = std::move(probe)](int) { ++*hits; });
            app.post([window = app.windows().front()] { window->close(); });
            return true;
        };
        expect(app.run(&root) == 0, "first app should close with its worker still pending");
    }

    TestRoot root;
    TestApplication app;
    bool workerDiscardedContinuation {};
    app.initialize = [&] {
        releaseWork.set_value();
        workerDiscardedContinuation = released.wait_for(3s) == std::future_status::ready;
        oldFuture.thenUi([hits](int) { ++*hits; });
        app.post([window = app.windows().front()] { window->close(); });
        return true;
    };
    expect(app.run(&root) == 0, "replacement app should run normally");
    expect(workerDiscardedContinuation && oldFuture.ready() && hits->load() == 0,
        "pending and late continuations must stay with their originating application");
}

void testRestartAndFailedInitializationReleaseRoot()
{
    TestRoot root;
    TestApplication app;
    auto completed = std::make_shared<std::atomic<int>>(0);
    app.initialize = [&] {
        app.post([completed] { ++*completed; });
        return false;
    };
    expect(app.run(&root) == -1 && !root.isMounted() && root.unmountCount == 1,
        "failed initialization must unmount the borrowed root");

    app.initialize = [&] {
        const auto window = app.windows().front();
        std::promise<void> releaseFailure;
        auto failure = Async::run([start = releaseFailure.get_future()] {
            start.wait();
            throw std::runtime_error("worker failure");
        });
        failure.catchUi([completed, window](std::exception_ptr error) {
            if (error)
            {
                ++*completed;
            }
            window->close();
        });
        failure.catchUi([completed](std::exception_ptr) { ++*completed; });
        releaseFailure.set_value();
        return true;
    };
    expect(app.run(&root) == 0 && !root.isMounted() && root.unmountCount == 2,
        "a second run should mount and release the same borrowed root");
    expect(completed->load() == 1,
        "a fresh run must drop old posts and skip remaining continuations after a callback closes it");

    app.quit(23);
    expect(app.run(&root) == 23 && root.unmountCount == 2,
        "pre-run quit must supply the next run's exit code without mounting a root");
}
}

int main()
{
    try
    {
        testElementStateAndBindingsAcrossRebuilds();
        testLastWindowCloseDiscardsPendingCallbacks();
        testClosingPrimaryRetargetsOffThreadPosts();
        testWindowPostDefersContentReplacement();
        testWidgetTaskReportsProgressAndErrorsOnUi();
        testNamedTaskOptionsRequireWorker();
        testOneShotTaskDeliversItsResultOnceOnUi();
        testOneShotTaskDeliversOnlyErrorOnFailure();
        testOneShotTaskStopsWhenItsWidgetIsRemoved();
        testWidgetTaskCompletesOnUiAfterLastReport();
        testWidgetUnmountStopsWorkersWithAndWithoutExternalSource();
        testCancellationInterruptsWait();
        testWidgetTaskDiscardsAlreadyQueuedProgress();
        testOldFutureDoesNotPostIntoNewApplication();
        testRestartAndFailedInitializationReleaseRoot();
        std::cout << "Passed Windows Direct2D state and async lifecycle tests\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Async lifecycle test failed: " << exception.what() << '\n';
        return 1;
    }
}
