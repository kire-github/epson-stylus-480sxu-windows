#include "usb.h"

#include <sddl.h>
#include <setupapi.h>
#include <winioctl.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "log.h"

#define EPSON_VENDOR_ID "vid_04b8"
#define DEVICE_PATH_SIZE 1024
#define FILE_CHUNK_SIZE 16384
#define RETRY_DELAY_MS 200
#define PATIENCE_MS 30000
#define SEND_TIMEOUT_MS 20000
#define RESET_DELAY_MS 1000

/* Held by whoever uses the printer: the service for a page, or the maintenance menu for a command. */
#define PRINTER_MUTEX "Global\\Epson480Printer"

/* Exists for as long as the printer accepts no data in the middle of a page. */
#define STUCK_MUTEX "Global\\Epson480Stuck"

/* Access for everyone, because the service and the user have different accounts. */
#define ACCESS_FOR_EVERYONE "D:(A;;GA;;;WD)"

/* IOCTL_USBPRINT_SOFT_RESET, which the MinGW headers lack. */
#define USB_PRINTER_SOFT_RESET CTL_CODE(FILE_DEVICE_UNKNOWN, 16, METHOD_BUFFERED, FILE_ANY_ACCESS)

/* GUID_DEVINTERFACE_USBPRINT, which the MinGW headers lack. */
static const GUID USB_PRINTER_INTERFACE = {
    0x28d78fad, 0x5a12, 0x11d1, {0xae, 0x5b, 0x00, 0x00, 0xf8, 0x03, 0xa8, 0xc2}};

static HANDLE printer_mutex;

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

static int write_once(HANDLE printer, const void *data, DWORD size, DWORD timeout_ms)
{
    OVERLAPPED transfer = {.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL)};

    if (!transfer_started(WriteFile(printer, data, size, NULL, &transfer), &transfer)) {
        return -1;
    }

    return finish_transfer(printer, &transfer, timeout_ms);
}

/* What a cancelled transfer claims to have sent is not reliable, so reaching the time limit is always a failure. */
bool usb_write(HANDLE printer, const void *data, DWORD size, DWORD timeout_ms)
{
    const uint8_t *remaining = data;
    ULONGLONG end = GetTickCount64() + timeout_ms;

    while (size > 0) {
        ULONGLONG now = GetTickCount64();
        int written = now < end ? write_once(printer, remaining, size, (DWORD)(end - now)) : 0;

        if (written < 0) {
            return false;
        }

        if (GetTickCount64() >= end) {
            SetLastError(ERROR_TIMEOUT);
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

void usb_soft_reset(HANDLE printer)
{
    OVERLAPPED request = {.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL)};
    BOOL finished = DeviceIoControl(printer, USB_PRINTER_SOFT_RESET, NULL, 0, NULL, 0, NULL, &request);

    if (transfer_started(finished, &request)) {
        finish_transfer(printer, &request, RESET_DELAY_MS);
    }

    log_message("soft reset (error %lu)", GetLastError());
    Sleep(RESET_DELAY_MS);
}

bool usb_send(const void *data, DWORD size)
{
    HANDLE printer = usb_open_printer();

    if (printer == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool sent = usb_write(printer, data, size, SEND_TIMEOUT_MS);

    if (!sent) {
        log_message("USB write failed (error %lu), trying again", GetLastError());
        usb_soft_reset(printer);
        sent = usb_write(printer, data, size, SEND_TIMEOUT_MS);
    }

    CloseHandle(printer);

    return sent;
}

/* Creates a mutex that the service and the user can both see, although they have different accounts. */
static HANDLE create_shared_mutex(const char *name)
{
    SECURITY_ATTRIBUTES attributes = {.nLength = sizeof(attributes)};

    ConvertStringSecurityDescriptorToSecurityDescriptorA(ACCESS_FOR_EVERYONE, SDDL_REVISION_1,
                                                         &attributes.lpSecurityDescriptor, NULL);
    HANDLE mutex = CreateMutexA(&attributes, FALSE, name);
    LocalFree(attributes.lpSecurityDescriptor);

    return mutex;
}

/*
 * Writes without a time limit, because a printer without paper or ink accepts nothing until that is solved.
 * The transfer is never cancelled and repeated: that could lose or repeat a piece of the page.
 */
static bool write_patiently(HANDLE printer, const char *data, DWORD size)
{
    while (size > 0) {
        OVERLAPPED transfer = {.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL)};
        HANDLE stuck = NULL;

        if (!transfer_started(WriteFile(printer, data, size, NULL, &transfer), &transfer)) {
            return false;
        }

        if (WaitForSingleObject(transfer.hEvent, PATIENCE_MS) == WAIT_TIMEOUT) {
            log_message("the printer accepts no data (empty cartridge, no paper?), waiting");
            stuck = create_shared_mutex(STUCK_MUTEX);
        }

        int written = finish_transfer(printer, &transfer, INFINITE);

        if (stuck) {
            CloseHandle(stuck);
        }

        if (written < 0) {
            return false;
        }

        if (written == 0) {
            Sleep(RETRY_DELAY_MS);
        }

        data += written;
        size -= (DWORD)written;
    }

    return true;
}

/* Copies an open file to an open printer. */
static bool copy_to_printer(FILE *file, HANDLE printer)
{
    static char chunk[FILE_CHUNK_SIZE];
    size_t size;

    while ((size = fread(chunk, 1, sizeof(chunk), file)) > 0) {
        if (!write_patiently(printer, chunk, (DWORD)size)) {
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

    if (!usb_take_turn(0)) {
        log_message("waiting for the maintenance menu");
        usb_take_turn(INFINITE);
    }

    HANDLE printer = usb_open_printer();
    bool sent = false;

    if (printer == INVALID_HANDLE_VALUE) {
        log_message("cannot open printer (error %lu)", GetLastError());
    } else {
        sent = copy_to_printer(file, printer);
        CloseHandle(printer);
    }

    usb_end_turn();
    fclose(file);

    return sent;
}

/* A turn also starts when the previous owner crashed, which Windows reports as an abandoned mutex. */
bool usb_take_turn(DWORD timeout_ms)
{
    if (!printer_mutex) {
        printer_mutex = create_shared_mutex(PRINTER_MUTEX);
    }

    DWORD result = WaitForSingleObject(printer_mutex, timeout_ms);

    return result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
}

void usb_end_turn(void)
{
    ReleaseMutex(printer_mutex);
}

bool usb_is_stuck(void)
{
    HANDLE stuck = OpenMutexA(SYNCHRONIZE, FALSE, STUCK_MUTEX);

    if (stuck) {
        CloseHandle(stuck);
    }

    return stuck != NULL;
}
