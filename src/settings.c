#include "settings.h"

#include <windows.h>

#include <stdio.h>
#include <string.h>

#define FILE_NAME "%ProgramData%\\Epson480\\quality.txt"
#define NAME_SIZE 16

const char *const QUALITY_NAMES[QUALITY_COUNT] = {"Draft", "Standard", "High", "Photo"};

static FILE *open_file(const char *mode)
{
    char path[MAX_PATH];

    ExpandEnvironmentStringsA(FILE_NAME, path, sizeof(path));

    return fopen(path, mode);
}

int settings_read_quality(void)
{
    char name[NAME_SIZE] = "";
    FILE *file = open_file("r");

    if (file) {
        fscanf(file, "%15s", name);
        fclose(file);
    }

    for (int i = 0; i < QUALITY_COUNT; i++) {
        if (!strcmp(name, QUALITY_NAMES[i])) {
            return i;
        }
    }

    return QUALITY_STANDARD;
}

bool settings_save_quality(int quality)
{
    FILE *file = open_file("w");

    if (!file) {
        return false;
    }

    bool written = fputs(QUALITY_NAMES[quality], file) >= 0;

    return fclose(file) == 0 && written;
}
