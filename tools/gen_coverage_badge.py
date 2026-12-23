#!/usr/bin/env python3
"""Generate a shields.io-style "coverage" badge as a self-contained SVG.

Usage: gen_coverage_badge.py <percentage> <output.svg>

The percentage is a number in [0, 100] (decimals allowed, displayed rounded
down, so the figure never contradicts the colour).
Badge colour: green >= 90 (project target), yellow >= 75, red below.

The output argument must be a plain file name: the badge is written to the
working directory, and path components (directories, traversal, absolute
paths) are rejected. This tool is designed to be invoked by CI.

This avoids depending on an external badge service: the SVG is published
on the project's GitHub Pages site by the CI pipeline.
"""

import sys
from pathlib import Path

LABEL = "coverage"
HEIGHT = 20
RADIUS = 3
FONT_SIZE = 11
CHAR_WIDTH = 6.2  # average glyph width for Verdana/Helvetica at 11px


def badge(pct: float) -> str:
    value = f"{int(pct)}%"
    if pct >= 90:
        color = "#4c1"  # bright green
    elif pct >= 75:
        color = "#dfb317"  # yellow
    else:
        color = "#e05d44"  # red

    label_w = int(len(LABEL) * CHAR_WIDTH + 10)
    value_w = int(len(value) * CHAR_WIDTH + 10)
    total_w = label_w + value_w

    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="{total_w}" height="{HEIGHT}" role="img" aria-label="{LABEL}: {value}">
  <title>{LABEL}: {value}</title>
  <linearGradient id="shine" x2="0" y2="100%">
    <stop offset="0" stop-color="#bbb" stop-opacity=".1"/>
    <stop offset="1" stop-opacity=".1"/>
  </linearGradient>
  <clipPath id="round"><rect width="{total_w}" height="{HEIGHT}" rx="{RADIUS}"/></clipPath>
  <g clip-path="url(#round)">
    <rect width="{label_w}" height="{HEIGHT}" fill="#555"/>
    <rect x="{label_w}" width="{value_w}" height="{HEIGHT}" fill="{color}"/>
    <rect width="{total_w}" height="{HEIGHT}" fill="url(#shine)"/>
  </g>
  <g fill="#fff" text-anchor="middle" font-family="Verdana,Geneva,DejaVu Sans,sans-serif" font-size="{FONT_SIZE}">
    <text x="{label_w // 2}" y="15">{LABEL}</text>
    <text x="{label_w + value_w // 2}" y="15">{value}</text>
  </g>
</svg>
"""


def safe_output_name(name: str) -> str:
    """Validate the output argument: a plain file name, no path components."""
    if name in ("", ".", "..") or Path(name).name != name:
        raise ValueError(
            f"output must be a plain file name in the working directory: {name!r}"
        )
    return name


def main() -> int:
    if len(sys.argv) != 3:
        print(f"usage: {sys.argv[0]} <percentage> <output.svg>", file=sys.stderr)
        return 2
    pct = float(sys.argv[1])
    if not 0.0 <= pct <= 100.0:
        print("percentage must be in [0, 100]", file=sys.stderr)
        return 2
    try:
        out = safe_output_name(sys.argv[2])
    except ValueError as exc:
        print(exc, file=sys.stderr)
        return 2
    with open(out, "w", encoding="utf-8") as f:
        f.write(badge(pct))
    return 0


if __name__ == "__main__":
    sys.exit(main())
