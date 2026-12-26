#include "tanks.h"

#include <stdio.h>

#define TANK_WIDTH 36
#define TANK_HEIGHT 104
#define TANK_DISTANCE 42
#define FRAME_PADDING 6
#define FRAME_DISTANCE 18
#define LINE_HEIGHT 20
#define PERCENTAGE_SIZE 8

static const COLORREF INK_COLORS[INK_COUNT] = {RGB(38, 40, 43), RGB(10, 155, 214), RGB(208, 36, 124), RGB(242, 197, 0)};

static void fill(HDC canvas, area_t area, HBRUSH brush)
{
    RECT place = layout_rect(area);

    FillRect(canvas, &place, brush);
}

static void write_centred(HDC canvas, area_t area, const wchar_t *text)
{
    RECT place = layout_rect(area);

    DrawTextW(canvas, text, -1, &place, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOCLIP);
}

static void draw_tank(HDC canvas, int x, int y, COLORREF color, int percentage)
{
    wchar_t text[PERCENTAGE_SIZE] = L"?";

    fill(canvas, (area_t){x, y, TANK_WIDTH, TANK_HEIGHT}, GetSysColorBrush(COLOR_BTNFACE));

    if (percentage != INK_UNKNOWN) {
        int level = TANK_HEIGHT * percentage / 100;
        HBRUSH brush = CreateSolidBrush(color);

        fill(canvas, (area_t){x, y + TANK_HEIGHT - level, TANK_WIDTH, level}, brush);
        DeleteObject(brush);
        swprintf(text, PERCENTAGE_SIZE, L"%d%%", percentage);
    }

    write_centred(canvas, (area_t){x, y + TANK_HEIGHT + FRAME_PADDING + 2, TANK_WIDTH, LINE_HEIGHT}, text);
}

/* Draws a cartridge with the given inks and returns its width. */
static int draw_cartridge(HDC canvas, int x, int y, const wchar_t *name, const int *ink, const COLORREF *colors,
                          int ink_count)
{
    int width = (ink_count - 1) * TANK_DISTANCE + TANK_WIDTH + 2 * FRAME_PADDING;
    RECT frame = layout_rect((area_t){x, y, width, TANK_HEIGHT + 2 * FRAME_PADDING});

    FillRect(canvas, &frame, GetSysColorBrush(COLOR_WINDOW));
    FrameRect(canvas, &frame, GetSysColorBrush(COLOR_BTNSHADOW));

    for (int i = 0; i < ink_count; i++) {
        draw_tank(canvas, x + FRAME_PADDING + i * TANK_DISTANCE, y + FRAME_PADDING, colors[i], ink[i]);
    }

    write_centred(canvas, (area_t){x, y + TANK_HEIGHT + 2 * FRAME_PADDING + LINE_HEIGHT, width, LINE_HEIGHT}, name);

    return width;
}

void tanks_draw(HDC canvas, int x, int y, const printer_status_t *status)
{
    SelectObject(canvas, layout_text_font());
    SetBkMode(canvas, TRANSPARENT);
    SetTextColor(canvas, GetSysColor(COLOR_BTNTEXT));

    int black_width = draw_cartridge(canvas, x, y, L"Fekete", status->ink, INK_COLORS, 1);
    draw_cartridge(canvas, x + black_width + FRAME_DISTANCE, y, L"Színes", status->ink + 1, INK_COLORS + 1,
                   INK_COUNT - 1);
}
