#include "weft_win32.h"

#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{
constexpr Color workspace = rgb(30, 28, 25);
constexpr Color surface = rgb(41, 38, 33);
constexpr Color inset = rgb(31, 29, 25);
constexpr Color outline = rgb(70, 63, 53);
constexpr Color title = rgb(248, 239, 224);
constexpr Color muted = rgb(181, 166, 145);
constexpr Color accent = rgb(251, 185, 99);
constexpr Color reference = rgb(204, 198, 156);

constexpr float minimumHz = 110.0f;
constexpr float frequencyRange = 770.0f;
constexpr float previewSeconds = 0.008f;
constexpr int previewSamples = 480;

struct Signal
{
    float frequency { 330.0f };
    float gainDb { -3.0f };
    float harmonics { 0.38f };

    [[nodiscard]] float amplitude() const { return std::pow(10.0f, gainDb / 20.0f); }

    [[nodiscard]] float sample(float seconds, float amplitude) const
    {
        const float phase = 2.0f * std::numbers::pi_v<float> * frequency * seconds;
        const float overtones = 0.62f * std::sin(2.0f * phase) +
            0.26f * std::sin(3.0f * phase) + 0.12f * std::sin(4.0f * phase);
        return amplitude * ((1.0f - 0.5f * harmonics) * std::sin(phase) + harmonics * overtones)
            / (1.0f + 0.5f * harmonics);
    }
};

struct Preset
{
    std::string_view name;
    Signal signal;
};

constexpr std::array presets {
    Preset { "Warm Keys", { 330.0f, -3.0f, 0.38f } },
    Preset { "Bright Lead", { 550.0f, -0.5f, 0.86f } },
    Preset { "Soft Bass", { 110.0f, -5.0f, 0.14f } },
};

struct Levels
{
    float peak {};
    float rms {};
};

[[nodiscard]] Levels measure(const Signal& signal)
{
    Levels levels;
    float sumSquares {};
    const float amplitude = signal.amplitude();
    for (int i = 0; i < previewSamples; ++i)
    {
        const float value = signal.sample(static_cast<float>(i) * previewSeconds / previewSamples, amplitude);
        levels.peak = std::fmax(levels.peak, std::abs(value));
        sumSquares += value * value;
    }
    levels.rms = std::sqrt(sumSquares / previewSamples);
    return levels;
}

[[nodiscard]] Text label(std::string value, float size, Color color = title, std::string font = "Segoe UI")
{
    return Text({.value = std::move(value), .style = TextStyle {color, size, std::move(font)}});
}

[[nodiscard]] ButtonStyle buttonStyle(float width, Color foreground, bool selected = false)
{
    return {
        .width = width,
        .height = 36.0f,
        .padding = EdgeInsets::symmetric(10.0f, 5.0f),
        .decoration = {selected ? rgb(86, 59, 34) : surface, Border::all(selected ? accent : outline), 7.0f},
        .hoverDecoration = {rgb(89, 68, 47), Border::all(accent), 7.0f},
        .pressedDecoration = {rgb(106, 79, 53), Border::all(accent), 7.0f},
        .textStyle = {foreground, 13.0f, "Segoe UI Semibold"},
        .focusLayerColor = rgba(251, 185, 99, 35),
        .focusBorderColor = accent,
    };
}

[[nodiscard]] WidgetObject panel(WidgetObject child, std::optional<float> width = std::nullopt)
{
    return Container({
        .width = width,
        .height = 540.0f,
        .decoration = BoxDecoration {surface, Border::all(outline), 13.0f},
        .padding = EdgeInsets::all(22.0f),
        .child = std::move(child),
    });
}

