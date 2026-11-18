#include <X11/Xlib.h>
#include <string.h>

#ifndef WITNESS_DISPLAY
#define WITNESS_DISPLAY ":1"
#endif
#ifndef WITNESS_WIDTH
#define WITNESS_WIDTH 640
#endif
#ifndef WITNESS_HEIGHT
#define WITNESS_HEIGHT 480
#endif

/* One local display only. Healthy connection means an actual X round trip. */
int main(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "allow") && strcmp(argv[1], "deny")))
        return 2;
    Display *display = XOpenDisplay(WITNESS_DISPLAY);
    if (!display)
        return strcmp(argv[1], "deny") != 0;
    if (!strcmp(argv[1], "deny")) {
        XCloseDisplay(display);
        return 1;
    }
    Window root;
    int x, y;
    unsigned int width, height, border, depth;
    int ok = XGetGeometry(display, DefaultRootWindow(display), &root, &x, &y,
                          &width, &height, &border, &depth);
    XCloseDisplay(display);
    return !(ok && width == WITNESS_WIDTH && height == WITNESS_HEIGHT && depth == 24);
}
