/* The packet exchange follows mtink by Jean-Jacques Sarton. */
#include "d4.h"

#include <string.h>

#include "usb.h"

#define ENTER_PACKET_MODE "\0\0\0\033\001@EJL 1284.4\n@EJL\n@EJL\n"
#define CONTROL_SERVICE "EPSON-CTRL"
#define PROTOCOL_REVISION 0x10
#define REPLY_FLAG 0x80
#define MAX_COMMAND_PACKET 64

#define OPEN_ATTEMPTS 3
#define CREDIT_ATTEMPTS 11
#define CREDIT_RETRY_MS 250
#define ENTER_TIMEOUT_MS 3000
#define REPLY_TIMEOUT_MS 5000
#define READ_TIMEOUT_MS 1000
#define FLUSH_TIMEOUT_MS 200
#define IDLE_DELAY_MS 50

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
    ULONGLONG deadline = GetTickCount64() + timeout_ms;

    for (;;) {
        int length = take_packet(d4, packet);

        if (length > 0) {
            return length;
        }

        if (GetTickCount64() >= deadline) {
            return 0;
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
}

static bool is_reply_to(d4_command_t command, const uint8_t *packet, int length)
{
    return length >= REPLY_HEADER_SIZE && packet[0] == 0 && packet[1] == 0 &&
           packet[COMMAND_OFFSET] == (command | REPLY_FLAG);
}

/* Sends a protocol command. Returns the length of its reply, or 0 if the printer refused or kept silent. */
static int run_command(d4_t *d4, d4_command_t command, const void *arguments, int arguments_size, uint8_t *reply)
{
    int size = ARGUMENTS_OFFSET + arguments_size;
    uint8_t packet[MAX_COMMAND_PACKET] = {0, 0, 0, (uint8_t)size, 1, 0, (uint8_t)command};
    int length;

    memcpy(packet + ARGUMENTS_OFFSET, arguments, arguments_size);

    if (!usb_write(d4->printer, packet, size)) {
        return 0;
    }

    while ((length = receive_packet(d4, reply, REPLY_TIMEOUT_MS)) > 0) {
        if (is_reply_to(command, reply, length)) {
            return reply[RESULT_OFFSET] == 0 ? length : 0;
        }
    }

    return 0;
}

static void discard_old_replies(d4_t *d4)
{
    uint8_t discarded[D4_MAX_PACKET];

    while (usb_read(d4->printer, discarded, sizeof(discarded), FLUSH_TIMEOUT_MS) > 0) {
    }

    d4->received_size = 0;
}

/* Asks for packets of 0x0200 = 512 bytes in both directions, and no credit yet. */
static bool open_channel(d4_t *d4)
{
    const uint8_t arguments[] = {d4->channel, d4->channel, 0x02, 0x00, 0x02, 0x00, 0, 0, 0, 0};
    uint8_t reply[D4_MAX_PACKET];

    return run_command(d4, COMMAND_OPEN_CHANNEL, arguments, sizeof(arguments), reply) > 0;
}

/* Enters packet mode and opens the control channel. */
static bool start_conversation(d4_t *d4)
{
    const uint8_t revision = PROTOCOL_REVISION;
    uint8_t reply[D4_MAX_PACKET];

    discard_old_replies(d4);

    if (!usb_write(d4->printer, ENTER_PACKET_MODE, sizeof(ENTER_PACKET_MODE) - 1)) {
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

bool d4_open(d4_t *d4)
{
    memset(d4, 0, sizeof(*d4));
    d4->printer = usb_open_printer();

    if (d4->printer == INVALID_HANDLE_VALUE) {
        return false;
    }

    for (int attempt = 0; attempt < OPEN_ATTEMPTS; attempt++) {
        if (start_conversation(d4)) {
            return true;
        }
    }

    CloseHandle(d4->printer);

    return false;
}

void d4_close(d4_t *d4)
{
    const uint8_t channel[] = {d4->channel, d4->channel, 0};
    uint8_t reply[D4_MAX_PACKET];

    run_command(d4, COMMAND_CLOSE_CHANNEL, channel, sizeof(channel), reply);
    run_command(d4, COMMAND_EXIT, "", 0, reply);
    usb_write(d4->printer, D4_LEAVE_PACKET_MODE, sizeof(D4_LEAVE_PACKET_MODE) - 1);
    CloseHandle(d4->printer);
}

/* Asks permission to send one packet; the printer may need a few moments. */
static bool obtain_credit(d4_t *d4)
{
    const uint8_t request[] = {d4->channel, d4->channel, 0x00, 0x80, 0xff, 0xff};
    uint8_t reply[D4_MAX_PACKET];

    for (int attempt = 0; attempt < CREDIT_ATTEMPTS; attempt++) {
        int length = run_command(d4, COMMAND_REQUEST_CREDIT, request, sizeof(request), reply);

        if (length >= CREDIT_REPLY_SIZE && (reply[GRANTED_CREDIT_OFFSET] || reply[GRANTED_CREDIT_OFFSET + 1])) {
            return true;
        }

        Sleep(CREDIT_RETRY_MS);
    }

    return false;
}

int d4_ask(d4_t *d4, const char *command, uint8_t argument, uint8_t reply[D4_REPLY_SIZE])
{
    const uint8_t packet[] = {d4->channel, d4->channel, 0, 11, 0, 1, command[0], command[1], 1, 0, argument};
    const uint8_t one_credit[] = {d4->channel, d4->channel, 0, 1};
    int length;

    if (!obtain_credit(d4) || !usb_write(d4->printer, packet, sizeof(packet)) ||
        !run_command(d4, COMMAND_GIVE_CREDIT, one_credit, sizeof(one_credit), reply)) {
        return 0;
    }

    while ((length = receive_packet(d4, reply, REPLY_TIMEOUT_MS)) > 0) {
        if (reply[0] == d4->channel) {
            length -= HEADER_SIZE;
            memmove(reply, reply + HEADER_SIZE, length);
            reply[length] = '\0';

            return length;
        }
    }

    return 0;
}
