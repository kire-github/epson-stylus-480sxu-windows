#include "maintenance.h"

#include <windows.h>

#include <stdbool.h>

#include "d4.h"
#include "usb.h"

#define TURN_TIMEOUT_MS 3000

/* Epson "remote" commands: two letters, a little-endian length and the arguments. */
#define REMOTE_START "\033@\033@\033(R\010\0\0REMOTE1"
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

/* Stays open after reading an empty cartridge and while the user swaps the cartridge. */
static d4_t conversation;
static bool is_talking;

static void end_conversation(bool is_ready)
{
    d4_close(&conversation, is_ready);
    usb_end_turn();
    is_talking = false;
}

/* Continues the open conversation, or starts one. */
static outcome_t start_conversation(void)
{
    if (is_talking) {
        return OUTCOME_DONE;
    }

    if (!usb_take_turn(TURN_TIMEOUT_MS)) {
        return OUTCOME_PAGE_WAITING;
    }

    if (!d4_open(&conversation)) {
        usb_end_turn();
        return OUTCOME_NO_ANSWER;
    }

    is_talking = true;

    return OUTCOME_DONE;
}

/* An open conversation no longer works after the printer was unplugged; then a new one gets a chance. */
static outcome_t read_in_conversation(printer_status_t *status)
{
    bool was_talking = is_talking;
    outcome_t outcome = start_conversation();

    if (outcome != OUTCOME_DONE || status_read(&conversation, status)) {
        return outcome;
    }

    end_conversation(false);

    return was_talking ? read_in_conversation(status) : OUTCOME_NO_ANSWER;
}

outcome_t maintenance_read_status(printer_status_t *status)
{
    *status = STATUS_UNKNOWN;

    outcome_t outcome = read_in_conversation(status);

    if (outcome == OUTCOME_DONE && !status_is_ink_out(status)) {
        end_conversation(status->state == STATE_READY);
    }

    return outcome;
}

static outcome_t send_job(const char *job, DWORD size)
{
    maintenance_release();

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

/* A refusal leaves the conversation open, so that the user can try again. */
outcome_t maintenance_begin_exchange(cartridge_t cartridge)
{
    static const outcome_t OUTCOMES[] = {
        [CARTRIDGE_IN_PLACE] = OUTCOME_DONE,
        [CARTRIDGE_REFUSED] = OUTCOME_REFUSED,
        [CARTRIDGE_STUCK] = OUTCOME_HOLDER_STUCK,
    };
    printer_status_t status;
    outcome_t outcome = read_in_conversation(&status);

    if (outcome != OUTCOME_DONE) {
        return outcome;
    }

    cartridge_result_t result = cartridge_begin(&conversation, cartridge);

    if (result != CARTRIDGE_IN_PLACE) {
        maintenance_read_status(&status);
    }

    return OUTCOMES[result];
}

outcome_t maintenance_finish_exchange(printer_status_t *status)
{
    bool is_filled = cartridge_fill(&conversation, status);

    cartridge_end(&conversation);

    if (!status_is_ink_out(status)) {
        end_conversation(is_filled);
    }

    if (is_filled) {
        return OUTCOME_DONE;
    }

    return status->state == STATE_ERROR ? OUTCOME_NOT_FILLED : OUTCOME_STILL_FILLING;
}

outcome_t maintenance_cancel_exchange(void)
{
    printer_status_t status;
    bool is_home = cartridge_cancel(&conversation);

    maintenance_read_status(&status);

    return is_home ? OUTCOME_DONE : OUTCOME_HOLDER_STUCK;
}

bool maintenance_is_talking(void)
{
    return is_talking;
}

outcome_t maintenance_release(void)
{
    if (is_talking) {
        end_conversation(false);
    }

    return OUTCOME_DONE;
}
