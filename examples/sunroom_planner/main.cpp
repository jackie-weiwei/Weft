#include "weft_win32.h"

#include <array>
#include <format>
#include <span>
#include <string>
#include <utility>

namespace
{
constexpr Color paper = rgb(249, 245, 234);
constexpr Color ink = rgb(44, 32, 52);
constexpr Color muted = rgb(100, 80, 104);
constexpr Color rule = rgb(226, 215, 210);
constexpr Color violet = rgb(100, 64, 184);
constexpr Color chartFill = rgb(227, 215, 253);
constexpr Color chartTrack = rgb(193, 172, 235);
constexpr Color lime = rgb(221, 240, 108);

struct Task
{
    const char* time;
    const char* name;
};

constexpr Task monday[] {{"09:00", "Triage the brief"}, {"11:00", "Gather references"}};
constexpr Task tuesday[] {{"09:30", "Sketch three directions"}, {"13:00", "Team check-in"},
    {"16:00", "Organize notes"}};
constexpr Task wednesday[] {{"09:00", "Morning notes"}, {"10:30", "Layout studies"},
    {"13:30", "Print color proofs"}, {"16:00", "Send the first draft"}};
constexpr Task thursday[] {{"10:00", "Review the draft"}, {"14:00", "Revise the cover"}};
constexpr Task friday[] {{"09:30", "Run the print check"}, {"11:30", "Package the files"},
    {"15:00", "Share the handoff"}};
constexpr Task saturday[] {{"11:00", "Visit the paper shop"}};
constexpr Task sunday[] {{"16:30", "Plan next week"}};

struct Day
{
    const char* name;
    const char* shortName;
    int date;
    Color color;
    std::span<const Task> tasks;
};

constexpr std::array days {
    Day {"Monday", "Mon", 15, rgb(230, 244, 156), monday},
    Day {"Tuesday", "Tue", 16, rgb(221, 207, 253), tuesday},
    Day {"Wednesday", "Wed", 17, rgb(255, 146, 99), wednesday},
    Day {"Thursday", "Thu", 18, rgb(145, 230, 211), thursday},
    Day {"Friday", "Fri", 19, rgb(255, 191, 208), friday},
    Day {"Saturday", "Sat", 20, rgb(255, 227, 131), saturday},
    Day {"Sunday", "Sun", 21, rgb(213, 230, 255), sunday},
};

WidgetObject text(std::string value, float size, Color color = ink, const char* face = "Segoe UI")
{
    return Text({.value = std::move(value), .style = TextStyle {color, size, face}});
}

WidgetObject column(WidgetList children, float gap)
{
    return Column({.mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Stretch,
        .children = std::move(children), .spacing = gap});
}

WidgetObject legend(Color color, const char* value)
{
    return Row({.mainAxisSize = MainAxisSize::Min,
        .children = Children(Container({.width = 10.0f, .height = 10.0f, .color = color, .borderRadius = 3.0f}),
            text(value, 12.0f, ink)), .spacing = 6.0f});
}

class SunroomPlanner final : public StatefulWidget
{
public:
    WidgetObject build(BuildContext&) override
    {
        return Scaffold({
            .appBar = TitleBar({.title = "Sunroom Planner"}),
            .body = ListView({
                .children = Children(overview(), week(), Row({
                    .children = Children(Expanded({.child = dayPlan(), .flex = 5}),
                        Expanded({.child = weeklyLoad(), .flex = 3})),
                    .spacing = 16.0f,
                })),
                .padding = {28.0f, 23.0f, 28.0f, 24.0f},
                .spacing = 17.0f,
            }),
            .backgroundColor = paper,
        });
    }

private:
    std::size_t completed(std::size_t day) const
    {
        std::size_t total = 0;
        for (std::size_t i = 0; i < days[day].tasks.size(); ++i)
        {
            total += m_done[day][i];
        }
        return total;
    }

    WidgetObject overview() const
    {
        std::size_t finished = 0;
        std::size_t total = 0;
        for (std::size_t i = 0; i < days.size(); ++i)
        {
            finished += completed(i);
            total += days[i].tasks.size();
        }
        return Row({.children = Children(
            Expanded({.child = column(Children(text("June 15–21, 2026", 16.0f, muted, "Segoe UI Semibold"),
                text("The week ahead", 49.0f, ink, "Georgia")), 2.0f)}),
            Container({.width = 270.0f,
                .decoration = BoxDecoration {Colors::white, Border::all(rule), 16.0f},
                .padding = {16.0f, 13.0f, 16.0f, 13.0f},
                .child = column(Children(
                    text("Week progress", 14.0f, ink, "Segoe UI Semibold"),
                    text(std::format("{} of {} tasks completed", finished, total), 13.0f, muted),
                    Progress({.value = static_cast<float>(finished) / static_cast<float>(total),
                        .width = 238.0f, .height = 7.0f,
                        .style = ProgressStyle {rgb(238, 232, 242), violet, 4.0f}})), 5.0f)})),
            .spacing = 16.0f});
    }

