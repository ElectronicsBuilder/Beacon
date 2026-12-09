"""Pictures for Beacon's Show mode: convert any image to 128x64 or 128x32 with
up to 256 colours (palette + one index per pixel), as the firmware stores them
(ScoreBoard/App/Services/pic_store.h)."""
from __future__ import annotations

from dataclasses import dataclass

from PIL import Image, ImageEnhance, ImageOps

WIDTH = 128
SIZES = {"full": (128, 64), "half": (128, 32)}


@dataclass
class Picture:
    w: int
    h: int
    palette: list[tuple[int, int, int]]     # up to 256 colours
    pixels: bytes                           # w * h palette indices, row by row
    name: str = ""

    def data(self) -> bytes:
        """What is uploaded: the palette (RGB bytes) then the pixels."""
        return bytes(c for rgb in self.palette for c in rgb) + self.pixels

    def image(self) -> Image.Image:
        """The picture as RGB (what the board draws)."""
        img = Image.new("RGB", (self.w, self.h))
        img.putdata([self.palette[i] for i in self.pixels])
        return img


def convert(src: Image.Image, size: str = "full", fit: str = "fill", colours: int = 256,
            saturation: float = 1.0, brightness: float = 1.0, name: str = "") -> Picture:
    """fill = crop to fill the screen, fit = whole image with black bars."""
    w, h = SIZES[size]
    img = ImageOps.exif_transpose(src).convert("RGB")
    if fit == "fit":
        img = ImageOps.pad(img, (w, h), method=Image.LANCZOS, color=(0, 0, 0))
    else:
        img = ImageOps.fit(img, (w, h), method=Image.LANCZOS)
    if saturation != 1.0:
        img = ImageEnhance.Color(img).enhance(saturation)
    if brightness != 1.0:
        img = ImageEnhance.Brightness(img).enhance(brightness)
    q = img.quantize(colors=max(2, min(256, colours)), method=Image.Quantize.MEDIANCUT,
                     dither=Image.Dither.FLOYDSTEINBERG)
    pal = q.getpalette()[: 3 * 256]
    used = max(q.getdata()) + 1
    palette = [tuple(pal[3 * i: 3 * i + 3]) for i in range(used)]
    return Picture(w, h, palette, bytes(q.getdata()), name[:19])


def crc16(data: bytes) -> int:
    """CRC-16/CCITT-FALSE (as the firmware's Crc16)."""
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc
