#include "layout.h"

#define NORMAL_DPI 96

static int screen_dpi = NORMAL_DPI;
static HFONT text_font;
static HFONT heading_font;

void layout_init(void)
{
    NONCLIENTMETRICSW metrics = {.cbSize = sizeof(metrics)};
    LOGFONTW *font = &metrics.lfMessageFont;
    HDC screen = GetDC(NULL);

    screen_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);

    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    text_font = CreateFontIndirectW(font);

    font->lfHeight = MulDiv(font->lfHeight, 4, 3);
    font->lfWeight = FW_SEMIBOLD;
    heading_font = CreateFontIndirectW(font);
}

int layout_scale(int size)
{
    return MulDiv(size, screen_dpi, NORMAL_DPI);
}

int layout_unscale(int pixels)
{
    return (pixels * NORMAL_DPI + screen_dpi - 1) / screen_dpi;
}

RECT layout_rect(area_t area)
{
    return (RECT){
        .left = layout_scale(area.x),
        .top = layout_scale(area.y),
        .right = layout_scale(area.x + area.width),
        .bottom = layout_scale(area.y + area.height),
    };
}

HFONT layout_text_font(void)
{
    return text_font;
}

void layout_register(const wchar_t *class_name, WNDPROC procedure)
{
    HINSTANCE program = GetModuleHandleW(NULL);
    WNDCLASSW window_class = {
        .lpfnWndProc = procedure,
        .cbWndExtra = DLGWINDOWEXTRA,
        .hInstance = program,
        .hIcon = LoadIconW(program, MAKEINTRESOURCEW(1)),
        .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
        .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1),
        .lpszClassName = class_name,
    };

    RegisterClassW(&window_class);
}

static RECT find_surroundings(HWND owner)
{
    RECT surroundings;

    if (!owner || !GetWindowRect(owner, &surroundings)) {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &surroundings, 0);
    }

    return surroundings;
}

HWND layout_open(const wchar_t *class_name, const wchar_t *title, DWORD style, HWND owner, int width, int height)
{
    RECT around = find_surroundings(owner);
    RECT frame = {0, 0, layout_scale(width), layout_scale(height)};

    AdjustWindowRectEx(&frame, style, FALSE, WS_EX_CONTROLPARENT);

    int full_width = frame.right - frame.left;
    int full_height = frame.bottom - frame.top;
    int x = (around.left + around.right - full_width) / 2;
    int y = (around.top + around.bottom - full_height) / 2;

    return CreateWindowExW(WS_EX_CONTROLPARENT, class_name, title, style, max(x, 0), max(y, 0), full_width, full_height,
                           owner, NULL, GetModuleHandleW(NULL), NULL);
}

HWND layout_add(HWND window, const wchar_t *control, const wchar_t *text, DWORD style, area_t area, int id)
{
    RECT place = layout_rect(area);
    HWND added = CreateWindowExW(0, control, text, WS_CHILD | WS_VISIBLE | style, place.left, place.top,
                                 place.right - place.left, place.bottom - place.top, window, (HMENU)(INT_PTR)id,
                                 GetModuleHandleW(NULL), NULL);

    SendMessageW(added, WM_SETFONT, (WPARAM)text_font, FALSE);

    return added;
}

HWND layout_add_heading(HWND window, const wchar_t *text, area_t area, int id)
{
    HWND heading = layout_add(window, L"STATIC", text, SS_NOPREFIX, area, id);

    SendMessageW(heading, WM_SETFONT, (WPARAM)heading_font, FALSE);

    return heading;
}
