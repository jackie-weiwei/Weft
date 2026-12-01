#include "weft_win32.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <utility>

namespace
{
constexpr Color paper = rgb(241, 240, 255);
constexpr Color ink = rgb(32, 29, 67);
constexpr Color muted = rgb(92, 88, 125);
constexpr Color rule = rgb(221, 218, 244);
constexpr Color cobalt = rgb(56, 59, 217);
constexpr Color white = rgb(255, 255, 255);

struct Palette
{
    const char* tab;
    const char* name;
    std::array<Color, 4> colors;
};

constexpr std::array palettes {
    Palette {"Electric", "Electric Bloom", {rgb(51, 65, 229), rgb(255, 230, 78), rgb(255, 103, 179), rgb(206, 195, 255)}},
    Palette {"Citrus", "Citrus Club", {rgb(255, 113, 59), rgb(255, 227, 88), rgb(17, 116, 90), rgb(255, 244, 210)}},
    Palette {"Sorbet", "Poolside Sorbet", {rgb(255, 177, 216), rgb(37, 75, 208), rgb(255, 94, 80), rgb(186, 247, 226)}},
};
constexpr std::array roles {"Background", "Sun", "Ribbon", "Detail"};

Text label(std::string value, float size, Color color = ink, std::string font = "Segoe UI")
{
    return Text({.value = std::move(value), .style = TextStyle {color, size, std::move(font)}});
}

Color mix(Color from, Color to, float amount)
{
    const auto blend = [amount](unsigned char a, unsigned char b) {
        return static_cast<unsigned char>(std::lround(std::lerp(static_cast<float>(a), static_cast<float>(b), amount)));
    };
    return rgb(blend(from.red, to.red), blend(from.green, to.green), blend(from.blue, to.blue));
}

Color adjusted(Color base, float lightness)
{
    return lightness < 0.5f
        ? mix(base, Colors::black, 1.0f - 2.0f * lightness)
        : mix(base, white, 2.0f * lightness - 1.0f);
}

std::string hex(Color color)
{
    return std::format("#{:02X}{:02X}{:02X}", color.red, color.green, color.blue);
}

float luminance(Color color)
{
    const auto linear = [](unsigned char channel) {
        const float srgb = channel / 255.0f;
        return srgb <= 0.04045f ? srgb / 12.92f : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126f * linear(color.red) + 0.7152f * linear(color.green) + 0.0722f * linear(color.blue);
}

ButtonStyle action(float width, bool selected = false)
{
    return {
        .width = width, .height = 38.0f, .padding = EdgeInsets::symmetric(6.0f, 5.0f),
        .decoration = {selected ? cobalt : paper, Border::all(selected ? cobalt : rule), 9.0f},
        .hoverDecoration = {selected ? rgb(42, 44, 196) : rgb(229, 224, 253), Border::all(cobalt), 9.0f},
        .pressedDecoration = {selected ? rgb(35, 35, 157) : rgb(220, 214, 251), Border::all(cobalt), 9.0f},
        .textStyle = {selected ? white : ink, 13.0f, "Segoe UI Semibold"},
        .focusBorderColor = rgb(230, 50, 137),
    };
}

void paintPoster(Canvas& canvas, const Size& size, std::array<Color, 4> colors, Color text, const char* name)
{
    const auto [background, sun, ribbon, detail] = colors;
    canvas.fillRoundedRect({0.0f, 0.0f, size.width, size.height}, 20.0f, {background});
    if (size.width < 280.0f || size.height < 170.0f)
    {
        return;
    }

    const auto point = [size](float x, float y) {
        return Point {x * size.width, y * size.height};
    };
    const auto circle = [&canvas](Point center, float radius, Color color) {
        canvas.fillRoundedRect({center.x - radius, center.y - radius, radius * 2, radius * 2}, radius, {color});
    };
    const float radius = (std::min)(size.width * 0.19f, size.height * 0.31f);
    const Point center = point(0.75f, 0.48f);
    circle(center, radius, sun);
    circle(point(0.9f, 0.22f), radius * 0.23f, detail);
    circle(point(0.59f, 0.74f), radius * 0.10f, detail);
    circle(point(0.9f, 0.77f), radius * 0.07f, sun);
    for (int stripe = 0; stripe < 3; ++stripe)
    {
        const float offset = 0.045f * static_cast<float>(stripe);
        Path wave;
        wave.moveTo(point(0.54f, 0.55f + offset))
            .cubicTo(point(0.66f, 0.84f + offset), point(0.74f, 0.17f + offset), point(0.87f, 0.47f + offset))
            .cubicTo(point(0.91f, 0.55f + offset), point(0.94f, 0.57f + offset), point(0.956f, 0.55f + offset));
        canvas.drawPath(wave, {ribbon, 5.0f});
    }

    const float headline = (std::min)(size.width * 0.105f, size.height * 0.205f);
    const float inset = (std::min)(34.0f, size.width * 0.065f);
    canvas.drawText(name, {inset, 28.0f}, {text}, 15.0f, "Segoe UI Semibold");
    canvas.drawText("Make it", {inset, size.height * 0.29f}, {text}, headline, "Segoe UI Black");
    canvas.drawText("vivid.", {inset, size.height * 0.29f + headline * 0.98f}, {text}, headline, "Segoe UI Black");
    const auto ratio = std::format("{:.1f}:1 text contrast",
        (std::max)(luminance(text) + 0.05f, luminance(background) + 0.05f) /
        (std::min)(luminance(text) + 0.05f, luminance(background) + 0.05f));
    canvas.drawText(ratio, {inset, size.height - 49.0f}, {text}, 14.0f, "Segoe UI");
}

class ColorLab final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        auto colors = palettes[m_preset].colors;
        for (std::size_t role = 0; role < colors.size(); ++role)
        {
            colors[role] = adjusted(colors[role], m_lightness[role]);
        }
        const Color posterInk = luminance(colors[0]) < 0.179f ? white : Colors::black;
        return Scaffold({
            .appBar = TitleBar({.title = "Weft Color Lab"}),
            .body = Padding({
                .padding = EdgeInsets::all(26.0f),
                .child = Column({
                    .crossAxisAlignment = CrossAxisAlignment::Stretch,
                    .children = Children(
                        Column({
                            .mainAxisSize = MainAxisSize::Min,
                            .crossAxisAlignment = CrossAxisAlignment::Start,
                            .children = Children(
                                label("Color Lab", 43.0f, ink, "Segoe UI Semibold"),
                                label("Build a palette and see it on a live poster.", 16.0f, muted)),
                            .spacing = 3.0f,
                        }),
                        Expanded(Row({
                            .children = Children(
                                Expanded(Column({
                                    .crossAxisAlignment = CrossAxisAlignment::Stretch,
                                    .children = Children(
                                        Expanded(CustomPaint({
                                            .painter = [colors, posterInk, name = palettes[m_preset].name]
                                                (Canvas& canvas, const Size& size) { paintPoster(canvas, size, colors, posterInk, name); },
                                        })),
                                        Row({
                                            .children = Children(
                                                Expanded(swatch(0, colors[0])), Expanded(swatch(1, colors[1])),
                                                Expanded(swatch(2, colors[2])), Expanded(swatch(3, colors[3]))),
                                            .spacing = 10.0f,
                                        })),
                                    .spacing = 14.0f,
                                })),
                                controls(colors[m_role])),
                            .spacing = 18.0f,
                        }))),
                    .spacing = 19.0f,
                }),
            }),
            .backgroundColor = paper,
        });
    }

private:
    WidgetObject swatch(std::size_t role, Color color)
    {
        const bool selected = m_role == role;
        auto style = action(125.0f);
        style.height = 91.0f;
        style.padding = EdgeInsets::all(9.0f);
        style.decoration = {white, Border::all(selected ? cobalt : rule, selected ? 2.0f : 1.0f), 12.0f};
        style.hoverDecoration = {rgb(250, 248, 255), Border::all(cobalt), 12.0f};
        style.pressedDecoration = {paper, Border::all(cobalt), 12.0f};
        return Button({
            .contentBuilder = [role, color] {
                return Column({
                    .mainAxisSize = MainAxisSize::Min,
                    .crossAxisAlignment = CrossAxisAlignment::Stretch,
                    .children = Children(
                        Container({.height = 25.0f, .color = color, .borderRadius = 5.0f}),
                        label(roles[role], 12.0f, ink, "Segoe UI Semibold"),
                        label(hex(color), 11.0f, muted, "Consolas")),
                    .spacing = 3.0f,
                });
            },
            .onTap = [this, role] {
                setState([&] {
                    m_role = role;
                    m_feedback.clear();
                });
            },
            .style = style,
        });
    }

