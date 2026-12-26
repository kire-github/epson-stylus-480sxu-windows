/* The order of the commands follows mtink by Jean-Jacques Sarton. */
#include "cartridge.h"

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "d4.h"
#include "status.h"

#define ASK_CARRIAGE "cx"
#define CARRIAGE_IN_PLACE "cx:01"
#define EXCHANGE_INK "xi"
#define EXCHANGE_BOTH_CARTRIDGES 0x01
#define EXCHANGE_FILL_INK 0x80
#define END_EXCHANGE "ei"

#define STEP_DELAY_MS 5000
#define CARRIAGE_ATTEMPTS 12
#define FILL_ATTEMPTS 36
#define ANSWER_SIZE 16

static bool confirm(const char *question)
{
    char answer[ANSWER_SIZE];

    printf("%s (i/n): ", question);
    fflush(stdout);

    return fgets(answer, sizeof(answer), stdin) && (answer[0] == 'i' || answer[0] == 'I');
}

/* Checks whether the printer's answer to a command contains the given text. */
static bool answers_with(d4_t *d4, const char *command, uint8_t argument, const char *expected)
{
    uint8_t reply[D4_REPLY_SIZE];

    return d4_ask(d4, command, argument, reply) > 0 && strstr((const char *)reply, expected);
}

static bool wait_for_carriage(d4_t *d4)
{
    for (int attempt = 0; attempt < CARRIAGE_ATTEMPTS; attempt++) {
        Sleep(STEP_DELAY_MS);

        if (answers_with(d4, ASK_CARRIAGE, 1, CARRIAGE_IN_PLACE)) {
            return true;
        }
    }

    return false;
}

static bool wait_until_ready(d4_t *d4)
{
    for (int attempt = 0; attempt < FILL_ATTEMPTS; attempt++) {
        Sleep(STEP_DELAY_MS);

        if (status_read(d4, false) == STATE_READY) {
            return true;
        }
    }

    return false;
}

static void fill_ink(d4_t *d4)
{
    uint8_t reply[D4_REPLY_SIZE];

    puts("Tintafeltöltés. NE kapcsold ki a nyomtatót...");

    if (!d4_ask(d4, EXCHANGE_INK, EXCHANGE_FILL_INK, reply)) {
        puts("A nyomtató nem igazolta vissza a feltöltést.");
    }

    puts(wait_until_ready(d4) ? "Kész." : "A nyomtató még dolgozik; várd meg, amíg a lámpa nem villog.");
}

/* Once begun, the exchange must always be ended, or the printer keeps waiting for a cartridge. */
void cartridge_exchange(void)
{
    d4_t d4;
    uint8_t reply[D4_REPLY_SIZE];

    if (!confirm("Csak új patronnal kezdj bele. Folytatod?")) {
        return;
    }

    puts("Kapcsolódás a nyomtatóhoz (legfeljebb egy perc)...");

    if (!d4_open(&d4)) {
        puts("Nem tudok beszélni a nyomtatóval. Kapcsold ki-be, majd próbáld újra.");
        return;
    }

    if (!answers_with(&d4, EXCHANGE_INK, EXCHANGE_BOTH_CARTRIDGES, "OK")) {
        puts("A nyomtató most nem engedi a patroncserét (talán még dolgozik).");
        d4_close(&d4);

        return;
    }

    puts("A patrontartó a cserehelyre mozog, várj...");

    if (!wait_for_carriage(&d4)) {
        puts("A patrontartó nem jelezte, hogy a helyén van. Ne erőltesd kézzel!");
    } else if (confirm("Cseréld ki a patront és zárd le a fedelet. Kicserélted?")) {
        fill_ink(&d4);
    }

    d4_ask(&d4, END_EXCHANGE, 0, reply);
    d4_close(&d4);
}