void drawWaveform(Canvas& canvas, const Size& size, const Signal& signal, bool showReference, bool showGrid)
{
    if (size.width < 68.0f || size.height < 84.0f)
    {
        return;
    }

    canvas.fillRoundedRect({0.0f, 0.0f, size.width, size.height}, 8.0f, {inset});
    constexpr float left = 49.0f;
    constexpr float top = 16.0f;
    const float width = size.width - left - 20.0f;
    const float height = size.height - top - 30.0f;
    const float midpoint = top + height / 2.0f;
    constexpr auto gridColor = rgb(59, 53, 45);
    const auto pointAt = [=](float position, float sample) {
        return Point {left + width * position, midpoint - sample * height * 0.5f};
    };

    if (showGrid)
    {
        for (int i = 0; i <= 8; ++i)
        {
            const float x = left + width * i / 8.0f;
            canvas.drawLine({x, top}, {x, top + height}, {gridColor});
        }
        for (int i = 0; i <= 4; ++i)
        {
            const float y = top + height * i / 4.0f;
            canvas.drawLine({left, y}, {left + width, y}, {gridColor});
        }
    }
    canvas.drawLine({left, midpoint}, {left + width, midpoint}, {rgb(93, 83, 70)});

    canvas.drawText("+1.0", {13.0f, top - 6.0f}, {muted}, 11.0f, "Consolas");
    canvas.drawText(" 0.0", {13.0f, midpoint - 6.0f}, {muted}, 11.0f, "Consolas");
    canvas.drawText("-1.0", {13.0f, top + height - 6.0f}, {muted}, 11.0f, "Consolas");
    if (width >= 180.0f)
    {
        for (int i = 0; i <= 4; ++i)
        {
            const float x = left + width * i / 4.0f - (i == 4 ? 21.0f : 0.0f);
            canvas.drawText(std::format("{} ms", i * 2), {x, top + height + 6.0f}, {muted}, 11.0f, "Consolas");
        }
    }

    const float amplitude = signal.amplitude();
    Path wave;
    Path area;
    Path fundamental;
    area.moveTo(pointAt(0.0f, 0.0f));
    wave.moveTo(pointAt(0.0f, 0.0f));
    fundamental.moveTo(pointAt(0.0f, 0.0f));
    for (int i = 1; i <= previewSamples; ++i)
    {
        const float progress = static_cast<float>(i) / previewSamples;
        const float seconds = progress * previewSeconds;
        const Point position = pointAt(progress, signal.sample(seconds, amplitude));
        wave.lineTo(position);
        area.lineTo(position);
        if (showReference)
        {
            const float phase = 2.0f * std::numbers::pi_v<float> * signal.frequency * seconds;
            fundamental.lineTo(pointAt(progress, amplitude * std::sin(phase)));
        }
    }
    area.lineTo(pointAt(1.0f, 0.0f)).close();
    canvas.fillPath(area, {rgba(251, 185, 99, 32)});
    if (showReference)
    {
        canvas.drawPath(fundamental, {rgba(reference.red, reference.green, reference.blue, 123), 1.0f});
    }
    canvas.drawPath(wave, {rgba(251, 185, 99, 34), 6.0f});
    canvas.drawPath(wave, {accent, 2.2f});
}

[[nodiscard]] WidgetObject readout(std::string name, std::string value)
{
    return Container({
        .height = 71.0f,
        .decoration = BoxDecoration {inset, Border::all(outline), 8.0f},
        .padding = EdgeInsets::symmetric(12.0f, 9.0f),
        .child = Column({
            .mainAxisSize = MainAxisSize::Min,
            .crossAxisAlignment = CrossAxisAlignment::Start,
            .children = Children(label(std::move(name), 12.0f, muted),
                                 label(std::move(value), 20.0f, title, "Consolas")),
            .spacing = 5.0f,
        }),
    });
}

[[nodiscard]] WidgetObject legend(Color color, std::string value)
{
    return Row({
        .mainAxisSize = MainAxisSize::Min,
        .children = Children(Container({.width = 12.0f, .height = 3.0f, .color = color, .borderRadius = 1.5f}),
                             label(std::move(value), 12.0f, muted)),
        .spacing = 6.0f,
    });
}

