"""Puts an autotest run's shots side by side in one image (contact_sheet.png).

    python tools/contact_sheet.py build/autotest/<run> [--columns 3] [--width 480]

Shots are taken in the order the script saved them (file time).
"""
import argparse
import pathlib

from PIL import Image, ImageDraw


def contact_sheet(folder: pathlib.Path, columns: int, width: int) -> pathlib.Path:
    shots = sorted((p for p in folder.glob('*.png') if p.name != 'contact_sheet.png'),
                   key=lambda p: p.stat().st_mtime)
    if not shots:
        raise SystemExit(f'no shots in {folder}')
    first = Image.open(shots[0])
    height = round(width * first.height / first.width)
    label = 18
    rows = (len(shots) + columns - 1) // columns
    sheet = Image.new('RGB', (columns * width, rows * (height + label)), (24, 24, 24))
    draw = ImageDraw.Draw(sheet)
    for index, shot in enumerate(shots):
        x, y = index % columns * width, index // columns * (height + label)
        sheet.paste(Image.open(shot).convert('RGB').resize((width, height)), (x, y + label))
        draw.text((x + 4, y + 3), shot.stem, fill=(230, 230, 230))
    out = folder / 'contact_sheet.png'
    sheet.save(out)
    return out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('folder', type=pathlib.Path)
    parser.add_argument('--columns', type=int, default=3)
    parser.add_argument('--width', type=int, default=480)
    args = parser.parse_args()
    print(contact_sheet(args.folder, args.columns, args.width))
