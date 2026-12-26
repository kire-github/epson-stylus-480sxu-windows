/* The state of the printer and its ink, as the printer reports them. */
#ifndef STATUS_H
#define STATUS_H

#include <stdbool.h>

#include "d4.h"

enum { STATE_UNKNOWN = -1, STATE_ERROR = 0, STATE_READY = 4 };

enum { ERROR_UNKNOWN = -1, ERROR_PAPER_JAM = 4, ERROR_INK_OUT = 5, ERROR_PAPER_OUT = 6 };

typedef struct {
    int state;
    int error;
} status_t;

/* Asks the printer for its status, and prints the ink levels if wanted. */
status_t status_read(d4_t *d4, bool show_ink);

/* Puts a status into words. */
const char *status_describe(status_t status);

#endif
