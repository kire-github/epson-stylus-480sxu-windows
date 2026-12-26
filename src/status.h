/* The state of the printer and its ink, as the printer reports them. */
#ifndef STATUS_H
#define STATUS_H

#include <stdbool.h>

#include "d4.h"

#define INK_COUNT 4
#define INK_UNKNOWN (-1)

enum { STATE_UNKNOWN = -1, STATE_ERROR = 0, STATE_READY = 4 };

enum { ERROR_UNKNOWN = -1, ERROR_PAPER_JAM = 4, ERROR_INK_OUT = 5, ERROR_PAPER_OUT = 6 };

/* The ink levels are percentages of black, cyan, magenta and yellow, or INK_UNKNOWN. */
typedef struct {
    int state;
    int error;
    int ink[INK_COUNT];
} printer_status_t;

extern const printer_status_t STATUS_UNKNOWN;

bool status_is_ink_out(const printer_status_t *status);

/* Returns whether the printer answered. */
bool status_read(d4_t *d4, printer_status_t *status);

#endif
