#include "weft_win32.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using namespace std::chrono_literals;

constexpr auto paper = rgb(246, 244, 239);
constexpr auto panel = rgb(255, 254, 251);
constexpr auto ink = rgb(25, 32, 36);
constexpr auto muted = rgb(89, 98, 105);
constexpr auto border = rgb(226, 222, 214);
constexpr auto blue = rgb(61, 70, 156);
constexpr auto blueWash = rgb(237, 238, 251);

enum class Stage { Ready, Active, Done };

struct StageStyle
{
    std::string_view label;
    Color text;
    Color background;
};

constexpr StageStyle stageStyle(Stage stage)
{
    switch (stage)
    {
    case Stage::Ready: return {"Ready", rgb(125, 84, 29), rgb(250, 237, 212)};
    case Stage::Active: return {"In progress", blue, blueWash};
    case Stage::Done: return {"Done", rgb(41, 104, 75), rgb(226, 241, 230)};
    }
    return {};
}

struct Draft
{
    std::string title;
    std::string owner;
};

struct Task
{
    int id;
    Draft data;
    Stage stage;
    int progress;
    std::string description;
};

WidgetObject label(std::string value, float size, Color color = ink,
    std::string font = "Segoe UI")
{
    return Text({.value = std::move(value), .style = TextStyle {color, size, std::move(font)}});
}

WidgetObject card(WidgetObject child, EdgeInsets padding = EdgeInsets::all(18.0f))
{
    return Container({
        .decoration = BoxDecoration {panel, Border::all(border, 1.0f), 16.0f},
        .padding = padding,
        .child = std::move(child),
    });
}

WidgetObject pill(std::string text, Color fill, Color foreground)
{
    return Container({
        .color = fill,
        .borderRadius = 14.0f,
        .padding = EdgeInsets::symmetric(10.0f, 4.0f),
        .alignment = Alignments::center,
        .child = label(std::move(text), 12.0f, foreground, "Segoe UI Semibold"),
    });
}

ButtonStyle buttonStyle(float width, bool primary, float height = 38.0f)
{
    return {
        .width = width,
        .height = height,
        .padding = EdgeInsets::symmetric(8.0f, 4.0f),
        .decoration = {primary ? blue : panel, Border::all(primary ? blue : border, 1.0f), 8.0f},
        .hoverDecoration = {primary ? rgb(49, 57, 137) : blueWash, {}, 8.0f},
        .pressedDecoration = {primary ? rgb(41, 47, 113) : rgb(222, 225, 248), {}, 8.0f},
        .textStyle = {primary ? Colors::white : ink, 13.0f, "Segoe UI Semibold"},
        .focusBorderColor = blue,
    };
}

TextBoxStyle fieldStyle()
{
    return {
        .padding = EdgeInsets::symmetric(12.0f, 7.0f),
        .textStyle = {ink, 14.0f, "Segoe UI"},
        .placeholderStyle = {muted, 13.0f, "Segoe UI"},
        .decoration = {Colors::white, Border::all(border, 1.0f), 8.0f},
        .focusedDecoration = {Colors::white, Border::all(blue, 2.0f), 8.0f},
        .cursorColor = blue,
    };
}

std::string trim(std::string_view value)
{
    const auto begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string_view::npos) return {};
    return std::string(value.substr(begin, value.find_last_not_of(" \t\r\n") - begin + 1));
}

