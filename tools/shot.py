#!/usr/bin/env python3
"""Fotografa a tela da placa pela serial USB e grava um PNG.

Uso: tools/shot.py saida.png [linha ...]

Cada linha extra é mandada à placa antes da foto, com meio segundo de
intervalo: serve para pôr a tela no estado que se quer ver. Uma linha só com
um número é uma pausa, em segundos.

A porta vem de CLAUDE_HUD_DEVICE ou, sem ela, é a primeira placa Espressif.
"""

import glob
import os
import select
import struct
import sys
import termios
import time
import tty
import zlib


def find_device():
    device = os.environ.get("CLAUDE_HUD_DEVICE")
    if device:
        return device
    found = sorted(glob.glob("/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_*"))
    if not found:
        sys.exit("Placa não encontrada. Ligue-a por USB.")
    return found[0]


def open_port(device):
    fd = os.open(device, os.O_RDWR | os.O_NOCTTY)
    tty.setraw(fd)
    attrs = termios.tcgetattr(fd)
    # Sem HUPCL, fechar a porta não mexe nas linhas de controle, que nesta
    # placa reiniciam o chip.
    attrs[2] &= ~termios.HUPCL
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    return fd


def read_lines(fd, timeout):
    """Entrega as linhas que chegam, até timeout segundos sem nada."""
    pending = b""
    while select.select([fd], [], [], timeout)[0]:
        data = os.read(fd, 65536)
        if not data:
            return
        pending += data
        *lines, pending = pending.split(b"\n")
        for line in lines:
            yield line.strip().decode("ascii", "replace")


def capture(fd):
    os.write(fd, b"shot\n")
    width = height = 0
    packed = False
    rows = []
    for line in read_lines(fd, 3):
        if line.startswith("SHOT "):
            parts = line.split()
            width, height, packed = int(parts[1]), int(parts[2]), parts[3:] == ["rle"]
            rows = []
        elif line == "END" and width:
            break
        elif width:
            if packed:
                row = []
                for i in range(0, len(line), 6):
                    row += [int(line[i : i + 4], 16)] * int(line[i + 4 : i + 6], 16)
            else:
                row = [int(line[i : i + 4], 16) for i in range(0, len(line), 4)]
            rows.append(row)
    if not width or len(rows) != height or any(len(row) != width for row in rows):
        sys.exit("A placa não devolveu um quadro inteiro.")
    return width, height, rows


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def write_png(path, width, height, rows):
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for pixel in row:
            raw += bytes(((pixel >> 11) << 3, ((pixel >> 5) & 0x3F) << 2, (pixel & 0x1F) << 3))
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as out:
        out.write(png)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    fd = open_port(find_device())
    for _ in read_lines(fd, 0.2):
        pass
    for line in sys.argv[2:]:
        try:
            time.sleep(float(line))
        except ValueError:
            os.write(fd, line.encode() + b"\n")
            time.sleep(0.5)
    width, height, rows = capture(fd)
    write_png(sys.argv[1], width, height, rows)
    os.close(fd)
    print(f"{sys.argv[1]}: {width}x{height}")


if __name__ == "__main__":
    main()
