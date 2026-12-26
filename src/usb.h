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

/* Writes everything, or gives up after the timeout. */
bool usb_write(HANDLE printer, const void *data, DWORD size, DWORD timeout_ms);

/* Makes the printer forget all data it has not processed yet. Rescues a printer that accepts nothing anymore. */
void usb_soft_reset(HANDLE printer);

/* Opens the printer, writes one short block of data and closes it again. */
bool usb_send(const void *data, DWORD size);

/* Sends a whole file, however long that takes: a printer without paper stops accepting data. */
bool usb_send_file(const char *path);

/* Waits until no other process uses the printer. Returns false if that takes too long. */
bool usb_take_turn(DWORD timeout_ms);

/* Lets other processes use the printer again. Must be called by the same thread. */
void usb_end_turn(void);

/* Tells whether a page is waiting because the printer accepts no data. */
bool usb_is_stuck(void);

#endif
