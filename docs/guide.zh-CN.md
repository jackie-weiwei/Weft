# Weft 使用说明

Weft 是 C++20 桌面 UI 头文件库。本文使用 Windows 和 MSVC，渲染可选 Direct2D 或 GDI+，默认使用 Direct2D。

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

## 开发里程碑

| 里程碑 | 当前状态 | 验收条件 |
| --- | --- | --- |
| [Linux 支持](https://github.com/jackie-weiwei/Weft/milestone/1) | 已有实验性的原生 X11 后端 | 在 Linux 上独立构建并运行示例，为窗口生命周期、键鼠输入、剪贴板和 DPI 缩放补齐回归测试。 |
| [macOS 支持](https://github.com/jackie-weiwei/Weft/milestone/2) | 计划新增原生后端 | 接入原生窗口和渲染，在 Apple Silicon 上构建并运行示例，验证窗口生命周期、键鼠输入、剪贴板和 Retina 缩放。 |
