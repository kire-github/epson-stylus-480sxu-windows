"""
Simulated USB Epson Stylus COLOR 480SXU for QEMU's usb-redir device. For testing only.

Usage: fake_printer.py PORT OUTPUT_FILE [FAULT]

FAULT makes the printer misbehave after its first two-way conversation:
  chatty    it keeps sending status messages until it is told to stop
  stuck     it accepts no more data until it gets a USB soft reset
  dead      it accepts no more data at all
or from the start:
  empty     the black cartridge is empty: it talks, but the first print data jams it until it is unplugged
  bothempty both cartridges are empty: it fills ink only after both were exchanged

Print data is appended to OUTPUT_FILE; the two-way (IEEE 1284.4, "D4") conversation is shown on stdout.
"""

import socket
import struct
import sys
import time
from enum import IntEnum, StrEnum
from pathlib import Path

DEVICE_ID = b"MFG:EPSON;CMD:ESCPL2,BDC,D4;MDL:Stylus COLOR 480SXU;CLS:PRINTER;DES:EPSON Stylus COLOR 480SXU;"
VENDOR_ID = 0x04B8
PRODUCT_ID = 0x0005
MAX_PACKET_SIZE = 64
OUT_ENDPOINT = 0x01
IN_ENDPOINT = 0x82
DIRECTION_IN = 0x80
REQUEST_TYPE_MASK = 0x60
CLASS_REQUEST = 0x20

DEVICE_DESCRIPTOR = struct.pack("<BBHBBBBHHHBBBB", 18, 1, 0x0110, 0, 0, 0, 8, VENDOR_ID, PRODUCT_ID, 0x0100, 1, 2, 3, 1)
CONFIGURATION_DESCRIPTOR = (
    struct.pack("<BBHBBBBB", 9, 2, 32, 1, 1, 0, 0xC0, 1)
    + bytes([9, 4, 0, 0, 2, 7, 1, 2, 0])
    + struct.pack("<BBBBHB", 7, 5, OUT_ENDPOINT, 2, MAX_PACKET_SIZE, 0)
    + struct.pack("<BBBBHB", 7, 5, IN_ENDPOINT, 2, MAX_PACKET_SIZE, 0)
)
LANGUAGES_DESCRIPTOR = b"\x04\x03\x09\x04"
STRINGS = {1: "EPSON", 2: "USB Printer", 3: "W123480"}

D4_HEADER_SIZE = 6
D4_CHANNEL = 2


class D4Command(IntEnum):
    """Commands of the IEEE 1284.4 protocol."""

    INIT = 0
    OPEN_CHANNEL = 1
    CLOSE_CHANNEL = 2
    GIVE_CREDIT = 3
    REQUEST_CREDIT = 4
    EXIT = 8
    FIND_SERVICE = 9


class Redir(IntEnum):
    """Packet types of the usbredir protocol."""

    HELLO = 0
    DEVICE_CONNECT = 1
    INTERFACE_INFO = 4
    ENDPOINT_INFO = 5
    SET_CONFIGURATION = 6
    GET_CONFIGURATION = 7
    CONFIGURATION_STATUS = 8
    SET_ALT_SETTING = 9
    GET_ALT_SETTING = 10
    ALT_SETTING_STATUS = 11
    CANCEL_DATA = 21
    CONTROL = 100
    BULK = 101


class RedirStatus(IntEnum):
    """Outcome of a USB transfer."""

    SUCCESS = 0
    CANCELLED = 1
    STALL = 4


class Fault(StrEnum):
    """Ways to misbehave."""

    NONE = "none"
    CHATTY = "chatty"
    STUCK = "stuck"
    DEAD = "dead"
    EMPTY = "empty"
    BOTH_EMPTY = "bothempty"


