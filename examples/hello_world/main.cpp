#include "weft_win32.h"

int main()
{
    Win32App app({.window = {.title = "Weft Hello World"}});
    return app.run(Text({.value = "Hello, Weft"}));
}
