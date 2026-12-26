/* The order of the commands follows mtink by Jean-Jacques Sarton. */
#include "cartridge.h"

#include <windows.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "console.h"
#include "d4.h"
#include "status.h"

#define ASK_CARRIAGE "cx"
#define CARRIAGE_IN_PLACE "cx:01"
#define EXCHANGE_INK "xi"
#define EXCHANGE_NOTHING 0x00
#define EXCHANGE_BLACK 0x03
#define EXCHANGE_COLOUR 0x04
#define EXCHANGE_FILL_INK 0x80
#define END_EXCHANGE "ei"

#define STEP_DELAY_MS 5000
#define CARRIAGE_ATTEMPTS 12
#define FILL_ATTEMPTS 36

/* Returns the argument for the exchange command, or EXCHANGE_NOTHING. */
static uint8_t ask_cartridge(void)
{
    puts("Melyik patront cseréled? Csak új patronnal kezdj bele.\n"
         "  1  Fekete\n"
         "  2  Színes\n"
         "  0  Mégsem");

    switch (console_ask("Választás:")) {
    case '1':
        return EXCHANGE_BLACK;
    case '2':
        return EXCHANGE_COLOUR;
    default:
        return EXCHANGE_NOTHING;
    }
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

        if (status_read(d4, false).state == STATE_READY) {
            return true;
        }
    }

    return false;
}

static void fill_ink(d4_t *d4)
{
    uint8_t reply[D4_REPLY_SIZE];

    puts("Tintafeltöltés, néhány perc. NE húzd ki a nyomtatót...");

    if (!d4_ask(d4, EXCHANGE_INK, EXCHANGE_FILL_INK, reply)) {
        puts("A nyomtató nem igazolta vissza a feltöltést.");
    }

    puts(wait_until_ready(d4) ? "Kész." : "A nyomtató még dolgozik; ne húzd ki, amíg el nem hallgat.");
}

/* The steps come from Epson's manual for this printer. */
static bool confirm_replacement(void)
{
    puts("Most cseréld ki a patront:\n"
         "  - Nyisd fel a patron rögzítőjét, és vedd ki a régit.\n"
         "  - Húzd le a SÁRGA szalagot az új patron tetejéről.\n"
         "  - Az alján lévő átlátszó fóliát hagyd rajta.\n"
         "  - Tedd be az újat, és nyomd le teljesen a rögzítőt.");

    return console_confirm("Kicserélted?");
}

/* Once begun, the exchange must always be ended, or the printer keeps waiting for a cartridge. */
void cartridge_exchange(void)
{
    d4_t d4;
    uint8_t reply[D4_REPLY_SIZE];

    uint8_t cartridge = ask_cartridge();

    if (cartridge == EXCHANGE_NOTHING) {
        return;
    }

    puts("Kapcsolódás a nyomtatóhoz (legfeljebb egy perc)...");

    if (!d4_open(&d4)) {
        puts("Nem tudok beszélni a nyomtatóval.");
        puts(CONSOLE_RESTART_PRINTER);
        return;
    }

    if (!answers_with(&d4, EXCHANGE_INK, cartridge, "OK")) {
        puts("A nyomtató most nem engedi a patroncserét (talán még dolgozik).");
        d4_close(&d4);

        return;
    }

    puts("A patrontartó a cserehelyre mozog, várj...");

    if (!wait_for_carriage(&d4)) {
        puts("A patrontartó nem jelezte, hogy a helyén van. Ne erőltesd kézzel!");
    } else if (confirm_replacement()) {
        fill_ink(&d4);
    }

    d4_ask(&d4, END_EXCHANGE, 0, reply);
    d4_close(&d4);
}
