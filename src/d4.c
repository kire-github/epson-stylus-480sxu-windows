/* The packet exchange follows mtink by Jean-Jacques Sarton and escputil from Gutenprint. */
#include "d4.h"

#include <stdio.h>
#include <string.h>

#include "log.h"
#include "usb.h"

#define ENTER_PACKET_MODE "\0\0\0\033\001@EJL 1284.4\n@EJL\n@EJL\n"
#define CONTROL_SERVICE "EPSON-CTRL"
#define PROTOCOL_REVISION 0x10
#define REPLY_FLAG 0x80
#define MAX_COMMAND_PACKET 64
#define CHANNEL_ALREADY_OPEN 6
#define COMMAND_LENGTH 2
#define STATUS_MARK "@BDC ST"
#define STATUS_MARK_LENGTH 7

/* Turns off the status messages that the printer sends by itself once it has been asked for its status. */
#define STOP_STATUS_MESSAGES "\033@\033@\033(R\010\0\0REMOTE1ST\2\0\0\0\033\0\0\0"

/* Enough zeros to complete any message in which the printer got stuck. */
#define FILLER_SIZE 16384

#define OPEN_ATTEMPTS 3
#define CREDIT_RETRY_MS 250
#define IDLE_DELAY_MS 50
#define LOGGED_BYTES 128

#define OPEN_DEADLINE_MS 40000
#define ASK_DEADLINE_MS 15000
#define CLOSE_DEADLINE_MS 8000
#define WRITE_TIMEOUT_MS 4000
#define ENTER_TIMEOUT_MS 2000
#define REPLY_TIMEOUT_MS 4000
#define READ_TIMEOUT_MS 500
#define DISCARD_TIMEOUT_MS 1500
#define QUIET_TIME_MS 200

/* Packet layout: two channel numbers, a big-endian length, credit, control; then the contents. */
enum {
    HEADER_SIZE = 6,
    COMMAND_OFFSET = 6,
    ARGUMENTS_OFFSET = 7,
    RESULT_OFFSET = 7,
    REPLY_HEADER_SIZE = 8,
    CHANNEL_OFFSET = 8,
    GRANTED_CREDIT_OFFSET = 10,
    CREDIT_REPLY_SIZE = 12,
};

typedef enum {
    COMMAND_INIT = 0,
    COMMAND_OPEN_CHANNEL = 1,
    COMMAND_CLOSE_CHANNEL = 2,
    COMMAND_GIVE_CREDIT = 3,
    COMMAND_REQUEST_CREDIT = 4,
    COMMAND_EXIT = 8,
    COMMAND_FIND_SERVICE = 9,
} d4_command_t;

static void set_deadline(d4_t *d4, DWORD timeout_ms)
{
    d4->deadline = GetTickCount64() + timeout_ms;
}

/* Shortens a timeout so that it ends at the deadline. */
static DWORD limit_timeout(const d4_t *d4, DWORD timeout_ms)
{
    ULONGLONG now = GetTickCount64();

    if (now >= d4->deadline) {
        return 0;
    }

    return (DWORD)min(timeout_ms, d4->deadline - now);
}

static void log_bytes(const char *title, const uint8_t *data, int size)
{
    char text[3 * LOGGED_BYTES + 1] = "";

    for (int i = 0; i < size && i < LOGGED_BYTES; i++) {
        snprintf(text + 3 * i, sizeof(text) - 3 * i, "%02x ", data[i]);
    }

    log_message("%s %d: %s", title, size, text);
}

static bool write_bytes(d4_t *d4, const void *data, int size)
{
    bool written = usb_write(d4->printer, data, size, limit_timeout(d4, WRITE_TIMEOUT_MS));

    log_bytes(written ? "sent" : "NOT sent", data, size);

    return written;
}

/*
 * Moves a complete packet out of the receive buffer. Returns its length, or 0 if there is none yet.
 * Anything that is not a packet is dropped, to start over with what comes next.
 */
static int take_packet(d4_t *d4, uint8_t *packet)
{
    if (d4->received_size < HEADER_SIZE) {
        return 0;
    }

    int length = d4->received[2] << 8 | d4->received[3];

    if (length < HEADER_SIZE || length > D4_MAX_PACKET) {
        d4->received_size = 0;
        return 0;
    }

    if (d4->received_size < length) {
        return 0;
    }

    memcpy(packet, d4->received, length);
    d4->received_size -= length;
    memmove(d4->received, d4->received + length, d4->received_size);

    return length;
}

/* Waits for the next packet. Returns its length, or 0 on timeout. */
static int receive_packet(d4_t *d4, uint8_t *packet, DWORD timeout_ms)
{
    ULONGLONG end = GetTickCount64() + limit_timeout(d4, timeout_ms);

    while (GetTickCount64() < end) {
        int length = take_packet(d4, packet);

        if (length > 0) {
            log_bytes("received", packet, length);
            return length;
        }

        int size =
            usb_read(d4->printer, d4->received + d4->received_size, D4_MAX_PACKET - d4->received_size, READ_TIMEOUT_MS);

        if (size < 0) {
            return 0;
        }

        if (size == 0) {
            Sleep(IDLE_DELAY_MS);
        }

        d4->received_size += size;
    }

    log_message("no answer");

    return 0;
}

static bool is_reply_to(d4_command_t command, const uint8_t *packet, int length)
{
    return length >= REPLY_HEADER_SIZE && packet[0] == 0 && packet[1] == 0 &&
           packet[COMMAND_OFFSET] == (command | REPLY_FLAG);
}

/* Sends a protocol command. Returns the length of its reply, or 0 if there is none. */
static int exchange_command(d4_t *d4, d4_command_t command, const void *arguments, int arguments_size, uint8_t *reply)
{
    int size = ARGUMENTS_OFFSET + arguments_size;
    uint8_t packet[MAX_COMMAND_PACKET] = {0, 0, 0, (uint8_t)size, 1, 0, (uint8_t)command};
    int length;

    memcpy(packet + ARGUMENTS_OFFSET, arguments, arguments_size);

    if (!write_bytes(d4, packet, size)) {
        return 0;
    }

    while ((length = receive_packet(d4, reply, REPLY_TIMEOUT_MS)) > 0) {
        if (is_reply_to(command, reply, length)) {
            return length;
        }
    }

    return 0;
}

/* Like exchange_command, but also returns 0 if the printer refused. */
static int run_command(d4_t *d4, d4_command_t command, const void *arguments, int arguments_size, uint8_t *reply)
{
    int length = exchange_command(d4, command, arguments, arguments_size, reply);

    return length > 0 && reply[RESULT_OFFSET] == 0 ? length : 0;
}

/* Reads until the printer is quiet, but not forever: it may keep sending status messages. */
static void discard_old_replies(d4_t *d4)
{
    uint8_t discarded[D4_MAX_PACKET];
    ULONGLONG end = GetTickCount64() + limit_timeout(d4, DISCARD_TIMEOUT_MS);
    int size;

    do {
        size = usb_read(d4->printer, discarded, sizeof(discarded), QUIET_TIME_MS);

        if (size > 0) {
            log_bytes("discarded", discarded, size);
        }
    } while (size > 0 && GetTickCount64() < end);

    d4->received_size = 0;
}

static bool close_channel(d4_t *d4)
{
    const uint8_t arguments[] = {d4->channel, d4->channel, 0};
    uint8_t reply[D4_MAX_PACKET];

    return run_command(d4, COMMAND_CLOSE_CHANNEL, arguments, sizeof(arguments), reply) > 0;
}

/*
 * Asks for packets of 0x0200 = 512 bytes in both directions, and no credit yet.
 * A channel that an earlier conversation left open is closed first.
 */
static bool open_channel(d4_t *d4)
{
    const uint8_t arguments[] = {d4->channel, d4->channel, 0x02, 0x00, 0x02, 0x00, 0, 0, 0, 0};
    uint8_t reply[D4_MAX_PACKET];

    int length = exchange_command(d4, COMMAND_OPEN_CHANNEL, arguments, sizeof(arguments), reply);

    if (length > 0 && reply[RESULT_OFFSET] == CHANNEL_ALREADY_OPEN) {
        close_channel(d4);
        length = exchange_command(d4, COMMAND_OPEN_CHANNEL, arguments, sizeof(arguments), reply);
    }

    return length > 0 && reply[RESULT_OFFSET] == 0;
}

/* Enters packet mode and opens the control channel. */
static bool start_conversation(d4_t *d4)
{
    const uint8_t revision = PROTOCOL_REVISION;
    uint8_t reply[D4_MAX_PACKET];

    discard_old_replies(d4);

    if (!write_bytes(d4, ENTER_PACKET_MODE, sizeof(ENTER_PACKET_MODE) - 1)) {
        return false;
    }

    receive_packet(d4, reply, ENTER_TIMEOUT_MS);

    if (!run_command(d4, COMMAND_INIT, &revision, sizeof(revision), reply)) {
        return false;
    }

    if (run_command(d4, COMMAND_FIND_SERVICE, CONTROL_SERVICE, sizeof(CONTROL_SERVICE) - 1, reply) <= CHANNEL_OFFSET) {
        return false;
    }

    d4->channel = reply[CHANNEL_OFFSET];

    return open_channel(d4);
}

