#include "weft.h"

#include <iostream>
#include <stdexcept>

namespace
{
void expect(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

class TestWindow final : public Window
{
public:
    TestWindow() : Window(nullptr) {}
    using Window::dispatchKeyEvent;
    using Window::dispatchPointerEvent;

    bool press(KeyCode key, bool shift = false)
    {
        return dispatchKeyEvent({.type = KeyEventType::Down, .key = key, .shift = shift, .text = {}});
    }

    int imeCancellations {};
    bool sendEndOnCancel {};
    bool consumedCancellingResult {};

    void show() override {}
    void close() noexcept override { onDestroyed(); }
    void invalidate() noexcept override {}
    void invalidateRect(const Rect&) noexcept override {}
    void requestFrame() noexcept override {}
    void beginMoveDrag() noexcept override {}
    void minimize() noexcept override {}
    void toggleMaximizeRestore() noexcept override {}
    void setTitle(const std::string&) override {}

private:
    void wakeUiThread() noexcept override {}
    void cancelNativeImeComposition() noexcept override
    {
        ++imeCancellations;
        if (sendEndOnCancel)
        {
            consumedCancellingResult = dispatchKeyEvent({.type = KeyEventType::ImeCommit, .text = "stale"});
            (void)dispatchKeyEvent({.type = KeyEventType::ImeEnd, .text = {}});
        }
    }
};

class InputProbe final : public Widget
{
public:
    explicit InputProbe(std::vector<KeyEventType>& inputs) : m_inputs(inputs) {}

    bool focusable() const noexcept override { return true; }
    bool focused() const { return hasFocus(); }
    void focus() { requestFocus(); }
    using Widget::mounted;
    using Widget::showConfirm;

    bool handleKeyEvent(const KeyEvent& event) override
    {
        if (event.type == KeyEventType::Down)
        {
            return false;
        }
        m_inputs.push_back(event.type);
        return true;
    }

private:
    std::vector<KeyEventType>& m_inputs;
};

class PointerProbe final : public Widget
{
public:
    PointerProbe(VoidCallback onPointerDown, bool& destroyed)
        : m_onPointerDown(std::move(onPointerDown)), m_destroyed(destroyed) {}

    ~PointerProbe() override { m_destroyed = true; }

    bool handlePointerEventCapture(const PointerEvent& event) override
    {
        if (event.type != PointerEventType::Down)
        {
            return false;
        }
        m_onPointerDown();
        // Let the enclosing element continue processing the event.
        return false;
    }

private:
    VoidCallback m_onPointerDown;
    bool& m_destroyed;
};

void testContentReplacementWaitsForPointerDispatch()
{
    std::vector<KeyEventType> nextInputs;
    std::vector<KeyEventType> supersededInputs;
    InputProbe next(nextInputs);
    bool originalDestroyed {};
    bool originalSurvivedNestedEvent {};
    bool nextWasDeferred {};
    TestWindow window;
    window.setContent(makeWidget<PointerProbe>([&] {
        window.setContent(makeWidget<InputProbe>(supersededInputs));
        (void)window.dispatchKeyEvent({.type = KeyEventType::Character, .character = U'a', .text = {}});
        originalSurvivedNestedEvent = !originalDestroyed;
        window.setContent(&next);
        nextWasDeferred = !next.mounted();
    }, originalDestroyed));

    (void)window.dispatchPointerEvent({.type = PointerEventType::Down, .position = {}});
    expect(originalSurvivedNestedEvent && nextWasDeferred && originalDestroyed && next.mounted(),
        "the owned root must survive nested dispatch and the last replacement must mount afterward");
    next.focus();
    expect(window.dispatchKeyEvent({.type = KeyEventType::Character, .character = U'b', .text = {}}) &&
        nextInputs == std::vector{KeyEventType::Character} && supersededInputs.empty(),
        "input after replacement must reach only the last requested root");
}

void testContentReplacementCancelsPreviousImeSession()
{
    std::vector<KeyEventType> nextInputs;
    InputProbe next(nextInputs);
    std::vector<std::string> commits;
    bool nextWasDeferred {};
    TestWindow window;
    window.setContent(TextBox(TextBoxOptions {
        .value = "before",
        .onChanged = [&](const std::string& text) {
            commits.push_back(text);
            window.setContent(&next);
            nextWasDeferred = !next.mounted();
        },
    }));

    expect(window.press(KeyCode::Tab), "focus the original text box");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeStart, .text = {}}), "start native composition");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeComposition, .text = "pinyin"}), "set preedit text");
    window.sendEndOnCancel = true;
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeCommit, .text = "new"}), "commit to the original text box");
    expect(commits == std::vector<std::string>{"beforenew"} && nextWasDeferred && next.mounted(),
        "TextBox.onChanged must finish before the replacement is installed");
    expect(window.imeCancellations == 1 && window.consumedCancellingResult && nextInputs.empty(),
        "replacing the root must cancel the native composition and consume its reentrant result");

    next.focus();
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeStart, .text = {}}) &&
        window.dispatchKeyEvent({.type = KeyEventType::ImeCommit, .text = "fresh"}) &&
        nextInputs == std::vector{KeyEventType::ImeStart, KeyEventType::ImeCommit},
        "the next composition must reach the new focused root");
}

