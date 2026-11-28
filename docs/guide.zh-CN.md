# Weft 使用说明

Weft 是 C++20 桌面 UI 头文件库。本文使用 Windows、MSVC 和 Direct2D。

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

## 把布局、表单和后台任务串起来

- 用 `Row`、`Column` 和 `Expanded` 组织布局。使用 `spacing` 设置子项间距，用 `Padding` 设置容器内边距。
- 用 `ListView::items()` 展示数据列表。给每项传入稳定的 ID 作为键，便于筛选或排序时保留组件身份。
- 用 `showDialog()` 打开自定义弹窗。在弹窗里用 `asyncSubmit()` 统一回车和保存按钮，自动防止重复提交。`input` 在 UI 线程读取草稿，`worker` 在后台执行，`onDone` 将结果送回 UI 线程。关闭弹窗时任务收到取消信号，迟到的回调会被拦截。
- 用 `runTask()` 处理一次性后台工作。需要持续更新进度时用 `runWithProgress()`，在 `.onProgress` 中更新界面。后台函数可以用 `CancellationToken` 响应取消。

![任务队列的异步编辑表单](screenshots/task-editor.png)

例子都使用公共接口。可以直接看[仪表盘](../examples/dashboard/main.cpp)的图表、[任务队列](../examples/task_queue/main.cpp)的筛选和保存，或[信号工作室](../examples/signal_studio/main.cpp)的控件绑定。
