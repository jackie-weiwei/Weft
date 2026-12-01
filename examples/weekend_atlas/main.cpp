#include "weft_win32.h"

#include <array>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace
{
constexpr Color paper = rgb(255, 249, 228);
constexpr Color white = rgb(255, 254, 249);
constexpr Color yellow = rgb(255, 216, 79);
constexpr Color softYellow = rgb(255, 243, 189);
constexpr Color blue = rgb(32, 65, 181);
constexpr Color paleBlue = rgb(231, 238, 255);
constexpr Color ink = rgb(22, 35, 77);
constexpr Color muted = rgb(73, 82, 109);
constexpr Color border = rgb(224, 216, 189);
constexpr Color paleCoral = rgb(255, 219, 201);
constexpr Color coralInk = rgb(145, 57, 34);

struct Stop
{
    const char* name;
    const char* detail;
    int offsetMinutes;
};

struct Route
{
    const char* tab;
    const char* name;
    const char* distance;
    const char* description;
    std::array<Stop, 4> stops;
};

constexpr std::array routes {
    Route { "Old Town", "Alfama & Baixa", "2.4 km", "Lookout terraces, tiled lanes and a walk down to the river.",
        {{ {"Santa Luzia viewpoint", "View across Alfama's rooftops", 0},
           {"Lisbon Cathedral", "The old city gate and cathedral square", 20},
           {"Praça do Comércio", "Waterfront arcade and triumphal arch", 50},
           {"Cais do Sodré", "Finish by the ferry terminal", 80} }} },
    Route { "Riverside", "Along the Tagus", "3.2 km", "Follow the river west to Belém with room for a pastry stop.",
        {{ {"MAAT riverfront", "Start on the riverside boardwalk", 0},
           {"Discoveries Monument", "A wide view across the Tagus", 25},
           {"Belém Tower", "Follow the path around the harbor", 55},
           {"Jerónimos Monastery", "Finish near the pastry shops", 95} }} },
    Route { "Tile Trail", "A trail of azulejos", "2.8 km", "Follow painted tilework from Intendente to the National Tile Museum.",
        {{ {"Largo do Intendente", "Look for the historic ceramic façades", 0},
           {"Nossa Senhora da Saúde", "A chapel tucked into Mouraria", 20},
           {"São Vicente de Fora", "White stone and blue tile panels", 55},
           {"National Tile Museum", "Finish at the former convent", 100} }} },
};
constexpr std::array departureTimes {9 * 60, 15 * 60};

std::string assetPath()
{
    std::array<wchar_t, 32768> executable {};
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (length == 0 || length >= executable.size())
    {
        return {};
    }

    const auto image = std::filesystem::path(std::wstring_view(executable.data(), length)).parent_path() /
        L"weft_weekend_atlas_assets" / L"lisbon.jpg";
    std::error_code error;
    if (!std::filesystem::is_regular_file(image, error))
    {
        return {};
    }
    const auto path = image.u8string();
    return { path.begin(), path.end() };
}

std::string timeLabel(int minutes)
{
    return std::format("{:02}:{:02}", minutes / 60, minutes % 60);
}

WidgetObject label(std::string text, float size, Color color = ink, const char* font = "Segoe UI")
{
    return Text({ .value = std::move(text), .style = TextStyle { color, size, font } });
}

WidgetObject strong(std::string text, float size, Color color = ink)
{
    return label(std::move(text), size, color, "Segoe UI Semibold");
}

WidgetObject flex(WidgetObject child, int weight = 1)
{
    return Expanded({ .child = std::move(child), .flex = weight });
}

ButtonStyle choiceStyle(float width, bool selected)
{
    return {
        .width = width, .height = 34.0f, .padding = EdgeInsets::symmetric(5.0f, 4.0f),
        .decoration = {selected ? blue : paper, Border::all(selected ? blue : border), 7.0f},
        .hoverDecoration = {selected ? blue : softYellow, Border::all(blue), 7.0f},
        .pressedDecoration = {selected ? ink : yellow, Border::all(blue), 7.0f},
        .textStyle = {selected ? white : ink, 13.0f, "Segoe UI Semibold"},
        .focusBorderColor = blue,
    };
}

WidgetObject routeFact(std::string value, std::string title)
{
    return Column({ .mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Start,
        .children = Children(strong(std::move(value), 21.0f, white), label(std::move(title), 12.0f, paleBlue)),
        .spacing = 3.0f });
}

WidgetObject stopRow(const Stop& stop, int departure, std::size_t position)
{
    const bool startingPoint = position == 0;
    return Container({ .decoration = BoxDecoration {startingPoint ? softYellow : paper, {}, 9.0f},
        .padding = EdgeInsets::symmetric(12.0f, 6.0f),
        .alignment = Alignments::center,
        .child = Row({ .children = Children(
            Container({
                .width = 29.0f, .height = 29.0f,
                .decoration = BoxDecoration {startingPoint ? yellow : paleCoral, {}, 14.5f},
                .alignment = Alignments::center,
                .child = strong(std::to_string(position + 1), 13.0f, startingPoint ? ink : coralInk),
            }),
            flex(Column({ .mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Start,
                .children = Children(strong(stop.name, 15.0f), label(stop.detail, 12.0f, muted)), .spacing = 2.0f })),
            strong(timeLabel(departure + stop.offsetMinutes), 14.0f, blue)),
            .spacing = 11.0f }) });
}

class WeekendAtlas final : public StatefulWidget
{
public:
    explicit WeekendAtlas(std::string photo) : m_photo(std::move(photo)) {}

    WidgetObject build(BuildContext&) override
    {
        const Route& route = routes[m_route];
        return Scaffold({
            .appBar = TitleBar({ .title = "Weekend Atlas" }),
            .body = Padding({ .padding = EdgeInsets::symmetric(27.0f, 20.0f),
                .child = Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
                    .children = Children(
                        header(),
                        flex(Row({ .children = Children(
                            flex(cityView(route), 11),
                            flex(itinerary(route), 9)), .spacing = 17.0f }))),
                    .spacing = 17.0f }) }),
            .backgroundColor = paper,
        });
    }

