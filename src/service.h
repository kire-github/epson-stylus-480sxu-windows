/* The background service that takes print jobs from Windows. */
#ifndef SERVICE_H
#define SERVICE_H

#include "render.h"

/* Accepts jobs on 127.0.0.1, converts them and sends them to the printer. Never returns. */
void service_run(const char *program_folder, const print_settings_t *settings);

#endif
