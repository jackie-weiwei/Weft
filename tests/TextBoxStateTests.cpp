#include "weft.h"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

static void expect(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

class TextBoxHost final : public StatefulWidget
{
public:
    explicit TextBoxHost(std::string value)
        : m_value(std::move(value))
    {
    }

    WidgetObject build(BuildContext&) override
    {
        return TextBox(TextBoxOptions {
            .value = m_value,
            .onChanged = [this](const std::string& next) {
                m_changes.push_back(next);
            },
            .enabled = m_enabled,
            .readOnly = m_readOnly,
            .onSubmitted = [this](const std::string& value) { m_submissions.push_back(value); },
            .valueRevision = m_valueRevision,
        });
    }

    void supplyValue(std::string value)
    {
        setState([&] { m_value = std::move(value); });
    }

    const std::vector<std::string>& changes() const noexcept
    {
        return m_changes;
    }

    const std::vector<std::string>& submissions() const noexcept { return m_submissions; }
    void resetLocalEdits() { setState([this] { ++m_valueRevision; }); }
    void setEnabled(bool enabled) { setState([&] { m_enabled = enabled; }); }
    void setReadOnly(bool readOnly) { setState([&] { m_readOnly = readOnly; }); }

private:
    std::string m_value;
    std::vector<std::string> m_changes;
    std::vector<std::string> m_submissions;
    std::size_t m_valueRevision {};
    bool m_enabled { true };
    bool m_readOnly {};
};

class TextBoxHarness
{
public:
    explicit TextBoxHarness(std::string value)
        : m_host(std::move(value)),
          m_root(&m_host, {}, {
              .requestFocus = [this](Element* element, bool) { m_focused = element; },
              .focusedElement = [this] { return m_focused; },
              .clipboardText = [this] { return m_clipboard; },
              .setClipboardText = [this](const std::string& text) {
                  m_clipboard = text;
                  return true;
              },
              .cancelImeComposition = [this](Element*) { ++m_imeCancellations; },
          })
    {
        focus();
    }

    void focus()
    {
        textBoxElement()->requestFocus();
    }

    void blur()
    {
        textBoxElement()->clearFocus();
    }

    void supplyValue(std::string value)
    {
        Element* previousFocus = m_focused;
        m_host.supplyValue(std::move(value));
        Element* textBox = textBoxElement();
        expect(m_focused == previousFocus, "rebuilding should not change focus");
        expect(m_focused == nullptr || textBox == m_focused,
            "a focused TextBox should retain its Element when rebuilt");
    }

    void send(const KeyEvent& event)
    {
        expect(m_focused != nullptr, "test TextBox must be focused");
        expect(m_focused->dispatchKeyEvent(event), "TextBox did not handle test key event");
    }

    bool trySend(const KeyEvent& event) { return m_root.dispatchKeyEvent(event); }
    bool hasFocus() const noexcept { return m_focused != nullptr; }
    std::size_t imeCancellations() const noexcept { return m_imeCancellations; }
    const std::vector<std::string>& submissions() const noexcept { return m_host.submissions(); }
    void setClipboard(std::string text) { m_clipboard = std::move(text); }
    const std::string& clipboard() const noexcept { return m_clipboard; }
    void resetLocalEdits()
    {
        m_host.resetLocalEdits();
        (void)focusableElements();
    }

    void setEnabled(bool enabled)
    {
        m_host.setEnabled(enabled);
        (void)focusableElements();
    }

    void setReadOnly(bool readOnly)
    {
        m_host.setReadOnly(readOnly);
        (void)focusableElements();
    }
    bool focusable() { return !focusableElements().empty(); }

    void type(char32_t character)
    {
        send({ .type = KeyEventType::Character, .character = character });
    }

    void press(KeyCode key, bool shift = false, bool control = false)
    {
        send({ .type = KeyEventType::Down, .key = key, .shift = shift, .control = control });
    }

    void ime(KeyEventType type, std::string text = {})
    {
        send({ .type = type, .text = std::move(text) });
    }

    const std::vector<std::string>& changes() const noexcept
    {
        return m_host.changes();
    }

private:
    std::vector<Element*> focusableElements()
    {
        std::vector<Element*> elements;
        m_root.collectFocusableElements(elements);
        return elements;
    }

    Element* textBoxElement()
    {
        auto elements = focusableElements();
        expect(elements.size() == 1, "test page should contain one focusable TextBox");
        return elements.front();
    }

    Element* m_focused {};
    std::string m_clipboard;
    std::size_t m_imeCancellations {};
    TextBoxHost m_host;
    Element m_root;
};

static void testFocusedExternalUpdateAndClear()
{
    TextBoxHarness textBox("old");
    textBox.type(U'!');
    textBox.supplyValue("new");
    expect(textBox.changes() == std::vector<std::string>{ "old!" },
        "a programmatic replacement must not call onChanged");
    textBox.type(U'!');
    expect(textBox.changes().back() == "new!", "focused TextBox must accept a new external value");

    textBox.supplyValue("");
    expect(textBox.changes().size() == 2, "external clearing must not call onChanged");
    textBox.type(U'x');
    expect(textBox.changes().back() == "x", "focused TextBox must accept an external clear");
}

static void testUnchangedValuePreservesLocalEdits()
{
    TextBoxHarness textBox("a");
    textBox.type(U'b');
    textBox.press(KeyCode::Home);
    textBox.supplyValue("a");
    textBox.type(U'c');
    expect(textBox.changes().back() == "cab", "a normal rebuild must preserve local text and caret");

    textBox.blur();
    textBox.supplyValue("a");
    textBox.focus();
    textBox.press(KeyCode::End);
    textBox.type(U'd');
    expect(textBox.changes().back() == "cabd", "a normal rebuild must preserve local edits after blur");
}

static void testEchoedEditPreservesSelection()
{
    TextBoxHarness textBox("abc");
    textBox.type(U'd');
    textBox.press(KeyCode::Home);
    textBox.press(KeyCode::Right, true);
    textBox.press(KeyCode::Right, true);
    textBox.supplyValue("abcd");
    textBox.type(U'X');
    expect(textBox.changes().back() == "Xcd", "echoing an edit must keep the selection and caret");
}

static void testReplacementClampsCaretAndResetsSelection()
{
    const std::string ideograph = "\xE4\xB8\xAD";
    TextBoxHarness textBox("abc");
    textBox.press(KeyCode::Left, true);
    textBox.supplyValue(ideograph + "a");
    textBox.type(U'x');
    expect(textBox.changes().back() == "x" + ideograph + "a",
        "an external replacement must clamp the caret to a UTF-8 boundary and reset selection");
}

static void testImeSurvivesRebuildButNotExternalReplacement()
{
    const std::string ideograph = "\xE4\xB8\xAD";
    TextBoxHarness textBox("abc");
    textBox.press(KeyCode::A, false, true);
    textBox.ime(KeyEventType::ImeStart);
    textBox.ime(KeyEventType::ImeComposition, ideograph);
    textBox.supplyValue("abc");
    textBox.ime(KeyEventType::ImeCommit, ideograph);
    textBox.ime(KeyEventType::ImeEnd);
    expect(textBox.changes() == std::vector<std::string>{ ideograph },
        "a normal rebuild must preserve the IME replacement range");

    textBox.press(KeyCode::A, false, true);
    textBox.ime(KeyEventType::ImeStart);
    textBox.ime(KeyEventType::ImeComposition, ideograph);
    textBox.supplyValue("new");
    textBox.supplyValue("new");
    textBox.ime(KeyEventType::ImeComposition, ideograph);
    textBox.ime(KeyEventType::ImeCommit, ideograph);
    textBox.ime(KeyEventType::ImeEnd);
    expect(textBox.changes().size() == 1, "a late IME commit must not edit the new external value");

    textBox.press(KeyCode::End);
    textBox.ime(KeyEventType::ImeStart);
    textBox.ime(KeyEventType::ImeComposition, ideograph);
    textBox.ime(KeyEventType::ImeCommit, ideograph);
    textBox.ime(KeyEventType::ImeEnd);
    expect(textBox.changes().back() == "new" + ideograph, "a new IME session must work after replacement");
}

static void testEnterSubmitsOnlyOutsideAnImeSession()
{
    TextBoxHarness textBox("a");
    textBox.type(U'b');
    textBox.press(KeyCode::Enter);
    expect(!textBox.trySend({.type = KeyEventType::Down, .key = KeyCode::Enter, .control = true}) &&
           !textBox.trySend({.type = KeyEventType::Down, .key = KeyCode::Enter, .shift = true}),
        "modified Enter is available for other shortcuts");

    textBox.ime(KeyEventType::ImeStart);
    textBox.press(KeyCode::Enter);
    textBox.ime(KeyEventType::ImeComposition, "c");
    textBox.supplyValue("a");
    textBox.ime(KeyEventType::ImeCommit, "c");
    textBox.press(KeyCode::Enter);
    expect(textBox.submissions() == std::vector<std::string>{"ab"},
        "Enter must not submit preedit or a committed result before the IME finishes");

    textBox.ime(KeyEventType::ImeEnd);
    textBox.press(KeyCode::Enter);
    expect(textBox.submissions() == std::vector<std::string>{"ab", "abc"},
        "Enter after the IME ends submits the fully updated text");
}

static void testRevisionReplacesUnchangedSuppliedValue()
{
    TextBoxHarness textBox("saved");
    textBox.type(U'!');
    textBox.ime(KeyEventType::ImeStart);
    textBox.ime(KeyEventType::ImeComposition, "preedit");
    textBox.resetLocalEdits();
    textBox.ime(KeyEventType::ImeCommit, "late");
    textBox.ime(KeyEventType::ImeEnd);
    textBox.press(KeyCode::Enter);
    expect(textBox.imeCancellations() == 1 &&
        textBox.changes() == std::vector<std::string>{"saved!"} &&
        textBox.submissions() == std::vector<std::string>{"saved"},
        "resetting to the same supplied value cancels composition and discards local edits");
}

static void testReadOnlyTextBoxCanCopyButCannotEdit()
{
    TextBoxHarness textBox("original");
    textBox.ime(KeyEventType::ImeStart);
    textBox.ime(KeyEventType::ImeComposition, "preedit");
    textBox.setReadOnly(true);
    expect(textBox.focusable() && textBox.hasFocus() && textBox.imeCancellations() == 1,
        "making a field read-only retains focus and cancels the current composition");

    textBox.setClipboard("paste candidate");
    textBox.press(KeyCode::A, false, true);
    textBox.press(KeyCode::V, false, true);
    textBox.press(KeyCode::X, false, true);
    expect(textBox.clipboard() == "paste candidate", "read-only cut must leave the clipboard alone");
    textBox.press(KeyCode::Backspace);
    textBox.press(KeyCode::Delete);
    textBox.type(U'!');
    textBox.ime(KeyEventType::ImeCommit, "late");
    expect(textBox.changes().empty(), "read-only fields must block edits from all input paths");
    expect(!textBox.trySend({.type = KeyEventType::Down, .key = KeyCode::Enter}),
        "read-only fields do not submit");
    textBox.press(KeyCode::C, false, true);
    expect(textBox.clipboard() == "original", "users can select and copy text from a read-only field");
}

static void testDisablingTextBoxRelinquishesFocus()
{
    TextBoxHarness textBox("draft");
    textBox.ime(KeyEventType::ImeStart);
    textBox.setEnabled(false);
    expect(!textBox.focusable() && !textBox.hasFocus() && textBox.imeCancellations() == 1,
        "disabling a field cancels IME and removes focus");
    expect(!textBox.trySend({.type = KeyEventType::Character, .character = U'!'}),
        "disabled fields ignore editing input");
    textBox.setEnabled(true);
    textBox.focus();
    textBox.type(U'!');
    expect(textBox.changes() == std::vector<std::string>{"draft!"},
        "reenabling a field restores editing");
}

class BoundForm final : public StatefulWidget
{
public:
    using Widget::bind;

    WidgetObject build(BuildContext&) override
    {
        return Column({.children = Children(
            TextBox(bind(query, [this] { observed = query; }), {
                .placeholder = "Search",
                .onSubmitted = [this](const std::string& value) { submitted = value; },
            }),
            Checkbox(bind(checked)),
            Switch(bind(switched)),
            Slider(bind(ratio))
        )});
    }

    std::string query { "draft" };
    std::string observed;
    std::string submitted;
    bool checked {};
    bool switched {};
    float ratio {};
};

static void testBoundFormUsesMountedFieldsAndForwardsOptions()
{
    BoundForm form;
    Element* focused {};
    ValueBinding<std::string> oldBinding;
    {
        Element root(&form, {}, {
            .requestFocus = [&](Element* element, bool) { focused = element; },
            .focusedElement = [&] { return focused; },
        });
        oldBinding = form.bind(form.query, [&] { form.observed = form.query; });
        std::vector<Element*> controls;
        root.collectFocusableElements(controls);
        expect(controls.size() == 4, "all four bound controls should be focusable");

        controls[0]->requestFocus();
        expect(controls[0]->dispatchKeyEvent({.type = KeyEventType::Character, .character = U'!'}),
            "the bound TextBox should accept editing");
        expect(form.query == "draft!" && form.observed == "draft!" && root.needsBuild(),
            "binding writes before calling the hook and schedules a rebuild");
        expect(controls[0]->dispatchKeyEvent({.type = KeyEventType::Down, .key = KeyCode::Enter}) &&
            form.submitted == "draft!", "bound controls still forward regular options");

        controls[1]->requestFocus();
        expect(controls[1]->dispatchKeyEvent({.type = KeyEventType::Down, .key = KeyCode::Space}) &&
            form.checked, "the bound Checkbox should update its bool field");
        controls[2]->requestFocus();
        expect(controls[2]->dispatchKeyEvent({.type = KeyEventType::Down, .key = KeyCode::Space}) &&
            form.switched, "the bound Switch should update its bool field");
        controls[3]->requestFocus();
        expect(controls[3]->dispatchKeyEvent({.type = KeyEventType::Down, .key = KeyCode::End}) &&
            form.ratio == 1.0f, "the bound Slider should update its float field");
    }

    oldBinding.onChanged("stale");
    expect(form.query == "draft!" && form.observed == "draft!",
        "a binding from a removed mount should not write or call the hook");
}

class ButtonHost final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        return Button({
            .label = "Run",
            .onTap = [this] { ++taps; },
            .enabled = m_enabled,
            .icon = IconData {'>', "run", "Test Icons"},
        });
    }

    void setEnabled(bool enabled) { setState([&] { m_enabled = enabled; }); }
    int taps {};

private:
    bool m_enabled { true };
};

class ButtonCanvas final : public Canvas
{
public:
    struct TextDraw
    {
        std::string text;
        Color color;
    };

    std::vector<TextDraw> textDraws;

    void save() override {}
    void restore() override {}
    void translate(float, float) override {}
    void scale(float, float) override {}
    void pushClipRect(const Rect&) override {}
    void popClip() override {}
    void clear(const Color&) override {}
    void fillRect(const Rect&, const Paint&) override {}
    void drawRect(const Rect&, const Paint&) override {}
    void drawLine(const Point&, const Point&, const Paint&) override {}
    void fillPath(const Path&, const Paint&) override {}
    void drawPath(const Path&, const Paint&) override {}
    Size imageSize(const std::string&) override { return {}; }
    void drawImage(const std::string&, const Rect&, const Rect&, float) override {}
    void fillRoundedRect(const Rect&, float, const Paint&) override {}
    void drawRoundedRect(const Rect&, float, const Paint&) override {}
    void drawText(const std::string& text, const Point&, const Paint& paint, float, const std::string&) override
    {
        textDraws.push_back({text, paint.color});
    }
    Size measureText(const std::string&, float size, const std::string&) override { return {size, size}; }
    bool hasFontFamily(const std::string& name) const noexcept override { return name == "Test Icons"; }
};

static void testButtonIconAndLabelShareColors()
{
    ButtonHost host;
    Element root(&host);
    ButtonCanvas canvas;
    const auto constraints = BoxConstraints::loose({200.0f, 100.0f});
    const ThemeData theme;
    const auto checkPaint = [&](Color expected) {
        canvas.textDraws.clear();
        root.layout(constraints, canvas);
        root.paint(canvas);
        expect(canvas.textDraws.size() == 2 && canvas.textDraws[0].text == ">" &&
            canvas.textDraws[1].text == "Run", "the button paints its leading icon and label");
        for (const auto& draw : canvas.textDraws)
        {
            expect(draw.color.red == expected.red && draw.color.green == expected.green &&
                draw.color.blue == expected.blue && draw.color.alpha == expected.alpha,
                "the icon and label use the same effective button color");
        }
    };

    checkPaint(theme.components.button.textStyle.color);
    host.setEnabled(false);
    checkPaint(theme.colors.textDisabled);
}

static void testDisabledButtonDropsFocusAndPendingClick()
{
    ButtonHost host;
    Element* focused {};
    Element root(&host, {}, {
        .requestFocus = [&](Element* element, bool) { focused = element; },
        .focusedElement = [&] { return focused; },
    });
    std::vector<Element*> focusable;
    root.collectFocusableElements(focusable);
    expect(focusable.size() == 1, "the enabled button is focusable");
    Element* button = focusable.front();
    expect(button->widget()->handlePointerEvent({.type = PointerEventType::Down}) && focused == button,
        "pressing the enabled button makes it focused");

    host.setEnabled(false);
    focusable.clear();
    root.collectFocusableElements(focusable);
    expect(focusable.empty() && focused == nullptr, "the disabled button drops focus and leaves tab order");
    expect(!button->widget()->handlePointerEvent({.type = PointerEventType::Up}) &&
           !button->dispatchKeyEvent({.type = KeyEventType::Down, .key = KeyCode::Enter}) && host.taps == 0,
        "the disabled button cannot activate on pointer release or Enter");

    host.setEnabled(true);
    root.collectFocusableElements(focusable);
    expect(focusable.size() == 1, "reenabling a button restores tab order");
    (void)button->widget()->handlePointerEvent({.type = PointerEventType::Up});
    expect(host.taps == 0, "reenabling a button does not resume a canceled press");
    button->requestFocus();
    expect(button->dispatchKeyEvent({.type = KeyEventType::Down, .key = KeyCode::Enter}) && host.taps == 1,
        "the reenabled button handles keyboard activation");
}

int main()
{
    try
    {
        testFocusedExternalUpdateAndClear();
        testUnchangedValuePreservesLocalEdits();
        testEchoedEditPreservesSelection();
        testReplacementClampsCaretAndResetsSelection();
        testImeSurvivesRebuildButNotExternalReplacement();
        testEnterSubmitsOnlyOutsideAnImeSession();
        testRevisionReplacesUnchangedSuppliedValue();
        testReadOnlyTextBoxCanCopyButCannotEdit();
        testDisablingTextBoxRelinquishesFocus();
        testBoundFormUsesMountedFieldsAndForwardsOptions();
        testButtonIconAndLabelShareColors();
        testDisabledButtonDropsFocusAndPendingClick();
        std::cout << "Passed 12 form control regressions\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "TextBox state test failed: " << exception.what() << '\n';
        return 1;
    }
}
