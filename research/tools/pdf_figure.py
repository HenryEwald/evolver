"""Crop a local PDF page with PyMuPDF; page numbers are one based."""
import argparse
import json
import math
import os
from pathlib import Path
import tempfile


def rectangle(text):
    try:
        values = tuple(float(v) for v in text.split(','))
    except ValueError as error:
        raise argparse.ArgumentTypeError('bbox needs four finite coordinates') from error
    if len(values) != 4 or not all(math.isfinite(v) for v in values) or values[0] >= values[2] or values[1] >= values[3]:
        raise argparse.ArgumentTypeError('bbox needs x0 < x1 and y0 < y1')
    return values


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pdf', required=True, type=Path)
    parser.add_argument('--page', type=int, default=1)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--bbox', type=rectangle, help='x0,y0,x1,y1 in points, PyMuPDF top-left page coordinates')
    group.add_argument('--whole', action='store_true')
    parser.add_argument('--dpi', type=int, default=300)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--overwrite', action='store_true')
    parser.add_argument('--list-images', type=int, metavar='PAGE')
    args = parser.parse_args()
    if not 1 <= args.dpi <= 2400:
        parser.error('dpi must be between 1 and 2400')
    if args.list_images is None and (args.out is None or not (args.whole or args.bbox)):
        parser.error('crop needs --out and either --whole or --bbox')
    if args.list_images is not None and (args.whole or args.bbox or args.out):
        parser.error('--list-images cannot be combined with crop options')
    try:
        import pymupdf
        with pymupdf.open(args.pdf) as document:
            number = args.list_images if args.list_images is not None else args.page
            if not 1 <= number <= len(document):
                parser.error('page is outside the document')
            page = document[number - 1]
            if args.list_images is not None:
                print(json.dumps({'page': number, 'images': [
                    {key: item[key] for key in ('bbox', 'width', 'height', 'xref')}
                    for item in page.get_image_info(xrefs=True)]}))
                return
            clip = page.rect if args.whole else pymupdf.Rect(args.bbox)
            if not page.rect.contains(clip):
                parser.error('bbox must be contained in the page rectangle')
            if clip.width * clip.height * (args.dpi / 72) ** 2 > 100_000_000:
                parser.error('crop exceeds 100 million pixels')
            if args.out.suffix.lower() != '.png':
                parser.error('--out must name a PNG')
            if args.out.exists() and not args.overwrite:
                parser.error('output exists; use --overwrite only with approval')
            args.out.parent.mkdir(parents=True, exist_ok=True)
            pixmap = page.get_pixmap(dpi=args.dpi, clip=clip, alpha=False)
            with tempfile.NamedTemporaryFile(dir=args.out.parent, suffix='.png', delete=False) as file:
                temporary = Path(file.name)
            try:
                pixmap.save(temporary)
                if args.overwrite:
                    os.replace(temporary, args.out)
                else:
                    os.link(temporary, args.out)  # exclusive publication, including a concurrent writer
                print(json.dumps({'page': number, 'bbox': list(clip), 'dpi': args.dpi,
                                  'width': pixmap.width, 'height': pixmap.height, 'out': str(args.out)}))
            finally:
                temporary.unlink(missing_ok=True)
    except (ImportError, OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f'pdf_figure: {error}\n')


if __name__ == '__main__':
    main()
