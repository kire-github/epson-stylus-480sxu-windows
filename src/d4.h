/* Two-way conversation with the printer, in IEEE 1284.4 ("D4") packets. */
#ifndef D4_H
#define D4_H

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>

#define D4_MAX_PACKET 4096
#define D4_ASK_STATUS "st"

/* Room for the longest reply and a closing zero. */
#define D4_REPLY_SIZE (D4_MAX_PACKET + 1)

/* Puts the printer back into its normal mode, in which it accepts print data. */
#define D4_LEAVE_PACKET_MODE "\0\0\0\033\001@EJL 1284.4\n@EJL     \n"

/* Every call below gives up at its deadline, whatever the printer does. */
typedef struct {
    HANDLE printer;
    ULONGLONG deadline;
    uint8_t channel;
    uint8_t received[D4_MAX_PACKET];
    int received_size;
} d4_t;

/* Opens the printer and its control channel. */
bool d4_open(d4_t *d4);

/*
 * Closes the channel and leaves packet mode. A printer that is not ready gets nothing after that:
 * with an empty cartridge it cannot process print data, and then accepts nothing until it is unplugged.
 */
void d4_close(d4_t *d4, bool is_ready);

/* Sends a two-letter command with one argument. Returns the length of the zero-terminated reply, or 0. */
int d4_ask(d4_t *d4, const char *command, uint8_t argument, uint8_t reply[D4_REPLY_SIZE]);

#endif