class SignalStudio final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        const Signal signal = currentSignal();
        const Levels levels = measure(signal);
        return Scaffold({
            .appBar = windowBar(),
            .body = Padding({
                .padding = EdgeInsets::symmetric(34.0f, 26.0f),
                .child = Column({
                    .mainAxisSize = MainAxisSize::Min,
                    .crossAxisAlignment = CrossAxisAlignment::Stretch,
                    .children = Children(
                        Row({.children = Children(
                            Column({
                                .mainAxisSize = MainAxisSize::Min,
                                .crossAxisAlignment = CrossAxisAlignment::Start,
                                .children = Children(label("Signal Studio", 42.0f, title, "Segoe UI Semibold"),
                                                     label("Shape a signal and see how its harmonics change.", 15.0f, muted)),
                                .spacing = 3.0f,
                            }),
                            Spacer(),
                            presetButton(0), presetButton(1), presetButton(2)),
                            .spacing = 8.0f}),
                        Row({.children = Children(Expanded({.child = preview(signal, levels)}), controls(signal, levels)),
                             .spacing = 16.0f})),
                    .spacing = 22.0f,
                }),
            }),
            .backgroundColor = workspace,
        });
    }

private:
    [[nodiscard]] Signal currentSignal() const
    {
        return {minimumHz + m_frequency * frequencyRange, -18.0f + m_gain * 18.0f, m_harmonics};
    }

    [[nodiscard]] WidgetObject windowBar()
    {
        auto chrome = [](IconKind kind, VoidCallback activate) -> WidgetObject {
            return Button({
                .contentBuilder = [kind] { return Icon(kind, 13.0f, title, 1.4f); },
                .onTap = std::move(activate),
                .style = buttonStyle(38.0f, title),
            });
        };
        return Container({
            .height = 51.0f,
            .decoration = BoxDecoration {inset, Border::all(outline)},
            .padding = EdgeInsets::symmetric(12.0f, 5.0f),
            .child = Row({
                .children = Children(
                    Expanded({.child = GestureDetector({
                        .onDown = [this] { beginWindowDrag(); },
                        .child = Container({
                            .height = 40.0f,
                            .padding = EdgeInsets::symmetric(11.0f, 0.0f),
                            .alignment = Alignments::centerLeft,
                            .child = Row({.children = Children(
                                Container({.width = 8.0f, .height = 8.0f, .color = accent, .borderRadius = 4.0f}),
                                label("Weft", 14.0f, title, "Segoe UI Semibold"),
                                label("/", 14.0f, muted), label("Signal Generator", 13.0f, muted)),
                                .spacing = 9.0f}),
                        }),
                    })}),
                    chrome(IconKind::Minimize, [this] { minimizeWindow(); }),
                    chrome(IconKind::Maximize, [this] { toggleMaximizeRestoreWindow(); }),
                    chrome(IconKind::Close, [this] { closeWindow(); })),
                .spacing = 6.0f,
            }),
        });
    }

    [[nodiscard]] WidgetObject presetButton(std::size_t index)
    {
        const Preset& preset = presets[index];
        const Signal signal = currentSignal();
        const bool selected = std::abs(signal.frequency - preset.signal.frequency) < 0.01f &&
            std::abs(signal.gainDb - preset.signal.gainDb) < 0.01f && signal.harmonics == preset.signal.harmonics;
        return Button({
            .label = std::string(preset.name),
            .onTap = [this, seed = preset.signal] {
                setState([&] {
                    m_frequency = (seed.frequency - minimumHz) / frequencyRange;
                    m_gain = (seed.gainDb + 18.0f) / 18.0f;
                    m_harmonics = seed.harmonics;
                });
            },
            .style = buttonStyle(105.0f, selected ? accent : title, selected),
        });
    }

    [[nodiscard]] WidgetObject preview(const Signal& signal, const Levels& levels) const
    {
        const bool showReference = m_showReference;
        const bool showGrid = m_showGrid;
        return panel(Column({
            .mainAxisSize = MainAxisSize::Min,
            .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                Row({.children = Children(label("Oscilloscope", 22.0f, title, "Segoe UI Semibold"), Spacer(),
                    label("8 ms window", 12.0f, muted, "Consolas"))}),
                CustomPaint({.height = 329.0f,
                    .painter = [signal, showReference, showGrid](Canvas& canvas, const Size& size) {
                        drawWaveform(canvas, size, signal, showReference, showGrid);
                    }}),
                Row({.children = Children(legend(accent, "Output"),
                    showReference ? legend(reference, "Fundamental") : WidgetObject {}, Spacer(),
                    label("Normalized amplitude", 12.0f, muted)), .spacing = 13.0f}),
                Row({.children = Children(
                    Expanded({.child = readout("PEAK", std::format("{:.2f} FS", levels.peak))}),
                    Expanded({.child = readout("RMS", std::format("{:.2f} FS", levels.rms))}),
                    Expanded({.child = readout("PERIOD", std::format("{:.2f} ms", 1000.0f / signal.frequency))})),
                    .spacing = 8.0f})),
            .spacing = 14.0f,
        }));
    }

    [[nodiscard]] WidgetObject slider(std::string name, std::string display, float& value)
    {
        return Column({
            .mainAxisSize = MainAxisSize::Min,
            .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                Row({.children = Children(label(std::move(name), 14.0f), Spacer(),
                                          label(std::move(display), 13.0f, accent, "Consolas"))}),
                Slider(bind(value), {
                    .width = 272.0f,
                    .height = 26.0f,
                    .style = SliderStyle {.trackColor = outline, .fillColor = accent, .thumbColor = title,
                                         .trackHeight = 4.0f, .thumbSize = 13.0f, .draggingThumbSize = 15.0f},
                })),
            .spacing = 2.0f,
        });
    }

    [[nodiscard]] WidgetObject toggle(std::string name, bool& value)
    {
        return Row({.children = Children(label(std::move(name), 14.0f), Spacer(),
            Switch(bind(value), {.width = 39.0f, .height = 22.0f,
                .activeTrackColor = accent, .inactiveTrackColor = outline, .thumbColor = inset}))});
    }

    [[nodiscard]] WidgetObject controls(const Signal& signal, const Levels& levels)
    {
        return panel(Column({
            .mainAxisSize = MainAxisSize::Min,
            .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                label("Generator", 22.0f, title, "Segoe UI Semibold"),
                slider("Frequency", std::format("{:.0f} Hz", signal.frequency), m_frequency),
                slider("Gain", std::format("{:.1f} dB", signal.gainDb), m_gain),
                slider("Harmonic mix", std::format("{:.0f}%", signal.harmonics * 100.0f), m_harmonics),
                Container({.height = 1.0f, .color = outline}),
                label("Display", 16.0f, title, "Segoe UI Semibold"),
                toggle("Fundamental overlay", m_showReference),
                toggle("Trace grid", m_showGrid),
                Spacer(),
                Container({.height = 1.0f, .color = outline}),
                Row({.children = Children(label("Output level", 14.0f), Spacer(),
                    label(std::format("{:.1f} dBFS", 20.0f * std::log10(std::fmax(levels.peak, 0.0001f))),
                          13.0f, accent, "Consolas"))}),
                CustomPaint({.height = 8.0f, .painter = [peak = levels.peak](Canvas& canvas, const Size& size) {
                    constexpr int segments = 22;
                    const float stride = size.width / segments;
                    const int filled = static_cast<int>(std::lround(peak * segments));
                    for (int i = 0; i < segments; ++i)
                    {
                        const auto color = i < filled ? accent : outline;
                        canvas.fillRoundedRect({i * stride, 0.0f, std::fmax(0.0f, stride - 3.0f), size.height}, 1.5f, {color});
                    }
                }})),
            .spacing = 14.0f,
        }), 310.0f);
    }

    float m_frequency {(presets[0].signal.frequency - minimumHz) / frequencyRange};
    float m_gain {(presets[0].signal.gainDb + 18.0f) / 18.0f};
    float m_harmonics {presets[0].signal.harmonics};
    bool m_showReference {true};
    bool m_showGrid {true};
};
}

int main()
{
    Win32App app({.window = {.title = "Weft Signal Studio", .width = 1200, .height = 750}});
    return app.run(SignalStudio{});
}
