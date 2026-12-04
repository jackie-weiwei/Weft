# Weft 使用说明

Weft 是 C++20 桌面 UI 头文件库。本文使用 Windows 和 MSVC，渲染可选 Direct2D 或 GDI+，默认使用 Direct2D。

## 项目特点

- **注重渲染性能。** Direct2D 支持按脏区域局部重绘。`ListView` 支持固定或可变行高的懒构建和布局。`GridView` 使用固定的 `itemExtent` 按范围构建条目。
- **API 简洁。** 用声明式组件和具名选项组织布局，用 `bind()` 连接表单和状态。CMake 通过 `add_subdirectory()` 和 `Weft::Win32` 接入。
- **发布文件少。** Weft 的头文件随应用一起编译。仅使用系统资源的 Hello World 示例启用静态 MSVC 运行库（`/MT`）后，可以发布为单个 `.exe`。
- **异步任务跟随组件生命周期。** `runTask()` 执行后台任务，`runWithProgress()` 报告进度。卸载组件时发出取消信号并拦截迟到的 UI 回调。`asyncSubmit()` 会拦截执行期间的重复提交。
- **支持常见 Windows 桌面交互。** 支持原生输入法、系统剪贴板、键盘焦点和每显示器 DPI 缩放。
- **支持自定义绘制。** `CustomPaint` 通过统一的 `Canvas` 接口绘制图表和波形，同一份绘制代码可用于两种 Windows 后端。[后端切换示例](../examples/backend_switch/main.cpp)

## 运行示例

准备 Visual Studio 的「使用 C++ 的桌面开发」工作负载、Windows SDK、CMake 3.24 或更新版本，以及 Ninja。在 Visual Studio 的 **x64 Native Tools Command Prompt** 里进入仓库目录，执行以下命令。

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWEFT_BUILD_EXAMPLES=ON -DWEFT_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

| 运行文件 | 演示内容 |
| --- | --- |
| `build\weft_hello_world.exe` | 创建 D2D 窗口并显示文字。 |
| `build\weft_dashboard.exe` | 组合运营指标、自绘趋势图，并交互切换时间范围。 |
| `build\weft_task_queue.exe` | 搜索与选择任务，通过表单异步保存到内存。 |
| `build\weft_signal_studio.exe` | 使用滑块、开关和预设实时改变合成波形。 |
| `build\weft_backend_switch.exe` | 用同一界面体验 Direct2D 和 GDI+，通过启动参数选择。 |
| `build\weft_color_lab.exe` | 选择和调整调色板，实时预览并复制十六进制色值。[源码](../examples/color_lab/main.cpp) |
| `build\weft_weekend_atlas.exe` | 切换里斯本步行路线，查看途经地点、步行距离和耗时。[源码](../examples/weekend_atlas/main.cpp) |
| `build\weft_sunroom_planner.exe` | 查看每周日程，切换日期并勾选任务。[源码](../examples/sunroom_planner/main.cpp) |

