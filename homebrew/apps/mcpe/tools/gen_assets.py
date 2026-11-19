#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Convert the MinecraftJ2ME res directory to the game's texture and sound tables."""

import argparse
import wave
from pathlib import Path
from struct import iter_unpack

from PIL import Image

KEY = 0xF81F
MOBS = "char pig cow sheep chicken zombie skeleton creeper spider pigzombie".split()
SOUNDS = """stone1 grass1 wood1 gravel1 sand1 cloth1 click pop pop2 hurt explode fuse
bow bowhit1 door_open door_close eat1 splash fallbig1 fallsmall glass1 zombie1 zombiehurt1
zombiedeath skeleton1 creeper1 spider1 pig1 cow1 sheep1 chicken1 zpighurt1""".split()


def array(out, kind, name, values, stride=32):
    print(f"const {kind} {name}[] = {{", file=out)
    for i in range(0, len(values), stride):
        print(",".join(map(str, values[i : i + stride])) + ",", file=out)
    print("};", file=out)


def image(res, file):
    with Image.open(res / file) as source:
        return source.convert("RGBA")


def texture(out, name, pixels):
    values = []
    for r, g, b, a in iter_unpack("4B", pixels.tobytes()):
        rgb = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        values.append(KEY if a < 128 else rgb - (rgb == KEY))
    array(out, "uint16_t", "TEX_" + name, values)
    print(f"const unsigned TEX_{name}_w={pixels.width}, TEX_{name}_h={pixels.height};", file=out)


def font(out, pixels):
    if pixels.size != (128, 128):
        raise ValueError("default8.png must be a 16×16 grid of 8×8 glyphs")
    alpha = pixels.getchannel("A")
    widths = []
    print("const uint8_t FONT_MASK[256][8] = {", file=out)
    for code in range(256):
        left, top = (code % 16) * 8, (code // 16) * 8
        glyph = alpha.crop((left, top, left + 8, top + 8))
        rows = [sum(128 >> x for x in range(8) if glyph.getpixel((x, y)) >= 128) for y in range(8)]
        bounds = glyph.getbbox()
        widths.append(bounds[2] + 1 if bounds else 4)
        print("{" + ",".join(map(str, rows)) + "},", file=out)
    print("};", file=out)
    array(out, "uint8_t", "FONT_W", widths)


def generate(res, out):
    print('#include "assets.h"', file=out)
    manifest = (Path(__file__).resolve().parents[1] / "MANIFEST.MF").read_text()
    version = next(line.split()[1] for line in manifest.splitlines() if line.startswith("MIDlet-Version:"))
    if len(version.split(".")) != 3 or not all(part.isascii() and part.isdigit() for part in version.split(".")):
        raise ValueError("Expected a three-part MIDlet-Version in MANIFEST.MF")
    print(f'const char GAME_VERSION[] = "{version}";', file=out)
    for name, file in [("TERRAIN", "terrain.png"), ("ITEMS", "gui/items.png")]:
        atlas = image(res, file)
        if atlas.size != (256, 256):
            raise ValueError(f"{file} must be 256×256")
        texture(out, name, atlas)
    texture(out, "TITLE", image(res, "gui/title.png").crop((0, 0, 256, 64)))
    texture(out, "ICONS", image(res, "gui/icons.png").crop((0, 0, 256, 48)))
    texture(out, "PART", image(res, "particles.png").resize((256, 256), Image.Resampling.NEAREST))
    texture(out, "CLOUD", image(res, "environment/clouds.png").crop((0, 0, 64, 64)))
    for mob in MOBS:
        skin = image(res, f"mob/{mob}.png")
        if skin.size != (64, 32):
            raise ValueError(f"{mob} skin must be 64×32")
        texture(out, mob.upper(), skin)
    font(out, image(res, "font/default8.png"))
    entries = []
    for name in SOUNDS:
        path = res / "snd" / (name + ".wav")
        if not path.exists():
            continue
        with wave.open(str(path), "rb") as wav:
            if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 1, 11025):
                raise ValueError(f"{path.name} must use 11025 Hz mono 8-bit PCM")
            samples = [(b - 128) * 256 for b in wav.readframes(11025)]
        if samples:
            array(out, "int16_t", "SND_" + name, samples)
            entries.append(f'{{"{name}", SND_{name}, {len(samples)}}}')
    print("const SndDef SOUNDS[] = {" + (",".join(entries) or "{0,0,0}") + "};", file=out)
    print(f"const unsigned SOUND_COUNT = {len(entries)};", file=out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("resources", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with args.output.open("w", encoding="utf-8") as stream:
        generate(args.resources, stream)
