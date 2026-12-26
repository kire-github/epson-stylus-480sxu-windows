/* The print quality that the user chose in the window. The print service reads it before every job. */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>

/* Gutenprint's names, from fast to beautiful. */
#define QUALITY_COUNT 4
#define QUALITY_STANDARD 1

extern const char *const QUALITY_NAMES[QUALITY_COUNT];

/* Returns the number of the chosen quality, or QUALITY_STANDARD if there is no valid choice. */
int settings_read_quality(void);

bool settings_save_quality(int quality);

#endif
