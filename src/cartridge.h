/* The steps of a cartridge exchange. Each of them can take minutes. */
#ifndef CARTRIDGE_H
#define CARTRIDGE_H

#include <stdbool.h>

#include "d4.h"
#include "status.h"

/* The printer counts only the exchanged cartridge as full again. */
typedef enum { CARTRIDGE_BLACK = 0x03, CARTRIDGE_COLOR = 0x04 } cartridge_t;

typedef enum { CARTRIDGE_IN_PLACE, CARTRIDGE_REFUSED, CARTRIDGE_STUCK } cartridge_result_t;

/* Moves the cartridge holder to the exchange position, in a conversation that is already open. */
cartridge_result_t cartridge_begin(d4_t *d4, cartridge_t cartridge);

/* Fills the ink system after the exchange. Returns whether the printer became ready, and its last status. */
bool cartridge_fill(d4_t *d4, printer_status_t *status);

/* Moves the cartridge holder back without filling ink, and ends the exchange. Returns whether it got back. */
bool cartridge_cancel(d4_t *d4);

/* Must follow every exchange that reached CARTRIDGE_IN_PLACE, or the printer keeps waiting for a cartridge. */
void cartridge_end(d4_t *d4);

#endif
