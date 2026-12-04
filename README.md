# Weft

Weft is a header-only C++20 library for building Windows desktop interfaces.
It builds with MSVC and the Windows SDK and supports Direct2D and GDI+.
Direct2D is the default.

[中文使用说明](docs/guide.zh-CN.md)

## Demo gallery

[Weekend Atlas](examples/weekend_atlas/main.cpp) demonstrates a Lisbon route guide. Switch routes to inspect the stops, duration, and walking distance.

![Weekend Atlas with a yellow Lisbon tram, an ultramarine guide, and a route selector](docs/screenshots/weekend-atlas.png)

| [Color Lab](examples/color_lab/main.cpp) | [Sunroom Planner](examples/sunroom_planner/main.cpp) |
| --- | --- |
| ![Color Lab with a bold cobalt preview and selectable color swatches](docs/screenshots/color-lab.png) | ![Sunroom Planner with colorful weekday cards and a checklist](docs/screenshots/sunroom-planner.png) |
| Pick a palette, adjust it in the live preview, and copy a swatch as hex. | Pick a day, inspect its agenda, and mark tasks complete. |

### More demos

![Weft operations dashboard running on Direct2D](docs/screenshots/dashboard.png)

[Operations Dashboard](examples/dashboard/main.cpp) shows service metrics and a time-range chart drawn with `CustomPaint`.

| [Task Queue](examples/task_queue/main.cpp) | [Signal Studio](examples/signal_studio/main.cpp) |
| --- | --- |
| ![Weft Task Queue](docs/screenshots/task-queue.png) | ![Weft Signal Studio](docs/screenshots/signal-studio.png) |
| Search tasks, select a row, and save changes to an in-memory queue with an asynchronous form. | Adjust a synthesized signal and see the waveform respond to sliders and presets. |

## Features

- **Efficient native rendering.** Direct2D uses dirty regions for incremental redraws. `ListView` can lazily build and lay out fixed- or variable-height rows near the viewport. `GridView` supports the same windowing with a fixed `itemExtent`.
- **Concise C++20 APIs.** Compose layouts with widgets and named options, connect form fields to state with `bind()`, and integrate through a single CMake target, `Weft::Win32`.
- **Compact deployment.** Weft compiles into the application. With the static MSVC runtime (`/MT`), the asset-free Hello World example ships as a single `.exe`.
- **Widget-scoped async work.** Start work with `runTask()` or report progress with `runWithProgress()`. Unmounting the widget requests cancellation and suppresses pending UI callbacks. `asyncSubmit()` guards against repeated submissions while work is in progress.
- **Windows desktop integration.** Use native IME input, the Windows clipboard, keyboard focus, and per-monitor DPI scaling.
- **Custom drawing.** Use `CustomPaint` and the same `Canvas` API for charts, waveforms, and other visuals on Windows renderers. [Backend Switch demo](examples/backend_switch/main.cpp)
- **Native window and styling options.** Style containers with linear gradients and text with bold weight, add widgets to the title bar, and configure executable icon resources through `Win32AppOptions`. [Examples and usage](docs/guide.zh-CN.md#渐变标题栏和窗口图标)

## Add Weft to your application

Place this repository in a `Weft/` directory beside your project's
`CMakeLists.txt`. Weft requires CMake 3.24 or newer.

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyApp LANGUAGES CXX)

add_subdirectory(Weft)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Weft::Win32)
```

```cpp
#include "weft_win32.h"

int main()
{
    Win32App app({.window = {.title = "Hello, Weft"}});
    return app.run(Text({.value = "Hello, Weft!"}));
}
```

`Weft::Win32` provides the include directory, C++20 compile features, UTF-8
source encoding, and Windows libraries. Use `Weft::Core` and `weft.h` for
platform-independent widget code.

## Choose a rendering backend

Both Windows backends are available through `Weft::Win32`. Set
`Win32AppOptions::backend` when creating the app to select GDI+.

```cpp
Win32App app({
    .window = {.title = "Hello, Weft"},
    .backend = Win32RenderBackend::GdiPlus,
});
```

Use `Win32RenderBackend::Direct2D` to select Direct2D explicitly. The
[Backend Switch demo](examples/backend_switch/main.cpp) renders the same
interface on the backend selected at startup. After building the examples,
run either command. Launching without `--backend` selects Direct2D.

```powershell
.\build\weft_backend_switch.exe --backend d2d
.\build\weft_backend_switch.exe --backend gdiplus
```

[Screenshot of the demo running on GDI+](docs/screenshots/backend-gdiplus.png)

## Build the demos and run the tests

From a Visual Studio developer shell with Ninja available, run the following
commands in the repository root.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWEFT_BUILD_EXAMPLES=ON -DWEFT_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
.\build\weft_hello_world.exe
.\build\weft_dashboard.exe
.\build\weft_task_queue.exe
.\build\weft_signal_studio.exe
.\build\weft_color_lab.exe
.\build\weft_weekend_atlas.exe
.\build\weft_sunroom_planner.exe
```

CMake stages the generated Weekend Atlas photo in the `weft_weekend_atlas_assets/` directory next to the executable. Keep that directory with the demo if you move it.

## Development roadmap

| Milestone | Current status | Completion criteria |
| --- | --- | --- |
| [Linux support](https://github.com/jackie-weiwei/Weft/milestone/1) | Experimental native X11 backend | Build and run a demo on Linux. Add regression coverage for window lifecycle, keyboard and mouse input, clipboard, and DPI scaling. |
| [macOS support](https://github.com/jackie-weiwei/Weft/milestone/2) | Planned native backend | Integrate native windowing and rendering. Build and run a demo on Apple Silicon, and verify window lifecycle, keyboard and mouse input, clipboard, and Retina scaling. |

## Material Symbols

For optional icon definitions, include `material_symbols_icons.h`. Supply a
compatible Material Symbols font and call
`app.useMaterialSymbols("MaterialSymbolsOutlined.ttf")` before `app.run()`.

## License

Weft is available under the [MIT License](LICENSE). The generated Material
Symbols codepoint definitions come from Google's Material Design Icons project
and are covered by the [Apache License 2.0](LICENSE-Material-Symbols.txt).
