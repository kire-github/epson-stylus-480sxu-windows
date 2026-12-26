/*
 * Epson Stylus COLOR 480SXU support for 64-bit Windows.
 *
 * Windows prints with its own PostScript driver to 127.0.0.1. From there:
 * service.c -> render.c (Ghostscript, Gutenprint) -> usb.c -> printer.
 *
 * The maintenance window is a program of its own; see window.c.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <windows.h>

#include <shellapi.h>
#include <stdio.h>
#include <string.h>

#include "log.h"
#include "render.h"
#include "service.h"

static const char USAGE[] = "epson480 convert IN.ps OUT.prn [Name=Value...]  convert one file\n"
                            "epson480 serve LOGFILE [Name=Value...]          run the print service\n";

static void get_program_folder(char *folder, DWORD size)
{
    GetModuleFileNameA(NULL, folder, size);
    *strrchr(folder, '\\') = '\0';
}

/* Resolves both paths first, because render_init changes the current folder. */
static int run_convert(const char *program_folder, int argument_count, char **arguments)
{
    char input_path[MAX_PATH];
    char output_path[MAX_PATH];

    GetFullPathNameA(arguments[0], sizeof(input_path), input_path, NULL);
    GetFullPathNameA(arguments[1], sizeof(output_path), output_path, NULL);

    render_job_t job = {
        .program_folder = program_folder,
        .input_path = input_path,
        .output_path = output_path,
        .settings = {argument_count - 2, arguments + 2},
    };

    render_init(program_folder);

    return render_postscript(&job) ? 0 : 1;
}

static void run_service(const char *program_folder, int argument_count, char **arguments)
{
    print_settings_t settings = {argument_count - 1, arguments + 1};

    log_open(arguments[0]);
    render_init(program_folder);
    service_run(program_folder, &settings);
}

/* A double click on this program gives no arguments; the user expects to see something. */
static int open_window(const char *program_folder)
{
    return (INT_PTR)ShellExecuteA(NULL, "open", "epson480w.exe", NULL, program_folder, SW_SHOWNORMAL) > 32 ? 0 : 1;
}

int main(int argc, char **argv)
{
    char program_folder[MAX_PATH];

    get_program_folder(program_folder, sizeof(program_folder));

    if (argc == 1) {
        return open_window(program_folder);
    }

    if (argc >= 4 && !strcmp(argv[1], "convert")) {
        return run_convert(program_folder, argc - 2, argv + 2);
    }

    if (argc >= 3 && !strcmp(argv[1], "serve")) {
        run_service(program_folder, argc - 2, argv + 2);
    }

    fputs(USAGE, stderr);

    return 2;
}
