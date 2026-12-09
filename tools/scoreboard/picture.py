"""Pictures for Beacon's Show mode: convert any image to 128x64 or 128x32 with
up to 256 colours (palette + one index per pixel), as the firmware stores them
(ScoreBoard/App/Services/pic_store.h).

LED panels show photos differently from a monitor: the firmware's gamma puts
each colour on 64 light levels, so everything darker than ~12 % collapses into
the lowest one or two levels (dark clothes, shadows, black objects turn to
mush). "Optimise for LEDs" lifts the shadows, stretches the contrast, adds a
little colour and sharpens; the crop can be zoomed and moved so the subject
fills the small screen.
"""
from __future__ import annotations

from dataclasses import dataclass

from PIL import Image, ImageEnhance, ImageFilter, ImageOps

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


def crop_box(src_w: int, src_h: int, w: int, h: int, zoom: float = 1.0,
             cx: float = 0.5, cy: float = 0.35) -> tuple[int, int, int, int]:
    """The part of the source that fills a w x h screen: the largest box of that
    shape, made smaller by zoom, placed at cx / cy (0 = left / top, 1 = right / bottom)."""
    aspect = w / h
    bw, bh = (src_w, src_w / aspect) if src_w / src_h < aspect else (src_h * aspect, src_h)
    zoom = max(1.0, zoom)
    bw, bh = bw / zoom, bh / zoom
    x0 = (src_w - bw) * min(max(cx, 0.0), 1.0)
    y0 = (src_h - bh) * min(max(cy, 0.0), 1.0)
    return round(x0), round(y0), round(x0 + bw), round(y0 + bh)


def led_tune(img: Image.Image, lift: float = 0.75, contrast: float = 1.15) -> Image.Image:
    """Prepare a photo for the LED panel (see the module text)."""
    img = ImageOps.autocontrast(img, cutoff=1)
    lut = [round(255 * (i / 255) ** lift) for i in range(256)]           # lift the shadows
    img = img.point(lut * 3)
    img = ImageEnhance.Contrast(img).enhance(contrast)
    return img.filter(ImageFilter.UnsharpMask(radius=1.2, percent=90, threshold=2))


def convert(src: Image.Image, size: str = "full", fit: str = "fill", colours: int = 256,
            saturation: float = 1.0, brightness: float = 1.0, name: str = "",
            led: bool = False, zoom: float = 1.0, cx: float = 0.5, cy: float = 0.35,
            dither: bool = True) -> Picture:
    """fill = crop to fill the screen (zoom / cx / cy choose the part), fit = whole
    image with black bars. led = optimise for the LED panel."""
    w, h = SIZES[size]
    img = ImageOps.exif_transpose(src).convert("RGB")
    if fit == "fit":
        img = ImageOps.pad(img, (w, h), method=Image.LANCZOS, color=(0, 0, 0))
    else:
        img = img.crop(crop_box(img.width, img.height, w, h, zoom, cx, cy)).resize((w, h), Image.LANCZOS)
    if led:
        img = led_tune(img)
    if saturation != 1.0:
        img = ImageEnhance.Color(img).enhance(saturation)
    if brightness != 1.0:
        img = ImageEnhance.Brightness(img).enhance(brightness)
    q = img.quantize(colors=max(2, min(256, colours)), method=Image.Quantize.MEDIANCUT,
                     dither=Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE)
    pal = q.getpalette()[: 3 * 256]
    used = max(q.getdata()) + 1
    palette = [tuple(pal[3 * i: 3 * i + 3]) for i in range(used)]
    return Picture(w, h, palette, bytes(q.getdata()), name[:19])


def panel_light(rgb: tuple[int, int, int]) -> tuple[int, int, int]:
    """How a colour looks on the panel: the firmware's gamma 2.0 into 64 light
    levels (at least 1 when not black), seen through a monitor's gamma."""
    out = []
    for v in rgb:
        lvl = round(v * v * 63 / 65025)
        if v and not lvl:
            lvl = 1
        out.append(int(255 * (lvl / 63) ** (1 / 2.2)))
    return tuple(out)


def crc16(data: bytes) -> int:
    """CRC-16/CCITT-FALSE (as the firmware's Crc16)."""
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc
