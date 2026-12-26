/* The order of the commands follows Epson's own utility for this printer, and mtink by Jean-Jacques Sarton. */
#include "cartridge.h"

#include <windows.h>

#include <stdint.h>
#include <string.h>

#include "log.h"

#define ASK_CARTRIDGES "cs"
#define ASK_CARRIAGE "cx"
#define CARRIAGE_IN_PLACE "cx:01"
#define EXCHANGE_INK "xi"
#define EXCHANGE_FILL_INK 0x80
#define END_EXCHANGE "ei"

#define STEP_DELAY_MS 5000
#define CARRIAGE_TIMEOUT_MS 60000
#define FILL_TIMEOUT_MS 240000
#define MAX_FILL_ERRORS 6

/* Checks whether the printer's answer to a command contains the given text. */
static bool answers_with(d4_t *d4, const char *command, uint8_t argument, const char *expected)
{
    uint8_t reply[D4_REPLY_SIZE];

    return d4_ask(d4, command, argument, reply) > 0 && strstr((const char *)reply, expected);
}

static bool wait_for_carriage(d4_t *d4)
{
    ULONGLONG end = GetTickCount64() + CARRIAGE_TIMEOUT_MS;

    while (GetTickCount64() < end) {
        Sleep(STEP_DELAY_MS);

        if (answers_with(d4, ASK_CARRIAGE, 1, CARRIAGE_IN_PLACE)) {
            return true;
        }
    }

    return false;
}

cartridge_result_t cartridge_begin(d4_t *d4, cartridge_t cartridge)
{
    uint8_t reply[D4_REPLY_SIZE];

    /* Only for the log: which cartridges the printer considers empty. */
    d4_ask(d4, ASK_CARTRIDGES, 0, reply);

    if (!answers_with(d4, EXCHANGE_INK, cartridge, "OK")) {
        cartridge_end(d4);
        return CARTRIDGE_REFUSED;
    }

    if (!wait_for_carriage(d4)) {
        cartridge_end(d4);
        return CARTRIDGE_STUCK;
    }

    return CARTRIDGE_IN_PLACE;
}

/* An error that stays is final, but the printer may still report the old one at first. */
bool cartridge_fill(d4_t *d4, printer_status_t *status)
{
    ULONGLONG end = GetTickCount64() + FILL_TIMEOUT_MS;
    int errors = 0;

    if (!answers_with(d4, EXCHANGE_INK, EXCHANGE_FILL_INK, "OK")) {
        log_message("the printer did not confirm the ink filling");
    }

    while (GetTickCount64() < end && errors < MAX_FILL_ERRORS) {
        Sleep(STEP_DELAY_MS);

        if (status_read(d4, status) && status->state == STATE_READY) {
            return true;
        }

        errors = status->state == STATE_ERROR ? errors + 1 : 0;
    }

    return false;
}

void cartridge_end(d4_t *d4)
{
    uint8_t reply[D4_REPLY_SIZE];

    d4_ask(d4, END_EXCHANGE, 0, reply);
}
