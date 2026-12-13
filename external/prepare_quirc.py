#!/usr/bin/env python3
"""Prepare bounded QR decoding sources without changing the pinned submodule."""
import hashlib
from pathlib import Path
import sys


def replace(source, old, new):
    if source.count(old) != 1:
        raise ValueError("QR decoder source differs from the pinned version")
    return source.replace(old, new, 1)


def prepare(root, destination):
    pins = {
        "identify.c": "c36e93edfbc92a795f3edc9ec42d9e89e4d00aa376a88d48cc2e8118542a5372",
        "quirc.c": "0294b6c56f8c021b256c4c153d70483368164c6cf0cce643e1b6be03ed3585c0",
    }
    destination.mkdir(parents=True, exist_ok=True)
    for name, expected in pins.items():
        raw = (root / name).read_bytes()
        if hashlib.sha256(raw).hexdigest() != expected:
            raise ValueError("Unreviewed QR decoder source: " + name)
        source = raw.decode()
        if name == "identify.c":
            source = replace(source, "\tret->x = (int) rint(x);", """
\tif (!isfinite(x) || !isfinite(y) || x < INT_MIN || x > INT_MAX ||
\t    y < INT_MIN || y > INT_MAX) {
\t\tret->x = ret->y = -1;
\t\treturn;
\t}
\tret->x = (int) rint(x);""")
            source = replace(source,
                "\tsize_estimate = abs((a.x - b.x) * -(c.y - b.y) +\n"
                "\t\t\t    (a.y - b.y) * (c.x - b.x));",
                """\t/* Reject impossible geometry before narrowing the area. */
\tconst double area = fabs(((double)a.x - b.x) * -((double)c.y - b.y) +
\t                         ((double)a.y - b.y) * ((double)c.x - b.x));
\tif (!isfinite(area) || area > (double)q->w * q->h)
\t\treturn;
\tsize_estimate = (int)area;""")
            source = replace(source,
                "\twhile (step_size * step_size < size_estimate * 100) {",
                "\tconst int max_step = (q->w > q->h ? q->w : q->h) + 1;\n"
                "\twhile (step_size <= max_step &&\n"
                "\t       (int64_t)step_size * step_size < (int64_t)size_estimate * 100) {")
        else:
            source = replace(source, "\tif (w < 0 || h < 0)",
                "\tif (w < 0 || h < 0 || w > 16384 || h > 16384 ||\n"
                "\t    (uint64_t)w * h > 16 * 1024 * 1024)")
            source = replace(source, "\t(void)memcpy(image, q->image, min);",
                "\tif (min > 0)\n\t\t(void)memcpy(image, q->image, min);")
        target = destination / name
        if not target.exists() or target.read_text() != source:
            target.write_text(source)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
