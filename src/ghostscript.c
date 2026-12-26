#include "ghostscript.h"

#include <windows.h>

#include <stdlib.h>

#include "log.h"

#define COMMAND_SIZE 2048
#define REDIRECT_SIZE (MAX_PATH + 16)
#define ERROR_TEXT_SIZE 600
#define MAX_PIXEL_VALUE 255
#define MAX_HEADER_NUMBER 1000000

/* The whole command gets an extra pair of quotes, because cmd.exe strips the outermost one. */
bool gs_start(gs_pages_t *pages, const gs_job_t *job)
{
    char command[COMMAND_SIZE];
    char redirect[REDIRECT_SIZE] = "";
    const char *messages_path = log_ghostscript_path();

    if (messages_path) {
        snprintf(redirect, sizeof(redirect), " 2>\"%s\"", messages_path);
    }

    snprintf(command, sizeof(command),
             "\"\"%s\\gswin64c.exe\" -q -dBATCH -dNOPAUSE -dSAFER -sDEVICE=ppmraw -r%dx%d %s"
             " -sstdout=%%stderr -sOutputFile=- \"%s\"%s\"",
             job->program_folder, job->x_dpi, job->y_dpi, job->extra_options, job->input_path, redirect);

    *pages = (gs_pages_t){.stream = _popen(command, "rb")};

    return pages->stream != NULL;
}

static bool is_space(int character)
{
    return character == ' ' || character == '\n' || character == '\r' || character == '\t';
}

static bool is_digit(int character)
{
    return character >= '0' && character <= '9';
}

static void skip_line(FILE *stream)
{
    int character;

    do {
        character = getc(stream);
    } while (character != '\n' && character != EOF);
}

/* Reads a number from a page header, skipping the spaces and # comments before it. */
static int read_header_number(FILE *stream)
{
    int number = 0;
    int character = getc(stream);

    while (is_space(character) || character == '#') {
        if (character == '#') {
            skip_line(stream);
        }

        character = getc(stream);
    }

    while (is_digit(character) && number < MAX_HEADER_NUMBER) {
        number = number * 10 + character - '0';
        character = getc(stream);
    }

    return number;
}

static bool allocate_row(gs_pages_t *pages)
{
    uint8_t *row = realloc(pages->row, GS_BYTES_PER_PIXEL * (size_t)pages->width);

    if (!row) {
        log_message("out of memory");
        return false;
    }

    pages->row = row;

    return true;
}

/* Every page starts with "P6 width height 255". */
gs_result_t gs_next_page(gs_pages_t *pages)
{
    int first = getc(pages->stream);

    if (first == EOF) {
        return GS_END;
    }

    if (first != 'P' || getc(pages->stream) != '6') {
        return GS_INVALID;
    }

    pages->width = read_header_number(pages->stream);
    pages->height = read_header_number(pages->stream);
    pages->next_row = 0;

    if (read_header_number(pages->stream) != MAX_PIXEL_VALUE || !pages->width || !pages->height) {
        return GS_INVALID;
    }

    return allocate_row(pages) ? GS_PAGE : GS_INVALID;
}

bool gs_read_row(gs_pages_t *pages)
{
    size_t width = (size_t)pages->width;

    if (fread(pages->row, GS_BYTES_PER_PIXEL, width, pages->stream) != width) {
        pages->truncated = true;
        return false;
    }

    pages->next_row++;

    return true;
}

int gs_finish(gs_pages_t *pages)
{
    free(pages->row);

    return _pclose(pages->stream);
}

void gs_log_failure(int exit_code)
{
    char text[ERROR_TEXT_SIZE] = "";
    const char *messages_path = log_ghostscript_path();
    FILE *messages = messages_path ? fopen(messages_path, "rb") : NULL;

    if (messages) {
        size_t length = fread(text, 1, sizeof(text) - 1, messages);
        text[length] = '\0';
        fclose(messages);
    }

    log_message("Ghostscript failed (code 0x%x) %s", exit_code, text);
}