class Printer:
    """What the real device does with the bytes: print them, or answer when they are D4 packets."""

    ENTER_PACKET_MODE = b"\0\0\0\x1b\x01@EJL 1284.4\n@EJL\n"
    MODE_SWITCH = b"\x01@EJL"
    LEAVE_MARK = b"@EJL     "
    STOP_STATUS = b"ST\2\0\0\0"
    STATUS_INTERVAL = 0.05
    SMALL_WRITE = 1024
    FILL_INK = 0x80
    GO_HOME = 0xFF
    BOTH_CARTRIDGES = {3, 4}

    def __init__(self, output_file: Path, fault: Fault) -> None:
        """Start in normal mode. A reply is held until the host gives credit, then waits to be read."""
        self.output = output_file.open("ab", buffering=0)
        self.in_packet_mode = False
        self.received = b""
        self.reply = b""
        self.held_reply = b""
        self.credit = 0
        self.is_moving = False
        self.is_home = True
        self.is_busy = False
        self.exchanged: set[int] = set()
        self.filled: set[int] = set()
        self.fault = fault
        self.accepts_data = True
        self.is_chatting = False

    def accepts(self, data: bytes) -> bool:
        """Tell whether there is room for the data. Without ink a page never fits, and blocks all that follows."""
        is_page = not self.in_packet_mode and len(data) > self.SMALL_WRITE

        if is_page and self.lacks_ink():
            self.accepts_data = False

        return self.accepts_data

    def lacks_ink(self) -> bool:
        """Tell whether a cartridge is empty."""
        return self.fault in {Fault.EMPTY, Fault.BOTH_EMPTY}

    def write(self, data: bytes) -> None:
        """Accept data from the host."""
        if self.STOP_STATUS in data:
            self.is_chatting = False

        if data.startswith(self.ENTER_PACKET_MODE):
            self.in_packet_mode = True

        if not self.in_packet_mode:
            self.output.write(data)
            self.jam_without_ink(data)
            return

        self.received += data

        while self.in_packet_mode and (packet := self.take_packet()):
            self.handle_packet(packet)

    def jam_without_ink(self, print_data: bytes) -> None:
        """Without ink, even a short piece of print data stays in the way. Not even a reset helps."""
        if print_data and self.lacks_ink():
            print("JAMMED by print data", flush=True)
            self.accepts_data = False

    def take_packet(self) -> bytes:
        """Remove one complete packet from the received data, or return nothing."""
        if len(self.received) < D4_HEADER_SIZE:
            return b""

        (length,) = struct.unpack_from(">H", self.received, 2)

        if not D4_HEADER_SIZE <= length <= len(self.received):
            return b""

        packet, self.received = self.received[:length], self.received[length:]

        return packet

    def handle_packet(self, packet: bytes) -> None:
        """Act on a mode switch, a protocol command or a printer command."""
        if packet[4:9] == self.MODE_SWITCH:
            self.switch_mode(packet)
        elif packet[0] == 0:
            self.answer_protocol(D4Command(packet[6]), packet[7:9])
        else:
            self.answer_printer_command(packet[6:8], packet[10])

    def switch_mode(self, packet: bytes) -> None:
        """Confirm entering packet mode, or leave it and print what follows."""
        if self.LEAVE_MARK not in packet:
            self.reply += b"\0\0\0\x08\x01\0\xc5\0"
            return

        print("D4 leave", flush=True)
        self.in_packet_mode = False
        self.output.write(self.received)
        self.is_chatting = self.fault == Fault.CHATTY and self.STOP_STATUS not in self.received
        self.accepts_data = self.fault not in {Fault.STUCK, Fault.DEAD}
        self.jam_without_ink(self.received)
        self.received = b""

    def reset(self) -> None:
        """Forget everything that is not processed yet."""
        print("soft reset", flush=True)
        self.in_packet_mode = False
        self.received = self.reply = self.held_reply = b""

        if self.fault == Fault.STUCK:
            self.fault = Fault.NONE
            self.accepts_data = True

    def chat(self) -> None:
        """Send a status message that nobody asked for."""
        if self.is_chatting and not self.reply:
            time.sleep(self.STATUS_INTERVAL)
            self.reply = self.status()

    def answer_protocol(self, command: D4Command, channels: bytes) -> None:
        """Answer a protocol command, which always succeeds."""
        contents = {
            D4Command.INIT: b"\x10",
            D4Command.FIND_SERVICE: bytes([D4_CHANNEL]) + b"EPSON-CTRL",
            D4Command.OPEN_CHANNEL: channels + b"\x02\0\x02\0\0\0",
            D4Command.CLOSE_CHANNEL: channels,
            D4Command.REQUEST_CREDIT: channels + b"\0\x01",
            D4Command.GIVE_CREDIT: channels,
            D4Command.EXIT: b"",
        }[command]
        self.reply += struct.pack(">BBHBBBB", 0, 0, 8 + len(contents), 1, 0, command | 0x80, 0) + contents

        if command == D4Command.OPEN_CHANNEL:
            self.credit = 0
            self.held_reply = b""

        if command == D4Command.GIVE_CREDIT:
            self.credit += 1
            self.release_reply()

    def release_reply(self) -> None:
        """Send the held reply if the host allows it."""
        if self.held_reply and self.credit:
            self.credit -= 1
            self.reply += self.held_reply
            self.held_reply = b""

    def answer_printer_command(self, name: bytes, argument: int) -> None:
        """Prepare the answer to a two-letter command, to be sent once there is credit."""
        print("D4 command", name.decode(), hex(argument), flush=True)

        if name == b"xi" and argument != self.FILL_INK:
            self.is_moving = self.is_busy = True
            self.is_home = argument == self.GO_HOME
            self.exchanged.add(argument)
        elif name == b"xi":
            self.is_home = self.is_busy = True
            self.filled |= self.exchanged
            self.fault = Fault.NONE if self.fault == Fault.EMPTY or self.filled == self.BOTH_CARTRIDGES else self.fault
        elif name == b"ei":
            self.exchanged.clear()

        if name == b"st":
            text = self.status()
        elif name == b"cx":
            position = b"00" if self.is_home else b"01"
            text = b"cx:" + (b"FF" if self.is_moving else position) + b";\x0c"
            self.is_moving = False
        elif name == b"ei" and self.is_busy:
            text = b"ei:BUSY;\x0c"
            self.is_busy = False
        elif name == b"ei":
            text = b"ei:00OK;\x0c"
            print("ENDED with the holder", "at home" if self.is_home else "STILL AT THE FRONT", flush=True)
        else:
            text = name + b":%02XOK;\x0c" % argument

        self.held_reply = struct.pack(">BBHBB", D4_CHANNEL, D4_CHANNEL, D4_HEADER_SIZE + len(text), 0, 1) + text
        self.release_reply()

    def status(self) -> bytes:
        """Report 70, 55, 44 and 33 percent of ink in the new format, or an empty cartridge like the real printer."""
        if self.lacks_ink():
            levels = b"0000372C" if self.fault == Fault.BOTH_EMPTY else b"00372C21"
            return b"@BDC ST\r\nST:00;ER:05;IQ:" + levels + b";\x0c"

        state_field = bytes([0x01, 1, 4])
        ink_field = bytes([0x0F, 13, 3, 0, 0, 70, 3, 1, 55, 4, 2, 44, 5, 3, 33])
        fields = state_field + ink_field

        return b"@BDC ST2\r\n" + struct.pack("<H", len(fields)) + fields


