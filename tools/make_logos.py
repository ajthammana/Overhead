"""Convert airline logos into one pack file the board reads: data/logos.pak

Usage (from the project folder):
    pip install pillow
    python tools/make_logos.py

Source images go in logos_src/, named by ICAO airline code (UAL.png, ASA.png...).
Square icon-style logos work best (e.g. FlightAware-style 90x90 icons).

What it does to each logo:
  - trims empty margins so the mark fills its box
  - square-ish marks -> 16x16 icon (shown left of the callsign)
  - wide wordmarks (FedEx, SkyWest...) -> up to 32x10 banner (own layout on the panel)
  - brightens and saturates so logos match the panel's text instead of looking dim
All logos go into a single file (~0.5 KB each), no per-file filesystem overhead.

Then: PlatformIO > Platform > Build Filesystem Image > Upload Filesystem Image
(or upload .pio/build/esp32s3/littlefs.bin on the board's /update page).
"""
import struct
from pathlib import Path
from PIL import Image, ImageEnhance

SIZE = 16             # square icon box
WIDE_W, WIDE_H = 32, 10  # wordmark box
WIDE_ASPECT = 1.6     # wider than this after trimming = wordmark layout
MAX_ASPECT = 9.0      # wider than this is a hairline at any size: skip
GAMMA = 0.6           # <1 lifts dark colors; the panel renders mid-tones dim
SATURATION = 1.35

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "logos_src"
DATA = ROOT / "data"
OUT = DATA / "logos.pak"

GAMMA_LUT = [round(255 * (i / 255) ** GAMMA) for i in range(256)]


def load(path: Path) -> Image.Image:
    """Open, trim empty margins, and flatten onto black (black = LED off)."""
    img = Image.open(path).convert("RGBA")
    # Trim using transparency when the image has it, else anything not near-black.
    alpha = img.getchannel("A")
    if alpha.getextrema()[0] < 250:
        box = alpha.point(lambda v: 255 if v > 40 else 0).getbbox()
    else:
        box = img.convert("L").point(lambda v: 255 if v > 24 else 0).getbbox()
    if box:
        img = img.crop(box)
    flat = Image.new("RGBA", img.size, (0, 0, 0, 255))
    flat.alpha_composite(img)
    return flat.convert("RGB")


def enhance(img: Image.Image) -> Image.Image:
    img = ImageEnhance.Color(img).enhance(SATURATION)
    # Stretch so the brightest channel reaches full brightness.
    hi = max(ch[1] for ch in img.getextrema())
    if 0 < hi < 255:
        img = img.point(lambda v: min(255, round(v * 255 / hi)))
    return img.point(GAMMA_LUT * 3)


def fit(img: Image.Image) -> Image.Image:
    img = img.copy()
    if img.width / max(1, img.height) > WIDE_ASPECT:
        img.thumbnail((WIDE_W, WIDE_H), Image.LANCZOS)  # banner, exact size
        return img
    img.thumbnail((SIZE, SIZE), Image.LANCZOS)
    canvas = Image.new("RGB", (SIZE, SIZE), (0, 0, 0))
    canvas.paste(img, ((SIZE - img.width) // 2, (SIZE - img.height) // 2))
    return canvas


def to_rgb565(img: Image.Image) -> bytes:
    raw = img.tobytes()
    out = bytearray()
    for i in range(0, len(raw), 3):
        r, g, b = raw[i], raw[i + 1], raw[i + 2]
        out += (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)).to_bytes(2, "little")
    return bytes(out)


def main() -> None:
    files = sorted(p for p in SRC.glob("*") if p.suffix.lower() in {".png", ".jpg", ".jpeg", ".webp", ".bmp", ".gif"})
    if not files:
        print(f"No images in {SRC}")
        return

    logos, skipped = {}, []
    for p in files:
        code = p.stem.upper()[:4]
        try:
            img = load(p)
        except Exception as e:  # unreadable file
            print(f"  ! {p.name}: {e}")
            continue
        if img.width / max(1, img.height) > MAX_ASPECT:
            skipped.append(code)
            continue
        out = fit(enhance(img))
        logos[code] = (out.width, out.height, to_rgb565(out))

    # Pack format v2 (little-endian):
    #   "LOG2" | uint16 count
    #   count x entry: 4-byte code (sorted, NUL-padded) | uint8 w | uint8 h | uint16 0 | uint32 data offset
    #   image data (RGB565, row by row)
    codes = sorted(logos)
    header = 6 + 12 * len(codes)
    DATA.mkdir(parents=True, exist_ok=True)
    with open(OUT, "wb") as f:
        f.write(b"LOG2")
        f.write(struct.pack("<H", len(codes)))
        offset = header
        for c in codes:
            w, h, px = logos[c]
            f.write(c.encode("ascii", "replace")[:4].ljust(4, b"\0"))
            f.write(struct.pack("<BBHI", w, h, 0, offset))
            offset += len(px)
        for c in codes:
            f.write(logos[c][2])

    wide = sum(1 for c in codes if logos[c][0] > SIZE)
    print(f"Packed {len(codes)} logos ({len(codes) - wide} icons, {wide} wordmarks) "
          f"into {OUT.relative_to(ROOT)} ({OUT.stat().st_size // 1024} KB)")
    if skipped:
        print(f"Skipped {len(skipped)} too-thin logos: {' '.join(skipped)}")


if __name__ == "__main__":
    main()
