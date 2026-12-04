#include "weft.h"

#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <unordered_map>

static int testCount = 0;

static void expect(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

static void expectNear(float actual, float expected, const char* message)
{
    if (!(std::fabs(actual - expected) <= 0.001f))
    {
        throw std::runtime_error(message);
    }
}

class LayoutCanvas : public Canvas
{
public:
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
    void drawText(const std::string&, const Point&, const Paint&, float, const std::string&) override {}
    Size measureText(const std::string&, float, const std::string&) override { return {}; }
    bool hasFontFamily(const std::string&) const noexcept override { return false; }
};

class TestReconciledWidget final : public Widget
{
public:
    explicit TestReconciledWidget(std::optional<std::size_t> id = std::nullopt)
        : m_id(id)
    {
    }

    [[nodiscard]] std::optional<std::size_t>
        reconciliationId() const noexcept override
    {
        return m_id;
    }

private:
    std::optional<std::size_t> m_id;
};

static void testBoxConstraints()
{
    const BoxConstraints constraints {
        10.0f,
        20.0f,
        5.0f,
        15.0f,
    };

    const Size small = constraints.constrain({ 2.0f, 1.0f });
    expectNear(small.width, 10.0f, "width should clamp to minimum");
    expectNear(small.height, 5.0f, "height should clamp to minimum");

    const Size large = constraints.constrain({ 80.0f, 40.0f });
    expectNear(large.width, 20.0f, "width should clamp to maximum");
    expectNear(large.height, 15.0f, "height should clamp to maximum");

    const BoxConstraints tight = BoxConstraints::tight({ 7.0f, 9.0f });
    const Size tightResult = tight.constrain({ 100.0f, 100.0f });
    expectNear(tightResult.width, 7.0f, "tight width should be fixed");
    expectNear(tightResult.height, 9.0f, "tight height should be fixed");

    const BoxConstraints loose = BoxConstraints::loose({ 30.0f, 40.0f });
    const Size looseResult = loose.constrain({ 50.0f, 60.0f });
    expectNear(looseResult.width, 30.0f, "loose width should cap maximum");
    expectNear(looseResult.height, 40.0f, "loose height should cap maximum");
    ++testCount;
}

static void testDirtyRegion()
{
    DirtyRegion region;
    expect(region.empty(), "new DirtyRegion should be empty");

    region.add({ 0.0f, 0.0f, 10.0f, 10.0f });
    region.add({ 10.0f, 0.0f, 5.0f, 4.0f });
    expect(!region.empty(), "non-empty rect should mark region dirty");
    expect(region.rects().size() == 1, "touching rects should merge");

    const Rect merged = region.boundingRect();
    expectNear(merged.x, 0.0f, "merged bounds x should match");
    expectNear(merged.y, 0.0f, "merged bounds y should match");
    expectNear(merged.width, 15.0f, "merged bounds width should include both rects");
    expectNear(merged.height, 10.0f, "merged bounds height should include both rects");

    region.add({ 100.0f, 100.0f, 1.0f, 1.0f });
    expect(region.rects().size() == 2, "separate rects should remain fragmented");
    expectNear(region.boundingRect().width, 101.0f, "bounds should include far rect");
    expectNear(region.boundingRect().height, 101.0f, "bounds should include far rect");

    region.add({ 2.0f, 2.0f, 0.0f, 10.0f });
    expect(region.rects().size() == 2, "empty rects should be ignored");

    region.clear();
    expect(region.empty(), "clear should reset DirtyRegion");
    ++testCount;
}

static void testPathCommands()
{
    Path path;
    expect(path.empty(), "new Path should be empty");

    path.moveTo({ 1.0f, 2.0f })
        .lineTo({ 3.0f, 4.0f })
        .quadraticTo({ 5.0f, 6.0f }, { 7.0f, 8.0f })
        .cubicTo({ 9.0f, 10.0f }, { 11.0f, 12.0f }, { 13.0f, 14.0f })
        .close();

    const auto& commands = path.commands();
    expect(commands.size() == 5, "Path should record each command");
    expect(commands[0].kind == PathCommandKind::MoveTo, "first command should be MoveTo");
    expect(commands[1].kind == PathCommandKind::LineTo, "second command should be LineTo");
    expect(commands[2].kind == PathCommandKind::QuadraticTo, "third command should be QuadraticTo");
    expect(commands[3].kind == PathCommandKind::CubicTo, "fourth command should be CubicTo");
    expect(commands[4].kind == PathCommandKind::Close, "last command should be Close");
    expectNear(commands[3].points[2].x, 13.0f, "cubic end x should be stored");
    expectNear(commands[3].points[2].y, 14.0f, "cubic end y should be stored");
    ++testCount;
}

static void testWidgetObjectOwnership()
{
    WidgetObject empty;
    expect(!empty, "default WidgetObject should be empty");

    WidgetObject boxObject(makeWidget<SizedBox>(12.0f, 8.0f));
    expect(static_cast<bool>(boxObject), "WidgetObject should hold a widget");

    WidgetPtr box = std::move(boxObject).take();
    expect(box != nullptr, "take should return the owned widget");
    expect(dynamic_cast<SizedBox*>(box.get()) != nullptr, "taken widget should keep its type");

    WidgetPtr reconciled = makeWidget<TestReconciledWidget>(42u);
    expect(
        reconciled->reconciliationId().has_value() &&
            *reconciled->reconciliationId() == 42u,
        "custom widget should expose reconciliation id");
    ++testCount;
}

static void testStyleHelpers()
{
    const EdgeInsets all = EdgeInsets::all(4.0f);
    expectNear(all.horizontal(), 8.0f, "all insets should affect both horizontal sides");
    expectNear(all.vertical(), 8.0f, "all insets should affect both vertical sides");

    const EdgeInsets symmetric = EdgeInsets::symmetric(3.0f, 5.0f);
    expectNear(symmetric.horizontal(), 6.0f, "symmetric horizontal inset should double");
    expectNear(symmetric.vertical(), 10.0f, "symmetric vertical inset should double");

    expect(!BorderSide::solid(Colors::transparent, 1.0f).visible(),
        "transparent border should not be visible");
    expect(BorderSide::solid(Colors::black, 1.0f).visible(),
        "opaque border with positive width should be visible");
    expect(!BorderSide::solid(Colors::black, 0.0f).visible(),
        "zero-width border should not be visible");
    ++testCount;
}

class TextWeightCanvas final : public LayoutCanvas
{
public:
    void drawText(const std::string&, const Point&, const Paint&, float,
        const std::string&, FontWeight weight) override
    {
        drawnWeights.push_back(weight);
    }

    Size measureText(const std::string& text, float, const std::string&,
        FontWeight weight) override
    {
        const bool bold = weight == FontWeight::Bold;
        return {static_cast<float>(text.size()) * (bold ? 8.0f : 5.0f),
            bold ? 14.0f : 10.0f};
    }

    std::vector<FontWeight> drawnWeights;
};

static void testTextWeightChangesLayoutAndPaint()
{
    TextWeightCanvas canvas;
    const auto constraints = BoxConstraints::loose({12.0f, 50.0f});
    const Text regular(TextOptions {.value = "WW"});
    auto render = regular.createRenderObject();
    render->layout(constraints, canvas);
    render->paint(canvas);
    expectNear(render->size().width, 10.0f, "regular text should fit on one line");
    expectNear(render->size().height, 10.0f, "regular text should use its line height");
    expect(canvas.drawnWeights == std::vector {FontWeight::Normal},
        "regular text should be painted with normal weight");

    const Text bold(TextOptions {
        .value = "WW",
        .style = TextStyle {.fontWeight = FontWeight::Bold},
    });
    expect(bold.updateRenderObject(*render) && render->needsLayout(),
        "changing only the weight should invalidate existing text layout");
    canvas.drawnWeights.clear();
    render->layout(constraints, canvas);
    render->paint(canvas);
    expectNear(render->size().width, 8.0f, "bold glyph advances should cause wrapping");
    expectNear(render->size().height, 28.0f, "wrapped bold text should use the new line height");
    expect(canvas.drawnWeights == std::vector {FontWeight::Bold, FontWeight::Bold},
        "both wrapped lines should be painted with bold weight");

    const Text shortcut(TextOptions {.value = "WW", .fontWeight = FontWeight::Bold});
    expect(shortcut.updateRenderObject(*render) && !render->needsLayout(),
        "the TextOptions weight should match the same explicit style");
    const Text explicitRegular(TextOptions {
        .value = "WW", .style = TextStyle {}, .fontWeight = FontWeight::Bold,
    });
    expect(explicitRegular.updateRenderObject(*render) && render->needsLayout(),
        "an explicit style should take precedence over the TextOptions weight");
    render->layout(constraints, canvas);
    expectNear(render->size().height, 10.0f, "restoring normal weight should restore the layout");
    ++testCount;
}

static void testWeightedTextForwardsToLegacyCanvas()
{
    class LegacyTextCanvas final : public LayoutCanvas
    {
    public:
        void drawText(const std::string&, const Point&, const Paint&, float,
            const std::string&) override { ++drawCalls; }
        Size measureText(const std::string&, float, const std::string&) override
        {
            return {24.0f, 12.0f};
        }

        unsigned drawCalls {};
    } legacy;
    Canvas& canvas = legacy;
    const Size measured = canvas.measureText("Title", 18.0f, {}, FontWeight::Bold);
    expectNear(measured.width, 24.0f, "weighted measurement should forward to a legacy canvas");
    canvas.drawText("Title", {}, {Colors::black}, 18.0f, {}, FontWeight::Bold);
    expect(legacy.drawCalls == 1, "weighted painting should forward to a legacy canvas");
    ++testCount;
}

static void testMenuControlsUseLabelWeights()
{
    const TextStyle bold {.fontWeight = FontWeight::Bold};
    const auto controls = Children(
        Select({.items = {{.label = "Choice"}}, .style = SelectStyle{.textStyle = bold}}),
        Select({.placeholder = "Choose", .style = SelectStyle{.placeholderTextStyle = bold}}),
        Dropdown({.label = "Action", .style = DropdownStyle{.disabledTextStyle = bold}, .enabled = false}),
        MenuList({.items = {{.label = "Menu item"}}, .selectedIndex = 0,
            .style = MenuStyle{.selectedTextStyle = bold}}));

    for (const auto& control : controls)
    {
        TextWeightCanvas canvas;
        Element root(control.get());
        root.layout(BoxConstraints::loose({300.0f, 260.0f}), canvas);
        root.paint(canvas);
        expect(canvas.drawnWeights == std::vector {FontWeight::Bold},
            "Menu controls should forward the active text style when painting their labels");
    }
    ++testCount;
}

static void testFlexSpacing()
{
    LayoutCanvas canvas;
    SizedBox first(SizedBoxOptions {.width = 20.0f, .height = 15.0f});
    Spacer flexible(SpacerOptions {});
    SizedBox last(SizedBoxOptions {.width = 30.0f, .height = 25.0f});
    Element firstElement(&first);
    Element flexElement(&flexible);
    Element lastElement(&last);
    std::vector<Point> offsets;
    const BoxConstraints constraints = BoxConstraints::loose({ 100.0f, 80.0f });
    const std::vector<Element*> children {&firstElement, &flexElement, &lastElement};

    Row row(RowOptions {.spacing = 5.0f});
    const Size rowContent = row.layoutChildren(constraints, canvas, children, offsets);
    expectNear(rowContent.width, 100.0f, "row should account for exactly two gaps");
    expectNear(offsets[0].x, 0.0f, "row should have no leading gap");
    expectNear(offsets[1].x, 25.0f, "row should put a gap after the first child");
    expectNear(flexElement.size().width, 40.0f, "row gaps should reduce the remaining flex width");
    expectNear(offsets[2].x, 70.0f, "row should put a gap after the flexible child");

    Column column(ColumnOptions {.spacing = 4.0f});
    const Size columnContent = column.layoutChildren(constraints, canvas, children, offsets);
    expectNear(columnContent.height, 80.0f, "column should account for exactly two gaps");
    expectNear(offsets[0].y, 0.0f, "column should have no leading gap");
    expectNear(offsets[1].y, 19.0f, "column should put a gap after the first child");
    expectNear(flexElement.size().height, 32.0f, "column gaps should reduce the remaining flex height");
    expectNear(offsets[2].y, 55.0f, "column should put a gap after the flexible child");

    const Size empty = row.layoutChildren(constraints, canvas, {}, offsets);
    expectNear(empty.width, 0.0f, "row should have no gap without children");
    const Size single = column.layoutChildren(constraints, canvas, {&lastElement}, offsets);
    expectNear(single.height, 25.0f, "column should have no gap with one child");
    ++testCount;
}

class TitleBarCanvas final : public LayoutCanvas
{
public:
    void save() override { m_savedOffsets.push_back(m_offset); }
    void restore() override
    {
        m_offset = m_savedOffsets.back();
        m_savedOffsets.pop_back();
    }
    void translate(float x, float y) override
    {
        m_offset.x += x;
        m_offset.y += y;
    }
    Size measureText(const std::string& text, float fontSize, const std::string&) override
    {
        return { static_cast<float>(text.size()) * fontSize * 0.5f, fontSize };
    }
    void fillRoundedRect(const Rect& rect, float, const Paint&) override
    {
        fills.push_back({rect.x + m_offset.x, rect.y + m_offset.y, rect.width, rect.height});
    }

    void drawLine(const Point& start, const Point& end, const Paint& paint) override
    {
        glyphStrokes.push_back({ paint.strokeWidth, std::fabs(end.x - start.x) });
    }
    void drawRect(const Rect& rect, const Paint& paint) override
    {
        glyphStrokes.push_back({ paint.strokeWidth, rect.width });
    }

    struct GlyphStroke
    {
        float weight;
        float horizontalSpan;
    };

    std::vector<Rect> fills;
    std::vector<GlyphStroke> glyphStrokes;

private:
    Point m_offset {};
    std::vector<Point> m_savedOffsets;
};

static void testTitleBarKeepsCaptionControlsInsideBorder()
{
    constexpr float height = 42.0f;
    constexpr float border = 1.0f;
    for (const float width : {320.0f, 104.0f})
    {
        TitleBar titleBar({.title = "A deliberately long title that cannot fit beside the caption controls"});
        std::array<unsigned, 3> calls {};
        Element root(&titleBar, {}, {
            .minimize = [&] { ++calls[0]; },
            .toggleMaximizeRestore = [&] { ++calls[1]; },
            .close = [&] { ++calls[2]; },
        });
        TitleBarCanvas canvas;
        root.layout(BoxConstraints::tight({width, height}), canvas);
        root.paint(canvas);
        expectNear(root.size().height, height, "The caption border should stay within the existing title bar height");
        expect(canvas.fills.size() == 4, "The title bar background and all three caption buttons should be drawn");

        for (std::size_t index = 0; index < calls.size(); ++index)
        {
            const Rect& fill = canvas.fills[index + 1];
            expect(fill.width > 0.0f && fill.height > 0.0f &&
                fill.x >= border && fill.y >= border &&
                fill.x + fill.width <= width - border && fill.y + fill.height <= height - border,
                "Caption button fills must not cover any title bar border");
            const Point center {fill.x + fill.width * 0.5f, fill.y + fill.height * 0.5f};
            root.dispatchPointerEvent({PointerEventType::Down, center});
            root.dispatchPointerEvent({PointerEventType::Up, center});
        }
        expect(calls == std::array<unsigned, 3> {1, 1, 1}, "Each caption button should still invoke its own action");
    }
    ++testCount;
}

static void testTitleBarCaptionIconStyle()
{
    const auto checkGlyphs = [](TitleBarOptions options, const std::array<float, 4>& expectedWeights,
        const std::array<float, 4>& expectedSizes) {
        TitleBar titleBar(std::move(options));
        Element root(&titleBar);
        TitleBarCanvas canvas;
        root.layout(BoxConstraints::tight({320.0f, 42.0f}), canvas);
        root.paint(canvas);
        expect(canvas.glyphStrokes.size() == expectedWeights.size(),
            "The minimize line, maximize rectangle, and two close diagonals should be drawn");
        for (std::size_t index = 0; index < expectedWeights.size(); ++index)
        {
            expectNear(canvas.glyphStrokes[index].weight, expectedWeights[index],
                "Each caption glyph should use the configured stroke width");
            expectNear(canvas.glyphStrokes[index].horizontalSpan, expectedSizes[index] * 0.56f,
                "Each caption glyph should keep its configured size");
        }
    };

    checkGlyphs({.title = "Default caption"}, {1.7f, 1.5f, 1.8f, 1.8f},
        {15.0f, 14.0f, 14.0f, 14.0f});
    checkGlyphs({.title = "Custom caption", .captionIconSize = 19.0f, .captionIconStrokeWidth = 1.5f},
        {1.5f, 1.5f, 1.5f, 1.5f}, {19.0f, 19.0f, 19.0f, 19.0f});
    ++testCount;
}

static void testTitleBarCustomSlotsRespondToClicks()
{
    unsigned leadingClicks {}, trailingClicks {}, drags {};
    const auto control = [](const char* label, float width, unsigned& clicks) {
        return Button({
            .label = label,
            .onTap = [&clicks] { ++clicks; },
            .style = ButtonStyle {.width = width, .height = 28.0f},
        });
    };
    TitleBar titleBar({
        .title = "Custom caption",
        .leading = [&] { return control("L", 32.0f, leadingClicks); },
        .trailing = [&] { return control("Action", 64.0f, trailingClicks); },
        .captionIconSize = 19.0f,
    });
    Element root(&titleBar, {}, {.beginMoveDrag = [&] { ++drags; }});
    TitleBarCanvas canvas;
    root.layout(BoxConstraints::tight({380.0f, 42.0f}), canvas);
    root.paint(canvas);
    const auto click = [&root](Point point) {
        root.dispatchPointerEvent({PointerEventType::Down, point});
        root.dispatchPointerEvent({PointerEventType::Up, point});
    };
    const auto findControl = [&canvas](float width) {
        return std::ranges::find_if(canvas.fills, [width](const Rect& fill) {
            return std::fabs(fill.width - width) <= 0.001f;
        });
    };
    const auto leading = findControl(32.0f);
    const auto trailing = findControl(64.0f);
    expect(leading != canvas.fills.end() && trailing != canvas.fills.end(),
        "Both custom caption slots should draw their controls");
    expect(leading->x >= 1.0f && leading->x + leading->width < trailing->x &&
        trailing->x + trailing->width <= 380.0f - 3.0f * 46.0f - 1.0f,
        "Custom caption slots should leave the window controls docked at the right border");
    click({leading->x + leading->width * 0.5f, leading->y + leading->height * 0.5f});
    click({trailing->x + trailing->width * 0.5f, trailing->y + trailing->height * 0.5f});
    expect(leadingClicks == 1 && trailingClicks == 1 && drags == 0,
        "Slot buttons should receive clicks without starting a window drag");
    click({150.0f, 21.0f});
    expect(drags == 1, "The caption between custom slots should still move the window");
    ++testCount;
}

class GradientCanvas final : public LayoutCanvas
{
public:
    void fillRoundedRect(const Rect&, float, const Paint&) override { operations.push_back('B'); }
    void fillPath(const Path&, const Paint&) override { operations.push_back('O'); }

    void fillLinearGradient(const Rect& rect, const LinearGradient& gradient, float radius) override
    {
        operations.push_back('G');
        area = rect;
        stopCount = gradient.stops.size();
        cornerRadius = radius;
    }

    std::string operations;
    Rect area;
    std::size_t stopCount {};
    float cornerRadius {};
};

static void testDecorationPaintsRoundedGradient()
{
    const auto paintDecoration = [](const BoxDecoration& decoration) {
        auto box = Container({.decoration = decoration});
        Element root(&box);
        GradientCanvas canvas;
        root.layout(BoxConstraints::tight({140.0f, 42.0f}), canvas);
        root.paint(canvas);
        expectNear(canvas.area.width, canvas.stopCount > 0 ? 140.0f : 0.0f,
            "The gradient should use the full decoration bounds");
        return std::pair {canvas.operations, canvas.cornerRadius};
    };
    const BoxDecoration decoration {
        .color = Colors::white,
        .border = Border::all(Colors::black),
        .borderRadius = 8.0f,
        .gradient = LinearGradient{.stops = {
            {0.0f, rgb(75, 150, 240)},
            {0.5f, rgba(101, 186, 125, 128)},
            {1.0f, rgb(255, 200, 80)},
        }},
    };
    const auto [operations, radius] = paintDecoration(decoration);
    expect(operations == "BGO", "Gradient should paint over the base color and under the border");
    expectNear(radius, 8.0f, "Gradient should use the decoration's corner radius");
    BoxDecoration invalid = decoration;
    invalid.gradient->stops[1].position = 1.1f;
    GradientCanvas fallback;
    fallback.Canvas::fillLinearGradient({0.0f, 0.0f, 140.0f, 42.0f}, *invalid.gradient, 8.0f);
    expect(fallback.operations.empty(), "The default Canvas must ignore invalid gradient stops");
    fallback.Canvas::fillLinearGradient({0.0f, 0.0f, 140.0f, 42.0f}, *decoration.gradient, 8.0f);
    expect(fallback.operations == "B", "The default Canvas should use a solid first-stop fallback");
    ++testCount;
}

static void testFixedExtentList()
{
    const auto itemBuilder = [](std::size_t) -> WidgetObject {
        return SizedBox({.width = 10.0f, .height = 50.0f});
    };
    const auto rejects = [](ListViewOptions options) {
        try
        {
            (void)ListView::fixedExtent(std::move(options));
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    expect(rejects({.itemBuilder = itemBuilder}), "fixed-extent lists must specify a row height");
    expect(rejects({.itemExtent = 50.0f}), "fixed-extent lists must specify a builder");
    expect(rejects({.itemBuilder = itemBuilder, .itemExtent = 0.0f}),
        "fixed-extent lists must reject a zero row height");
    expect(rejects({.itemBuilder = itemBuilder, .itemExtent = std::numeric_limits<float>::infinity()}),
        "fixed-extent lists must reject a non-finite row height");
    expect(rejects({.itemBuilder = itemBuilder, .itemExtent = 50.0f,
        .children = Children(SizedBox(SizedBoxOptions {}))}),
        "fixed-extent lists must reject static children");

    auto list = ListView::fixedExtent({
        .itemCount = 1000,
        .itemBuilder = itemBuilder,
        .itemExtent = 50.0f,
        .itemKey = [](std::size_t index) { return 1000 - index; },
    });
    Element element(&list);
    BuildContext context(element);
    const WidgetList children = list.buildChildren(context);
    expect(children.size() >= 2 && children.size() < 1000,
        "fixed-extent list should build only a window of rows");
    expect(children[0]->reconciliationId() == std::size_t{1000} &&
        children[1]->reconciliationId() == std::size_t{999},
        "builder list rows should reconcile with their supplied keys");

    auto tinyRows = ListView::fixedExtent({
        .itemCount = 3,
        .itemBuilder = itemBuilder,
        .itemExtent = std::numeric_limits<float>::min(),
    });
    Element tinyElement(&tinyRows);
    BuildContext tinyContext(tinyElement);
    expect(tinyRows.buildChildren(tinyContext).size() == 3,
        "a viewport covering more rows than representable should clamp to the item count");
    ++testCount;
}

struct VariableListRowProbe
{
    std::size_t builds {};
    std::size_t layouts {};
    std::size_t state {};
    const Element* element {};
    MountToken mount;

    [[nodiscard]] Rect bounds() const
    {
        expect(mount.mounted(), "the requested row should be retained");
        const auto bounds = element->boundsInWindow();
        expect(bounds.has_value(), "the requested row should be laid out");
        return *bounds;
    }
};

class TestVariableListRow final : public Widget
{
public:
    TestVariableListRow(float height, VariableListRowProbe& observed, std::size_t& nextState,
        std::optional<float> narrowHeight = std::nullopt)
        : m_height(height), m_observed(observed), m_nextState(nextState), m_narrowHeight(narrowHeight)
    {
        ++m_observed.builds;
    }

    void setHeight(float height)
    {
        m_height = height;
        markNeedsLayout();
    }

    WidgetObject build(BuildContext& context) override
    {
        auto& state = context.state<std::size_t>();
        if (state == 0)
        {
            state = ++m_nextState;
        }
        m_observed.state = state;
        m_observed.element = &context.element();
        m_observed.mount = mountToken();
        return {};
    }

    [[nodiscard]] Size layoutSize(
        const BoxConstraints& constraints, const Size&, const Size&) const override
    {
        ++m_observed.layouts;
        const float height = constraints.maxWidth < 250.0f ? m_narrowHeight.value_or(m_height) : m_height;
        return constraints.constrain({10.0f, height});
    }

private:
    float m_height;
    VariableListRowProbe& m_observed;
    std::size_t& m_nextState;
    std::optional<float> m_narrowHeight;
};

static void testVariableExtentListVirtualizesAndCaches()
{
    constexpr std::size_t rowCount = 10000;
    constexpr float estimate = 40.0f;
    constexpr float spacing = 3.0f;
    constexpr EdgeInsets padding {0.0f, 7.0f, 0.0f, 11.0f};
    constexpr std::array<float, 4> shorterRows {20.0f, 30.0f, 25.0f, 20.0f};
    constexpr float measuredDelta = -65.0f;
    std::unordered_map<std::size_t, VariableListRowProbe> observed;
    std::size_t nextState {};
    ScrollController controller;
    ListView list({
        .controller = &controller,
        .itemCount = rowCount,
        .itemBuilder = [&](std::size_t index) {
            const float height = index < shorterRows.size() ? shorterRows[index] : estimate;
            return TestVariableListRow(height, observed[index], nextState);
        },
        .cacheExtent = 20.0f,
        .padding = padding,
        .spacing = spacing,
        .estimatedItemExtent = estimate,
    });
    Element root(&list);
    LayoutCanvas canvas;
    const auto viewport = BoxConstraints::tight({300.0f, 110.0f});
    root.layout(viewport, canvas);

    expect(observed.size() <= 10, "initial layout should build only the viewport and its buffer");
    expect(observed.contains(0) && observed.contains(3), "initial layout should build the visible rows");
    expectNear(observed.at(0).bounds().height, 20.0f, "the estimate must not force a row height");
    expectNear(observed.at(0).bounds().y, 7.0f, "the first row should include top padding");
    expectNear(observed.at(3).bounds().y, 91.0f,
        "one layout should cover rows revealed when estimates shrink");
    const float measuredContent = padding.vertical() + rowCount * estimate
        + (rowCount - 1) * spacing + measuredDelta;
    expectNear(controller.contentExtent(), measuredContent,
        "the scroll extent should combine measured heights, unmeasured estimates, padding and spacing");

    const std::size_t rowOneBuilds = observed.at(1).builds;
    const std::size_t rowOneLayouts = observed.at(1).layouts;
    controller.jumpTo(8.0f);
    root.layout(viewport, canvas);
    expectNear(observed.at(0).bounds().y, -1.0f, "scrolling should reposition the retained rows");
    expect(observed.at(1).builds == rowOneBuilds && observed.at(1).layouts == rowOneLayouts,
        "scrolling within the same window should reuse clean rows");

    constexpr std::size_t target = 7000;
    const float targetTop = padding.top + target * (estimate + spacing) + measuredDelta;
    const std::size_t initialBuilds = observed.size();
    controller.jumpTo(targetTop + 8.0f);
    root.layout(viewport, canvas);
    expect(observed.size() <= initialBuilds + 10 && !observed.contains(target / 2),
        "jumping deep into the list must not build or lay out intermediate rows");
    expect(observed.contains(target), "a deep jump should build the destination rows");
    expectNear(observed.at(target).bounds().y, -8.0f,
        "the jump should account for previously measured rows above the target");
    expect(!observed.at(0).mount.mounted(), "rows outside the buffer should be released");
    expectNear(controller.contentExtent(), measuredContent,
        "releasing offscreen rows should retain their measured heights");
    ++testCount;
}

struct VariableListItem
{
    std::size_t id;
    float height {40.0f};
};

class TestVariableListHost final : public Widget
{
public:
    explicit TestVariableListHost(ScrollController& controller)
        : m_controller(controller)
    {
    }

    void setItems(const std::vector<VariableListItem>& items)
    {
        m_items = std::make_shared<const std::vector<VariableListItem>>(items);
        setState();
    }

    WidgetObject build(BuildContext&) override
    {
        const auto items = m_items;
        return ListView({
            .controller = &m_controller,
            .itemCount = items->size(),
            .itemBuilder = [this, items](std::size_t index) {
                const auto& item = (*items)[index];
                return TestVariableListRow(item.height, observed[item.id], m_nextState);
            },
            .cacheExtent = 100.0f,
            .itemKey = [items](std::size_t index) { return (*items)[index].id; },
            .estimatedItemExtent = 40.0f,
        });
    }

    std::unordered_map<std::size_t, VariableListRowProbe> observed;

private:
    ScrollController& m_controller;
    std::shared_ptr<const std::vector<VariableListItem>> m_items;
    std::size_t m_nextState {};
};

static void testVariableExtentListKeepsScrollAnchor()
{
    ScrollController controller;
    TestVariableListHost list(controller);
    std::vector<VariableListItem> items;
    for (std::size_t index = 0; index < 50; ++index)
    {
        items.push_back({index + 100});
    }
    list.setItems(items);
    Element root(&list);
    LayoutCanvas canvas;
    const auto viewport = BoxConstraints::loose({300.0f, 100.0f});
    root.layout(viewport, canvas);
    controller.jumpTo(90.0f);
    root.layout(viewport, canvas);

    const std::size_t anchor = items[2].id;
    const std::size_t originalState = list.observed.at(anchor).state;
    const std::size_t following = items[3].id;
    const std::size_t followingState = list.observed.at(following).state;
    expectNear(list.observed.at(anchor).bounds().y, -10.0f, "start partway through the anchor row");

    items[0].height = 72.0f;
    const auto& rowAbove = list.observed.at(items[0].id);
    expect(rowAbove.mount.mounted(), "the row above the anchor should be buffered");
    auto* rowWidget = static_cast<TestVariableListRow*>(rowAbove.element->widget());
    rowWidget->setHeight(items[0].height);
    root.layout(viewport, canvas);
    expectNear(controller.offset(), 122.0f, "growth above the viewport should correct the scroll offset");
    expectNear(list.observed.at(anchor).bounds().y, -10.0f, "growth above the viewport should not move the anchor");

    items[2].height = 80.0f;
    list.setItems(items);
    root.layout(viewport, canvas);
    expectNear(controller.offset(), 122.0f, "growing the anchor should preserve its intra-row scroll position");
    expectNear(list.observed.at(following).bounds().y, 70.0f, "later rows should follow the new anchor height");

    std::swap(items[1], items[2]);
    list.setItems(items);
    root.layout(viewport, canvas);
    expectNear(controller.offset(), 82.0f, "the anchor should follow its key when rows move");
    expectNear(list.observed.at(anchor).bounds().y, -10.0f, "the reordered anchor should remain at its screen position");
    expect(list.observed.at(anchor).state == originalState && list.observed.at(following).state == followingState,
        "height changes and reordering should retain mounted keyed row state");

    const std::size_t distantAnchor = items[20].id;
    const std::size_t resizedRow = items[0].id;
    controller.jumpTo(882.0f);
    root.layout(viewport, canvas);
    expectNear(list.observed.at(distantAnchor).bounds().y, -10.0f, "cached heights should affect later rows");
    expect(!list.observed.at(resizedRow).mount.mounted(), "the measured row should be unmounted");
    const std::size_t resizedBuilds = list.observed.at(resizedRow).builds;
    std::swap(items[0], items[30]);
    list.setItems(items);
    root.layout(viewport, canvas);
    expectNear(controller.offset(), 850.0f, "an offscreen height should move with its key");
    expectNear(list.observed.at(distantAnchor).bounds().y, -10.0f, "offscreen reordering should preserve the viewport anchor");
    expect(list.observed.at(resizedRow).builds == resizedBuilds,
        "moving an offscreen measurement should not rebuild its row");

    list.setItems({});
    root.layout(viewport, canvas);
    expectNear(controller.offset(), 0.0f, "removing all rows should clamp the scroll offset to zero");
    expectNear(controller.contentExtent(), 0.0f, "an empty list should release its measured extent");
    expect(!list.observed.at(distantAnchor).mount.mounted(), "an empty list should unmount retained rows");
    ++testCount;
}

static void testVariableExtentListWidthReflow()
{
    constexpr std::array<float, 3> narrowRows {70.0f, 40.0f, 60.0f};
    std::unordered_map<std::size_t, VariableListRowProbe> observed;
    std::size_t nextState {};
    ScrollController controller;
    ListView list({
        .controller = &controller,
        .itemCount = 50,
        .itemBuilder = [&](std::size_t index) {
            const float narrowHeight = index < narrowRows.size() ? narrowRows[index] : 40.0f;
            return TestVariableListRow(40.0f, observed[index], nextState, narrowHeight);
        },
        .cacheExtent = 80.0f,
        .spacing = 12.0f,
        .estimatedItemExtent = 40.0f,
    });
    Element root(&list);
    LayoutCanvas canvas;
    const auto wide = BoxConstraints::tight({300.0f, 100.0f});
    const auto narrow = BoxConstraints::tight({200.0f, 100.0f});
    root.layout(wide, canvas);
    controller.jumpTo(114.0f);
    root.layout(wide, canvas);
    const std::size_t anchorState = observed.at(2).state;

    root.layout(narrow, canvas);
    expectNear(controller.offset(), 144.0f, "width-dependent growth above the anchor should shift the offset");
    expectNear(observed.at(2).bounds().y, -10.0f, "the viewport anchor should survive width reflow");
    expectNear(observed.at(2).bounds().height, 60.0f, "narrower constraints should update cached row heights");
    expectNear(observed.at(3).bounds().y, 62.0f, "next rows should follow the reflowed height and spacing");

    root.layout(wide, canvas);
    expectNear(controller.offset(), 114.0f, "restored width should replace previously cached heights");
    expectNear(observed.at(2).bounds().y, -10.0f, "expanding the width should preserve the same anchor");
    expect(observed.at(2).state == anchorState, "reflow should preserve the retained row's state");

    controller.jumpTo(45.0f);
    root.layout(wide, canvas);
    expectNear(observed.at(1).bounds().y, 7.0f, "the viewport should start in the gap before a visible row");
    root.layout(narrow, canvas);
    expectNear(controller.offset(), 75.0f, "reflow should move the scroll offset within the same gap");
    expectNear(observed.at(1).bounds().y, 7.0f, "reflow inside a gap should preserve the next row's position");
    ++testCount;
}

static void testVariableExtentListSingleRow()
{
    VariableListRowProbe observed;
    std::size_t nextState {};
    ScrollController controller;
    controller.jumpTo(1000.0f);
    ListView list({
        .controller = &controller,
        .itemCount = 1,
        .itemBuilder = [&](std::size_t) { return TestVariableListRow(25.0f, observed, nextState); },
        .cacheExtent = 0.0f,
        .padding = {0.0f, 17.0f, 0.0f, 29.0f},
        .spacing = 10.0f,
        .estimatedItemExtent = 100.0f,
    });
    Element root(&list);
    LayoutCanvas canvas;
    root.layout(BoxConstraints::tight({300.0f, 100.0f}), canvas);
    expect(observed.builds == 1 && observed.layouts == 1, "the only row should be built and laid out once");
    expectNear(observed.bounds().y, 17.0f, "the only row should appear after top padding");
    expectNear(controller.contentExtent(), 71.0f, "a single row should include padding without inter-row spacing");
    expectNear(controller.offset(), 0.0f, "initial scroll should clamp after measuring a shorter single row");
    ++testCount;
}

static void testListItems()
{
    std::vector<std::size_t> values {30, 10, 20};
    std::vector<std::size_t> built;
    const auto build = [&built](std::size_t value) {
        built.push_back(value);
        return SizedBox({.width = 10.0f, .height = 50.0f});
    };

    auto object = ListView::items(values, {.itemExtent = 50.0f}, build, std::identity{});
    values.clear();
    expect(built.empty(), "item factories should defer building rows");
    auto widget = std::move(object).take();
    auto* list = dynamic_cast<ListView*>(widget.get());
    expect(list != nullptr, "a nonempty item snapshot should yield a list");
    Element element(list);
    BuildContext context(element);
    const auto children = list->buildChildren(context);
    expect(built == std::vector<std::size_t>({30, 10, 20}), "builders should receive snapshot values in order");
    expect(children.size() == 3 && children[0]->reconciliationId() == std::size_t{30}
        && children[1]->reconciliationId() == std::size_t{10},
        "stable row keys should be derived from the same snapshot as the builders");

    auto noKey = ListView::items(std::vector<std::size_t> {42}, {.itemExtent = 50.0f}, build);
    auto noKeyWidget = std::move(noKey).take();
    auto* noKeyList = dynamic_cast<ListView*>(noKeyWidget.get());
    expect(noKeyList != nullptr, "item factories should accept an omitted key renderer");
    Element noKeyElement(noKeyList);
    BuildContext noKeyContext(noKeyElement);
    const auto noKeyChildren = noKeyList->buildChildren(noKeyContext);
    expect(noKeyChildren.size() == 1 && noKeyChildren[0]->reconciliationId() == std::size_t{0},
        "rows should use their position if no key is provided");

    auto empty = ListView::items(std::vector<std::size_t>{},
        {.itemExtent = 50.0f, .empty = Text({.value = "No matching items"})}, build);
    auto emptyWidget = std::move(empty).take();
    expect(dynamic_cast<Text*>(emptyWidget.get()) != nullptr && built.size() == 4,
        "an empty snapshot should return its fallback without building rows");

    bool rejectedExtent = false;
    try
    {
        (void)ListView::items(std::vector<std::size_t>{}, {.empty = Text({.value = "Empty"})}, build);
    }
    catch (const std::invalid_argument&)
    {
        rejectedExtent = true;
    }
    expect(rejectedExtent, "the item factory should validate row extent even for empty snapshots");
    ++testCount;
}

struct TestListRecord
{
    std::string id;
    std::size_t numericId;
};

struct TestListState
{
    std::unordered_map<std::string, std::size_t> rowStates;
    std::size_t nextState {};
};

class TestListRow final : public Widget
{
public:
    TestListRow(std::string id, TestListState& observed)
        : m_id(std::move(id)), m_observed(observed) {}

    WidgetObject build(BuildContext& context) override
    {
        auto& state = context.state<std::size_t>();
        if (state == 0)
        {
            state = ++m_observed.nextState;
        }
        m_observed.rowStates[m_id] = state;
        return {};
    }

private:
    std::string m_id;
    TestListState& m_observed;
};

class TestKeyedList final : public Widget
{
public:
    explicit TestKeyedList(bool variableExtent)
        : m_variableExtent(variableExtent)
    {
    }

    void setItems(std::vector<TestListRecord> values, bool numericKeys = false)
    {
        setState([&] {
            snapshot = std::make_shared<const std::vector<TestListRecord>>(std::move(values));
            m_numericKeys = numericKeys;
            builtItems.clear();
        });
    }

    WidgetObject build(BuildContext&) override
    {
        const auto row = [this](const TestListRecord& item) {
            builtItems.push_back(&item);
            return TestListRow(item.id, observed);
        };
        ListViewItemsOptions options = m_variableExtent
            ? ListViewItemsOptions {.estimatedItemExtent = 50.0f}
            : ListViewItemsOptions {.itemExtent = 50.0f};
        if (m_numericKeys)
        {
            return ListView::items(snapshot, std::move(options), row,
                [](const TestListRecord& item) { return item.numericId; });
        }
        return ListView::items(snapshot, std::move(options), row,
            [](const TestListRecord& item) -> std::string_view { return item.id; });
    }

    std::shared_ptr<const std::vector<TestListRecord>> snapshot;
    std::vector<const TestListRecord*> builtItems;
    TestListState observed;

private:
    bool m_variableExtent;
    bool m_numericKeys {};
};

static void testStringListKeyReconciliation(bool variableExtent)
{
    TestKeyedList list(variableExtent);
    list.setItems({{"1", 1}, {"JOB-2", 2}, {"job-2", 3}});
    Element root(&list);
    LayoutCanvas canvas;
    const auto constraints = BoxConstraints::tight({300.0f, 240.0f});
    root.layout(constraints, canvas);
    const auto original = list.observed.rowStates;
    expect(original.size() == 3, "all three rows should initialize their state");
    expect(!list.builtItems.empty() && list.builtItems.front() == &list.snapshot->front(),
        "the builder should receive the original shared snapshot without copying items");

    list.setItems({{"job-2", 3}, {"1", 1}, {"JOB-2", 2}});
    root.layout(constraints, canvas);
    expect(list.observed.rowStates == original,
        "reordering should keep state with each exact text key, including case differences");

    list.setItems({{"1", 1}}, true);
    root.layout(constraints, canvas);
    expect(list.observed.rowStates.at("1") != original.at("1"),
        "the text key '1' and numeric key 1 should have separate identities");
    ++testCount;
}

int main()
{
    try
    {
        testBoxConstraints();
        testDirtyRegion();
        testPathCommands();
        testWidgetObjectOwnership();
        testStyleHelpers();
        testTextWeightChangesLayoutAndPaint();
        testWeightedTextForwardsToLegacyCanvas();
        testMenuControlsUseLabelWeights();
        testFlexSpacing();
        testTitleBarKeepsCaptionControlsInsideBorder();
        testTitleBarCaptionIconStyle();
        testTitleBarCustomSlotsRespondToClicks();
        testDecorationPaintsRoundedGradient();
        testFixedExtentList();
        testVariableExtentListVirtualizesAndCaches();
        testVariableExtentListKeepsScrollAnchor();
        testVariableExtentListWidthReflow();
        testVariableExtentListSingleRow();
        testListItems();
        testStringListKeyReconciliation(false);
        testStringListKeyReconciliation(true);
        std::cout << "Passed " << testCount << " core tests\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Core test failed: " << exception.what() << '\n';
        return 1;
    }
}
