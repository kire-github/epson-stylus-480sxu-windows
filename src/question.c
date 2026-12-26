#include "question.h"

#include "layout.h"

#define CLASS_NAME L"Epson480Question"
#define WIDTH 380
#define MARGIN 18
#define TEXT_WIDTH (WIDTH - 2 * MARGIN)
#define TEXT_TOP 48
#define TEXT_SPACE 14
#define PATTERN_HEIGHT 74
#define SAMPLE_WIDTH 150
#define SAMPLE_LINE_HEIGHT 3
#define SAMPLE_LINE_DISTANCE 11
#define SAMPLE_GAP_WIDTH 22
#define BUTTON_HEIGHT 28
#define FIRST_WIDTH 126
#define SECOND_WIDTH 126
#define CANCEL_WIDTH 76
#define BUTTON_DISTANCE 8

static const COLORREF SAMPLE_COLORS[] = {RGB(38, 40, 43), RGB(10, 155, 214), RGB(208, 36, 124), RGB(242, 197, 0)};
#define SAMPLE_COUNT ((int)(sizeof(SAMPLE_COLORS) / sizeof(SAMPLE_COLORS[0])))

static bool is_open;
static answer_t answer;
static bool has_pattern;
static int pattern_top;

static void fill(HDC canvas, area_t area, COLORREF color)
{
    RECT place = layout_rect(area);
    HBRUSH brush = CreateSolidBrush(color);

    FillRect(canvas, &place, brush);
    DeleteObject(brush);
}

/* Draws one line per ink. In the bad sample, the black and the magenta line have a gap. */
static void draw_sample(HDC canvas, int x, const wchar_t *caption, bool with_gaps)
{
    static const int GAPS[SAMPLE_COUNT] = {55, 0, 98, 0};

    for (int i = 0; i < SAMPLE_COUNT; i++) {
        int y = pattern_top + i * SAMPLE_LINE_DISTANCE;

        fill(canvas, (area_t){x, y, SAMPLE_WIDTH, SAMPLE_LINE_HEIGHT}, SAMPLE_COLORS[i]);

        if (with_gaps && GAPS[i]) {
            fill(canvas, (area_t){x + GAPS[i], y, SAMPLE_GAP_WIDTH, SAMPLE_LINE_HEIGHT}, GetSysColor(COLOR_BTNFACE));
        }
    }

    RECT place = layout_rect((area_t){x, pattern_top + SAMPLE_COUNT * SAMPLE_LINE_DISTANCE, SAMPLE_WIDTH, 20});
    DrawTextW(canvas, caption, -1, &place, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
}

static void paint(HWND window)
{
    PAINTSTRUCT area;
    HDC canvas = BeginPaint(window, &area);

    if (has_pattern) {
        SelectObject(canvas, layout_text_font());
        SetBkMode(canvas, TRANSPARENT);
        SetTextColor(canvas, GetSysColor(COLOR_BTNTEXT));

        draw_sample(canvas, MARGIN, L"Jó", false);
        draw_sample(canvas, WIDTH - MARGIN - SAMPLE_WIDTH, L"Hézagos", true);
    }

    EndPaint(window, &area);
}

static void close_with(answer_t given)
{
    answer = given;
    is_open = false;
}

static void handle_button(int id)
{
    switch (id) {
    case IDOK:
        close_with(ANSWER_FIRST);
        break;
    case IDNO:
        close_with(ANSWER_SECOND);
        break;
    case IDCANCEL:
        close_with(ANSWER_CANCEL);
        break;
    }
}

static LRESULT CALLBACK handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_CLOSE:
        close_with(ANSWER_CANCEL);
        return 0;
    case WM_COMMAND:
        handle_button(LOWORD(wparam));
        return 0;
    default:
        return DefDlgProcW(window, message, wparam, lparam);
    }
}

static int measure_text(const wchar_t *text)
{
    RECT place = {0, 0, layout_scale(TEXT_WIDTH), 0};
    HDC screen = GetDC(NULL);

    SelectObject(screen, layout_text_font());
    DrawTextW(screen, text, -1, &place, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    ReleaseDC(NULL, screen);

    return layout_unscale(place.bottom);
}

/* Adds the buttons from right to left. Returns the one that the Enter key presses at first. */
static HWND add_buttons(HWND window, const question_t *question, int top)
{
    int right = WIDTH - MARGIN;
    HWND cancel = NULL;

    if (question->cancel) {
        right -= CANCEL_WIDTH;
        cancel = layout_add(window, L"BUTTON", question->cancel, WS_TABSTOP,
                            (area_t){right, top, CANCEL_WIDTH, BUTTON_HEIGHT}, IDCANCEL);
        right -= BUTTON_DISTANCE;
    }

    right -= SECOND_WIDTH;
    layout_add(window, L"BUTTON", question->second, WS_TABSTOP, (area_t){right, top, SECOND_WIDTH, BUTTON_HEIGHT},
               IDNO);
    right -= BUTTON_DISTANCE + FIRST_WIDTH;
    HWND first = layout_add(window, L"BUTTON", question->first, WS_TABSTOP,
                            (area_t){right, top, FIRST_WIDTH, BUTTON_HEIGHT}, IDOK);

    return cancel ? cancel : first;
}

static HWND open_question(HWND owner, const question_t *question)
{
    int text_height = measure_text(question->text);

    pattern_top = TEXT_TOP + text_height + TEXT_SPACE;

    int buttons_top = question->shows_pattern ? pattern_top + PATTERN_HEIGHT : pattern_top + 4;
    HWND window = layout_open(CLASS_NAME, L"Epson 480", WS_POPUP | WS_CAPTION | WS_SYSMENU, owner, WIDTH,
                              buttons_top + BUTTON_HEIGHT + MARGIN);

    layout_add_heading(window, question->heading, (area_t){MARGIN, 14, TEXT_WIDTH, 28}, 0);
    layout_add(window, L"STATIC", question->text, SS_NOPREFIX, (area_t){MARGIN, TEXT_TOP, TEXT_WIDTH, text_height}, 0);
    HWND initial = add_buttons(window, question, buttons_top);

    ShowWindow(window, SW_SHOW);
    SetFocus(initial);

    return window;
}

answer_t question_ask(HWND owner, const question_t *question)
{
    MSG message;

    layout_register(CLASS_NAME, handle_message);
    has_pattern = question->shows_pattern;
    is_open = true;
    answer = ANSWER_CANCEL;

    HWND window = open_question(owner, question);
    EnableWindow(owner, FALSE);

    while (is_open && GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    EnableWindow(owner, TRUE);
    DestroyWindow(window);

    return answer;
}
