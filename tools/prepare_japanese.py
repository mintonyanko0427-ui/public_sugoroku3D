"""Generate the game's text images from a local Makinas 4 font file."""
import argparse
import json
import math
import re
from pathlib import Path
import struct

from PIL import Image, ImageDraw, ImageFont


def save_image(image, path):
    path.write_bytes(struct.pack('<II', *image.size) + image.tobytes())


def make_atlas(font, phrases):
    characters = set(''.join(phrases)) | {chr(i) for i in range(33, 127)}
    # Names entered at the character selection screen can use kana and ASCII.
    characters.update(chr(i) for i in range(0x3041, 0x3097))
    characters.update(chr(i) for i in range(0x30A1, 0x30FB))
    characters.update('・ーゝゞヽヾ')
    entries = sorted(set(phrases) | (characters - {' '}), key=lambda text: (-len(text), text))
    bounds = [font.getbbox(text, anchor='ls') for text in entries]
    baseline = 2 - min(box[1] for box in bounds)
    height = baseline + max(box[3] for box in bounds) + 2
    atlas = Image.new('RGBA', (4096, 4096), (255, 255, 255, 0))
    draw = ImageDraw.Draw(atlas)
    x = y = 0
    rows = []
    for text, (left, _, right, _) in zip(entries, bounds):
        offset = 1 - min(0, left)
        width = offset + max(right, math.ceil(font.getlength(text))) + 1
        if x + width > atlas.width:
            x = 0
            y += height
        if width > atlas.width or y + height > atlas.height:
            raise ValueError(f'Text image overflow at {text!r}')
        draw.text((x + offset, y + baseline), text, font=font, anchor='ls', fill='white')
        rows.append(f'    PHRASE({json.dumps(text, ensure_ascii=False)}, {x}, {y}, {width}, {height}),')
        x += width
    return atlas.crop((0, 0, atlas.width, y + height)), rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--font', required=True, help='Path to Makinas-4-Square.otf')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    phrases = json.loads((root / 'tools/japanese_phrases.json').read_text(encoding='utf-8'))
    # Include glyphs used by dynamic labels, even if the complete message
    # isn't cached as one phrase. Skip unused phrases to keep the atlas small.
    source = '\n'.join(p.read_text(encoding='utf-8') for p in (root / 'src').iterdir()
                       if p.suffix in ('.c', '.inc'))
    strings = ''.join(re.findall(r'"([^"\n]*)"', source))
    phrases = [s for s in phrases if s in strings]
    phrases.extend(c for c in set(strings) if ord(c) > 127)
    font = ImageFont.truetype(args.font, 96)
    atlas, rows = make_atlas(font, phrases)
    save_image(atlas, root / 'assets/japanese_text.rgba')
    (root / 'src/japanese_text.h').write_text(
        '/* Generated phrase-image coordinates. No font outlines are embedded. */\n'
        f'enum {{ TEXT_SPACE_WIDTH = {round(font.getlength(" "))} }};\n'
        '#define PHRASE(s, x, y, w, h) {s, sizeof(s) - 1, {x, y, w, h}}\n'
        'static const struct { const char *text; unsigned short length; SDL_Rect rect; } phrases[] = {\n'
        + '\n'.join(rows) + '\n};\n#undef PHRASE\n', encoding='utf-8')

    # The original game logo is a separate artwork asset.
    font = ImageFont.truetype(args.font, 160)
    for text, name in [('はじめる', 'start_label.rgba'), ('せってい', 'settings_label.rgba'),
                       ('すごろく', 'board_label.rgba'), ('ミニゲーム', 'mini_label.rgba')]:
        left, top, right, bottom = font.getbbox(text)
        image = Image.new('RGBA', (right - left + 8, bottom - top + 8))
        ImageDraw.Draw(image).text((4 - left, 4 - top), text, font=font, fill='black')
        save_image(image, root / 'assets' / name)


if __name__ == '__main__':
    main()
