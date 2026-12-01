#!/usr/bin/env python3
"""Gera src/wide/font.h: as letras do painel, já desenhadas.

Uso: uv run --with pillow tools/mkfont.py > src/wide/font.h

Cada letra ocupa uma célula de largura fixa, com 4 bits de opacidade por
pixel. As formas vêm da JetBrains Mono (SIL Open Font License 1.1).
"""

import sys

from PIL import Image, ImageDraw, ImageFont

FONT_DIR = "/usr/share/fonts/TTF/"
FONTS = [
    # nome, arquivo, tamanho em pixels
    ("kSmall", "JetBrainsMonoNerdFont-Regular.ttf", 12),
    ("kBig", "JetBrainsMonoNerdFont-Bold.ttf", 20),
]

# ASCII, Latin-1 e alguns sinais avulsos. A ordem aqui é a ordem das células.
EXTRAS = [0x2026, 0x2014, 0x2013, 0x2022, 0x2192, 0x2713]
CODEPOINTS = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + EXTRAS


def cells(path, size):
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    width = round(font.getlength("M"))
    pad = size
    images = []
    for cp in CODEPOINTS:
        image = Image.new("L", (width, ascent + descent + 2 * pad), 0)
        ImageDraw.Draw(image).text((0, pad + ascent), chr(cp), font=font, fill=255, anchor="ls")
        images.append(image)

    # A célula vai só até onde alguma letra tem tinta.
    top = min(box[1] for box in (i.getbbox() for i in images) if box)
    bottom = max(box[3] for box in (i.getbbox() for i in images) if box)
    return width, bottom - top, [i.crop((0, top, width, bottom)) for i in images]


def pack(image):
    width, height = image.size
    data = []
    for y in range(height):
        for x in range(0, width, 2):
            high = image.getpixel((x, y)) >> 4
            low = image.getpixel((x + 1, y)) >> 4 if x + 1 < width else 0
            data.append(high << 4 | low)
    return data


def main():
    out = sys.stdout
    out.write("// Gerado por tools/mkfont.py. Não edite à mão.\n")
    out.write("// Formas da JetBrains Mono, SIL Open Font License 1.1.\n")
    out.write("#pragma once\n\n#include <stdint.h>\n\nnamespace hud {\nnamespace font {\n\n")
    out.write("struct Font {\n  uint8_t width;\n  uint8_t height;\n")
    out.write("  const uint8_t* cells;  // 4 bits de opacidade por pixel, linhas inteiras\n};\n\n")
    out.write(f"constexpr int kLatin1 = {0x7F - 0x20};  // primeira célula de U+00A0\n")
    out.write(f"constexpr int kExtra = {0x7F - 0x20 + 0x100 - 0xA0};  // primeira célula de kExtras\n")
    out.write("constexpr uint16_t kExtras[] = {" + ", ".join(f"0x{cp:04X}" for cp in EXTRAS) + "};\n\n")

    for name, filename, size in FONTS:
        width, height, images = cells(FONT_DIR + filename, size)
        out.write(f"// {filename}, {size} px: células de {width}x{height}.\n")
        out.write(f"const uint8_t {name}Cells[] = {{\n")
        for cp, image in zip(CODEPOINTS, images):
            data = pack(image)
            out.write("    " + ",".join(str(b) for b in data) + f",  // U+{cp:04X}\n")
        out.write("};\n")
        out.write(f"constexpr Font {name} = {{{width}, {height}, {name}Cells}};\n\n")

    out.write("}  // namespace font\n}  // namespace hud\n")


if __name__ == "__main__":
    main()
