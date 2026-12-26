/* The maintenance window: status, ink levels, print quality and everything the printer has no buttons for. */
#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <winspool.h>

#include "layout.h"
#include "log.h"
#include "maintenance.h"
#include "question.h"
#include "settings.h"
#include "status.h"
#include "tanks.h"
#include "usb.h"

#define CLASS_NAME L"Epson480Window"
#define WINDOW_TITLE L"Epson 480"
#define WINDOW_STYLE (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN)
#define PRINTER_NAME L"Epson Stylus COLOR 480SXU"
#define PRINT_LOG L"%ProgramData%\\Epson480\\naplo.txt"
#define PACKET_LOG "%TEMP%\\epson480-karbantartas.txt"

#define WM_TASK_FINISHED (WM_APP + 1)
#define TIMER_ID 1
#define TIMER_MS 2000
#define DETAIL_SIZE 256

#define WIDTH 484
#define HEIGHT 326
#define MARGIN 18
#define FULL_WIDTH (WIDTH - 2 * MARGIN)
#define DETAIL_TOP 52
#define DETAIL_HEIGHT 34
#define BAND_PADDING 7
#define TANKS_TOP 104
#define ACTIONS_LEFT (MARGIN + TANKS_WIDTH + 24)
#define ACTIONS_WIDTH (WIDTH - MARGIN - ACTIONS_LEFT)
#define BUTTON_HEIGHT 28
#define BUTTON_DISTANCE 36
#define SETTINGS_TOP 281

enum { ID_HEADING = 100, ID_DETAIL, ID_NOZZLE_CHECK, ID_CLEAN, ID_EXCHANGE, ID_REFRESH, ID_QUALITY, ID_LOG };

/* Work that takes too long for the window itself: "run" happens in the background, "finish" in the window. */
typedef struct {
    const wchar_t *heading;
    const wchar_t *detail;
    outcome_t (*run)(void);
    void (*finish)(void);
} task_t;

typedef enum { LINK_MISSING, LINK_FREE, LINK_SENDING, LINK_STUCK } link_t;

static struct {
    HWND window;
    const task_t *task;
    const wchar_t *message;
    bool message_is_problem;
    bool shows_problem;
    bool closing;
    bool was_read;
    link_t link;
    HWND last_button;
    HBRUSH problem_brush;
    HANDLE work;
    cartridge_t cartridge;
    bool swaps_other_next;
    bool has_swapped;
    printer_status_t status;
    printer_status_t fresh_status;
} app;

static const wchar_t *const PROBLEMS[] = {
    [OUTCOME_NO_ANSWER] = L"A nyomtató nem válaszol. Húzd ki a tápkábelét, 10 másodperc múlva dugd vissza, "
                          L"majd kattints a Frissítés gombra.",
    [OUTCOME_NOT_ACCEPTED] =
        L"A nyomtató nem fogad adatot. Nem üres egy patron? Ha nem, húzd ki 10 másodpercre a tápkábelét.",
    [OUTCOME_PAGE_WAITING] = L"Most éppen egy oldal nyomtatódik. Próbáld újra, ha kész.",
    [OUTCOME_REFUSED] = L"A nyomtató most nem engedi a patroncserét. Lehet, hogy még dolgozik.",
    [OUTCOME_HOLDER_STUCK] = L"A patrontartó nem jelezte, hogy a helyén van. Ne erőltesd kézzel!",
    [OUTCOME_STILL_FILLING] = L"A nyomtató még tölti a tintát. Ne húzd ki, amíg el nem hallgat.",
    [OUTCOME_NOT_FILLED] = L"A nyomtató nem fogadta el a patront. Új, és le van nyomva a rögzítője? Próbáld újra.",
};

static void set_text(int id, const wchar_t *text)
{
    wchar_t current[DETAIL_SIZE];
    HWND control = GetDlgItem(app.window, id);

    GetWindowTextW(control, current, DETAIL_SIZE);

    if (wcscmp(current, text) != 0) {
        SetWindowTextW(control, text);
    }
}

static bool is_problem(void)
{
    if (app.task) {
        return false;
    }

    switch (app.link) {
    case LINK_MISSING:
    case LINK_STUCK:
        return true;
    case LINK_SENDING:
        return false;
    default:
        return app.message ? app.message_is_problem : app.status.state == STATE_ERROR;
    }
}

