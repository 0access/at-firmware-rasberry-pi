#!/usr/bin/env python3
"""Play the Ethernet chip of a Raspberry Pi 3B or 3B+ for QEMU: usb-lan.py <lan9514|lan7515> <MAC address> <folder>

QEMU connects to <folder>/usb.sock (usb-redir: the USB side) and <folder>/net.sock (-netdev stream: the cable). The chip is
as strict as the real one, and starts in modes that the driver has to change. It prints what it did when QEMU stops.
"""
import os
import selectors
import socket
import struct
import sys
import time

BULK_IN, BULK_OUT, INTERRUPT = 0x81, 0x02, 0x83
PACKET = 512
OK, CANCELLED, STALL, BABBLE = 0, 1, 4, 6


class Phy:
    def __init__(self):
        self.started = None
        self.resetting = 0
        self.advertised = 0
        self.lost = True    # the link bit stays 0 until it is read

    def up(self):
        return self.started is not None and time.monotonic() - self.started > 1.5

    def read(self, reg):
        if reg == 0:
            self.resetting = max(self.resetting - 1, 0)
            return 0x8000 if self.resetting else 0x1000
        if reg == 1:
            link, self.lost = self.up() and not self.lost, False
            return 0x7809 | (0x20 if self.up() else 0) | (4 if link else 0)
        return {4: self.advertised, 5: 0xC5E1 if self.up() else 0}.get(reg, 0)

    def write(self, reg, value):
        if reg == 0:
            if value & 0x8000:
                self.__init__()
                self.resetting = 3
            elif value & 0x1200 == 0x1200:
                assert not self.resetting and self.advertised & 0x5E1 == 0x5E1
                self.started = time.monotonic()
        elif reg == 4:
            self.advertised = value


class Chip:
    """What both chips have in common. Subclasses know the registers and the headers of the packets."""
    def __init__(self, mac):
        self.mac = mac
        self.phy = Phy()
        self.busy = {}           # (register, bits): number of reads until they are cleared
        self.received = []       # packets for the computer
        self.sending = b""
        self.count = {"sent": 0, "received": 0, "bad": 0, "filled": 0}
        self.power_on()

    def read(self, reg):
        for (register, bits), reads in list(self.busy.items()):
            if register == reg:
                if reads:
                    self.busy[register, bits] -= 1
                else:
                    del self.busy[register, bits]
                    self.regs[reg] &= ~bits
        return self.regs.get(reg, 0)

    def write(self, reg, value):
        self.regs[reg] = value
        if reg == self.MII_ADDR:
            assert value & 1 and (value >> 11) & 31 == 1 and (reg, 1) not in self.busy
            self.busy[reg, 1] = 2
            if value & 2:
                self.phy.write((value >> 6) & 31, self.regs[self.MII_DATA])
            else:
                self.regs[self.MII_DATA] = self.phy.read((value >> 6) & 31)
        elif reg == self.PHY_RESET and value & 0x10:
            self.busy[reg, 0x10] = 2
            self.phy = Phy()
        elif reg == self.HW_CFG and value & self.RESET:
            self.power_on()
            self.regs[self.ADDR_L] = self.regs[self.ADDR_H] = 0xFFFFFFFF
            self.regs[reg] = self.RESET
            self.busy[reg, self.RESET] = 2

    def own(self, low, high):
        return struct.pack("<IH", self.regs.get(low, 0), self.regs.get(high, 0) & 0xFFFF)

    def from_cable(self, frame):
        if not (self.phy.up() and self.accepts(frame)) or sum(map(len, self.received)) > 10000:
            return
        self.count["received"] += 1
        if self.count["received"] % 7 == 3:    # something is wrong with a packet now and then
            self.count["bad"] += 1
            self.received.append(self.header(64, bad=True) + b"\xEE" * 64)
        self.received.append(self.header(len(frame) + 4) + frame + b"CRC.")

    def bulk_in(self, size):
        """The answer to a request, or None when the chip lets it wait"""
        assert size % PACKET == 0
        if not self.received:
            return None if self.waits_when_empty() else b""
        if self.puts_packets_together():
            data = b"".join(p + bytes(-len(p) % 4) for p in self.received)
            self.received = []
        else:
            data = self.received.pop(0)
        return data

    def bulk_out(self, data):
        """A frame for the cable, or None"""
        self.sending += data
        if len(data) % PACKET == 0:
            return None    # the last USB packet is full, so more has to come
        data, self.sending = self.sending, b""
        frame = data[8:]
        self.check(struct.unpack("<II", data[:8]), len(frame))
        if len(frame) % PACKET == 1 + PACKET - 8 and frame[-1] == 0:
            self.count["filled"] += 1
        if not (self.phy.up() and self.can_send()):
            return None
        self.count["sent"] += 1
        return frame


