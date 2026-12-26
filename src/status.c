#include "status.h"

#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Status reply: "@BDC ST2", CR LF, a 16-bit size, then fields of type, size and contents. */
#define BINARY_STATUS_PREFIX "@BDC ST2"
#define BINARY_STATUS_HEADER_SIZE 12
#define STATUS_FIELD_STATE 0x01
#define STATUS_FIELD_ERROR 0x02
#define STATUS_FIELD_INK 0x0f
#define MIN_INK_ENTRY_SIZE 3

#define HEXADECIMAL 16
#define MAX_PERCENTAGE 100

/* The numbers that the binary format uses for black, cyan, magenta and yellow. */
static const uint8_t INK_CODES[INK_COUNT] = {0, 3, 4, 5};

const printer_status_t STATUS_UNKNOWN = {
    .state = STATE_UNKNOWN,
    .error = ERROR_UNKNOWN,
    .ink = {INK_UNKNOWN, INK_UNKNOWN, INK_UNKNOWN, INK_UNKNOWN},
};

static void set_ink(printer_status_t *status, uint8_t code, int percentage)
{
    for (int i = 0; i < INK_COUNT; i++) {
        if (INK_CODES[i] == code) {
            status->ink[i] = min(percentage, MAX_PERCENTAGE);
        }
    }
}

/* Reads an ink field: the entry size, then entries of colour, type and percentage. */
static void parse_ink_field(const uint8_t *field, int size, printer_status_t *status)
{
    int entry_size = field[0];

    if (entry_size < MIN_INK_ENTRY_SIZE) {
        return;
    }

    for (int i = 1; i + 2 < size; i += entry_size) {
        set_ink(status, field[i], field[i + 2]);
    }
}

static void parse_binary_status(const uint8_t *reply, int length, printer_status_t *status)
{
    int position = BINARY_STATUS_HEADER_SIZE;

    while (position + 2 < length) {
        const uint8_t *field = reply + position + 2;
        int size = min(reply[position + 1], length - position - 2);

        switch (reply[position]) {
        case STATUS_FIELD_STATE:
            status->state = field[0];
            break;
        case STATUS_FIELD_ERROR:
            status->error = field[0];
            break;
        case STATUS_FIELD_INK:
            parse_ink_field(field, size, status);
            break;
        }

        position += 2 + reply[position + 1];
    }
}

/* Finds a "NAME:" in the text format and reads the hexadecimal number after it. */
static int read_text_number(const char *reply, const char *name, int fallback)
{
    const char *found = strstr(reply, name);

    return found ? (int)strtol(found + strlen(name), NULL, HEXADECIMAL) : fallback;
}

/* Older format: "ST:04;ER:05;...IQ:46372c21;", with two digits for each ink. */
static void parse_text_status(const char *reply, printer_status_t *status)
{
    const char *levels = strstr(reply, "IQ:");
    unsigned percentage;

    status->state = read_text_number(reply, "ST:", STATE_UNKNOWN);
    status->error = read_text_number(reply, "ER:", ERROR_UNKNOWN);

    if (!levels) {
        return;
    }

    levels += strlen("IQ:");

    for (int i = 0; i < INK_COUNT && sscanf(levels + 2 * i, "%2x", &percentage) == 1; i++) {
        set_ink(status, INK_CODES[i], (int)percentage);
    }
}

bool status_is_ink_out(const printer_status_t *status)
{
    return status->state == STATE_ERROR && status->error == ERROR_INK_OUT;
}

bool status_read(d4_t *d4, printer_status_t *status)
{
    uint8_t reply[D4_REPLY_SIZE];
    int length = d4_ask(d4, D4_ASK_STATUS, 1, reply);

    *status = STATUS_UNKNOWN;

    if (length == 0) {
        return false;
    }

    if (length > BINARY_STATUS_HEADER_SIZE && !memcmp(reply, BINARY_STATUS_PREFIX, strlen(BINARY_STATUS_PREFIX))) {
        parse_binary_status(reply, length, status);
    } else {
        parse_text_status((const char *)reply, status);
    }

    return true;
}
