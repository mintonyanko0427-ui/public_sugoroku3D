"""Convert supplied title assets to runtime RGBA without changing their pixels.
Usage: python tools/prepare_title.py [--font /path/to/Makinas-4-Square.otf]
Pillow is needed only when regenerating assets; the game requires SDL2 alone.
"""
from pathlib import Path
from PIL import Image
import argparse
import struct
parser = argparse.ArgumentParser()
parser.add_argument('--font', help='Optional Makinas 4 font for regenerating text images')
args = parser.parse_args()
root = Path(__file__).resolve().parents[1] / 'assets'
def save(image, name):
    image = image.convert('RGBA')
    (root / name).write_bytes(struct.pack('<II', *image.size) + image.tobytes())
for name in ('main_background.jpg', 'title_logo.png', 'button1.png'):
    with Image.open(root / name) as image:
        save(image, Path(name).stem + '.rgba')
if args.font:
    import subprocess, sys
    subprocess.run([sys.executable, str(Path(__file__).with_name('prepare_japanese.py')), '--font', args.font], check=True)