class Lan9514(Chip):
    PRODUCT = 0xEC00
    MII_ADDR, MII_DATA, PHY_RESET, HW_CFG, RESET, ADDR_L, ADDR_H = 0x114, 0x118, 0x20, 0x14, 8, 0x108, 0x104

    def power_on(self):
        self.regs = {0x14: 1 << 12 | 3 << 9 | 1 << 5 | 1 << 1, 0x100: 1 << 18,
                     self.ADDR_L: int.from_bytes(self.mac[:4], "little"), self.ADDR_H: int.from_bytes(self.mac[4:], "little")}

    def accepts(self, frame):
        control = self.regs[0x100]
        assert control & 1 << 20, "half duplex on a full duplex link"
        return control & 4 and (frame[:6] == self.own(0x108, 0x104) or frame[:6] == b"\xFF" * 6
                                or control & 1 << 18 or (frame[0] & 1 and control & 1 << 19))

    def header(self, length, bad=False):
        return struct.pack("<I", length << 16 | (1 << 15 if bad else 0)) + bytes(self.regs[0x14] >> 9 & 3)

    def waits_when_empty(self):
        return self.regs[0x14] & 1 << 12

    def puts_packets_together(self):
        return self.regs[0x14] & 1 << 5

    def check(self, command, length):
        assert command == (3 << 12 | length, length), command

    def can_send(self):
        return self.regs[0x100] & 8 and self.regs.get(0x10, 0) & 4


class Lan7515(Chip):
    PRODUCT = 0x7800
    MII_ADDR, MII_DATA, PHY_RESET, HW_CFG, RESET, ADDR_L, ADDR_H = 0x120, 0x124, 0x14, 0x10, 2, 0x11C, 0x118

    def power_on(self):
        self.regs = {0x10: 1 << 4, 0x80: 3 << 5, 0xB0: 1 << 8, 0x104: 1518 << 16,
                     self.ADDR_L: int.from_bytes(self.mac[:4], "little"), self.ADDR_H: int.from_bytes(self.mac[4:], "little")}

    def accepts(self, frame):
        rules = self.regs[0xB0]
        own = rules & 2 and self.regs.get(0x400, 0) & 1 << 31 and frame[:6] == self.own(0x404, 0x400)
        return (self.regs[0x104] & 1 and self.regs.get(0xC0, 0) & 1 << 31 and len(frame) + 4 <= self.regs[0x104] >> 16
                and self.regs.get(0x100, 0) & 3 << 11 == 3 << 11
                and (own or rules & 1 << 8 or (frame[:6] == b"\xFF" * 6 and rules & 1 << 10) or (frame[0] & 1 and rules & 1 << 9)))

    def header(self, length, bad=False):
        return struct.pack("<IIH", length | (1 << 22 if bad else 0), 0, 0)

    def waits_when_empty(self):
        return self.regs[0x80] & 1 << 6

    def puts_packets_together(self):
        return self.regs[0x10] & 1 << 4

    def check(self, command, length):
        assert command == (1 << 22 | length, 0) and length >= 60, command

    def can_send(self):
        return self.regs.get(0x108, 0) & 1 and self.regs.get(0xC4, 0) & 1 << 31


