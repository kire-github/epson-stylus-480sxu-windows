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
} outcome_t;

outcome_t maintenance_read_status(printer_status_t *status);

/* These two are done when the printer has accepted the command, not when it has carried it out. */
outcome_t maintenance_print_nozzle_check(void);

outcome_t maintenance_clean_heads(void);

/* When this is done, the cartridge can be swapped and one of the two functions below must follow. */
outcome_t maintenance_begin_exchange(cartridge_t cartridge);

outcome_t maintenance_finish_exchange(printer_status_t *status);

outcome_t maintenance_cancel_exchange(void);

#endif
