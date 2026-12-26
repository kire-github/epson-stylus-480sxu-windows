#include "usb.h"

#include <setupapi.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "log.h"

#define EPSON_VENDOR_ID "vid_04b8"
#define DEVICE_PATH_SIZE 1024
#define FILE_CHUNK_SIZE 16384
#define RETRY_DELAY_MS 200

/* GUID_DEVINTERFACE_USBPRINT, which the MinGW headers lack. */
static const GUID USB_PRINTER_INTERFACE = {
    0x28d78fad, 0x5a12, 0x11d1, {0xae, 0x5b, 0x00, 0x00, 0xf8, 0x03, 0xa8, 0xc2}};

/* Stores the path of one device if it is an Epson printer. */
static bool read_epson_path(HDEVINFO devices, SP_DEVICE_INTERFACE_DATA *device, char *path, size_t path_size)
{
    union {
        SP_DEVICE_INTERFACE_DETAIL_DATA_A detail;
        char storage[DEVICE_PATH_SIZE];
    } buffer;

    char *device_path = buffer.detail.DevicePath;

    buffer.detail.cbSize = sizeof(buffer.detail);

    if (!SetupDiGetDeviceInterfaceDetailA(devices, device, &buffer.detail, sizeof(buffer), NULL, NULL)) {
        return false;
    }

    _strlwr(device_path);

    if (!strstr(device_path, EPSON_VENDOR_ID) || strlen(device_path) >= path_size) {
        return false;
    }

    strcpy(path, device_path);

    return true;
}

bool usb_find_printer(char *path, size_t path_size)
{
    SP_DEVICE_INTERFACE_DATA device = {.cbSize = sizeof(device)};
    bool found = false;
    HDEVINFO devices = SetupDiGetClassDevsA(&USB_PRINTER_INTERFACE, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);

    if (devices == INVALID_HANDLE_VALUE) {
        return false;
    }

    for (DWORD index = 0; !found; index++) {
        if (!SetupDiEnumDeviceInterfaces(devices, NULL, &USB_PRINTER_INTERFACE, index, &device)) {
            break;
        }

        found = read_epson_path(devices, &device, path, path_size);
    }

    SetupDiDestroyDeviceInfoList(devices);

    return found;
}

HANDLE usb_open_printer(void)
{
    char path[DEVICE_PATH_SIZE];

    if (!usb_find_printer(path, sizeof(path))) {
        return INVALID_HANDLE_VALUE;
    }

    return CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                       FILE_FLAG_OVERLAPPED, NULL);
}

/* Waits for a started transfer. Returns the byte count, which is short after a timeout, or -1 on failure. */
static int finish_transfer(HANDLE printer, OVERLAPPED *transfer, DWORD timeout_ms)
{
    DWORD transferred = 0;
    DWORD error = ERROR_SUCCESS;

    if (WaitForSingleObject(transfer->hEvent, timeout_ms) == WAIT_TIMEOUT) {
        CancelIoEx(printer, transfer);
    }

    if (!GetOverlappedResult(printer, transfer, &transferred, TRUE)) {
        error = GetLastError();
    }

    CloseHandle(transfer->hEvent);
    SetLastError(error);

    bool timed_out = error == ERROR_OPERATION_ABORTED || error == ERROR_SEM_TIMEOUT;

    return error == ERROR_SUCCESS || timed_out ? (int)transferred : -1;
}

/* Tells whether ReadFile or WriteFile got going; cleans up if it did not. */
static bool transfer_started(BOOL finished_at_once, OVERLAPPED *transfer)
{
    DWORD error = GetLastError();

    if (finished_at_once || error == ERROR_IO_PENDING) {
        return true;
    }

    CloseHandle(transfer->hEvent);
    SetLastError(error);

    return false;
}

int usb_read(HANDLE printer, void *buffer, DWORD size, DWORD timeout_ms)
{
    OVERLAPPED transfer = {.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL)};

    if (!transfer_started(ReadFile(printer, buffer, size, NULL, &transfer), &transfer)) {
        return -1;
    }

    return finish_transfer(printer, &transfer, timeout_ms);
}

static int write_once(HANDLE printer, const void *data, DWORD size)
{
    OVERLAPPED transfer = {.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL)};

    if (!transfer_started(WriteFile(printer, data, size, NULL, &transfer), &transfer)) {
        return -1;
    }

    return finish_transfer(printer, &transfer, INFINITE);
}

bool usb_write(HANDLE printer, const void *data, DWORD size)
{
    const uint8_t *remaining = data;

    while (size > 0) {
        int written = write_once(printer, remaining, size);

        if (written < 0) {
            return false;
        }

        if (written == 0) {
            Sleep(RETRY_DELAY_MS);
        }

        remaining += written;
        size -= (DWORD)written;
    }

    return true;
}

bool usb_send(const void *data, DWORD size)
{
    HANDLE printer = usb_open_printer();

    if (printer == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool sent = usb_write(printer, data, size);
    CloseHandle(printer);

    return sent;
}

/* Copies an open file to an open printer. */
static bool copy_to_printer(FILE *file, HANDLE printer)
{
    static char chunk[FILE_CHUNK_SIZE];
    size_t size;

    while ((size = fread(chunk, 1, sizeof(chunk), file)) > 0) {
        if (!usb_write(printer, chunk, (DWORD)size)) {
            log_message("USB write failed (error %lu)", GetLastError());
            return false;
        }
    }

    return true;
}

bool usb_send_file(const char *path)
{
    FILE *file = fopen(path, "rb");

    if (!file) {
        log_message("cannot open job %s", path);
        return false;
    }

    HANDLE printer = usb_open_printer();
    bool sent = false;

    if (printer == INVALID_HANDLE_VALUE) {
        log_message("cannot open printer (error %lu)", GetLastError());
    } else {
        sent = copy_to_printer(file, printer);
        CloseHandle(printer);
    }

    fclose(file);

    return sent;
}