void testContentReplacementPreservesOwnedAliases()
{
    bool originalDestroyed {};
    bool nextDestroyed {};
    int nextClicks {};
    auto next = makeWidget<PointerProbe>([&] { ++nextClicks; }, nextDestroyed);
    Widget* alias = next.get();
    TestWindow window;
    window.setContent(makeWidget<PointerProbe>([&] {
        window.setContent(std::move(next));
        window.setContent(alias);
    }, originalDestroyed));

    const PointerEvent click {.type = PointerEventType::Down, .position = {}};
    (void)window.dispatchPointerEvent(click);
    expect(originalDestroyed && !nextDestroyed,
        "a borrowed alias of pending content must retain its existing ownership");

    window.setContent(alias);
    (void)window.dispatchPointerEvent(click);
    expect(nextClicks == 1 && !nextDestroyed,
        "setting the owned root by pointer must leave it mounted and owned");
    window.setContent(nullptr);
    expect(nextDestroyed, "clearing content outside dispatch must destroy it immediately");
}

void testCloseDiscardsPendingContentReplacement()
{
    std::vector<KeyEventType> discardedInputs;
    InputProbe discarded(discardedInputs);
    bool originalDestroyed {};
    bool originalSurvivedClose {};
    TestWindow window;
    window.setContent(makeWidget<PointerProbe>([&] {
        window.setContent(&discarded);
        window.close();
        originalSurvivedClose = !originalDestroyed;
    }, originalDestroyed));

    (void)window.dispatchPointerEvent({.type = PointerEventType::Down, .position = {}});
    expect(originalSurvivedClose && originalDestroyed && !discarded.mounted(),
        "closing during dispatch must defer teardown and discard pending content");
}

PopoverHandle showTooltip(TestWindow& window)
{
    return window.showPopover({
        .dismissOnOutsideTap = false,
        .closeOnEscape = false,
        .onClosed = {},
        .onClosedWithResult = {},
        .child = Text(TextOptions {.value = "Tooltip", .style = {}}),
    });
}

void testFocusedCancelAndConfirm()
{
    TestWindow window;
    int confirmationCount {};
    int cancellationCount {};
    DialogResult result {DialogResult::Close};
    const auto showConfirm = [&](bool destructive = true) {
        return window.showDialog({
            .barrierDismissible = false,
            .onClosed = {},
            .onClosedWithResult = [&](DialogResult value) { result = value; },
            .child = ConfirmDialog({
                .title = "Delete item?",
                .message = "This action cannot be undone.",
                .onConfirm = [&] { ++confirmationCount; },
                .onCancel = [&] { ++cancellationCount; },
                .destructive = destructive,
            }),
        });
    };

    showConfirm();
    const PopoverHandle tooltip = showTooltip(window);
    expect(window.press(KeyCode::Enter), "Enter should be handled by the initially focused Cancel button");
    expect(cancellationCount == 1 && confirmationCount == 0 && result == DialogResult::Cancel,
        "focused Cancel must cancel a destructive dialog instead of confirming or only closing the tooltip");
    expect(window.closePopover(tooltip), "the tooltip should not have intercepted the dialog close");

    showConfirm();
    const PopoverHandle secondTooltip = showTooltip(window);
    expect(window.press(KeyCode::Tab), "a non-focusable tooltip must not intercept Tab");
    expect(window.press(KeyCode::Enter), "Enter should activate the explicitly focused Confirm button");
    expect(confirmationCount == 1 && cancellationCount == 1 && result == DialogResult::Confirm,
        "explicit confirmation must remain available");
    expect(window.closePopover(secondTooltip), "the second tooltip should not have intercepted Confirm");

    const auto clickBlankSpace = [&] {
        (void)window.dispatchPointerEvent({
            .type = PointerEventType::Down,
            .position = {-10.0f, -10.0f},
        });
    };
    const DialogHandle destructive = showConfirm();
    clickBlankSpace();
    expect(window.press(KeyCode::Enter) && confirmationCount == 1 && cancellationCount == 1,
        "Enter without focus must not implicitly confirm a destructive dialog");
    expect(window.closeDialog(destructive), "the destructive dialog should remain open");

    showConfirm(false);
    clickBlankSpace();
    expect(window.press(KeyCode::Enter) && confirmationCount == 2 && result == DialogResult::Confirm,
        "Enter without focus should still trigger a non-destructive default action");
}

void testStandardDialogShortcuts()
{
    std::vector<KeyEventType> inputs;
    InputProbe page(inputs);
    TestWindow window;
    window.setContent(&page);
    page.focus();

    int confirmations {};
    int cancellations {};
    const auto confirm = page.showConfirm({
        .title = "Delete item?",
        .onConfirm = [&] { ++confirmations; },
        .onCancel = [&] { ++cancellations; },
        .destructive = true,
    });
    expect(confirm != 0 && !page.focused(), "showConfirm must open a modal from a mounted widget");
    expect(window.press(KeyCode::Enter) && confirmations == 0 && cancellations == 1 && page.focused(),
        "showConfirm must preserve the destructive dialog's initial Cancel focus");

    int alertsClosed {};
    const auto alert = window.showAlert({.title = "Saved", .onClose = [&] { ++alertsClosed; }});
    expect(alert != 0 && window.press(KeyCode::Enter) && alertsClosed == 1 && page.focused(),
        "showAlert must retain its action and restore the previous focus");

    std::string submitted;
    const auto prompt = window.showPrompt({
        .title = "Rename",
        .value = "Draft",
        .onConfirm = [&](std::string value) { submitted = std::move(value); },
    });
    expect(prompt != 0 && window.press(KeyCode::Enter) && submitted == "Draft" && page.focused(),
        "showPrompt must submit its value and restore the previous focus");
}

void testCompactConfirmation()
{
    std::vector<KeyEventType> inputs;
    InputProbe page(inputs);
    TestWindow window;
    window.setContent(&page);
    page.focus();

    int confirmations {};
    const auto run = [&] { ++confirmations; };
    const auto localized = page.showConfirm("Run task?", "The task is ready.", run,
        {.confirmLabel = "Run", .cancelLabel = "Back"});
    expect(localized != 0 && !page.focused(), "the compact widget overload must open a modal");
    expect(window.press(KeyCode::Escape) && confirmations == 0 && page.focused(),
        "canceling the compact confirmation must restore focus without running the action");

    const auto defaultLabels = window.showConfirm("Run task?", "The task is ready.", run);
    expect(defaultLabels != 0 && window.press(KeyCode::Tab) && window.press(KeyCode::Enter),
        "the compact window overload must support confirming with the keyboard");
    expect(confirmations == 1 && page.focused(), "the confirmation must run once and restore focus");
}

void testNestedFocusAndInputIsolation()
{
    std::vector<KeyEventType> backgroundInputs;
    std::vector<KeyEventType> firstInputs;
    std::vector<KeyEventType> secondInputs;
    InputProbe background(backgroundInputs);
    TestWindow window;
    window.setContent(&background);
    background.focus();
    expect(background.focused(), "the background must begin with focus");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeStart, .text = {}}),
        "start composition in the background");

    auto first = makeWidget<InputProbe>(firstInputs);
    auto second = makeWidget<InputProbe>(secondInputs);
    auto* firstProbe = static_cast<InputProbe*>(first.get());
    auto* secondProbe = static_cast<InputProbe*>(second.get());
    DialogResult outerResult {DialogResult::Close};
    window.showDialog({
        .onClosed = {},
        .onClosedWithResult = [&](DialogResult result) { outerResult = result; },
        .child = Column(ColumnOptions {.children = Children(std::move(first), std::move(second))}),
    });
    expect(firstProbe->focused() && !background.focused(), "opening the modal should move focus inside");
    expect(window.imeCancellations == 1, "opening a modal should cancel native background composition");
    expect(backgroundInputs == std::vector{KeyEventType::ImeStart, KeyEventType::ImeEnd},
        "opening a modal should end the background preedit");
    background.focus();
    expect(firstProbe->focused(), "background cannot request focus while a modal is open");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeCommit, .text = "stale"}),
        "stale IME input must be consumed without fallback");
    expect(firstInputs.empty(), "a background commit must not be redirected into the modal");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeEnd, .text = {}}),
        "consume end of the stale IME session");
    expect(window.dispatchKeyEvent({.type = KeyEventType::Character, .character = U'a', .text = {}}),
        "the focused modal control should receive character input");
    expect(firstInputs == std::vector{KeyEventType::Character} && secondInputs.empty(),
        "character input must only reach the focused control");

    const PopoverHandle tooltip = showTooltip(window);
    expect(window.press(KeyCode::Tab, true) && secondProbe->focused(), "Shift+Tab must wrap inside the modal");
    expect(window.press(KeyCode::Tab) && firstProbe->focused(), "Tab must wrap back to the first control");
    expect(window.press(KeyCode::Tab) && secondProbe->focused(), "Tab must move to the next modal control");
    expect(window.closePopover(tooltip), "close tooltip before opening nested modal");

    const DialogHandle inner = window.showDialog({
        .closeOnEscape = false,
        .onClosed = {},
        .onClosedWithResult = {},
        .child = Text(TextOptions {.value = "Blocking dialog", .style = {}}),
    });
    expect(!firstProbe->focused() && !secondProbe->focused(), "non-focusable modal should clear previous focus");
    expect(window.press(KeyCode::Tab), "non-focusable modal must still trap Tab");
    expect(window.press(KeyCode::Escape) && outerResult == DialogResult::Close && !secondProbe->focused(),
        "Escape must not close the underlying modal when the top modal opts out");
    expect(window.closeDialog(inner) && secondProbe->focused(), "closing nested modal should restore outer focus");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeStart, .text = {}}),
        "start composition inside the modal before closing it");
    expect(window.press(KeyCode::Escape) && outerResult == DialogResult::Escape && background.focused(),
        "Escape should close a generic modal and restore background focus");
    expect(window.imeCancellations == 2, "closing a composing modal should cancel native composition");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeCommit, .text = "stale"}),
        "consume late result from the closed modal");
    expect(backgroundInputs == std::vector{KeyEventType::ImeStart, KeyEventType::ImeEnd},
        "the restored background must not receive a result from the closed modal");
}

