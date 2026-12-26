/* Turns PostScript into printer data: Ghostscript draws the pages, Gutenprint converts them to ink dots. */
#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>

/* Gutenprint settings from the command line, each written as "Name=Value". */
typedef struct {
    int count;
    char **values;
} print_settings_t;

typedef struct {
    const char *program_folder;
    const char *input_path;
    const char *output_path;
    print_settings_t settings;
} render_job_t;

/* Prepares Gutenprint. Makes the program folder the current one. */
void render_init(const char *program_folder);

/* Converts a PostScript file; pages too wide for the printer are shrunk to A4. */
bool render_postscript(const render_job_t *job);

#endif
