# Weft

Weft is a header-only C++20 library for building Windows desktop interfaces.
It uses Direct2D by default and builds with MSVC and the Windows SDK.

- Compose layouts with widgets such as `Row`, `Column`, and `ListView`.
- Bind form fields to state with `bind()` and manage submissions with `asyncSubmit()`.
- Run background work with `runTask()`. A task is cancelled when its widget unmounts.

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

## Build the example and run the tests

From a Visual Studio developer shell with Ninja available, run the following
commands in the repository root.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWEFT_BUILD_EXAMPLES=ON -DWEFT_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
.\build\weft_hello_world.exe
```

## Material Symbols

For optional icon definitions, include `material_symbols_icons.h`. Supply a
compatible Material Symbols font and call
`app.useMaterialSymbols("MaterialSymbolsOutlined.ttf")` before `app.run()`.

## License

Weft is available under the [MIT License](LICENSE). The generated Material
Symbols codepoint definitions come from Google's Material Design Icons project
and are covered by the [Apache License 2.0](LICENSE-Material-Symbols.txt).
