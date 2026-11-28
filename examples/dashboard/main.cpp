#include "weft_win32.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace
{
constexpr Color background = rgb(13, 17, 34);
constexpr Color surface = rgb(21, 27, 48);
constexpr Color border = rgb(42, 51, 80);
constexpr Color text = rgb(239, 243, 255);
constexpr Color muted = rgb(157, 172, 206);
constexpr Color blue = rgb(116, 157, 255);
constexpr Color mint = rgb(110, 229, 195);

using Samples = std::array<float, 13>;

struct TimeRange
{
    std::string_view label;
    int minutes;
    std::array<std::string_view, 4> ticks;
    Samples requestsPerMinute;
};

constexpr std::array ranges {
    TimeRange { "1 hour", 60, { "60m ago", "40m ago", "20m ago", "Now" },
        { 790, 820, 740, 860, 1070, 1010, 1130, 960, 1170, 1250, 1120, 1310, 1280 } },
    TimeRange { "24 hours", 1440, { "00:00", "08:00", "16:00", "Now" },
        { 560, 630, 510, 730, 870, 775, 1010, 880, 1160, 1080, 1340, 1190, 1280 } },
    TimeRange { "7 days", 10080, { "7d ago", "5d ago", "2d ago", "Now" },
        { 645, 730, 840, 750, 920, 1060, 915, 1120, 1025, 1180, 1090, 1330, 1280 } },
};

struct Service
{
    std::string_view name;
    std::string_view detail;
    Color accent;
    float requestShare;
    int latencyMs;
    float errorPercent;
    float availability;
};

constexpr std::array services {
    Service { "API Gateway", "Routing", blue, 0.46f, 46, 0.12f, 99.99f },
    Service { "Search", "Index and retrieval", rgb(176, 145, 255), 0.25f, 86, 0.23f, 99.97f },
    Service { "Job Runner", "Background jobs", mint, 0.17f, 68, 0.10f, 99.99f },
    Service { "Event Stream", "Ingestion", rgb(255, 188, 119), 0.12f, 38, 0.32f, 99.96f },
};

WidgetObject label(std::string value, float size, Color color = text, bool semibold = false)
{
    return Text({ .value = std::move(value),
        .style = TextStyle { color, size, semibold ? "Segoe UI Semibold" : "Segoe UI" } });
}

WidgetObject dot(Color color, float size = 8.0f)
{
    return Container({ .width = size, .height = size,
        .decoration = BoxDecoration { color, {}, size / 2.0f } });
}

WidgetObject panel(WidgetObject child)
{
    return Container({ .decoration = BoxDecoration { surface, Border::all(border), 16.0f },
        .padding = EdgeInsets::all(21.0f), .child = std::move(child) });
}

WidgetObject grow(WidgetObject child, int flex = 1)
{
    return Expanded({ .child = std::move(child), .flex = flex });
}

ButtonStyle controlStyle(float width, float height, bool selected = false)
{
    return {
        .width = width, .height = height, .padding = EdgeInsets::symmetric(9.0f, 4.0f),
        .decoration = { selected ? rgb(39, 61, 109) : rgb(24, 31, 55), Border::all(border), 8.0f },
        .hoverDecoration = { rgb(48, 64, 107), Border::all(rgb(70, 95, 155)), 8.0f },
        .pressedDecoration = { rgb(32, 51, 93), Border::all(blue), 8.0f },
        .textStyle = { selected ? text : muted, 13.0f, "Segoe UI Semibold" },
        .focusBorderColor = blue,
    };
}

WidgetObject metric(std::string title, std::string value, std::string note, Color accent)
{
    return panel(Column({ .mainAxisSize = MainAxisSize::Min,
        .crossAxisAlignment = CrossAxisAlignment::Start,
        .children = Children(label(std::move(title), 13.0f, muted, true),
            label(std::move(value), 27.0f, text, true), label(std::move(note), 12.0f, accent)),
        .spacing = 4.0f }));
}

std::string totalRequests(const Samples& samples, int minutes)
{
    float sum = 0.0f;
    for (std::size_t i = 1; i < samples.size(); ++i)
    {
        sum += (samples[i - 1] + samples[i]) / 2.0f;
    }
    const float total = sum * static_cast<float>(minutes) / static_cast<float>(samples.size() - 1);
    return total >= 1'000'000.0f ? std::format("{:.2f}M", total / 1'000'000.0f) :
        std::format("{:.1f}k", total / 1'000.0f);
}

void paintThroughput(Canvas& canvas, const Size& size, const Samples& samples,
                     const std::array<std::string_view, 4>& ticks)
{
    constexpr float left = 40.0f;
    constexpr float top = 14.0f;
    const float right = size.width - 15.0f;
    const float bottom = size.height - 32.0f;
    if (right <= left || bottom <= top)
    {
        return;
    }

    const float step = (std::max)(50.0f, std::ceil(*std::ranges::max_element(samples) / 200.0f) * 50.0f);
    for (int tick = 0; tick <= 4; ++tick)
    {
        const float y = bottom - (bottom - top) * static_cast<float>(tick) / 4.0f;
        canvas.drawLine({ left, y }, { right, y }, { border });
        canvas.drawText(std::format("{:.0f}", step * tick), { 0.0f, y - 7.0f }, { muted }, 11.0f);
    }

    for (std::size_t i = 0; i < ticks.size(); ++i)
    {
        const float x = left + (right - left) * static_cast<float>(i) /
            static_cast<float>(ticks.size() - 1);
        const std::string tick(ticks[i]);
        const float width = canvas.measureText(tick, 11.0f).width;
        canvas.drawText(tick, { std::clamp(x - width / 2.0f, 0.0f, (std::max)(0.0f, size.width - width)),
            bottom + 11.0f }, { muted }, 11.0f);
    }

    const auto point = [&](std::size_t i) {
        return Point { left + (right - left) * static_cast<float>(i) / static_cast<float>(samples.size() - 1),
            bottom - samples[i] * (bottom - top) / (step * 4.0f) };
    };

    Path line;
    line.moveTo(point(0));
    for (std::size_t i = 1; i < samples.size(); ++i)
    {
        const Point previous = point(i - 1);
        const Point current = point(i);
        const float middle = (previous.x + current.x) / 2.0f;
        line.cubicTo({ middle, previous.y }, { middle, current.y }, current);
    }
    Path area = line;
    area.lineTo({ right, bottom }).lineTo({ left, bottom }).close();
    canvas.fillPath(area, { Color { 76, 124, 244, 42 } });
    canvas.drawPath(line, { Color { 111, 153, 255, 45 }, 7.0f });
    canvas.drawPath(line, { blue, 2.5f });

    const Point last = point(samples.size() - 1);
    canvas.fillRoundedRect({ last.x - 7.0f, last.y - 7.0f, 14.0f, 14.0f }, 7.0f,
        { Color { 110, 229, 195, 70 } });
    canvas.fillRoundedRect({ last.x - 3.5f, last.y - 3.5f, 7.0f, 7.0f }, 3.5f, { mint });
}

class Dashboard final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        const TimeRange& range = ranges[m_range];
        const Service* service = m_service ? &services[*m_service] : nullptr;
        Samples samples = range.requestsPerMinute;
        if (service)
        {
            for (float& value : samples)
            {
                value *= service->requestShare;
            }
        }

        return Container({ .color = background,
            .child = Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
                .children = Children(titleBar(), grow(Padding({
                    .padding = { 28.0f, 21.0f, 28.0f, 20.0f },
                    .child = Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
                        .children = Children(overview(), metrics(range, service, samples),
                            grow(Row({ .children = Children(grow(chart(range, samples, service), 7),
                                    grow(servicePanel(), 3)), .spacing = 16.0f })),
                            footer()),
                        .spacing = 16.0f }),
                }))) }) });
    }

private:
    WidgetObject titleBar()
    {
        return Container({ .height = 53.0f, .color = surface, .border = Border::all(border),
            .padding = EdgeInsets::symmetric(16.0f, 0.0f),
            .alignment = Alignments::center,
            .child = Row({ .children = Children(
                grow(GestureDetector({ .onDown = [this] { beginWindowDrag(); },
                    .child = Row({ .children = Children(CustomPaint({ .width = 28.0f, .height = 28.0f,
                        .painter = [](Canvas& canvas, const Size&) {
                            canvas.fillRoundedRect({ 0.0f, 0.0f, 28.0f, 28.0f }, 8.0f,
                                { rgb(48, 71, 137) });
                            Path trace;
                            trace.moveTo({ 5.0f, 18.0f }).lineTo({ 10.0f, 18.0f }).lineTo({ 13.0f, 10.0f })
                                .lineTo({ 17.0f, 20.0f }).lineTo({ 21.0f, 13.0f }).lineTo({ 24.0f, 13.0f });
                            canvas.drawPath(trace, { mint, 1.6f });
                        } }), label("Fieldwork", 17.0f, text, true), label("/  Operations", 13.0f, muted)),
                        .spacing = 11.0f }) })),
                Row({ .mainAxisSize = MainAxisSize::Min,
                    .children = Children(dot(mint), label("All systems operational", 12.0f, mint)),
                    .spacing = 7.0f }),
                Button({ .label = "\xE2\x88\x92", .onTap = [this] { minimizeWindow(); },
                    .style = controlStyle(32.0f, 29.0f) }),
                Button({ .label = "\xE2\x96\xA1", .onTap = [this] { toggleMaximizeRestoreWindow(); },
                    .style = controlStyle(32.0f, 29.0f) }),
                Button({ .label = "\xC3\x97", .onTap = [this] { closeWindow(); },
                    .style = controlStyle(32.0f, 29.0f) })), .spacing = 7.0f }) });
    }

    WidgetObject overview()
    {
        WidgetList buttons;
        for (std::size_t i = 0; i < ranges.size(); ++i)
        {
            buttons.push_back(makeWidget<Button>(ButtonOptions { .label = std::string(ranges[i].label),
                .onTap = [this, i] { setState([&] { m_range = i; }); },
                .style = controlStyle(76.0f, 34.0f, m_range == i) }));
        }
        return Row({ .children = Children(
            grow(Column({ .mainAxisSize = MainAxisSize::Min,
                .crossAxisAlignment = CrossAxisAlignment::Start,
                .children = Children(label("Traffic overview", 34.0f, text, true),
                    label("Production  /  US East", 14.0f, muted)), .spacing = 4.0f })),
            Row({ .mainAxisSize = MainAxisSize::Min, .children = std::move(buttons), .spacing = 6.0f })) });
    }

    WidgetObject metrics(const TimeRange& range, const Service* service, const Samples& samples) const
    {
        constexpr std::array latencyShift { -4, 0, 5 };
        const int latency = (service ? service->latencyMs : 86) + latencyShift[m_range];
        const float error = service ? service->errorPercent : 0.18f;
        const float availability = service ? service->availability : 99.98f;
        return Row({ .children = Children(
            grow(metric("Requests", totalRequests(samples, range.minutes), "In selected window", blue)),
            grow(metric("P95 latency", std::format("{} ms", latency), "Target < 120 ms", mint)),
            grow(metric("Error rate", std::format("{:.2f}%", error), "Budget < 0.50%", mint)),
            grow(metric("Availability", std::format("{:.2f}%", availability), "SLO 99.95%", mint))),
            .spacing = 16.0f });
    }

    WidgetObject chart(const TimeRange& range, const Samples& samples, const Service* service)
    {
        return panel(Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                Row({ .children = Children(
                    grow(Column({ .mainAxisSize = MainAxisSize::Min,
                        .crossAxisAlignment = CrossAxisAlignment::Start,
                        .children = Children(label("Request throughput", 20.0f, text, true),
                            label(std::format("{}  /  Requests per minute", service ? service->name : "All services"),
                                13.0f, muted)), .spacing = 4.0f })),
                    Row({ .mainAxisSize = MainAxisSize::Min,
                        .children = Children(dot(mint), label(std::format("{:.0f} now", samples.back()), 13.0f, text, true)),
                        .spacing = 6.0f })) }),
                grow(CustomPaint({ .painter = [samples, ticks = range.ticks](Canvas& canvas, const Size& size) {
                    paintThroughput(canvas, size, samples, ticks);
                } }))),
            .spacing = 15.0f }));
    }

    WidgetObject servicePanel()
    {
        WidgetList rows;
        rows.push_back(toWidgetPtr(Column({ .mainAxisSize = MainAxisSize::Min,
            .crossAxisAlignment = CrossAxisAlignment::Start,
            .children = Children(label("Services", 20.0f, text, true),
                label("Select a service to filter traffic", 13.0f, muted)), .spacing = 4.0f })));
        for (std::size_t i = 0; i < services.size(); ++i)
        {
            const Service item = services[i];
            rows.push_back(makeWidget<Button>(ButtonOptions {
                .contentBuilder = [item] {
                    return Row({ .children = Children(dot(item.accent, 8.0f),
                        grow(Column({ .mainAxisSize = MainAxisSize::Min,
                            .crossAxisAlignment = CrossAxisAlignment::Start,
                            .children = Children(label(std::string(item.name), 14.0f, text, true),
                                label(std::string(item.detail), 11.0f, muted)), .spacing = 3.0f })),
                        label(std::format("{} ms", item.latencyMs), 12.0f, muted, true)), .spacing = 9.0f });
                },
                .onTap = [this, i] {
                    setState([&] { m_service = m_service == i ? std::nullopt : std::optional { i }; });
                },
                .style = controlStyle(500.0f, 54.0f, m_service == i),
            }));
        }
        if (m_service)
        {
            rows.push_back(makeWidget<Button>(ButtonOptions { .label = "Show all services",
                .onTap = [this] { setState([&] { m_service.reset(); }); }, .style = controlStyle(500.0f, 34.0f) }));
        }
        return panel(Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch, .children = std::move(rows),
            .spacing = 8.0f }));
    }

    WidgetObject footer() const
    {
        return Row({ .children = Children(grow(label("Sample telemetry  ·  All times UTC", 12.0f, muted)),
            label("4 services monitored", 12.0f, muted)) });
    }

    std::size_t m_range { 1 };
    std::optional<std::size_t> m_service;
};
}

int main()
{
    Win32App app({ .window = { .title = "Weft Dashboard", .width = 1200, .height = 780 } });
    return app.run(Dashboard {});
}
