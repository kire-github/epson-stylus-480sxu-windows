#include "render.h"

#include <windows.h>

#include <gutenprint/gutenprint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ghostscript.h"
#include "log.h"

#define PRINTER_MODEL "escp2-480"
#define POINTS_PER_INCH 72.0
#define MAX_PAGE_WIDTH_POINTS 684
#define FALLBACK_DPI 360
#define SETTING_NAME_SIZE 64
#define SHRINK_TO_A4 "-sPAPERSIZE=a4 -dFIXEDMEDIA -dPSFitPage"

typedef enum { RENDER_OK, RENDER_FAILED, RENDER_TOO_WIDE } render_result_t;

/* A page on its way from Ghostscript to Gutenprint, with the area that the printer can reach, in pixels. */
typedef struct {
    gs_pages_t pages;
    int x_dpi;
    int y_dpi;
    int left;
    int top;
    int width;
    int height;
} sheet_t;

static void image_ignore(stp_image_t *image)
{
    (void)image;
}

static int image_width(stp_image_t *image)
{
    const sheet_t *sheet = image->rep;

    return sheet->width;
}

static int image_height(stp_image_t *image)
{
    const sheet_t *sheet = image->rep;

    return sheet->height;
}

static const char *image_application(stp_image_t *image)
{
    (void)image;

    return "epson480";
}

/* Gutenprint asks for rows in ascending order, but may skip some. */
static stp_image_status_t image_row(stp_image_t *image, unsigned char *data, size_t size, int row)
{
    sheet_t *sheet = image->rep;
    gs_pages_t *pages = &sheet->pages;

    while (pages->next_row <= sheet->top + row) {
        if (!gs_read_row(pages)) {
            return STP_IMAGE_STATUS_ABORT;
        }
    }

    memcpy(data, pages->row + GS_BYTES_PER_PIXEL * sheet->left, size);

    return STP_IMAGE_STATUS_OK;
}

static void write_output(void *file, const char *data, size_t size)
{
    fwrite(data, 1, size, file);
}

static void write_error(void *unused, const char *text, size_t size)
{
    (void)unused;

    log_message("gutenprint: %.*s", (int)size, text);
}

/* Applies one "Name=Value" setting; anything else is ignored. */
static void apply_setting(stp_vars_t *vars, const char *setting)
{
    char name[SETTING_NAME_SIZE];
    const char *separator = strchr(setting, '=');

    if (!separator || separator - setting >= SETTING_NAME_SIZE) {
        return;
    }

    snprintf(name, sizeof(name), "%.*s", (int)(separator - setting), setting);
    stp_set_string_parameter(vars, name, separator + 1);
}

/* The final merge adds the model's own gamma, without which midtones come out far too dark. */
static stp_vars_t *create_vars(const stp_printer_t *model, FILE *output, const print_settings_t *settings)
{
    stp_vars_t *vars = stp_vars_create();

    stp_set_printer_defaults(vars, model);
    stp_set_outfunc(vars, write_output);
    stp_set_outdata(vars, output);
    stp_set_errfunc(vars, write_error);

    stp_set_string_parameter(vars, "InputImageType", "RGB");
    stp_set_string_parameter(vars, "ChannelBitDepth", "8");
    stp_set_string_parameter(vars, "JobMode", "Job");
    stp_set_string_parameter(vars, "PageSize", "Custom");
    stp_set_string_parameter(vars, "Quality", "Standard");
    stp_set_string_parameter(vars, "ImageType", "TextGraphics");
    stp_set_string_parameter(vars, "MediaType", "Plain");

    for (int i = 0; i < settings->count; i++) {
        apply_setting(vars, settings->values[i]);
    }

    stp_merge_printvars(vars, stp_printer_get_defaults(model));

    return vars;
}

static int to_pixels(double points, int dpi)
{
    return (int)(points * dpi / POINTS_PER_INCH);
}

static double to_points(int pixels, int dpi)
{
    return pixels * POINTS_PER_INCH / dpi;
}

static bool printable_area_fits(const sheet_t *sheet)
{
    bool has_size = sheet->width > 0 && sheet->height > 0;
    bool fits_width = sheet->left >= 0 && sheet->left + sheet->width <= sheet->pages.width;
    bool fits_height = sheet->top >= 0 && sheet->top + sheet->height <= sheet->pages.height;

    return has_size && fits_width && fits_height;
}

/* Tells Gutenprint the paper size and works out which part of the page the printer can reach. */
static render_result_t set_up_page(stp_vars_t *vars, sheet_t *sheet)
{
    stp_dimension_t left, right, bottom, top;
    double paper_width = to_points(sheet->pages.width, sheet->x_dpi);
    double paper_height = to_points(sheet->pages.height, sheet->y_dpi);

    if (paper_width > MAX_PAGE_WIDTH_POINTS) {
        return RENDER_TOO_WIDE;
    }

    stp_set_page_width(vars, paper_width);
    stp_set_page_height(vars, paper_height);
    stp_get_imageable_area(vars, &left, &right, &bottom, &top);

    stp_set_left(vars, left);
    stp_set_top(vars, top);
    stp_set_width(vars, right - left);
    stp_set_height(vars, bottom - top);

    sheet->left = to_pixels(left, sheet->x_dpi);
    sheet->top = to_pixels(top, sheet->y_dpi);
    sheet->width = to_pixels(right - left, sheet->x_dpi);
    sheet->height = to_pixels(bottom - top, sheet->y_dpi);

    if (!printable_area_fits(sheet)) {
        log_message("unusable page size %dx%d", sheet->pages.width, sheet->pages.height);
        return RENDER_FAILED;
    }

    return RENDER_OK;
}

