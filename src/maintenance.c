#include "maintenance.h"

#include <windows.h>

#include "d4.h"
#include "usb.h"

#define TURN_TIMEOUT_MS 3000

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

/* An exchange keeps its conversation and its turn while the user swaps the cartridge. */
static d4_t exchange;

outcome_t maintenance_read_status(printer_status_t *status)
{
    d4_t d4;
    bool answered = false;

    *status = STATUS_UNKNOWN;

    if (!usb_take_turn(TURN_TIMEOUT_MS)) {
        return OUTCOME_PAGE_WAITING;
    }

    if (d4_open(&d4)) {
        answered = status_read(&d4, status);
        d4_close(&d4);
    }

    usb_end_turn();

    return answered ? OUTCOME_DONE : OUTCOME_NO_ANSWER;
}

static outcome_t send_job(const char *job, DWORD size)
{

    if (!usb_take_turn(TURN_TIMEOUT_MS)) {
        return OUTCOME_PAGE_WAITING;
    }

    bool sent = usb_send(job, size);
    usb_end_turn();

    return sent ? OUTCOME_DONE : OUTCOME_NOT_ACCEPTED;
}

outcome_t maintenance_print_nozzle_check(void)
{
    return send_job(NOZZLE_CHECK_JOB, sizeof(NOZZLE_CHECK_JOB) - 1);
}

outcome_t maintenance_clean_heads(void)
{
    return send_job(CLEAN_HEADS_JOB, sizeof(CLEAN_HEADS_JOB) - 1);
}

outcome_t maintenance_begin_exchange(cartridge_t cartridge)
{
    static const outcome_t OUTCOMES[] = {
        [CARTRIDGE_IN_PLACE] = OUTCOME_DONE,
        [CARTRIDGE_NO_ANSWER] = OUTCOME_NO_ANSWER,
        [CARTRIDGE_REFUSED] = OUTCOME_REFUSED,
        [CARTRIDGE_STUCK] = OUTCOME_HOLDER_STUCK,
    };

    if (!usb_take_turn(TURN_TIMEOUT_MS)) {
        return OUTCOME_PAGE_WAITING;
    }

    cartridge_result_t result = cartridge_begin(&exchange, cartridge);

    if (result != CARTRIDGE_IN_PLACE) {
        usb_end_turn();
    }

    return OUTCOMES[result];
}

outcome_t maintenance_finish_exchange(printer_status_t *status)
{
    bool filled = cartridge_fill(&exchange, status);

    cartridge_end(&exchange);
    usb_end_turn();

    return filled ? OUTCOME_DONE : OUTCOME_STILL_FILLING;
}

outcome_t maintenance_cancel_exchange(void)
{
    cartridge_end(&exchange);
    usb_end_turn();

    return OUTCOME_DONE;
}