class Usb:
    """The USB side of the chip, in the protocol of usbredir"""
    HELLO, CONNECT, RESET, INTERFACES, ENDPOINTS, SET_CONFIG, GET_CONFIG, CONFIG = 0, 1, 3, 4, 5, 6, 7, 8
    SET_ALT, GET_ALT, ALT, START_INT, STOP_INT, INT, CANCEL, CONTROL, BULK = 9, 10, 11, 15, 16, 17, 21, 100, 101

    def __init__(self, sock, chip, to_cable):
        self.sock, self.chip, self.to_cable = sock, chip, to_cable
        self.buffer, self.waiting = b"", []
        self.id_size = 4
        # device version, size of packets, 64-bit numbers, 32-bit lengths
        self.send(self.HELLO, 0, struct.pack("<64sI", b"usb-lan", 1 << 1 | 1 << 4 | 1 << 5 | 1 << 6))

    def send(self, kind, number, data):
        self.sock.sendall(struct.pack("<II", kind, len(data)) + number.to_bytes(self.id_size, "little") + data)

    def describe(self):
        types, intervals, sizes = [255] * 32, [0] * 32, [0] * 32
        for endpoint, kind, size in ((0, 0, 64), (0x80, 0, 64), (BULK_IN, 2, PACKET), (BULK_OUT, 2, PACKET), (INTERRUPT, 3, 16)):
            index = (endpoint & 0x80) >> 3 | endpoint & 15
            types[index], sizes[index], intervals[index] = kind, size, 4 if kind == 3 else 0
        self.send(self.ENDPOINTS, 0, struct.pack("<32B32B32B32H", *types, *intervals, *[0] * 32, *sizes))
        self.send(self.INTERFACES, 0, struct.pack("<I", 1) + bytes(32) + b"\xFF" + bytes(31) + bytes(32) + b"\xFF" + bytes(31))

    def data(self, data):
        self.buffer += data
        while len(self.buffer) >= 8 + self.id_size:
            kind, length = struct.unpack("<II", self.buffer[:8])
            start = 8 + self.id_size
            if len(self.buffer) < start + length:
                return
            number = int.from_bytes(self.buffer[8:start], "little")
            body, self.buffer = self.buffer[start:start + length], self.buffer[start + length:]
            self.packet(kind, number, body)

    def packet(self, kind, number, body):
        if kind == self.HELLO:
            assert struct.unpack("<I", body[64:68])[0] & 0x72 == 0x72
            self.id_size = 8
            self.describe()
            self.send(self.CONNECT, 0, struct.pack("<BBBBHHH", 2, 255, 0, 255, 0x0424, self.chip.PRODUCT, 0x0200))
        elif kind == self.SET_CONFIG:
            self.describe()
            self.send(self.CONFIG, number, bytes([OK, body[0]]))
        elif kind == self.GET_CONFIG:
            self.send(self.CONFIG, number, bytes([OK, 1]))
        elif kind in (self.SET_ALT, self.GET_ALT):
            self.send(self.ALT, number, bytes([OK, body[0], 0]))
        elif kind in (self.START_INT, self.STOP_INT):
            self.send(self.INT, number, bytes([OK, body[0]]))
        elif kind == self.CANCEL:
            if any(number == n for n, _ in self.waiting):
                self.waiting = [(n, s) for n, s in self.waiting if n != number]
                self.answer(number, CANCELLED, b"")
        elif kind == self.CONTROL:
            self.control(number, *struct.unpack("<BBBBHHH", body[:10]), body[10:])
        elif kind == self.BULK:
            endpoint, _, low, _, high = struct.unpack("<BBHIH", body[:10])
            size = high << 16 | low
            if endpoint == BULK_IN:
                self.waiting.append((number, size))
                self.poll()
            else:
                assert endpoint == BULK_OUT and size == len(body) - 10
                frame = self.chip.bulk_out(body[10:])
                if frame:
                    self.to_cable(frame)
                self.send(self.BULK, number, struct.pack("<BBHIH", BULK_OUT, OK, low, 0, high))

    def answer(self, number, status, data):
        self.send(self.BULK, number, struct.pack("<BBHIH", BULK_IN, status, len(data), 0, 0) + data)

    def poll(self):
        while self.waiting:
            data = self.chip.bulk_in(self.waiting[0][1])
            if data is None:
                return
            number, size = self.waiting.pop(0)
            self.answer(number, BABBLE if len(data) > size else OK, b"" if len(data) > size else data)

    def control(self, number, endpoint, request, kind, _, value, index, length, data):
        status, answer = OK, b""
        if kind == 0x80 and request == 6:
            config = struct.pack("<BBHBBBBB", 9, 2, 39, 1, 1, 0, 0xE0, 1) + bytes([9, 4, 0, 0, 3, 255, 0, 255, 0])
            for address, attributes, size, interval in ((BULK_IN, 2, PACKET, 0), (BULK_OUT, 2, PACKET, 0), (INTERRUPT, 3, 16, 4)):
                config += struct.pack("<BBBBHB", 7, 5, address, attributes, size, interval)
            device = struct.pack("<BBHBBBBHHHBBBB", 18, 1, 0x200, 255, 0, 255, 64, 0x0424, self.chip.PRODUCT, 0x200, 0, 0, 0, 1)
            answer = {1: device, 2: config}.get(value >> 8, b"")[:length]
            status = OK if answer else STALL
        elif kind == 0xC0 and request == 0xA1 and length == 4:
            answer = struct.pack("<I", self.chip.read(index))
        elif kind == 0x40 and request == 0xA0 and length == 4:
            self.chip.write(index, struct.unpack("<I", data)[0])
        elif kind != 0x02:    # 2: start an endpoint again
            status = STALL
        count = len(answer) if endpoint & 0x80 else length
        self.send(self.CONTROL, number, struct.pack("<BBBBHHH", endpoint, request, kind, status, value, index, count) + answer)


def listen(path):
    server = socket.socket(socket.AF_UNIX)
    server.bind(path)
    server.listen(1)
    return server


chip = {"lan9514": Lan9514, "lan7515": Lan7515}[sys.argv[1]](bytes.fromhex(sys.argv[2].replace(":", "")))
servers = [listen(os.path.join(sys.argv[3], name)) for name in ("net.sock", "usb.sock")]
print("ready", flush=True)
net, usb = [server.accept()[0] for server in servers]
side = Usb(usb, chip, lambda frame: net.sendall(struct.pack(">I", len(frame)) + frame))
selector = selectors.DefaultSelector()
selector.register(net, selectors.EVENT_READ)
selector.register(usb, selectors.EVENT_READ)
cable = b""
running = True
try:
    while running:
        for key, _ in selector.select():
            received = key.fileobj.recv(65536)
            if not received:
                running = False
            elif key.fileobj is usb:
                side.data(received)
            else:
                cable += received
                while len(cable) >= 4 and len(cable) >= 4 + (size := int.from_bytes(cable[:4], "big")):
                    chip.from_cable(cable[4:4 + size].ljust(60, b"\0"))
                    cable = cable[4 + size:]
                side.poll()
except (BrokenPipeError, ConnectionResetError):
    pass
print(" ".join(f"{name}={number}" for name, number in chip.count.items()), flush=True)
