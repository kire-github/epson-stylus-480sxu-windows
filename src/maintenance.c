#include "maintenance.h"

#include <windows.h>

#include <stdio.h>

#include "cartridge.h"
#include "d4.h"
#include "status.h"
#include "usb.h"

/* Hungarian console text. The build stores it in this code page, as Windows 7 consoles lack UTF-8. */
#define HUNGARIAN_CODE_PAGE 852
#define ANSWER_SIZE 16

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

static void show_status(void)
{
    d4_t d4;

    if (!d4_open(&d4)) {
        puts("Nem tudok beszélni a nyomtatóval. Be van kapcsolva? Nem nyomtat éppen?");
        return;
    }

    int state = status_read(&d4, true);
    d4_close(&d4);
    puts(status_describe(state));
}

static void send_job(const char *job, size_t size, const char *success_text)
{
    bool sent = usb_send(job, (DWORD)size);

    puts(sent ? success_text : "Nem érem el a nyomtatót. Be van kapcsolva és csatlakoztatva?");
}

/* Shows the choices and returns the one the user typed, or '0' at the end of the input. */
static char ask_choice(void)
{
    char answer[ANSWER_SIZE];

    puts("\nEpson Stylus COLOR 480SXU - karbantartás\n"
         "  1  Állapot és tintaszint\n"
         "  2  Fúvókateszt (tegyél be papírt)\n"
         "  3  Fejtisztítás (tintát fogyaszt)\n"
         "  4  Patroncsere\n"
         "  0  Kilépés");
    printf("Választás: ");
    fflush(stdout);

    return fgets(answer, sizeof(answer), stdin) ? answer[0] : '0';
}

void maintenance_menu(void)
{
    SetConsoleOutputCP(HUNGARIAN_CODE_PAGE);

    for (;;) {
        switch (ask_choice()) {
        case '0':
            return;
        case '1':
            show_status();
            break;
        case '2':
            send_job(NOZZLE_CHECK_JOB, sizeof(NOZZLE_CHECK_JOB) - 1,
                     "Elküldve. Ha a mintában hézag van, jöhet a fejtisztítás.");
            break;
        case '3':
            send_job(CLEAN_HEADS_JOB, sizeof(CLEAN_HEADS_JOB) - 1,
                     "Elküldve. Várj, amíg a lámpa nem villog, aztán fúvókateszt.");
            break;
        case '4':
            cartridge_exchange();
            break;
        }
    }
}
