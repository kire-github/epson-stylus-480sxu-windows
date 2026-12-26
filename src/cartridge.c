/* The order of the commands follows mtink by Jean-Jacques Sarton. */
#include "cartridge.h"

#include <windows.h>

#include <stdint.h>
#include <string.h>

#include "log.h"

#define ASK_CARRIAGE "cx"
#define CARRIAGE_IN_PLACE "cx:01"
#define EXCHANGE_INK "xi"
#define EXCHANGE_FILL_INK 0x80
#define END_EXCHANGE "ei"

#define STEP_DELAY_MS 5000
#define CARRIAGE_TIMEOUT_MS 60000
#define FILL_TIMEOUT_MS 240000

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

/* The exchange is always ended, or the printer could keep waiting for a cartridge. */
cartridge_result_t cartridge_begin(d4_t *d4, cartridge_t cartridge)
{
    if (!d4_open(d4)) {
        return CARTRIDGE_NO_ANSWER;
    }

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

bool cartridge_fill(d4_t *d4, printer_status_t *status)
{
    uint8_t reply[D4_REPLY_SIZE];
    ULONGLONG end = GetTickCount64() + FILL_TIMEOUT_MS;

    if (!d4_ask(d4, EXCHANGE_INK, EXCHANGE_FILL_INK, reply)) {
        log_message("the printer did not confirm the ink filling");
    }

    while (GetTickCount64() < end) {
        Sleep(STEP_DELAY_MS);

        if (status_read(d4, status) && status->state == STATE_READY) {
            return true;
        }
    }

    return false;
}

void cartridge_end(d4_t *d4)
{
    uint8_t reply[D4_REPLY_SIZE];

    d4_ask(d4, END_EXCHANGE, 0, reply);
    d4_close(d4);
}
