#include "maintenance.h"

#include <windows.h>

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "cartridge.h"
#include "console.h"
#include "d4.h"
#include "log.h"
#include "status.h"
#include "usb.h"
#include "version.h"

/* Hungarian console text. The build stores it in this code page, as Windows 7 consoles lack UTF-8. */
#define HUNGARIAN_CODE_PAGE 852
#define TURN_TIMEOUT_MS 2000
#define LOG_NAME "epson480-karbantartas.txt"

/* Epson "remote" commands: two letters, a little-endian length and the arguments. */
#define REMOTE_START "\033@\033(R\010\0\0REMOTE1"
#define REMOTE_END "\033\0\0\0\033\0"
#define EJECT_PAGE "\f\033\0\033\0"
#define CLEAN_HEADS "CH\2\0\0\0"
#define PRINT_VERSION "VI\2\0\0\0"
#define PRINT_NOZZLE_CHECK \
    "NC\2\0\0\x10"         \
    "NC\2\0\0\0"

static const char CLEAN_HEADS_JOB[] = D4_LEAVE_PACKET_MODE REMOTE_START CLEAN_HEADS REMOTE_END EJECT_PAGE;
static const char NOZZLE_CHECK_JOB[] =
    D4_LEAVE_PACKET_MODE REMOTE_START PRINT_VERSION PRINT_NOZZLE_CHECK REMOTE_END EJECT_PAGE;

static void open_log(void)
{
    char path[MAX_PATH + sizeof(LOG_NAME)];

    GetTempPathA(MAX_PATH, path);
    strcat(path, LOG_NAME);
    log_open(path);
    log_message("maintenance menu, version " VERSION);
}

static void show_status(void)
{
    d4_t d4;

    puts("Kapcsolódás a nyomtatóhoz (legfeljebb egy perc)...");

    if (!d4_open(&d4)) {
        puts("A nyomtató nem válaszol.");
        puts(CONSOLE_RESTART_PRINTER);
        return;
    }

    status_t status = status_read(&d4, true);
    d4_close(&d4);
    puts(status_describe(status));
}

static void send_job(const char *job, size_t size, const char *success_text)
{
    puts("Küldés (legfeljebb egy perc)...");

    bool sent = usb_send(job, (DWORD)size);

    if (sent) {
        puts(success_text);
    } else {
        puts("A nyomtató nem fogad adatot. Csatlakoztatva van? Nem üres egy patron?");
        puts(CONSOLE_RESTART_PRINTER);
    }
}

/* Shows the choices and returns the one the user made. */
static char ask_choice(void)
{
    puts("\nEpson Stylus COLOR 480SXU - karbantartás (" VERSION ")\n"
         "  1  Állapot és tintaszint\n"
         "  2  Fúvókateszt (tegyél be papírt)\n"
         "  3  Fejtisztítás (tintát fogyaszt)\n"
         "  4  Patroncsere\n"
         "  0  Kilépés");

    return console_ask("Választás:");
}

static void run_choice(char choice)
{
    switch (choice) {
    case '1':
        show_status();
        break;
    case '2':
        send_job(NOZZLE_CHECK_JOB, sizeof(NOZZLE_CHECK_JOB) - 1,
                 "Elküldve. Ha a mintában hézag van, jöhet a fejtisztítás.");
        break;
    case '3':
        send_job(CLEAN_HEADS_JOB, sizeof(CLEAN_HEADS_JOB) - 1,
                 "Elküldve. Várj, amíg a nyomtató elhallgat, aztán fúvókateszt.");
        break;
    case '4':
        cartridge_exchange();
        break;
    }
}

/* Every choice waits for its turn, because a command in the middle of a page would spoil the page. */
void maintenance_menu(void)
{
    SetConsoleOutputCP(HUNGARIAN_CODE_PAGE);
    open_log();

    for (;;) {
        char choice = ask_choice();

        if (choice == '0' || choice == END_OF_INPUT) {
            return;
        }

        if (!usb_take_turn(TURN_TIMEOUT_MS)) {
            puts("Egy oldal még a nyomtatóra vár. Ha nem nyomtat, üres lehet egy patron.");
            puts(CONSOLE_RESTART_PRINTER);
            continue;
        }

        run_choice(choice);
        usb_end_turn();
    }
}