static void leave_packet_mode(d4_t *d4, bool stops_status)
{
    static const char LEAVE[] = D4_LEAVE_PACKET_MODE STOP_STATUS_MESSAGES;
    int size = stops_status ? sizeof(LEAVE) - 1 : sizeof(D4_LEAVE_PACKET_MODE) - 1;

    write_bytes(d4, LEAVE, size);
    discard_old_replies(d4);
}

/* Gets the printer out of a half-finished message. The reset comes only when it accepts nothing at all. */
static void recover(d4_t *d4)
{
    static const uint8_t FILLER[FILLER_SIZE];

    if (!write_bytes(d4, FILLER, sizeof(FILLER))) {
        usb_soft_reset(d4->printer);
    }

    leave_packet_mode(d4, true);
}

bool d4_open(d4_t *d4)
{
    memset(d4, 0, sizeof(*d4));
    d4->printer = usb_open_printer();

    if (d4->printer == INVALID_HANDLE_VALUE) {
        return false;
    }

    set_deadline(d4, OPEN_DEADLINE_MS);

    for (int attempt = 0; attempt < OPEN_ATTEMPTS; attempt++) {
        log_message("opening conversation, attempt %d", attempt + 1);

        if (start_conversation(d4)) {
            return true;
        }

        /* The first time gently, because the rest is print data, which jams a printer with an empty cartridge. */
        if (attempt == 0) {
            leave_packet_mode(d4, false);
        } else {
            recover(d4);
        }
    }

    CloseHandle(d4->printer);

    return false;
}

void d4_close(d4_t *d4, bool is_ready)
{
    uint8_t reply[D4_MAX_PACKET];

    set_deadline(d4, CLOSE_DEADLINE_MS);

    if (close_channel(d4)) {
        run_command(d4, COMMAND_EXIT, "", 0, reply);
    }

    leave_packet_mode(d4, is_ready);
    CloseHandle(d4->printer);
}

/* Asks permission to send one packet. A busy printer grants it only after a few moments. */
static bool obtain_credit(d4_t *d4)
{
    const uint8_t request[] = {d4->channel, d4->channel, 0x00, 0x80, 0xff, 0xff};
    uint8_t reply[D4_MAX_PACKET];

    while (limit_timeout(d4, 1) > 0) {
        int length = exchange_command(d4, COMMAND_REQUEST_CREDIT, request, sizeof(request), reply);

        if (length == 0) {
            return false;
        }

        if (length >= CREDIT_REPLY_SIZE && reply[RESULT_OFFSET] == 0 &&
            (reply[GRANTED_CREDIT_OFFSET] || reply[GRANTED_CREDIT_OFFSET + 1])) {
            return true;
        }

        Sleep(CREDIT_RETRY_MS);
    }

    return false;
}

static bool give_credit(d4_t *d4)
{
    const uint8_t one_credit[] = {d4->channel, d4->channel, 0, 1};
    uint8_t reply[D4_MAX_PACKET];

    return run_command(d4, COMMAND_GIVE_CREDIT, one_credit, sizeof(one_credit), reply) > 0;
}

/* An answer starts with the letters of the command, except for the binary status format. */
static bool is_answer_to(const char *command, const uint8_t *answer, int length)
{
    if (length >= COMMAND_LENGTH && !memcmp(answer, command, COMMAND_LENGTH)) {
        return true;
    }

    return !strcmp(command, D4_ASK_STATUS) && length >= STATUS_MARK_LENGTH &&
           !memcmp(answer, STATUS_MARK, STATUS_MARK_LENGTH);
}

/* Waits for the printer's next message. If none comes, it may have missed its permission to send one. */
static int receive_message(d4_t *d4, uint8_t *packet)
{
    int length = receive_packet(d4, packet, REPLY_TIMEOUT_MS);

    if (length == 0 && give_credit(d4)) {
        length = receive_packet(d4, packet, REPLY_TIMEOUT_MS);
    }

    return length;
}

/*
 * The printer gets its permission to answer before the question, or the answer may get lost.
 * A status message that it sends in between uses up that permission, so it needs another one.
 */
int d4_ask(d4_t *d4, const char *command, uint8_t argument, uint8_t reply[D4_REPLY_SIZE])
{
    const uint8_t packet[] = {d4->channel, d4->channel, 0, 11, 0, 1, command[0], command[1], 1, 0, argument};
    int length;

    set_deadline(d4, ASK_DEADLINE_MS);

    if (!obtain_credit(d4) || !give_credit(d4) || !write_bytes(d4, packet, sizeof(packet))) {
        return 0;
    }

    while ((length = receive_message(d4, reply)) > 0) {
        if (reply[0] != d4->channel) {
            continue;
        }

        length -= HEADER_SIZE;
        memmove(reply, reply + HEADER_SIZE, length);
        reply[length] = '\0';

        if (is_answer_to(command, reply, length)) {
            return length;
        }

        if (!give_credit(d4)) {
            return 0;
        }
    }

    return 0;
}