class TextBoxHost final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        return TextBox(TextBoxOptions {
            .value = m_value,
            .onChanged = [this](const std::string& value) { commits.push_back(value); },
        });
    }

    void update(std::string value)
    {
        m_value = std::move(value);
        setState();
    }

    std::vector<std::string> commits;

private:
    std::string m_value {"before"};
};

void testExternalValueCancelsNativeComposition()
{
    TextBoxHost host;
    TestWindow window;
    window.setContent(&host);
    expect(window.press(KeyCode::Tab), "focus the text box");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeStart, .text = {}}), "start native composition");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeComposition, .text = "nihao"}), "set preedit text");
    host.update("before");
    expect(window.press(KeyCode::Tab) && window.imeCancellations == 0,
        "rebuilding with the same value must preserve native composition");

    window.sendEndOnCancel = true;
    host.update("after");
    expect(window.press(KeyCode::Tab) && window.imeCancellations == 1,
        "a changed external value must cancel native composition");
    expect(window.consumedCancellingResult && host.commits.empty(),
        "even a reentrant native result during cancellation must not be committed");

    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeStart, .text = {}}), "start a new composition");
    expect(window.dispatchKeyEvent({.type = KeyEventType::ImeCommit, .text = "new"}), "commit a new result");
    expect(host.commits == std::vector<std::string>{"afternew"},
        "a fresh native composition should edit the new external value");
}

void testPopoverKeyboardSelection()
{
    std::vector<KeyEventType> inputs;
    InputProbe background(inputs);
    TestWindow window;
    window.setContent(&background);
    background.focus();

    std::optional<std::size_t> selected;
    const PopoverHandle menu = window.showPopover({
        .onClosed = {},
        .onClosedWithResult = {},
        .child = MenuList({
            .items = {{"First"}, {"Second"}},
            .selectedIndex = std::nullopt,
            .onSelected = [&](std::size_t value) { selected = value; },
            .style = {},
        }),
    });
    const PopoverHandle tooltip = showTooltip(window);
    expect(window.press(KeyCode::End) && window.press(KeyCode::Enter) && selected == std::size_t{1},
        "a menu above the focused trigger should still receive keyboard navigation and activation");
    expect(window.press(KeyCode::Escape) && !window.closePopover(menu),
        "Escape from the menu must close its own popover");
    expect(window.closePopover(tooltip), "the tooltip must not consume menu keyboard shortcuts");
}

void testClosingAnUnderlyingDialog()
{
    std::vector<KeyEventType> backgroundInputs;
    std::vector<KeyEventType> outerInputs;
    std::vector<KeyEventType> innerInputs;
    InputProbe background(backgroundInputs);
    TestWindow window;
    window.setContent(&background);
    background.focus();

    const DialogHandle outer = window.showDialog(WidgetObject(makeWidget<InputProbe>(outerInputs)));
    auto inner = makeWidget<InputProbe>(innerInputs);
    auto* innerProbe = static_cast<InputProbe*>(inner.get());
    const DialogHandle innerHandle = window.showDialog(WidgetObject(std::move(inner)));
    expect(window.closeDialog(outer) && innerProbe->focused(),
        "closing an underlying dialog must not steal focus from the top modal");
    expect(window.closeDialog(innerHandle) && background.focused(),
        "closing the top modal must restore focus past the already closed dialog");
}
}

int main()
{
    try
    {
        testContentReplacementWaitsForPointerDispatch();
        testContentReplacementCancelsPreviousImeSession();
        testContentReplacementPreservesOwnedAliases();
        testCloseDiscardsPendingContentReplacement();
        testFocusedCancelAndConfirm();
        testStandardDialogShortcuts();
        testCompactConfirmation();
        testNestedFocusAndInputIsolation();
        testExternalValueCancelsNativeComposition();
        testPopoverKeyboardSelection();
        testClosingAnUnderlyingDialog();
        std::cout << "Passed modal focus and keyboard regression tests\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Modal focus test failed: " << exception.what() << '\n';
        return 1;
    }
}