static const wchar_t *describe_error(void)
{
    switch (app.status.error) {
    case ERROR_INK_OUT:
        return L"Kifogyott egy tintapatron";
    case ERROR_PAPER_OUT:
        return L"Nincs papír a nyomtatóban";
    case ERROR_PAPER_JAM:
        return L"Elakadt a papír a nyomtatóban";
    default:
        return L"A nyomtató hibát jelez";
    }
}

static const wchar_t *describe_state(void)
{
    switch (app.status.state) {
    case STATE_READY:
        return L"Nyomtatásra kész";
    case STATE_ERROR:
        return describe_error();
    case STATE_UNKNOWN:
        return L"A nyomtató állapota ismeretlen";
    default:
        return L"A nyomtató dolgozik";
    }
}

static const wchar_t *advise_on_error(void)
{
    if (app.status.error == ERROR_INK_OUT) {
        return L"Üres patronnal a nyomtató a másik színnel sem nyomtat. Cseréld ki a Patroncsere gombbal.";
    }

    return L"Nézd meg a papírt és a patronokat, majd kattints a Frissítés gombra.";
}

static int count_waiting_jobs(void)
{
    HANDLE printer;
    DWORD size = 0;
    int count = 0;

    if (!OpenPrinterW((wchar_t *)PRINTER_NAME, &printer, NULL)) {
        return 0;
    }

    GetPrinterW(printer, 2, NULL, 0, &size);
    PRINTER_INFO_2W *information = malloc(size);

    if (information && GetPrinterW(printer, 2, (BYTE *)information, size, &size)) {
        count = (int)information->cJobs;
    }

    free(information);
    ClosePrinter(printer);

    return count;
}

static void show_missing_printer(void)
{
    wchar_t detail[DETAIL_SIZE] = L"Nézd meg a nyomtató tápkábelét és USB-kábelét.";
    int jobs = count_waiting_jobs();

    if (jobs > 0) {
        swprintf(detail, DETAIL_SIZE,
                 L"Nézd meg a nyomtató tápkábelét és USB-kábelét. "
                 L"Várakozó munkák: %d. Ezek maguktól kinyomtatódnak.",
                 jobs);
    }

    set_text(ID_HEADING, L"A nyomtató nem található");
    set_text(ID_DETAIL, detail);
}

static void show_free_printer(void)
{
    const wchar_t *detail = L"Epson Stylus COLOR 480SXU, USB-n csatlakoztatva";

    if (app.message) {
        detail = app.message;
    } else if (app.status.state == STATE_ERROR) {
        detail = advise_on_error();
    }

    set_text(ID_HEADING, describe_state());
    set_text(ID_DETAIL, detail);
}

static void show_texts(void)
{
    if (app.task) {
        set_text(ID_HEADING, app.task->heading);
        set_text(ID_DETAIL, app.task->detail);
        return;
    }

    switch (app.link) {
    case LINK_MISSING:
        show_missing_printer();
        break;
    case LINK_SENDING:
        set_text(ID_HEADING, L"Nyomtatás...");
        set_text(ID_DETAIL, L"A gombok újra használhatók lesznek, amint az oldal elkészült.");
        break;
    case LINK_STUCK:
        set_text(ID_HEADING, L"A nyomtatás vár");
        set_text(ID_DETAIL, L"Van benne papír? A nyomtató nem nyomtat, ha bármelyik patron üres. "
                            L"Csere előtt húzd ki 10 másodpercre a tápkábelét, csere után nyomtass újra.");
        break;
    case LINK_FREE:
        show_free_printer();
        break;
    }
}

/* Gives the keyboard back to the button that was used, because a disabled button loses it. */
static void enable_buttons(void)
{
    bool usable = !app.task && app.link == LINK_FREE;

    for (int id = ID_NOZZLE_CHECK; id <= ID_REFRESH; id++) {
        bool needs_ink = id == ID_NOZZLE_CHECK || id == ID_CLEAN;

        EnableWindow(GetDlgItem(app.window, id), usable && !(needs_ink && status_is_ink_out(&app.status)));
    }

    if (usable && app.last_button) {
        SetFocus(app.last_button);
        app.last_button = NULL;
    }
}

