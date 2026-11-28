#include "weft_win32.h"

int main()
{
    Win32App app({.window = {.title = "Weft Hello World", .width = 520, .height = 320}});
    return app.run(Scaffold({
        .appBar = TitleBar({.title = "Weft Hello World"}),
        .body = Center(Text({.value = "Hello, Weft!", .fontSize = 28.0f})),
    }));
}
