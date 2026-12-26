/*
 * Everything the printer has no buttons for. Each function takes its turn with the print service and
 * can take minutes, so the window runs them in the background, all in the same thread.
 */
#ifndef MAINTENANCE_H
#define MAINTENANCE_H

#include "cartridge.h"
#include "status.h"

typedef enum {
    OUTCOME_DONE,
    OUTCOME_NO_ANSWER,
    OUTCOME_NOT_ACCEPTED,
    OUTCOME_PAGE_WAITING,
    OUTCOME_REFUSED,
    OUTCOME_HOLDER_STUCK,
    OUTCOME_STILL_FILLING,
    OUTCOME_NOT_FILLED,
} outcome_t;

outcome_t maintenance_read_status(printer_status_t *status);

/* These two are done when the printer has accepted the command, not when it has carried it out. */
outcome_t maintenance_print_nozzle_check(void);

outcome_t maintenance_clean_heads(void);

/*
 * When this is done, the cartridge can be swapped. Then one of the two functions below must follow,
 * or this one again for the other cartridge.
 */
outcome_t maintenance_begin_exchange(cartridge_t cartridge);

outcome_t maintenance_finish_exchange(printer_status_t *status);

outcome_t maintenance_cancel_exchange(void);

/*
 * After reading an empty cartridge the conversation stays open, and with it the turn, because the printer
 * may not listen a second time. It ends with the exchange or with maintenance_release.
 */
bool maintenance_is_talking(void);

outcome_t maintenance_release(void);

#endif
