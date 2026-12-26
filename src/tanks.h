/* The picture of the ink levels: one frame per cartridge, with a tank for each ink. */
#ifndef TANKS_H
#define TANKS_H

#include <windows.h>

#include "layout.h"
#include "status.h"

/* The space that the picture takes up. */
#define TANKS_WIDTH 208
#define TANKS_HEIGHT 160

void tanks_draw(HDC canvas, int x, int y, const printer_status_t *status);

#endif