    WidgetObject week()
    {
        WidgetList cards;
        cards.reserve(days.size());
        for (std::size_t i = 0; i < days.size(); ++i)
        {
            const auto& day = days[i];
            const Border outline = Border::all(ink, m_selected == i ? 2.0f : 0.0f);
            ButtonStyle style {
                .width = 134.0f,
                .height = 124.0f,
                .padding = EdgeInsets::symmetric(11.0f, 8.0f),
                .decoration = {day.color, outline, 15.0f},
                .hoverDecoration = {day.color, Border::all(violet, 2.0f), 15.0f},
                .pressedDecoration = {day.color, Border::all(ink, 2.0f), 15.0f},
                .focusBorderColor = violet,
            };
            cards.push_back(toWidgetPtr(Expanded({.child = Button({
                .contentBuilder = [i] {
                    const auto& info = days[i];
                    const auto count = info.tasks.size();
                    return column(Children(
                        text(info.shortName, 14.0f, ink, "Segoe UI Semibold"),
                        text(std::to_string(info.date), 36.0f, ink, "Georgia"),
                        text(std::format("{} {}", count, count == 1 ? "task" : "tasks"), 12.0f)), 2.0f);
                },
                .onTap = [this, i] { setState([this, i] { m_selected = i; }); },
                .style = style,
            })})));
        }
        return Row({.children = std::move(cards), .spacing = 10.0f});
    }

    WidgetObject dayPlan()
    {
        const auto day = m_selected;
        const auto& plan = days[day];
        WidgetList rows;
        rows.push_back(toWidgetPtr(Row({.children = Children(
            Expanded({.child = text(std::format("{}, June {}", plan.name, plan.date), 23.0f, ink, "Georgia")}),
            text(std::format("{} left", plan.tasks.size() - completed(day)), 13.0f, muted))})));

        for (std::size_t i = 0; i < plan.tasks.size(); ++i)
        {
            const bool done = m_done[day][i];
            rows.push_back(toWidgetPtr(Container({
                .height = 52.0f,
                .decoration = BoxDecoration {done ? rgb(240, 247, 217) : rgb(251, 248, 242),
                    Border::all(done ? rgb(215, 226, 170) : rule), 10.0f},
                .padding = EdgeInsets::symmetric(12.0f, 0.0f),
                .alignment = Alignments::center,
                .child = Row({.children = Children(
                    Checkbox({.value = done, .onChanged = [this, day, i](bool value) {
                            setState([this, day, i, value] { m_done[day][i] = value; });
                        }, .size = 20.0f, .activeColor = violet, .borderColor = rgb(128, 103, 134)}),
                    Container({.width = 57.0f, .child = text(plan.tasks[i].time, 13.0f, muted, "Segoe UI Semibold")}),
                    Expanded({.child = text(plan.tasks[i].name, 16.0f, ink, "Segoe UI Semibold")})),
                    .spacing = 12.0f}),
            })));
        }
        return Container({.height = 308.0f,
            .decoration = BoxDecoration {Colors::white, Border::all(rule), 17.0f},
            .padding = EdgeInsets::all(17.0f), .child = column(std::move(rows), 7.0f)});
    }

    WidgetObject weeklyLoad() const
    {
        std::array<std::size_t, days.size()> totals {};
        for (std::size_t i = 0; i < days.size(); ++i)
        {
            totals[i] = completed(i);
        }
        return Container({.height = 308.0f, .decoration = BoxDecoration {chartFill, {}, 17.0f},
            .padding = EdgeInsets::all(18.0f),
            .child = column(Children(
                text("Weekly load", 25.0f, ink, "Georgia"),
                text("Tasks scheduled each day", 13.0f, muted),
                CustomPaint({.height = 165.0f, .painter = [totals, selected = m_selected](Canvas& canvas,
                    const Size& size) {
                    constexpr float unit = 29.0f;
                    const float pitch = size.width / static_cast<float>(days.size());
                    const float baseline = size.height - 25.0f;
                    if (pitch <= 8.0f || baseline < 4 * unit) return;
                    for (std::size_t i = 0; i < days.size(); ++i)
                    {
                        const float width = pitch * 0.52f;
                        const float center = (static_cast<float>(i) + 0.5f) * pitch;
                        const float height = unit * static_cast<float>(days[i].tasks.size());
                        const float done = unit * static_cast<float>(totals[i]);
                        const float x = center - width * 0.5f;
                        if (i == selected)
                        {
                            canvas.fillRoundedRect({center - pitch * 0.46f, 0.0f, pitch * 0.92f, size.height},
                                9.0f, {rgb(247, 240, 255)});
                        }
                        canvas.fillRoundedRect({x, baseline - height, width, height}, 5.0f, {chartTrack});
                        if (done > 0.0f)
                        {
                            canvas.fillRoundedRect({x, baseline - done, width, done}, 5.0f, {lime});
                        }
                        const std::string label = days[i].shortName;
                        const auto labelWidth = canvas.measureText(label, 11.0f).width;
                        canvas.drawText(label, {center - labelWidth * 0.5f, baseline + 7.0f}, {ink}, 11.0f);
                    }
                }}),
                Row({.children = Children(legend(lime, "Completed"), legend(chartTrack, "Remaining")),
                    .spacing = 15.0f})), 7.0f)});
    }

    std::size_t m_selected {2};
    std::array<std::array<bool, 4>, days.size()> m_done {{
        {true, true}, {true, true, false}, {true, false, false, false},
    }};
};
} // namespace

int main()
{
    Win32App app({.window = {.title = "Weft Sunroom Planner", .width = 1080, .height = 680}});
    return app.run(SunroomPlanner {});
}