class UsbDevice:
    """The USB side: speaks usbredir with QEMU and passes the data on to the printer."""

    BULK_HEADER = struct.Struct("<BBHI")
    CONTROL_HEADER = struct.Struct("<BBBBHHH")

    def __init__(self, connection: socket.socket, printer: Printer) -> None:
        """Prepare for a conversation with a freshly connected QEMU."""
        self.connection = connection
        self.printer = printer
        self.packet_header = struct.Struct("<III")
        self.pending_reads: list[int] = []
        self.pending_writes: list[tuple[int, bytes]] = []
        self.handlers = {
            Redir.HELLO: self.on_hello,
            Redir.SET_CONFIGURATION: self.on_set_configuration,
            Redir.GET_CONFIGURATION: self.on_get_configuration,
            Redir.SET_ALT_SETTING: self.on_set_alt_setting,
            Redir.GET_ALT_SETTING: self.on_get_alt_setting,
            Redir.CANCEL_DATA: self.on_cancel,
            Redir.CONTROL: self.on_control,
            Redir.BULK: self.on_bulk,
        }

    def run(self) -> None:
        """Greet QEMU, then answer its packets until it disconnects."""
        device_version, packet_sizes, long_ids = 1 << 1, 1 << 4, 1 << 5
        capabilities = device_version | packet_sizes | long_ids
        self.send(Redir.HELLO, b"fake480".ljust(64, b"\0") + struct.pack("<I", capabilities))

        while True:
            kind, size, packet_id = self.packet_header.unpack(self.receive(self.packet_header.size))
            body = self.receive(size)

            if kind in self.handlers:
                self.handlers[kind](body, packet_id)

            self.deliver_replies()

    def receive(self, size: int) -> bytes:
        """Read exactly this many bytes."""
        data = b""

        while len(data) < size:
            chunk = self.connection.recv(size - len(data))

            if not chunk:
                sys.exit("emulator closed the connection")

            data += chunk

        return data

    def send(self, kind: Redir, body: bytes, packet_id: int = 0) -> None:
        """Send one usbredir packet."""
        self.connection.sendall(self.packet_header.pack(kind, len(body), packet_id) + body)

    def send_bulk(self, endpoint: int, status: RedirStatus, packet_id: int, data: bytes = b"", size: int = 0) -> None:
        """Complete a bulk transfer."""
        self.send(Redir.BULK, self.BULK_HEADER.pack(endpoint, status, size or len(data), 0) + data, packet_id)

    def deliver_replies(self) -> None:
        """Hand the printer's replies to the reads that wait for them."""
        if self.pending_reads:
            self.printer.chat()

        while self.pending_reads and self.printer.reply:
            chunk = self.printer.reply[:MAX_PACKET_SIZE]
            self.printer.reply = self.printer.reply[MAX_PACKET_SIZE:]
            self.send_bulk(IN_ENDPOINT, RedirStatus.SUCCESS, self.pending_reads.pop(0), chunk)

    def on_hello(self, _body: bytes, _packet_id: int) -> None:
        """
        Plug the printer in. From here on packet IDs have 64 bits.

        Slots 0-15 of the tables are the OUT endpoints and 16-31 the IN endpoints.
        """
        self.packet_header = struct.Struct("<IIQ")
        control, bulk, unused = 0, 2, 255
        types = [unused] * 32
        types[0] = types[16] = control
        types[OUT_ENDPOINT] = types[16 + (IN_ENDPOINT & 0x0F)] = bulk
        sizes = [0 if kind == unused else MAX_PACKET_SIZE for kind in types]
        self.send(Redir.ENDPOINT_INFO, bytes(types) + bytes(64) + struct.pack("<32H", *sizes))

        interface = b"".join(bytes([value]).ljust(32, b"\0") for value in (0, 7, 1, 2))
        self.send(Redir.INTERFACE_INFO, struct.pack("<I", 1) + interface)

        full_speed = 1
        self.send(Redir.DEVICE_CONNECT, struct.pack("<BBBBHHH", full_speed, 0, 0, 0, VENDOR_ID, PRODUCT_ID, 0x0100))

    def on_set_configuration(self, body: bytes, packet_id: int) -> None:
        """Accept the configuration."""
        self.send(Redir.CONFIGURATION_STATUS, bytes([RedirStatus.SUCCESS, body[0]]), packet_id)

    def on_get_configuration(self, _body: bytes, packet_id: int) -> None:
        """Report the only configuration there is."""
        self.send(Redir.CONFIGURATION_STATUS, bytes([RedirStatus.SUCCESS, 1]), packet_id)

    def on_set_alt_setting(self, body: bytes, packet_id: int) -> None:
        """Accept the alternate setting."""
        self.send(Redir.ALT_SETTING_STATUS, bytes([RedirStatus.SUCCESS, body[0], body[1]]), packet_id)

    def on_get_alt_setting(self, body: bytes, packet_id: int) -> None:
        """Report the only alternate setting there is."""
        self.send(Redir.ALT_SETTING_STATUS, bytes([RedirStatus.SUCCESS, body[0], 0]), packet_id)

    def on_cancel(self, _body: bytes, packet_id: int) -> None:
        """Drop a transfer that QEMU no longer waits for."""
        if packet_id in self.pending_reads:
            self.pending_reads.remove(packet_id)
            self.send_bulk(IN_ENDPOINT, RedirStatus.CANCELLED, packet_id)

        for write in self.pending_writes:
            if write[0] == packet_id:
                self.pending_writes.remove(write)
                self.send_bulk(OUT_ENDPOINT, RedirStatus.CANCELLED, packet_id)
                break

    def on_bulk(self, body: bytes, packet_id: int) -> None:
        """Pass print data on, or remember that the host wants to read."""
        endpoint, _status, _size, _stream = self.BULK_HEADER.unpack_from(body)

        if endpoint & DIRECTION_IN:
            self.pending_reads.append(packet_id)
            return

        self.pending_writes.append((packet_id, body[self.BULK_HEADER.size :]))
        self.accept_writes()

    def accept_writes(self) -> None:
        """Pass print data on for as long as the printer accepts it."""
        while self.pending_writes and self.printer.accepts(self.pending_writes[0][1]):
            packet_id, data = self.pending_writes.pop(0)
            self.printer.write(data)
            self.send_bulk(OUT_ENDPOINT, RedirStatus.SUCCESS, packet_id, size=len(data))

    def on_control(self, body: bytes, packet_id: int) -> None:
        """Answer a control request."""
        endpoint, request, request_type, _status, value, index, length = self.CONTROL_HEADER.unpack_from(body)
        soft_reset = 2
        status = RedirStatus.SUCCESS
        data = b""

        is_class_request = request_type & (DIRECTION_IN | REQUEST_TYPE_MASK) == CLASS_REQUEST

        if is_class_request and request == soft_reset:
            self.printer.reset()
            self.accept_writes()

        size = len(body) - self.CONTROL_HEADER.size

        if request_type & DIRECTION_IN:
            answer = self.answer_control(request_type, request, value)

            if answer is None:
                status = RedirStatus.STALL
            else:
                data = answer[:length]

            size = len(data)

        header = self.CONTROL_HEADER.pack(endpoint, request, request_type, status, value, index, size)
        self.send(Redir.CONTROL, header + data, packet_id)

    def answer_control(self, request_type: int, request: int, value: int) -> bytes | None:
        """Look up the answer to a control request, or None if the device does not know it."""
        standard, printer_class = 0x80, 0xA1
        get_status, get_descriptor = 0, 6
        get_device_id, get_port_status = 0, 1
        self_powered, selected_without_error = b"\1\0", b"\x18"

        if (request_type, request) == (standard, get_descriptor):
            return self.descriptor(kind=value >> 8, index=value & 0xFF)

        return {
            (standard, get_status): self_powered,
            (printer_class, get_device_id): struct.pack(">H", len(DEVICE_ID) + 2) + DEVICE_ID,
            (printer_class, get_port_status): selected_without_error,
        }.get((request_type, request))

    @staticmethod
    def descriptor(kind: int, index: int) -> bytes | None:
        """Return a USB descriptor, or None if there is no such descriptor."""
        device, configuration, string = 1, 2, 3
        fixed = {
            (device, 0): DEVICE_DESCRIPTOR,
            (configuration, 0): CONFIGURATION_DESCRIPTOR,
            (string, 0): LANGUAGES_DESCRIPTOR,
        }

        if (kind, index) in fixed:
            return fixed[kind, index]

        if kind == string and index in STRINGS:
            text = STRINGS[index].encode("utf-16le")
            return bytes([len(text) + 2, string]) + text

        return None


def main() -> None:
    """Wait for QEMU to connect and act as its printer."""
    port, output_file = int(sys.argv[1]), Path(sys.argv[2])
    fault = Fault(sys.argv[3]) if sys.argv[3:] else Fault.NONE

    with socket.create_server(("127.0.0.1", port)) as server:
        connection, _address = server.accept()

    UsbDevice(connection, Printer(output_file, fault)).run()


if __name__ == "__main__":
    main()