[查看示例截图](../README.md#demo-gallery)。Weekend Atlas 的照片会在构建时复制到可执行文件旁的 `weft_weekend_atlas_assets/`，移动 Demo 时请一并带上。

### 构建单文件发布示例

在新的 `build-release` 目录配置 Release，选择静态 MSVC 运行库，再单独构建 Hello World。

```bat
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DWEFT_BUILD_EXAMPLES=ON
cmake --build build-release --target weft_hello_world
```

示例的发布文件是 `build-release\weft_hello_world.exe`。如果应用加载自带字体、图片等资源，发布时需一并带上用到的资源。

## 接入自己的项目

把源码放到项目里的 `Weft/` 目录。CMake 会通过 `Weft::Win32` 带入头文件路径、C++20、UTF-8 编译选项和所需的 Windows 系统库。

```cmake
cmake_minimum_required(VERSION 3.24)
project(MyApp LANGUAGES CXX)

add_subdirectory(Weft)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Weft::Win32)
```

在 `main.cpp` 中，`Win32App` 默认选择 Direct2D。`TitleBar` 提供窗口拖动与操作按钮，这里再加一个由同一份状态驱动的输入框和文字预览。

```cpp
#include "weft_win32.h"

class Notes final : public StatefulWidget
{
    struct State { std::string note; };

    WidgetObject build(BuildContext& context) override
    {
        auto& state = context.state<State>();
        return Scaffold({
            .appBar = TitleBar({.title = "My Notes"}),
            .body = Padding({
                .padding = EdgeInsets::all(24.0f),
                .child = Column({
                    .children = Children(
                        TextBox(bind(state.note), {.placeholder = "Write a note"}),
                        Text({.value = state.note}),
                        Button({
                            .label = "Clear",
                            .onTap = [this, &state] { setState([&] { state.note.clear(); }); },
                        })),
                    .spacing = 12.0f,
                }),
            }),
        });
    }
};

int main()
{
    Win32App app({.window = {.title = "My Notes", .width = 480, .height = 320}});
    return app.run(Notes{});
}
```

`context.state<T>()` 在组件重建时保存状态。`bind()` 自动把输入框的值写回字段并请求重建。按钮需要同时更改多个字段时，把这次更新放进 `setState()`。

## 文字字重

在 `TextStyle` 里设置 `.fontWeight = FontWeight::Bold` 即可加粗，也可直接在 `Text` 的具名选项中使用 `fontWeight`。默认字重为 `FontWeight::Normal`。Windows 上的 Direct2D 和 GDI+ 会用同一字重测量和绘制文字。

```cpp
auto heading = Text({
    .value = "设备列表",
    .style = TextStyle{.fontSize = 22.0f, .fontWeight = FontWeight::Bold},
});
auto label = Text({.value = "运行中", .fontWeight = FontWeight::Bold});
```

## 渐变、标题栏和窗口图标

给 `BoxDecoration` 设置 `gradient`，就能为容器、按钮等使用装饰的组件添加线性渐变。色标位置取 0 到 1，按位置严格递增，方向默认从左到右。`start` 和 `end` 相对绘制区域归一化，例如 `{0, 0}` 到 `{1, 1}` 是左上到右下。Direct2D 和 GDI+ 都支持多色标、透明度和圆角。

```cpp
auto banner = Container({
    .decoration = {
        .borderRadius = 12.0f,
        .gradient = LinearGradient{.stops = {
            {0.0f, rgb(232, 250, 242)},
            {0.5f, rgb(181, 232, 213)},
            {1.0f, rgb(116, 201, 171)},
        }},
    },
    .padding = EdgeInsets::all(16.0f),
    .child = Text({.value = "Service overview"}),
});
```

`CustomPaint` 中也可以用 `canvas.fillLinearGradient(rect, gradient, radius)`。标题栏的 `leading` 和 `trailing` 接收返回组件的构建函数，分别位于标题前和系统窗口按钮前。普通组件可交互，点击按钮会执行按钮自己的回调。用 `captionIconSize` 和 `captionIconStrokeWidth` 可以统一调整三个系统按钮的图标尺寸和线条粗细，单位为 DIP。

```cpp
auto titleBar = TitleBar({
    .title = "My App",
    .leading = [] { return Text({.value = "◆"}); },
    .trailing = [] {
        return Button({
            .label = "Help",
            .onTap = [] { /* Open help. */ },
            .style = ButtonStyle{.width = 68.0f, .height = 30.0f},
        });
    },
    .captionIconSize = 19.0f,
    .captionIconStrokeWidth = 1.5f,
});
```

把 ICO 放入可执行文件的 `.rc` 资源，再通过 `Win32AppOptions::icon` 指定资源 ID。可以为小图标指定不同的 ID，省略时共用主图标资源。Weft 会在窗口显示前安装图标，并在 DPI 变化时重新选择合适的尺寸。

```cpp
Win32App app({
    .window = {.title = "My App"},
    .icon = {.resourceId = IDI_MY_APP, .smallResourceId = IDI_MY_APP_SMALL},
});
```

## 选择 Direct2D 或 GDI+

两种后端都通过 `Weft::Win32` 使用。创建 `Win32App` 时，给 `Win32AppOptions::backend` 指定 `Win32RenderBackend::GdiPlus` 即可使用 GDI+。

```cpp
Win32App app({
    .window = {.title = "My App"},
    .backend = Win32RenderBackend::GdiPlus,
});
```

可以用 `Win32RenderBackend::Direct2D` 显式选择 Direct2D。要查看同一界面在两种后端下的效果，按[运行示例](#运行示例)中的命令完成构建，再运行以下任一命令。

```bat
build\weft_backend_switch.exe --backend d2d
build\weft_backend_switch.exe --backend gdiplus
```

省略 `--backend` 时使用 Direct2D。后端在窗口启动时选择，重新运行即可切换。 [示例源码](../examples/backend_switch/main.cpp)

![Weft 后端切换示例在 GDI+ 下运行的实拍](screenshots/backend-gdiplus.png)

## 把布局、表单和后台任务串起来

- 用 `Row`、`Column` 和 `Expanded` 组织布局。使用 `spacing` 设置子项间距，用 `Padding` 设置容器内边距。
- 用 `ListView::items()` 展示数据列表。给每项传入稳定的 ID 作为键，便于筛选或排序时保留组件身份。
- 用 `showDialog()` 打开自定义弹窗。在弹窗里用 `asyncSubmit()` 统一回车和保存按钮，自动防止重复提交。`input` 在 UI 线程读取草稿，`worker` 在后台执行，`onDone` 将结果送回 UI 线程。关闭弹窗时任务收到取消信号，迟到的回调会被拦截。
- 用 `runTask()` 处理一次性后台工作。需要持续更新进度时用 `runWithProgress()`，在 `.onProgress` 中更新界面。后台函数可以用 `CancellationToken` 响应取消。

![任务队列的异步编辑表单](screenshots/task-editor.png)

例子都使用公共接口。可以直接看[仪表盘](../examples/dashboard/main.cpp)的图表、[任务队列](../examples/task_queue/main.cpp)的筛选和保存，或[信号工作室](../examples/signal_studio/main.cpp)的控件绑定。

## 可变行高的懒列表

把列表放在有高度约束的容器里，例如 `Column` 的 `Expanded`。用 `estimatedItemExtent` 提供未测量行的初始高度估计，单位为 DIP。行高由行组件自身决定。

```cpp
auto list = ListView::items(cabinets, {
    .spacing = 12.0f,
    .estimatedItemExtent = 160.0f,
}, [](const Cabinet& cabinet) {
    return CabinetRow(cabinet);
}, [](const Cabinet& cabinet) {
    return cabinet.id;
});
```

列表只挂载并布局可见范围和缓冲区内的行。测过的高度按键缓存，行高更新时尽量保持视口顶端的同一项及其行内偏移。宽度变化时会重新测量。尚未测过的行使用估计高度，因此远距离滚动和滚动条长度会随测量校正。

为每行提供唯一且稳定的 ID。行离开缓冲区后组件会卸载，需要跨滚动保存的编辑或展开状态可放在列表外。直接使用 `ListViewOptions` 时，可以用 `itemBuilder`、数值 `itemKey` 和 `estimatedItemExtent`，并用 `cacheExtent` 调整视口两侧的缓冲距离。

## 开发里程碑

| 里程碑 | 当前状态 | 验收条件 |
| --- | --- | --- |
| [Linux 支持](https://github.com/jackie-weiwei/Weft/milestone/1) | 已有实验性的原生 X11 后端 | 在 Linux 上独立构建并运行示例，为窗口生命周期、键鼠输入、剪贴板和 DPI 缩放补齐回归测试。 |
| [macOS 支持](https://github.com/jackie-weiwei/Weft/milestone/2) | 计划新增原生后端 | 接入原生窗口和渲染，在 Apple Silicon 上构建并运行示例，验证窗口生命周期、键鼠输入、剪贴板和 Retina 缩放。 |
