#include "log.h"

#include <windows.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

#define MAX_LOG_BYTES 1000000
#define GHOSTSCRIPT_SUFFIX ".gs"

static FILE *log_file;
static char ghostscript_path[MAX_PATH + sizeof(GHOSTSCRIPT_SUFFIX)];

void log_open(const char *path)
{
    WIN32_FILE_ATTRIBUTE_DATA attributes;
    bool is_large =
        GetFileAttributesExA(path, GetFileExInfoStandard, &attributes) && attributes.nFileSizeLow > MAX_LOG_BYTES;

    log_file = fopen(path, is_large ? "w" : "a");

    if (!log_file) {
        log_file = fopen("NUL", "w");
    }

    snprintf(ghostscript_path, sizeof(ghostscript_path), "%s" GHOSTSCRIPT_SUFFIX, path);
}

static void write_timestamp(FILE *output)
{
    char timestamp[32];
    time_t now = time(NULL);

    strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S ", localtime(&now));
    fputs(timestamp, output);
}

void log_message(const char *format, ...)
{
    FILE *output = log_file ? log_file : stderr;
    va_list arguments;

    if (log_file) {
        write_timestamp(output);
    }

    va_start(arguments, format);
    vfprintf(output, format, arguments);
    va_end(arguments);
    fputc('\n', output);
    fflush(output);
}

const char *log_ghostscript_path(void)
{
    return ghostscript_path[0] ? ghostscript_path : NULL;
}
