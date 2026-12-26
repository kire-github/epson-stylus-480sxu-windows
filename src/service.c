#include "service.h"

#include <winsock2.h>

#include <windows.h>

#include <stdio.h>
#include <string.h>

#include "log.h"
#include "settings.h"
#include "usb.h"
#include "version.h"

#define SERVICE_PORT 9148
#define POLL_SECONDS 2
#define PORT_RETRY_MS 10000
#define JOB_IDLE_TIMEOUT_MS 120000
#define RECEIVE_CHUNK_SIZE 65536
#define DEVICE_PATH_SIZE 1024
#define TEMP_FILE_SIZE (MAX_PATH + 32)
#define QUALITY_SETTING_SIZE 32
#define MAX_SETTINGS 32

typedef enum { JOB_COMPLETE, JOB_INCOMPLETE, JOB_EMPTY } job_t;

static SOCKET open_listener(void)
{
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(SERVICE_PORT),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    int exclusive = 1;
    SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);

    setsockopt(listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&exclusive, sizeof(exclusive));

    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0 || listen(listener, 1) != 0) {
        closesocket(listener);
        return INVALID_SOCKET;
    }

    return listener;
}

static void close_listener(SOCKET *listener)
{
    if (*listener != INVALID_SOCKET) {
        log_message("printer disconnected");
        closesocket(*listener);
        *listener = INVALID_SOCKET;
    }
}

/*
 * Listens only while the printer is connected. Otherwise Windows cannot deliver a job, so it stays
 * in the Windows queue, where the user can see and cancel it. Returns whether jobs can come in.
 */
static bool update_listener(SOCKET *listener)
{
    char printer_path[DEVICE_PATH_SIZE];

    if (!usb_find_printer(printer_path, sizeof(printer_path))) {
        close_listener(listener);
        Sleep(POLL_SECONDS * 1000);

        return false;
    }

    if (*listener != INVALID_SOCKET) {
        return true;
    }

    *listener = open_listener();

    if (*listener == INVALID_SOCKET) {
        log_message("port %d is in use (error %d)", SERVICE_PORT, WSAGetLastError());
        Sleep(PORT_RETRY_MS);

        return false;
    }

    log_message("printer ready: %s", printer_path);

    return true;
}

/* Waits a moment for a job. Returns INVALID_SOCKET if none came. */
static SOCKET accept_job(SOCKET listener)
{
    struct timeval timeout = {.tv_sec = POLL_SECONDS};
    DWORD idle_timeout = JOB_IDLE_TIMEOUT_MS;
    fd_set sockets;

    FD_ZERO(&sockets);
    FD_SET(listener, &sockets);

    if (select(0, &sockets, NULL, NULL, &timeout) != 1) {
        return INVALID_SOCKET;
    }

    SOCKET connection = accept(listener, NULL, NULL);

    if (connection != INVALID_SOCKET) {
        setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, (const char *)&idle_timeout, sizeof(idle_timeout));
    }

    return connection;
}

/* Stores everything Windows sends over the connection. */
static job_t receive_job(SOCKET connection, const char *path)
{
    static char chunk[RECEIVE_CHUNK_SIZE];
    bool stored = true;
    bool has_data = false;
    int size;
    FILE *file = fopen(path, "wb");

    while ((size = recv(connection, chunk, sizeof(chunk), 0)) > 0) {
        has_data = true;
        stored = stored && file && fwrite(chunk, 1, size, file) == (size_t)size;
    }

    if (file && fclose(file) != 0) {
        stored = false;
    }

    if (!has_data) {
        return JOB_EMPTY;
    }

    return stored && size == 0 ? JOB_COMPLETE : JOB_INCOMPLETE;
}

/* Converts a job in the quality chosen in the window. Settings from the command line win. */
static bool convert_job(const render_job_t *job)
{
    char quality[QUALITY_SETTING_SIZE];
    char *values[MAX_SETTINGS] = {quality};
    render_job_t complete_job = *job;
    int count = min(job->settings.count, MAX_SETTINGS - 1);

    snprintf(quality, sizeof(quality), "Quality=%s", QUALITY_NAMES[settings_read_quality()]);
    memcpy(values + 1, job->settings.values, count * sizeof(values[0]));
    complete_job.settings = (print_settings_t){count + 1, values};

    return render_postscript(&complete_job);
}

/* Converts and prints one received job. */
static void process_job(job_t received, const render_job_t *job)
{
    if (received == JOB_INCOMPLETE) {
        log_message("job not received completely, discarded");
    }

    if (received != JOB_COMPLETE) {
        return;
    }

    if (convert_job(job) && usb_send_file(job->output_path)) {
        log_message("sent to printer");
    }
}

void service_run(const char *program_folder, const print_settings_t *settings)
{
    char temp_folder[MAX_PATH];
    char postscript_path[TEMP_FILE_SIZE];
    char printer_data_path[TEMP_FILE_SIZE];
    WSADATA winsock;
    SOCKET listener = INVALID_SOCKET;
    render_job_t job = {
        .program_folder = program_folder,
        .input_path = postscript_path,
        .output_path = printer_data_path,
        .settings = *settings,
    };

    WSAStartup(MAKEWORD(2, 2), &winsock);
    GetTempPathA(sizeof(temp_folder), temp_folder);
    snprintf(postscript_path, sizeof(postscript_path), "%sepson480.ps", temp_folder);
    snprintf(printer_data_path, sizeof(printer_data_path), "%sepson480.prn", temp_folder);
    log_message("started, version " VERSION ", temp folder %s", temp_folder);

    for (;;) {
        if (!update_listener(&listener)) {
            continue;
        }

        SOCKET connection = accept_job(listener);

        if (connection == INVALID_SOCKET) {
            continue;
        }

        job_t received = receive_job(connection, postscript_path);
        closesocket(connection);

        process_job(received, &job);

        remove(postscript_path);
        remove(printer_data_path);
    }
}