static bool start_job(stp_vars_t *vars, stp_image_t *image)
{
    if (!stp_verify(vars)) {
        log_message("settings rejected by Gutenprint");
        return false;
    }

    stp_start_job(vars, image);

    return true;
}

static void skip_bottom_margin(gs_pages_t *pages)
{
    while (!pages->truncated && pages->next_row < pages->height) {
        gs_read_row(pages);
    }
}

static bool print_page(stp_vars_t *vars, stp_image_t *image, sheet_t *sheet, int page_number)
{
    stp_set_int_parameter(vars, "PageNumber", page_number);

    if (stp_print(vars, image) != 1) {
        return false;
    }

    skip_bottom_margin(&sheet->pages);

    return !sheet->pages.truncated;
}

static render_result_t print_pages(stp_vars_t *vars, sheet_t *sheet, int *page_count)
{
    gs_result_t next;
    stp_image_t image = {
        .init = image_ignore,
        .reset = image_ignore,
        .width = image_width,
        .height = image_height,
        .get_row = image_row,
        .get_appname = image_application,
        .conclude = image_ignore,
        .rep = sheet,
    };

    while ((next = gs_next_page(&sheet->pages)) == GS_PAGE) {
        render_result_t result = set_up_page(vars, sheet);

        if (result != RENDER_OK) {
            return result;
        }

        if (*page_count == 0 && !start_job(vars, &image)) {
            return RENDER_FAILED;
        }

        if (!print_page(vars, &image, sheet, *page_count)) {
            return RENDER_FAILED;
        }

        (*page_count)++;
    }

    if (next != GS_END || *page_count == 0) {
        return RENDER_FAILED;
    }

    stp_end_job(vars, &image);

    return RENDER_OK;
}

static void read_resolution(const stp_vars_t *vars, sheet_t *sheet)
{
    stp_describe_resolution(vars, &sheet->x_dpi, &sheet->y_dpi);

    if (sheet->x_dpi <= 0 || sheet->y_dpi <= 0) {
        sheet->x_dpi = FALLBACK_DPI;
        sheet->y_dpi = FALLBACK_DPI;
    }
}

/* Runs Ghostscript on the input and prints every page it draws. */
static render_result_t convert_pages(stp_vars_t *vars, const render_job_t *job, const char *extra_options)
{
    sheet_t sheet = {0};
    int page_count = 0;

    read_resolution(vars, &sheet);

    gs_job_t drawing = {
        .program_folder = job->program_folder,
        .input_path = job->input_path,
        .extra_options = extra_options,
        .x_dpi = sheet.x_dpi,
        .y_dpi = sheet.y_dpi,
    };

    if (!gs_start(&sheet.pages, &drawing)) {
        log_message("cannot start Ghostscript");
        return RENDER_FAILED;
    }

    render_result_t result = print_pages(vars, &sheet, &page_count);
    int exit_code = gs_finish(&sheet.pages);

    if (result == RENDER_TOO_WIDE) {
        return RENDER_TOO_WIDE;
    }

    if (result == RENDER_FAILED) {
        log_message("conversion stopped after %d page(s)", page_count);
    }

    if (exit_code != 0) {
        gs_log_failure(exit_code);
        return RENDER_FAILED;
    }

    if (result == RENDER_OK) {
        log_message("%d page(s) converted", page_count);
    }

    return result;
}

static render_result_t convert(const render_job_t *job, const char *extra_options)
{
    const stp_printer_t *model = stp_get_printer_by_driver(PRINTER_MODEL);

    if (!model) {
        log_message("printer data missing (xml folder)");
        return RENDER_FAILED;
    }

    FILE *output = fopen(job->output_path, "wb");

    if (!output) {
        log_message("cannot write %s", job->output_path);
        return RENDER_FAILED;
    }

    stp_vars_t *vars = create_vars(model, output, &job->settings);
    render_result_t result = convert_pages(vars, job, extra_options);
    stp_vars_destroy(vars);

    if (fclose(output) != 0) {
        log_message("cannot finish writing %s", job->output_path);
        return RENDER_FAILED;
    }

    return result;
}

/* The data path has to be relative: Gutenprint splits it at every colon, as in "C:". */
void render_init(const char *program_folder)
{
    SetCurrentDirectoryA(program_folder);
    _putenv("STP_DATA_PATH=xml");
    stp_init();
}

bool render_postscript(const render_job_t *job)
{
    render_result_t result = convert(job, "");

    if (result == RENDER_TOO_WIDE) {
        result = convert(job, SHRINK_TO_A4);
    }

    return result == RENDER_OK;
}
