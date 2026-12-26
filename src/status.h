/* The state of the printer and its ink, as the printer reports them. */
#ifndef STATUS_H
#define STATUS_H

#include <stdbool.h>

#include "d4.h"

enum { STATE_UNKNOWN = -1, STATE_ERROR = 0, STATE_READY = 4 };

/* Asks the printer for its state, and prints the ink levels if wanted. */
int status_read(d4_t *d4, bool show_ink);

/* Puts a state into Hungarian words. */
const char *status_describe(int state);

#endif
