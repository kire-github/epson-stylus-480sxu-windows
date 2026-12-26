/* Messages for the log file, or for the console when no log file is open. */
#ifndef LOG_H
#define LOG_H

/* Opens the log file, starting afresh once it has grown large. Without access to it, nothing is logged. */
void log_open(const char *path);

/* Writes one line, formatted like printf. */
void log_message(const char *format, ...);

/*
 * The file for Ghostscript's own messages, or NULL when logging to the console.
 * It is separate, because cmd.exe cannot redirect into a log that is already open.
 */
const char *log_ghostscript_path(void);

#endif
