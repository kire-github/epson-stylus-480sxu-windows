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
#define INK_COUNT 4

static const char *const INK_NAMES[INK_COUNT] = {"Fekete", "Cián", "Bíbor", "Sárga"};

/* The numbers that the binary format uses for these inks. */
static const uint8_t INK_CODES[INK_COUNT] = {0, 3, 4, 5};

static const status_t UNKNOWN_STATUS = {STATE_UNKNOWN, ERROR_UNKNOWN};

static const char *ink_name(uint8_t code)
{
    for (int i = 0; i < INK_COUNT; i++) {
        if (INK_CODES[i] == code) {
            return INK_NAMES[i];
        }
    }

    return "Tinta";
}

/* Prints the levels from an ink field: the entry size, then entries of colour, type and percentage. */
static void print_ink_field(const uint8_t *field, int size)
{
    int entry_size = field[0];

    if (entry_size < MIN_INK_ENTRY_SIZE) {
        return;
    }

    for (int i = 1; i + 2 < size; i += entry_size) {
        printf("  %s: %d%%\n", ink_name(field[i]), field[i + 2]);
    }
}

static status_t parse_binary_status(const uint8_t *reply, int length, bool show_ink)
{
    status_t status = UNKNOWN_STATUS;
    int position = BINARY_STATUS_HEADER_SIZE;

    while (position + 2 < length) {
        const uint8_t *field = reply + position + 2;
        int size = min(reply[position + 1], length - position - 2);

        switch (reply[position]) {
        case STATUS_FIELD_STATE:
            status.state = field[0];
            break;
        case STATUS_FIELD_ERROR:
            status.error = field[0];
            break;
        case STATUS_FIELD_INK:
            if (show_ink) {
                print_ink_field(field, size);
            }
            break;
        }

        position += 2 + reply[position + 1];
    }

    return status;
}

/* Finds a "NAME:" in the text format and reads the hexadecimal number after it. */
static int read_text_number(const char *reply, const char *name, int fallback)
{
    const char *found = strstr(reply, name);

    return found ? (int)strtol(found + strlen(name), NULL, HEXADECIMAL) : fallback;
}

/* Prints the levels from the text format, two digits for each ink. */
static void print_text_ink(const char *reply)
{
    const char *levels = strstr(reply, "IQ:");
    unsigned percentage;

    if (!levels) {
        return;
    }

    levels += strlen("IQ:");

    for (int i = 0; i < INK_COUNT && sscanf(levels + 2 * i, "%2x", &percentage) == 1; i++) {
        printf("  %s: %u%%\n", INK_NAMES[i], percentage);
    }
}

/* Older format: "ST:04;ER:05;...IQ:46372c21;". */
static status_t parse_text_status(const char *reply, bool show_ink)
{
    if (show_ink) {
        print_text_ink(reply);
    }

    return (status_t){
        .state = read_text_number(reply, "ST:", STATE_UNKNOWN),
        .error = read_text_number(reply, "ER:", ERROR_UNKNOWN),
    };
}

status_t status_read(d4_t *d4, bool show_ink)
{
    uint8_t reply[D4_REPLY_SIZE];
    int length = d4_ask(d4, D4_ASK_STATUS, 1, reply);

    if (length == 0) {
        return UNKNOWN_STATUS;
    }

    if (length > BINARY_STATUS_HEADER_SIZE && !memcmp(reply, BINARY_STATUS_PREFIX, strlen(BINARY_STATUS_PREFIX))) {
        return parse_binary_status(reply, length, show_ink);
    }

    return parse_text_status((const char *)reply, show_ink);
}

static const char *describe_error(int error)
{
    switch (error) {
    case ERROR_INK_OUT:
        return "Kifogyott egy tintapatron. Cseréld ki a 4-es menüponttal.";
    case ERROR_PAPER_OUT:
        return "Nincs papír a nyomtatóban.";
    case ERROR_PAPER_JAM:
        return "Elakadt a papír a nyomtatóban.";
    default:
        return "A nyomtató hibát jelez (papír, patron?).";
    }
}

const char *status_describe(status_t status)
{
    switch (status.state) {
    case STATE_READY:
        return "A nyomtató készen áll.";
    case STATE_ERROR:
        return describe_error(status.error);
    case STATE_UNKNOWN:
        return "A nyomtató nem adott állapotot.";
    default:
        return "A nyomtató dolgozik.";
    }
}
