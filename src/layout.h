/* Windows and controls, measured in pixels of a normal screen and enlarged on sharper ones. */
#ifndef LAYOUT_H
#define LAYOUT_H

#include <windows.h>

typedef struct {
    int x;
    int y;
    int width;
    int height;
} area_t;

/* Reads the screen's sharpness and the user's font. Comes before everything else here. */
void layout_init(void);

int layout_scale(int size);

/* The opposite of layout_scale, rounded up. */
int layout_unscale(int pixels);

RECT layout_rect(area_t area);

HFONT layout_text_font(void);

/* Creates a window class whose windows handle the keyboard like a dialog. */
void layout_register(const wchar_t *class_name, WNDPROC procedure);

/* Opens a window with the given space inside, centred on its owner or on the screen. */
HWND layout_open(const wchar_t *class_name, const wchar_t *title, DWORD style, HWND owner, int width, int height);

HWND layout_add(HWND window, const wchar_t *control, const wchar_t *text, DWORD style, area_t area, int id);

/* Adds a line of large text. */
HWND layout_add_heading(HWND window, const wchar_t *text, area_t area, int id);

#endif
