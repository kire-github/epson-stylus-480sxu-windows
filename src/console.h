/* Questions to the user in the maintenance menu. */
#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>

/* The printer has no power button. */
#define CONSOLE_RESTART_PRINTER "Húzd ki a tápkábelét, 10 másodperc múlva dugd vissza, és próbáld újra."

#define END_OF_INPUT '\0'

/* Shows a prompt and returns the first character of the answer, or END_OF_INPUT. */
char console_ask(const char *prompt);

/* Repeats a question until the answer is a clear yes or no. */
bool console_confirm(const char *question);

#endif
