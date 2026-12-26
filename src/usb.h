/* Direct access to the printer through Windows' own usbprint.sys. */
#ifndef USB_H
#define USB_H

#include <windows.h>

#include <stdbool.h>
#include <stddef.h>

/* Finds the first connected Epson USB printer and stores its device path. */
bool usb_find_printer(char *path, size_t path_size);

/* Opens the printer, or returns INVALID_HANDLE_VALUE. */
HANDLE usb_open_printer(void);

/* Reads what the printer has to say. Returns the byte count, 0 on timeout, or -1 on failure. */
int usb_read(HANDLE printer, void *buffer, DWORD size, DWORD timeout_ms);

/* Writes everything, however long that takes: a printer without paper stops accepting data. */
bool usb_write(HANDLE printer, const void *data, DWORD size);

/* Opens the printer, writes one block of data and closes it again. */
bool usb_send(const void *data, DWORD size);

/* Sends a whole file to the printer and logs what went wrong, if anything. */
bool usb_send_file(const char *path);

#endif