static void show_state(void)
{
    bool problem = is_problem();

    show_texts();
    enable_buttons();

    if (problem != app.shows_problem) {
        app.shows_problem = problem;
        RedrawWindow(app.window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
}

static void show_message(const wchar_t *message, bool problem)
{
    app.message = message;
    app.message_is_problem = problem;
}

/* All work happens in this one thread, because a turn with the printer belongs to the thread that took it. */
static DWORD WINAPI run_tasks(void *unused)
{
    (void)unused;

    for (;;) {
        WaitForSingleObject(app.work, INFINITE);
        PostMessageW(app.window, WM_TASK_FINISHED, app.task->run(), 0);
    }

    return 0;
}

static void start_task(const task_t *task)
{
    app.task = task;
    show_message(NULL, false);
    show_state();
    SetEvent(app.work);
}

/* A window that was closed during a task only disappears then; the printer must not be left in mid-sentence. */
static void finish_task(outcome_t outcome)
{
    const task_t *task = app.task;

    app.task = NULL;

    if (outcome != OUTCOME_DONE) {
        show_message(PROBLEMS[outcome], true);
    } else if (task->finish && !app.closing) {
        task->finish();
    }

    if (app.closing && !app.task) {
        DestroyWindow(app.window);
        return;
    }

    show_state();
}

static outcome_t read_status(void)
{
    return maintenance_read_status(&app.fresh_status);
}

static void show_fresh_status(void)
{
    app.status = app.fresh_status;
    InvalidateRect(app.window, NULL, TRUE);
}

static const task_t READ_STATUS = {
    .heading = L"Tintaszint lekérdezése...",
    .detail = L"Ez legfeljebb egy percig tart.",
    .run = read_status,
    .finish = show_fresh_status,
};

static void start_reading(void)
{
    app.was_read = true;
    app.status = STATUS_UNKNOWN;
    InvalidateRect(app.window, NULL, TRUE);
    start_task(&READ_STATUS);
}

static void finish_cleaning(void)
{
    show_message(L"A fejtisztítás elindult. Várj, amíg a nyomtató elhallgat, aztán nyomtass új fúvókatesztet.", false);
}

static const task_t CLEAN_HEADS = {
    .heading = L"Fejtisztítás indítása...",
    .detail = L"Ne húzd ki a nyomtatót.",
    .run = maintenance_clean_heads,
    .finish = finish_cleaning,
};

static void ask_about_gaps(void)
{
    static const question_t GAPS = {
        .heading = L"Hézagos a minta?",
        .text =
            L"Várd meg, amíg kijön a lap, és nézd meg a mintát. Minden vonalnak megszakítás nélkülinek kell lennie.",
        .first = L"Igen, fejtisztítás",
        .second = L"Nem, jó",
        .shows_pattern = true,
    };

    show_state();

    if (question_ask(app.window, &GAPS) == ANSWER_FIRST) {
        start_task(&CLEAN_HEADS);
    }
}

static const task_t PRINT_NOZZLE_CHECK = {
    .heading = L"Fúvókateszt küldése...",
    .detail = L"Tegyél papírt a nyomtatóba.",
    .run = maintenance_print_nozzle_check,
    .finish = ask_about_gaps,
};

static outcome_t move_holder(void)
{
    return maintenance_begin_exchange(app.cartridge);
}

static outcome_t fill_ink(void)
{
    return maintenance_finish_exchange(&app.fresh_status);
}

static void finish_exchange(void)
{
    show_fresh_status();
    show_message(L"Patroncsere kész.", false);
}

static const task_t FILL_INK = {
    .heading = L"Tintafeltöltés...",
    .detail = L"NE húzd ki a nyomtatót. Ez néhány percig tart.",
    .run = fill_ink,
    .finish = finish_exchange,
};

/* The printer must not count the second cartridge as full, so the first one starts again without a swap. */
static outcome_t fill_first_only(void)
{
    maintenance_cancel_exchange();
    app.cartridge = app.cartridge == CARTRIDGE_BLACK ? CARTRIDGE_COLOR : CARTRIDGE_BLACK;

    outcome_t outcome = maintenance_begin_exchange(app.cartridge);

    return outcome == OUTCOME_DONE ? maintenance_finish_exchange(&app.fresh_status) : outcome;
}

static const task_t FILL_FIRST_ONLY = {
    .heading = L"Tintafeltöltés...",
    .detail = L"NE húzd ki a nyomtatót. Ez néhány percig tart.",
    .run = fill_first_only,
    .finish = finish_exchange,
};

static const task_t CANCEL_EXCHANGE = {
    .heading = L"Patroncsere megszakítása...",
    .detail = L"A patrontartó visszamegy a helyére.",
    .run = maintenance_cancel_exchange,
};

/* No work, but the printer is waiting: the window stays busy until the user has answered. */
static const task_t WAIT_FOR_SWAP = {
    .heading = L"Patroncsere",
    .detail = L"A nyomtató az új patronra vár.",
};

/* The printer fills no ink while the other cartridge is empty, so then both are swapped first. */
static bool are_both_empty(void)
{
    const int *ink = app.status.ink;

    return ink[0] == 0 && (ink[1] == 0 || ink[2] == 0 || ink[3] == 0);
}

static void ask_for_swap(void);

static const task_t MOVE_HOLDER = {
    .heading = L"Patroncsere előkészítése...",
    .detail = L"A patrontartó mindjárt a cserehelyre mozog. Ez legfeljebb két percig tart. Még ne nyúlj a patronhoz.",
    .run = move_holder,
    .finish = ask_for_swap,
};

/* The steps come from Epson's manual for this printer. */
static void ask_for_swap(void)
{
    question_t swap = {
        .heading = app.cartridge == CARTRIDGE_BLACK ? L"Cseréld ki a fekete patront" : L"Cseréld ki a színes patront",
        .text = L"•  Nyisd fel a patron rögzítőjét, és vedd ki a régit.\n"
                L"•  Húzd le a SÁRGA szalagot az új patron tetejéről.\n"
                L"•  Az alján lévő átlátszó fóliát hagyd rajta.\n"
                L"•  Tedd be az újat, és nyomd le teljesen a rögzítőt.",
        .first = L"Kicseréltem",
        .second = L"Mégse",
    };

    app.task = &WAIT_FOR_SWAP;
    show_state();

    if (question_ask(app.window, &swap) != ANSWER_FIRST) {
        start_task(app.has_swapped ? &FILL_FIRST_ONLY : &CANCEL_EXCHANGE);
    } else if (app.swaps_other_next) {
        app.swaps_other_next = false;
        app.has_swapped = true;
        app.cartridge = app.cartridge == CARTRIDGE_BLACK ? CARTRIDGE_COLOR : CARTRIDGE_BLACK;
        start_task(&MOVE_HOLDER);
    } else {
        start_task(&FILL_INK);
    }
}

static bool is_exchanging(void)
{
    return app.task == &MOVE_HOLDER || app.task == &WAIT_FOR_SWAP || app.task == &FILL_INK ||
           app.task == &FILL_FIRST_ONLY || app.task == &CANCEL_EXCHANGE;
}

static void start_exchange(void)
{
    static const question_t NEW_CARTRIDGE = {
        .heading = L"Melyik patront cseréli?",
        .text = L"Egyszerre csak egy patront cserélj! "
                L"Ha mindkét patront ki szeretnéd cserélni, csináld egyesével, egymás után.",
        .first = L"Fekete",
        .second = L"Színes",
        .cancel = L"Mégse",
    };

    answer_t answer = question_ask(app.window, &NEW_CARTRIDGE);

    if (answer != ANSWER_CANCEL) {
        app.cartridge = answer == ANSWER_FIRST ? CARTRIDGE_BLACK : CARTRIDGE_COLOR;
        app.swaps_other_next = are_both_empty();
        app.has_swapped = false;
        start_task(&MOVE_HOLDER);
    }
}

static link_t find_link(void)
{
    char path[MAX_PATH];

    if (!usb_find_printer(path, sizeof(path))) {
        return LINK_MISSING;
    }

    if (maintenance_is_talking()) {
        return LINK_FREE;
    }

    if (usb_is_stuck()) {
        return LINK_STUCK;
    }

    if (!usb_take_turn(0)) {
        return LINK_SENDING;
    }

    usb_end_turn();

    return LINK_FREE;
}

/* The printer is asked only after it was connected, because frequent questions can make it hang. */
static void check_link(void)
{
    if (app.task) {
        return;
    }

    link_t link = find_link();

    if (link == LINK_MISSING) {
        app.was_read = false;
        show_message(NULL, false);
    }

    app.link = link;

    if (link == LINK_FREE && !app.was_read && IsWindowEnabled(app.window)) {
        start_reading();
        return;
    }

    show_state();
}

static void open_print_log(void)
{
    wchar_t path[MAX_PATH];

    ExpandEnvironmentStringsW(PRINT_LOG, path, MAX_PATH);

    if ((INT_PTR)ShellExecuteW(app.window, L"open", path, NULL, NULL, SW_SHOWNORMAL) <= 32) {
        show_message(L"A naplót nem sikerült megnyitni.", true);
        show_state();
    }
}

static void save_quality(void)
{
    int quality = (int)SendDlgItemMessageW(app.window, ID_QUALITY, CB_GETCURSEL, 0, 0);
    bool saved = settings_save_quality(quality);

    if (saved) {
        show_message(L"Az új minőség a következő nyomtatástól érvényes, minden programban.", false);
    } else {
        show_message(L"A minőséget nem sikerült menteni.", true);
        SendDlgItemMessageW(app.window, ID_QUALITY, CB_SETCURSEL, settings_read_quality(), 0);
    }

    show_state();
}

static void handle_command(int id, int notification)
{
    if (id != ID_QUALITY) {
        app.last_button = GetFocus();
    }

    switch (id) {
    case ID_NOZZLE_CHECK:
        start_task(&PRINT_NOZZLE_CHECK);
        break;
    case ID_CLEAN:
        start_task(&CLEAN_HEADS);
        break;
    case ID_EXCHANGE:
        start_exchange();
        break;
    case ID_REFRESH:
        start_reading();
        break;
    case ID_LOG:
        open_print_log();
        break;
    case ID_QUALITY:
        if (notification == CBN_SELCHANGE) {
            save_quality();
        }

        break;
    }
}

static void add_quality_choice(void)
{
    static const wchar_t *const CHOICES[QUALITY_COUNT] = {L"Vázlat (gyors)", L"Normál", L"Jó", L"Fénykép (lassú)"};

    layout_add(app.window, L"STATIC", L"&Minőség", SS_CENTERIMAGE, (area_t){MARGIN, SETTINGS_TOP, 56, BUTTON_HEIGHT},
               0);
    HWND list = layout_add(app.window, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                           (area_t){MARGIN + 60, SETTINGS_TOP + 2, 148, 200}, ID_QUALITY);

    for (int i = 0; i < QUALITY_COUNT; i++) {
        SendMessageW(list, CB_ADDSTRING, 0, (LPARAM)CHOICES[i]);
    }

    SendMessageW(list, CB_SETCURSEL, settings_read_quality(), 0);
}

static void add_controls(void)
{
    static const struct {
        int id;
        const wchar_t *text;
    } ACTIONS[] = {
        {ID_NOZZLE_CHECK, L"&Fúvókateszt nyomtatása"},
        {ID_CLEAN, L"Fej&tisztítás"},
        {ID_EXCHANGE, L"&Patroncsere..."},
    };

    layout_add_heading(app.window, L"", (area_t){MARGIN, 14, FULL_WIDTH, 28}, ID_HEADING);
    layout_add(app.window, L"STATIC", L"", SS_NOPREFIX, (area_t){MARGIN, DETAIL_TOP, FULL_WIDTH, DETAIL_HEIGHT},
               ID_DETAIL);

    for (int i = 0; i < (int)(sizeof(ACTIONS) / sizeof(ACTIONS[0])); i++) {
        area_t area = {ACTIONS_LEFT, TANKS_TOP + i * BUTTON_DISTANCE, ACTIONS_WIDTH, BUTTON_HEIGHT};

        layout_add(app.window, L"BUTTON", ACTIONS[i].text, WS_TABSTOP, area, ACTIONS[i].id);
    }

    add_quality_choice();
    layout_add(app.window, L"BUTTON", L"F&rissítés", WS_TABSTOP,
               (area_t){WIDTH - MARGIN - 192, SETTINGS_TOP, 92, BUTTON_HEIGHT}, ID_REFRESH);
    layout_add(app.window, L"BUTTON", L"&Napló", WS_TABSTOP,
               (area_t){WIDTH - MARGIN - 92, SETTINGS_TOP, 92, BUTTON_HEIGHT}, ID_LOG);
}

static void paint(HWND window)
{
    PAINTSTRUCT area;
    HDC canvas = BeginPaint(window, &area);
    RECT line = layout_rect((area_t){MARGIN, SETTINGS_TOP - 13, FULL_WIDTH, 1});

    if (app.shows_problem) {
        RECT band = layout_rect((area_t){MARGIN - BAND_PADDING, DETAIL_TOP - BAND_PADDING,
                                         FULL_WIDTH + 2 * BAND_PADDING, DETAIL_HEIGHT + 2 * BAND_PADDING});

        FillRect(canvas, &band, app.problem_brush);
    }

    tanks_draw(canvas, MARGIN, TANKS_TOP, &app.status);
    FillRect(canvas, &line, GetSysColorBrush(COLOR_BTNSHADOW));
    EndPaint(window, &area);
}

static const task_t RELEASE_PRINTER = {
    .heading = L"",
    .detail = L"",
    .run = maintenance_release,
};

static void close_window(HWND window)
{
    if (is_exchanging()) {
        MessageBeep(MB_ICONWARNING);
        return;
    }

    if (app.task) {
        app.closing = true;
        ShowWindow(window, SW_HIDE);
        return;
    }

    if (maintenance_is_talking()) {
        app.closing = true;
        ShowWindow(window, SW_HIDE);
        start_task(&RELEASE_PRINTER);
        return;
    }

    DestroyWindow(window);
}

/* Shows a problem on a yellow background. */
static LRESULT color_text(HWND window, HDC canvas, HWND control)
{
    if (GetDlgCtrlID(control) != ID_DETAIL || !app.shows_problem) {
        return DefDlgProcW(window, WM_CTLCOLORSTATIC, (WPARAM)canvas, (LPARAM)control);
    }

    SetTextColor(canvas, RGB(0, 0, 0));
    SetBkMode(canvas, TRANSPARENT);

    return (LRESULT)app.problem_brush;
}

static LRESULT CALLBACK handle_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_CTLCOLORSTATIC:
        return color_text(window, (HDC)wparam, (HWND)lparam);
    case WM_SHOWWINDOW:
        /* Opened again while it was still finishing its work after being closed. */
        if (wparam) {
            app.closing = false;
        }

        return DefDlgProcW(window, message, wparam, lparam);
    case WM_TIMER:
        check_link();
        return 0;
    case WM_TASK_FINISHED:
        finish_task((outcome_t)wparam);
        return 0;
    case WM_COMMAND:
        handle_command(LOWORD(wparam), HIWORD(wparam));
        return 0;
    case WM_CLOSE:
        close_window(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefDlgProcW(window, message, wparam, lparam);
    }
}

/* A second window would get in the way of the first one's conversation with the printer. */
static bool show_existing_window(void)
{
    HWND existing = FindWindowW(CLASS_NAME, NULL);

    if (!existing) {
        return false;
    }

    ShowWindow(existing, SW_RESTORE);
    SetForegroundWindow(existing);

    return IsWindowVisible(existing);
}

static void open_packet_log(void)
{
    char path[MAX_PATH];

    ExpandEnvironmentStringsA(PACKET_LOG, path, sizeof(path));
    log_open(path);
}

static void open_window(int show)
{
    app.status = STATUS_UNKNOWN;
    app.problem_brush = CreateSolidBrush(RGB(255, 244, 206));
    app.window = layout_open(CLASS_NAME, WINDOW_TITLE, WINDOW_STYLE, NULL, WIDTH, HEIGHT);

    add_controls();
    app.work = CreateEventW(NULL, FALSE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, run_tasks, NULL, 0, NULL));
    check_link();
    SetTimer(app.window, TIMER_ID, TIMER_MS, NULL);
    ShowWindow(app.window, show);
}

int WINAPI WinMain(HINSTANCE program, HINSTANCE unused, LPSTR command_line, int show)
{
    MSG message;

    (void)program;
    (void)unused;
    (void)command_line;

    if (show_existing_window()) {
        return 0;
    }

    InitCommonControls();
    layout_init();
    layout_register(CLASS_NAME, handle_message);
    open_packet_log();
    open_window(show);

    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(app.window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    return 0;
}
