/* Ghostscript, which draws the pages of a PostScript file as RGB pixels. */
#ifndef GHOSTSCRIPT_H
#define GHOSTSCRIPT_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define GS_BYTES_PER_PIXEL 3

typedef enum { GS_PAGE, GS_END, GS_INVALID } gs_result_t;

/* What to draw, and how finely. */
typedef struct {
    const char *program_folder;
    const char *input_path;
    const char *extra_options;
    int x_dpi;
    int y_dpi;
} gs_job_t;

/* The current page, which arrives row by row. Sizes are in pixels. */
typedef struct {
    FILE *stream;
    uint8_t *row;
    int width;
    int height;
    int next_row;
    bool truncated;
} gs_pages_t;

/* Starts drawing in the background. */
bool gs_start(gs_pages_t *pages, const gs_job_t *job);

/* Moves on to the next page, once all rows of the current one are read. */
gs_result_t gs_next_page(gs_pages_t *pages);

/* Reads the next row of the page into pages->row. */
bool gs_read_row(gs_pages_t *pages);

/* Waits for Ghostscript to end and returns its exit code. */
int gs_finish(gs_pages_t *pages);

/* Logs the exit code, together with Ghostscript's own explanation. */
void gs_log_failure(int exit_code);

#endif
