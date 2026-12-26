/* The steps of a cartridge exchange. Each of them can take minutes. */
#ifndef CARTRIDGE_H
#define CARTRIDGE_H

#include <stdbool.h>

#include "d4.h"
#include "status.h"

/* The printer counts only the exchanged cartridge as full again. */
typedef enum { CARTRIDGE_BLACK = 0x03, CARTRIDGE_COLOR = 0x04 } cartridge_t;

typedef enum { CARTRIDGE_IN_PLACE, CARTRIDGE_NO_ANSWER, CARTRIDGE_REFUSED, CARTRIDGE_STUCK } cartridge_result_t;

/* Moves the cartridge holder to the exchange position. Only CARTRIDGE_IN_PLACE leaves the exchange open. */
cartridge_result_t cartridge_begin(d4_t *d4, cartridge_t cartridge);

/* Fills the ink system after the exchange. Returns whether the printer became ready in time, and its last status. */
bool cartridge_fill(d4_t *d4, printer_status_t *status);

/* Must follow every exchange that was left open, or the printer keeps waiting for a cartridge. */
void cartridge_end(d4_t *d4);

#endif
