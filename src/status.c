#include "status.h"

#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ASK_STATUS "st"

/* Status reply: "@BDC ST2", CR LF, a 16-bit size, then fields of type, size and contents. */
#define BINARY_STATUS_PREFIX "@BDC ST2"
#define BINARY_STATUS_HEADER_SIZE 12
#define STATUS_FIELD_STATE 0x01
#define STATUS_FIELD_INK 0x0f
#define MIN_INK_ENTRY_SIZE 3

static const char *const INK_NAMES[] = {"Fekete", "Cián", "Bíbor", "Sárga"};
#define INK_COUNT ((int)(sizeof(INK_NAMES) / sizeof(INK_NAMES[0])))

/* Prints the levels from an ink field: the entry size, then entries of colour, type and percentage. */
static void print_ink_field(const uint8_t *field, int size)
{
    int entry_size = field[0];

    if (entry_size < MIN_INK_ENTRY_SIZE) {
        return;
    }

    for (int i = 1; i + 2 < size; i += entry_size) {
        const char *name = field[i] < INK_COUNT ? INK_NAMES[field[i]] : "Tinta";
        printf("  %s: %d%%\n", name, field[i + 2]);
    }
}

static int parse_binary_status(const uint8_t *reply, int length, bool show_ink)
{
    int state = STATE_UNKNOWN;
    int position = BINARY_STATUS_HEADER_SIZE;

    while (position + 2 < length) {
        const uint8_t *field = reply + position + 2;
        int size = min(reply[position + 1], length - position - 2);

        if (reply[position] == STATUS_FIELD_STATE) {
            state = field[0];
        } else if (reply[position] == STATUS_FIELD_INK && show_ink) {
            print_ink_field(field, size);
        }

        position += 2 + reply[position + 1];
    }

    return state;
}

/* Older format: "ST:04;...IQ:46372c21;", with all numbers in hexadecimal. */
static int parse_text_status(const char *reply, bool show_ink)
{
    const char *state = strstr(reply, "ST:");
    const char *ink = strstr(reply, "IQ:");
    unsigned percentage;

    if (!state) {
        return STATE_UNKNOWN;
    }

    if (show_ink && ink) {
        ink += strlen("IQ:");

        for (int i = 0; i < INK_COUNT && sscanf(ink + 2 * i, "%2x", &percentage) == 1; i++) {
            printf("  %s: %u%%\n", INK_NAMES[i], percentage);
        }
    }

    return (int)strtol(state + strlen("ST:"), NULL, 16);
}

int status_read(d4_t *d4, bool show_ink)
{
    uint8_t reply[D4_REPLY_SIZE];
    int length = d4_ask(d4, ASK_STATUS, 1, reply);

    if (length == 0) {
        return STATE_UNKNOWN;
    }

    if (length > BINARY_STATUS_HEADER_SIZE && !memcmp(reply, BINARY_STATUS_PREFIX, strlen(BINARY_STATUS_PREFIX))) {
        return parse_binary_status(reply, length, show_ink);
    }

    return parse_text_status((const char *)reply, show_ink);
}

const char *status_describe(int state)
{
    switch (state) {
    case STATE_READY:
        return "A nyomtató készen áll.";
    case STATE_ERROR:
        return "A nyomtató hibát jelez (papír, patron?).";
    case STATE_UNKNOWN:
        return "A nyomtató nem adott állapotot.";
    default:
        return "A nyomtató dolgozik.";
    }
}