std::string searchKey(std::string value)
{
    std::ranges::transform(value, value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

class TaskEditor final : public StatefulWidget
{
public:
    TaskEditor(Draft draft, bool creating, std::function<void(const Draft&)> onSaved)
        : m_initial(std::move(draft)), m_creating(creating), m_onSaved(std::move(onSaved)) {}

    WidgetObject build(BuildContext& context) override
    {
        auto& draft = context.state<Draft>(m_initial);
        const auto save = asyncSubmit<Draft, Draft>({
            .input = [&] { return Draft {trim(draft.title), trim(draft.owner)}; },
            .validate = [](const Draft& data) {
                if (data.title.empty() || data.owner.empty()) return "Enter a title and an assignee.";
                if (data.title.size() > 80 || data.owner.size() > 44) return "Use a shorter title or assignee name.";
                return "";
            },
            .worker = [](const Draft& data, CancellationToken token) {
                (void)token.waitFor(300ms);
                return data;
            },
            .onDone = [this](const Draft& saved) {
                m_onSaved(saved);
                closeDialog(DialogResult::Confirm);
            },
        });

        return Column({
            .mainAxisSize = MainAxisSize::Min,
            .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                label(m_creating ? "Add a task" : "Edit task", 30.0f, ink, "Georgia"),
                label("Task title", 13.0f, muted, "Segoe UI Semibold"),
                save.textBox(bind(draft.title), {.placeholder = "What needs to happen?", .width = 394.0f,
                    .height = 40.0f, .style = fieldStyle()}),
                label("Assignee", 13.0f, muted, "Segoe UI Semibold"),
                save.textBox(bind(draft.owner), {.placeholder = "Who owns this task?", .width = 394.0f,
                    .height = 40.0f, .style = fieldStyle()}),
                save.error().empty() ? WidgetObject {} : label(save.error(), 13.0f, rgb(159, 54, 48)),
                Row({.children = Children(
                    Spacer(),
                    Button({.label = "Cancel", .onTap = [this] { closeDialog(DialogResult::Cancel); },
                        .style = buttonStyle(84.0f, false)}),
                    save.button({.label = m_creating ? "Add task" : "Save changes",
                        .style = buttonStyle(126.0f, true)}, "Saving...")
                ), .spacing = 8.0f})
            ),
            .spacing = 10.0f,
        });
    }

private:
    Draft m_initial;
    bool m_creating;
    std::function<void(const Draft&)> m_onSaved;
};

class TaskQueue final : public StatefulWidget
{
public:
    TaskQueue() { refreshVisible(); }

    WidgetObject build(BuildContext&) override
    {
        return Scaffold({
            .appBar = TitleBar({.title = "Weft Task Queue"}),
            .body = Padding({.padding = {40.0f, 25.0f, 40.0f, 28.0f}, .child = Column({
                .crossAxisAlignment = CrossAxisAlignment::Stretch,
                .children = Children(
                    heading(),
                    Row({.children = Children(
                        Expanded(summary(Stage::Ready)),
                        Expanded(summary(Stage::Active)),
                        Expanded(summary(Stage::Done))
                    ), .spacing = 14.0f}),
                    Expanded(Row({.children = Children(
                        Expanded({.child = listPanel(), .flex = 7}),
                        Expanded({.child = detailPanel(), .flex = 4})
                    ), .spacing = 16.0f}))
                ),
                .spacing = 18.0f,
            })}),
            .backgroundColor = paper,
        });
    }

private:
    WidgetObject heading()
    {
        return Row({.children = Children(
            Expanded(Column({.mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Start,
                .children = Children(
                    label("RELEASE DESK / 1.4", 12.0f, blue, "Segoe UI Semibold"),
                    label("Work queue", 47.0f, ink, "Georgia"),
                    label("Plan, review and ship the next release.", 15.0f, muted)
                ), .spacing = 5.0f})),
            Button({.label = "+  Add task", .onTap = [this] { openEditor(std::nullopt); },
                .style = buttonStyle(118.0f, true, 41.0f)})
        ), .spacing = 12.0f});
    }

    WidgetObject summary(Stage stage) const
    {
        const auto style = stageStyle(stage);
        const auto count = std::ranges::count(m_tasks, stage, &Task::stage);
        return card(Row({.children = Children(
            Container({.width = 40.0f, .height = 40.0f, .color = style.background,
                .borderRadius = 11.0f, .alignment = Alignments::center,
                .child = label(std::to_string(count), 23.0f, style.text, "Segoe UI Semibold")}),
            label(std::string(style.label), 15.0f, ink, "Segoe UI Semibold")
        ), .spacing = 11.0f}), EdgeInsets::all(13.0f));
    }

    WidgetObject filterButton(std::string name, std::optional<Stage> stage, float width)
    {
        auto style = buttonStyle(width, false, 30.0f);
        if (stage == m_filter)
        {
            style.decoration = {blueWash, {}, 8.0f};
            style.textStyle.color = blue;
        }
        return Button({.label = std::move(name), .onTap = [this, stage] {
            setState([&] { m_filter = stage; refreshVisible(); });
        }, .style = style});
    }

    WidgetObject listPanel()
    {
        return card(Column({
            .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                Row({.children = Children(
                    label("Tasks", 25.0f, ink, "Segoe UI Semibold"),
                    label(std::to_string(m_visible->size()), 14.0f, muted),
                    Spacer(),
                    TextBox(bind(m_query, [this] { refreshVisible(); }), {
                        .placeholder = "Search tasks or names", .width = 188.0f, .height = 36.0f, .style = fieldStyle()})
                ), .spacing = 7.0f}),
                Row({.children = Children(
                    filterButton("All tasks", std::nullopt, 71.0f),
                    filterButton("Ready", Stage::Ready, 60.0f),
                    filterButton("In progress", Stage::Active, 91.0f),
                    filterButton("Done", Stage::Done, 61.0f)
                ), .spacing = 5.0f}),
                Padding({.padding = EdgeInsets::symmetric(12.0f, 0.0f), .child = Row({.children = Children(
                    Expanded(label("TASK", 11.0f, muted, "Segoe UI Semibold")),
                    Container({.width = 110.0f, .child = label("ASSIGNEE", 11.0f, muted, "Segoe UI Semibold")}),
                    Container({.width = 100.0f, .child = label("STATUS", 11.0f, muted, "Segoe UI Semibold")}),
                    SizedBox({.width = 14.0f})
                ), .spacing = 9.0f})}),
                Expanded(ListView::items(m_visible, {
                    .itemExtent = 49.0f, .spacing = 4.0f,
                    .empty = Padding({.padding = EdgeInsets::all(12.0f),
                        .child = label("No tasks match this search.", 15.0f, muted)}),
                }, [this](const Task& task) { return taskRow(task); }, [](const Task& task) { return std::to_string(task.id); }))
            ),
            .spacing = 11.0f,
        }));
    }

    WidgetObject taskRow(const Task& task)
    {
        const bool selected = m_selected == task.id;
        auto style = buttonStyle(1200.0f, false, 49.0f);
        style.padding = EdgeInsets::symmetric(12.0f, 4.0f);
        style.decoration = {selected ? blueWash : Colors::transparent,
            Border::all(selected ? rgb(219, 222, 248) : rgb(243, 239, 232), 1.0f), 9.0f};
        return Button({
            .contentBuilder = [task, selected] {
                const auto stage = stageStyle(task.stage);
                return Row({.children = Children(
                    Expanded(Column({.mainAxisSize = MainAxisSize::Min,
                        .crossAxisAlignment = CrossAxisAlignment::Start,
                        .children = Children(
                            label(task.data.title, 14.0f, ink, "Segoe UI Semibold"),
                            label("WK-" + std::to_string(task.id), 11.0f, muted)
                        )})),
                    Container({.width = 110.0f, .child = label(task.data.owner, 13.0f, muted)}),
                    Container({.width = 100.0f, .child = pill(std::string(stage.label), stage.background, stage.text)}),
                    Icon(IconKind::ChevronRight, 14.0f, selected ? blue : muted)
                ), .spacing = 9.0f});
            },
            .onTap = [this, id = task.id] { setState([&] { m_selected = id; }); },
            .style = style,
        });
    }

    WidgetObject detailPanel()
    {
        if (!m_selected)
        {
            return card(label("Select a task to see its details.", 15.0f, muted));
        }
        const auto current = std::ranges::find(*m_visible, *m_selected, &Task::id);
        if (current == m_visible->end()) return {};
        const auto& task = *current;
        const auto style = stageStyle(task.stage);
        return card(Column({.crossAxisAlignment = CrossAxisAlignment::Stretch, .children = Children(
            Row({.children = Children(
                label("TASK WK-" + std::to_string(task.id), 12.0f, muted, "Segoe UI Semibold"),
                Spacer(), pill(std::string(style.label), style.background, style.text)
            )}),
            label(task.data.title, 29.0f, ink, "Georgia"),
            label(task.description, 15.0f, muted),
            Container({.height = 1.0f, .color = border}),
            Row({.children = Children(
                label("Assignee", 14.0f, muted), Spacer(), label(task.data.owner, 15.0f, ink, "Segoe UI Semibold")
            )}),
            Column({.mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Stretch,
                .children = Children(
                    Row({.children = Children(label("Progress", 14.0f, muted), Spacer(),
                        label(std::to_string(task.progress) + "%", 15.0f, blue, "Segoe UI Semibold"))}),
                    Progress({.value = static_cast<float>(task.progress) / 100.0f, .width = 900.0f, .height = 7.0f,
                        .style = ProgressStyle {.trackColor = rgb(235, 233, 226), .fillColor = style.text}})
                ), .spacing = 8.0f}),
            Spacer(),
            Row({.children = Children(
                Expanded(Button({.label = "Edit task", .onTap = [this, id = task.id] { openEditor(id); },
                    .style = buttonStyle(900.0f, true)})),
                Expanded(Button({.label = task.stage == Stage::Done ? "Reopen" : "Mark done",
                    .onTap = [this, id = task.id] { toggleDone(id); }, .style = buttonStyle(900.0f, false)}))
            ), .spacing = 8.0f})
        ), .spacing = 16.0f}), EdgeInsets::all(22.0f));
    }

    void refreshVisible()
    {
        std::vector<Task> matches;
        const auto query = searchKey(trim(m_query));
        for (const auto& task : m_tasks)
        {
            if ((!m_filter || *m_filter == task.stage) &&
                searchKey("WK-" + std::to_string(task.id) + " " + task.data.title + " " + task.data.owner)
                    .find(query) != std::string::npos)
            {
                matches.push_back(task);
            }
        }
        if (!m_selected || std::ranges::find(matches, *m_selected, &Task::id) == matches.end())
        {
            m_selected = matches.empty() ? std::nullopt : std::optional(matches.front().id);
        }
        m_visible = std::make_shared<const std::vector<Task>>(std::move(matches));
    }

    void openEditor(std::optional<int> id)
    {
        Draft draft;
        if (id)
        {
            const auto item = std::ranges::find(m_tasks, *id, &Task::id);
            if (item == m_tasks.end()) return;
            draft = item->data;
        }
        showDialog({
            .width = 450.0f,
            .padding = EdgeInsets::all(24.0f),
            .decoration = {panel, Border::all(border, 1.0f), 19.0f},
            .barrierColor = rgba(26, 29, 37, 95),
            .child = TaskEditor(std::move(draft), !id, [this, id, lifetime = mountToken()](const Draft& result) {
                if (lifetime.mounted()) saveTask(id, result);
            }),
        });
    }

    void saveTask(std::optional<int> id, const Draft& draft)
    {
        setState([&] {
            if (id)
            {
                const auto item = std::ranges::find(m_tasks, *id, &Task::id);
                if (item == m_tasks.end()) return;
                item->data = draft;
                m_selected = item->id;
            }
            else
            {
                m_tasks.insert(m_tasks.begin(), {m_nextId++, draft, Stage::Ready, 0,
                    "This task is ready for its assignee to start work."});
                m_selected = m_tasks.front().id;
                m_query.clear();
                m_filter.reset();
            }
            refreshVisible();
        });
    }

    void toggleDone(int id)
    {
        setState([&] {
            const auto item = std::ranges::find(m_tasks, id, &Task::id);
            if (item == m_tasks.end()) return;
            const auto done = item->stage != Stage::Done;
            item->stage = done ? Stage::Done : Stage::Ready;
            item->progress = done ? 100 : 0;
            refreshVisible();
        });
    }

    std::vector<Task> m_tasks {
        {104, {"Refresh onboarding flow", "Maya Chen"}, Stage::Active, 62,
            "Review the setup checklist and routing.\nVerify the first screen for new teams."},
        {105, {"Audit keyboard shortcuts", "Nora Ellis"}, Stage::Ready, 0,
            "Check Windows shortcuts and flag conflicts."},
        {106, {"Validate billing export", "Leo Park"}, Stage::Active, 45,
            "Reconcile sample totals and export fields."},
        {107, {"Write release notes", "Priya Shah"}, Stage::Ready, 0,
            "Summarize changes for the 1.4 upgrade."},
        {108, {"Approve icon set", "Eva Reed"}, Stage::Done, 100,
            "Check icons at common display scales."},
        {109, {"Review empty states", "Owen Brooks"}, Stage::Done, 100,
            "Make the next action clear for new teams."},
    };
    std::shared_ptr<const std::vector<Task>> m_visible;
    std::optional<Stage> m_filter;
    std::optional<int> m_selected {104};
    std::string m_query;
    int m_nextId {110};
};
}

int main()
{
    Win32App app({.window = {.title = "Weft Task Queue", .width = 1200, .height = 780}});
    return app.run(TaskQueue {});
}