private:
    WidgetObject header()
    {
        WidgetList times;
        for (const int departure : departureTimes)
        {
            times.push_back(toWidgetPtr(Button({
                .label = timeLabel(departure),
                .onTap = [this, departure] { setState([this, departure] { m_departure = departure; }); },
                .style = choiceStyle(63.0f, m_departure == departure),
            })));
        }

        return Row({ .children = Children(
            flex(Column({ .mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Start,
                .children = Children(label("Lisbon, on foot", 43.0f, blue, "Georgia"),
                    label("Self-guided walks through the Portuguese capital", 15.0f, muted)),
                .spacing = 2.0f })),
            Container({ .decoration = BoxDecoration {yellow, {}, 10.0f},
                .padding = EdgeInsets::symmetric(11.0f, 7.0f),
                .child = Row({ .mainAxisSize = MainAxisSize::Min,
                    .children = Children(strong("Depart at", 14.0f),
                        Row({ .mainAxisSize = MainAxisSize::Min, .children = std::move(times), .spacing = 5.0f })),
                    .spacing = 10.0f }) })),
            .spacing = 12.0f });
    }

    WidgetObject photo()
    {
        if (m_photo.empty())
        {
            return Container({ .color = softYellow, .alignment = Alignments::center,
                .child = strong("Lisbon photo unavailable", 18.0f) });
        }
        return Image({ .path = m_photo, .fit = BoxFit::Cover });
    }

    WidgetObject cityView(const Route& route)
    {
        return Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
            .children = Children(
                flex(photo()),
                Container({
                    .decoration = BoxDecoration {blue, {}, 11.0f},
                    .padding = EdgeInsets::all(17.0f),
                    .child = Row({ .children = Children(
                        flex(Column({ .mainAxisSize = MainAxisSize::Min, .crossAxisAlignment = CrossAxisAlignment::Start,
                            .children = Children(label(route.name, 25.0f, white, "Georgia"),
                                label(route.description, 13.0f, paleBlue)), .spacing = 5.0f })),
                        routeFact(route.distance, "Distance"),
                        routeFact(std::format("{} min", route.stops.back().offsetMinutes), "To finish")),
                        .spacing = 14.0f }),
                })), .spacing = 12.0f });
    }

    WidgetObject itinerary(const Route& route)
    {
        WidgetList choices;
        for (std::size_t index = 0; index < routes.size(); ++index)
        {
            choices.push_back(toWidgetPtr(flex(Button({
                .label = routes[index].tab,
                .onTap = [this, index] { setState([this, index] { m_route = index; }); },
                .style = choiceStyle(112.0f, m_route == index),
            }))));
        }

        WidgetList stops;
        for (std::size_t index = 0; index < route.stops.size(); ++index)
        {
            stops.push_back(toWidgetPtr(flex(stopRow(route.stops[index], m_departure, index))));
        }

        return Container({
            .decoration = BoxDecoration {white, Border::all(border), 13.0f},
            .padding = EdgeInsets::all(17.0f),
            .child = Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
                .children = Children(
                    strong("Choose a route", 21.0f),
                    Row({ .children = std::move(choices), .spacing = 7.0f }),
                    Container({ .height = 1.0f, .color = border }),
                    flex(Column({ .crossAxisAlignment = CrossAxisAlignment::Stretch,
                        .children = std::move(stops), .spacing = 8.0f }))),
                .spacing = 12.0f }),
        });
    }

    std::string m_photo;
    std::size_t m_route {};
    int m_departure {departureTimes.front()};
};
}

int main()
{
    Win32App app({ .window = {.title = "Weft Weekend Atlas", .width = 1050, .height = 690} });
    return app.run(WeekendAtlas(assetPath()));
}