    WidgetObject preset(std::size_t index)
    {
        return Button({
            .label = palettes[index].tab,
            .onTap = [this, index] {
                setState([&] {
                    m_preset = index;
                    m_lightness.fill(0.5f);
                    m_feedback.clear();
                });
            },
            .style = action(85.0f, index == m_preset),
        });
    }

    WidgetObject controls(Color current)
    {
        const Color base = palettes[m_preset].colors[m_role];
        const auto value = hex(current);
        return Container({
            .width = 318.0f,
            .decoration = BoxDecoration {white, Border::all(rule), 18.0f},
            .padding = EdgeInsets::all(19.0f),
            .child = Column({
                .crossAxisAlignment = CrossAxisAlignment::Stretch,
                .children = Children(
                    label("Palette presets", 21.0f, ink, "Segoe UI Semibold"),
                    Row({.children = Children(Expanded(preset(0)), Expanded(preset(1)), Expanded(preset(2))), .spacing = 6.0f}),
                    Container({.height = 1.0f, .color = rule}),
                    Row({
                        .children = Children(
                            Container({.width = 46.0f, .height = 46.0f, .color = current, .border = Border::all(rule),
                                .borderRadius = 9.0f}),
                            Column({
                                .mainAxisSize = MainAxisSize::Min,
                                .crossAxisAlignment = CrossAxisAlignment::Start,
                                .children = Children(label(roles[m_role], 13.0f, muted),
                                    label(value, 24.0f, ink, "Consolas")),
                            })),
                        .spacing = 12.0f,
                    }),
                    Column({
                        .mainAxisSize = MainAxisSize::Min,
                        .crossAxisAlignment = CrossAxisAlignment::Stretch,
                        .children = Children(
                            Row(Children(label("Lightness", 14.0f, ink, "Segoe UI Semibold"), Spacer(),
                                label(std::format("{:.0f}%", m_lightness[m_role] * 100.0f), 13.0f, muted))),
                            Slider({
                                .value = m_lightness[m_role],
                                .onChanged = [this](float lightness) {
                                    setState([&] {
                                        m_lightness[m_role] = lightness;
                                        m_feedback.clear();
                                    });
                                },
                                .width = 278.0f,
                                .style = SliderStyle {.trackColor = rule, .fillColor = cobalt, .thumbColor = white},
                            }),
                            CustomPaint({
                                .width = 278.0f, .height = 28.0f,
                                .painter = [base](Canvas& canvas, const Size& size) {
                                    constexpr float gap = 3.0f;
                                    const float width = (size.width - gap * 6.0f) / 7.0f;
                                    if (width <= 0.0f) return;
                                    for (int stop = 0; stop < 7; ++stop)
                                    {
                                        const Color tone = adjusted(base, 0.12f + static_cast<float>(stop) * 0.125f);
                                        canvas.fillRoundedRect({(width + gap) * stop, 0.0f, width, size.height}, 4.0f, {tone});
                                    }
                                },
                            })),
                        .spacing = 7.0f,
                    }),
                    Spacer(),
                    Row({.children = Children(
                        Expanded(Button({
                            .label = "Copy hex",
                            .onTap = [this, value] {
                                const bool copied = setClipboardText(value);
                                setState([&] { m_feedback = copied ? "Copied " + value : "Clipboard unavailable"; });
                            },
                            .style = action(177.0f, true),
                        }), 2),
                        Expanded(Button({
                            .label = "Reset",
                            .onTap = [this] {
                                setState([&] {
                                    m_lightness[m_role] = 0.5f;
                                    m_feedback.clear();
                                });
                            },
                            .style = action(85.0f),
                        }))), .spacing = 8.0f}),
                    label(m_feedback.empty() ? "Choose a swatch to edit its tone." : m_feedback, 12.0f, muted)),
                .spacing = 13.0f,
            }),
        });
    }

    std::size_t m_preset {};
    std::size_t m_role {};
    std::array<float, 4> m_lightness {0.5f, 0.5f, 0.5f, 0.5f};
    std::string m_feedback;
};
}

int main()
{
    Win32App app({.window = {.title = "Weft Color Lab", .width = 1020, .height = 685}});
    return app.run(ColorLab{});
}
