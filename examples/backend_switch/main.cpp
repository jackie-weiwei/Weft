#include "weft_win32.h"

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace
{
constexpr Color ink = rgb(21, 37, 47);
constexpr Color muted = rgb(76, 98, 111);
constexpr Color teal = rgb(19, 109, 96);

std::optional<Win32RenderBackend> parseBackend(int argc, char* argv[])
{
    if (argc == 1)
    {
        return Win32RenderBackend::Direct2D;
    }

    constexpr std::string_view prefix = "--backend=";
    const std::string_view option = argv[1];
    std::string_view name;
    if (argc == 3 && option == "--backend")
    {
        name = argv[2];
    }
    else if (argc == 2 && option.starts_with(prefix))
    {
        name = option.substr(prefix.size());
    }

    if (name == "d2d") return Win32RenderBackend::Direct2D;
    if (name == "gdiplus") return Win32RenderBackend::GdiPlus;
    return std::nullopt;
}

void paintPreview(Canvas& canvas, const Size& size, bool showGrid)
{
    canvas.fillRoundedRect({0.0f, 0.0f, size.width, size.height}, 16.0f, {rgb(19, 36, 48)});
    constexpr float inset = 24.0f;
    const float width = size.width - 2.0f * inset;
    const float height = size.height - 2.0f * inset;
    if (width <= 0.0f || height <= 0.0f)
    {
        return;
    }

    const auto point = [width, height](float x, float y) {
        return Point {inset + x * width, inset + y * height};
    };
    if (showGrid)
    {
        const Paint grid {rgb(50, 68, 82)};
        for (int line = 0; line <= 8; ++line)
        {
            const float position = static_cast<float>(line) / 8.0f;
            canvas.drawLine(point(position, 0.0f), point(position, 1.0f), grid);
        }
        for (int line = 0; line <= 4; ++line)
        {
            const float position = static_cast<float>(line) / 4.0f;
            canvas.drawLine(point(0.0f, position), point(1.0f, position), grid);
        }
    }

    const Point last = point(1.0f, 0.21f);
    Path curve;
    curve.moveTo(point(0.0f, 0.76f))
        .cubicTo(point(0.13f, 0.76f), point(0.19f, 0.30f), point(0.31f, 0.39f))
        .cubicTo(point(0.45f, 0.51f), point(0.49f, 0.70f), point(0.60f, 0.52f))
        .cubicTo(point(0.72f, 0.31f), point(0.80f, 0.12f), last);

    Path area = curve;
    area.lineTo(point(1.0f, 1.0f)).lineTo(point(0.0f, 1.0f)).close();
    canvas.fillPath(area, {rgba(46, 181, 147, 61)});
    canvas.drawPath(curve, {rgb(111, 230, 196), 2.6f});
    canvas.fillRoundedRect({last.x - 5.0f, last.y - 5.0f, 10.0f, 10.0f}, 5.0f,
        {rgb(198, 250, 235)});
}

class BackendPreview final : public StatefulWidget
{
public:
    explicit BackendPreview(std::string_view backendName) : m_backendName(backendName) {}

    WidgetObject build(BuildContext&) override
    {
        return Scaffold({
            .appBar = TitleBar({.title = "Weft Backend Switch"}),
            .body = Padding({
                .padding = EdgeInsets::all(26.0f),
                .child = Column({
                    .crossAxisAlignment = CrossAxisAlignment::Stretch,
                    .children = Children(
                        Row({.children = Children(
                            Expanded(Column({
                                .mainAxisSize = MainAxisSize::Min,
                                .crossAxisAlignment = CrossAxisAlignment::Start,
                                .children = Children(
                                    Text({.value = "Rendering preview", .color = ink, .fontSize = 32.0f}),
                                    Text({.value = "Compare the same path and controls on either backend.",
                                        .color = muted, .fontSize = 14.0f})),
                                .spacing = 7.0f,
                            })),
                            Container({
                                .decoration = BoxDecoration {rgb(218, 239, 231), {}, 16.0f},
                                .padding = EdgeInsets::symmetric(13.0f, 7.0f),
                                .child = Text({.value = m_backendName, .color = teal, .fontSize = 14.0f}),
                            })), .spacing = 12.0f}),
                        Expanded(CustomPaint({.painter = [showGrid = m_showGrid](Canvas& canvas, const Size& size) {
                            paintPreview(canvas, size, showGrid);
                        }})),
                        Row({.children = Children(
                            Switch(bind(m_showGrid), {.width = 37.0f, .height = 21.0f, .activeTrackColor = teal}),
                            Text({.value = "Show grid", .color = ink, .fontSize = 14.0f})), .spacing = 9.0f})),
                    .spacing = 18.0f,
                }),
            }),
            .backgroundColor = rgb(240, 245, 246),
        });
    }

private:
    std::string m_backendName;
    bool m_showGrid {true};
};
}

int main(int argc, char* argv[])
{
    const auto backend = parseBackend(argc, argv);
    if (!backend)
    {
        std::fputs("Usage: weft_backend_switch [--backend d2d|gdiplus]\n", stderr);
        return 2;
    }

    const char* name = *backend == Win32RenderBackend::GdiPlus ? "GDI+" : "Direct2D";
    Win32App app({
        .window = {.title = std::string("Weft Backend Switch - ") + name, .width = 780, .height = 450},
        .backend = *backend,
    });
    return app.run(BackendPreview(name));
}
