"""Draw a block or state diagram as an SVG, from a script.

A diagram in ``docs/assets/`` is generated: a script lists its boxes, arrows
and labels, and this module turns them into the file. Nobody edits the SVG.

Every label carries its width (``textLength``), so that a browser without the
font it was drawn for does not run labels into each other. The widths are
Helvetica's, read from the metrics matplotlib ships, so every machine writes
the same bytes whatever fonts it has.

A label may hold runs of another style:

=========  ==================================
``<b>``    bold
``<i>``    italic
``<s>``    semibold
``<u>``    underlined, monospace
``<f>``    semibold in the green of a flag
=========  ==================================

Examples
--------
>>> d = Diagram(200, 80, "One box", "A single box.")
>>> d.box(20, 10, 160, 60, "Searching", ("no signal held",))
>>> svg = d.render()
>>> svg.count("<rect")  # the page and the box
2
>>> "Searching</text>" in svg
True
"""

from __future__ import annotations

import importlib.util
import re
from functools import cache
from pathlib import Path
from xml.sax.saxutils import escape

INK = "#191919"
GRAY = "#666666"
LINE = "#444444"
BLUE = "#257de0"
BLUE_INK = "#1d5fae"
GREEN = "#2f7d3b"
GREEN_INK = "#1f5f2a"
GREEN_FILL = "#e4f3e6"
BAND = "#f5f6f8"
BAND_EDGE = "#d5d8dd"
MONO = "ui-monospace, Consolas, monospace"

# What a tag changes: weight, fill (None keeps the label's), extra attributes.
_TAGS = {
    "b": (700, INK, ""),
    "i": (500, INK, ' font-style="italic"'),
    "s": (600, INK, ""),
    "u": (
        400,
        INK,
        f' font-family="{MONO}" text-decoration="underline"',
    ),
    "f": (600, GREEN_INK, ""),
}
_RUN = re.compile(r"<([bisuf])>(.*?)</\1>")

# The names the font metrics use for the characters a label may hold beyond
# ASCII. The two brackets are not in Helvetica: they take the width of "[".
_GLYPHS = {
    "×": "multiply",
    "÷": "divide",
    "−": "minus",
    "·": "periodcentered",
    "⌈": "bracketleft",
    "⌉": "bracketleft",
    "⌊": "bracketleft",
    "⌋": "bracketleft",
}


@cache
def _metrics(bold: bool) -> tuple[dict[int, int], dict[str, int]]:
    """Return Helvetica's widths, by character code and by glyph name."""
    spec = importlib.util.find_spec("matplotlib")
    if spec is None or spec.origin is None:
        raise SystemExit("svg_diagram: matplotlib is needed for its metrics")
    name = "phvb8a.afm" if bold else "phvr8a.afm"
    afm = Path(spec.origin).parent / "mpl-data" / "fonts" / "afm" / name
    code: dict[int, int] = {}
    glyph: dict[str, int] = {}
    for m in re.finditer(
        r"^C (-?\d+) ; WX (\d+) ; N (\w+)", afm.read_text("latin-1"), re.M
    ):
        code[int(m[1])] = glyph[m[3]] = int(m[2])
    return code, glyph


def text_width(
    text: str, size: float, weight: int = 400, mono: bool = False
) -> float:
    """Return the width of ``text`` in pixels, set in Helvetica.

    Parameters
    ----------
    text : str
        The text, without tags.
    size : float
        Font size in pixels.
    weight : int
        700 takes the bold face's widths, 600 the mean of the two faces.
    mono : bool
        Set in a monospace font instead: 0.6 of the size a character.

    Returns
    -------
    float
        The sum of the characters' advance widths.

    Examples
    --------
    >>> text_width("  ", 10)
    5.56
    """
    if mono:
        return 0.6 * size * len(text)
    if weight == 600:
        return (text_width(text, size) + text_width(text, size, 700)) / 2
    code, glyph = _metrics(weight > 600)
    total = 0
    for ch in text:
        total += glyph[_GLYPHS[ch]] if ch in _GLYPHS else code[ord(ch)]
    return total * size / 1000


class Diagram:
    """An SVG page and the elements drawn on it, in order.

    Parameters
    ----------
    width, height : int
        Size of the page in pixels.
    title : str
        The page's accessible name.
    desc : str
        What the picture shows, for a reader who cannot see it.
    """

    def __init__(self, width: int, height: int, title: str, desc: str):
        self._head = (width, height, title, desc)
        self._out: list[str] = []

    def label(
        self,
        x: float,
        y: float,
        text: str,
        size: float = 12.5,
        weight: int = 400,
        fill: str = INK,
        anchor: str = "middle",
    ) -> None:
        """Write one line of text at its baseline, tags allowed."""
        runs = []
        at = 0
        for m in _RUN.finditer(text):
            runs.append((text[at : m.start()], weight, fill, ""))
            runs.append((m[2], *_TAGS[m[1]]))
            at = m.end()
        runs.append((text[at:], weight, fill, ""))
        runs = [r for r in runs if r[0]]
        widths = [text_width(r[0], size, r[1], MONO in r[3]) for r in runs]
        shift = {"start": 0.0, "middle": 0.5, "end": 1.0}[anchor]
        x -= shift * sum(widths)
        for (s, w, f, extra), wide in zip(runs, widths):
            # A run's outer spaces are positions, not text: SVG drops them.
            mono = MONO in extra
            lead = text_width(s[: len(s) - len(s.lstrip())], size, w, mono)
            body = s.strip()
            if body:
                n = text_width(body, size, w, mono)
                self._out.append(
                    f'<text x="{x + lead:.1f}" y="{y}" font-size="{size}"'
                    f' font-weight="{w}" fill="{f}"{extra}'
                    f' textLength="{n:.1f}" lengthAdjust="spacingAndGlyphs">'
                    f"{escape(body)}</text>"
                )
            x += wide

    def rect(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        fill: str = "#ffffff",
        stroke: str | None = LINE,
        width: float = 1.3,
        rx: float = 0,
        dash: str = "",
    ) -> None:
        """Draw a plain rectangle."""
        self._out.append(
            f'<rect x="{x}" y="{y}" width="{w}" height="{h}"'
            + (f' rx="{rx}"' if rx else "")
            + f' fill="{fill}"'
            + (f' stroke="{stroke}" stroke-width="{width}"' if stroke else "")
            + (f' stroke-dasharray="{dash}"' if dash else "")
            + "/>"
        )

    def band(self, x: float, y: float, w: float, h: float) -> None:
        """Draw the gray area behind a group of boxes."""
        self.rect(x, y, w, h, BAND, BAND_EDGE, 1, 8)

    def box(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        title: str = "",
        lines: tuple[str, ...] = (),
        lock: bool = False,
    ) -> None:
        """Draw a box with a title and gray lines under it, centered.

        ``lock`` draws it in the green of a lock flag.
        """
        if lock:
            self.rect(x, y, w, h, GREEN_FILL, GREEN, 1.6, 5)
        else:
            self.rect(x, y, w, h, rx=5)
        y0 = y + (h - 17 * len(lines)) / 2 + 5
        if title:
            self.label(x + w / 2, y0, title, 14, 600)
        for i, line in enumerate(lines, 1):
            self.label(x + w / 2, y0 + 17 * i, line, fill=GRAY)

    def polygon(
        self,
        points: str,
        fill: str = "#ffffff",
        stroke: str = LINE,
        width: float = 1.3,
    ) -> None:
        """Draw a closed outline through ``points``, ``"x,y x,y ..."``."""
        self._out.append(
            f'<polygon points="{points}" fill="{fill}" stroke="{stroke}"'
            f' stroke-width="{width}" stroke-linejoin="round"/>'
        )

    def line(
        self,
        points: str,
        control: bool = False,
        head: bool = True,
        stroke: str | None = None,
        width: float = 1.6,
    ) -> None:
        """Draw an arrow through ``points``, ``"x,y x,y ..."``.

        ``control`` makes it blue and dashed; ``head=False`` leaves the
        arrowhead off.
        """
        self._out.append(
            f'<polyline points="{points}" fill="none"'
            f' stroke="{stroke or (BLUE if control else LINE)}"'
            f' stroke-width="{width}"'
            + (' stroke-dasharray="6 4"' if control else "")
            + (f' marker-end="url(#{"b" if control else "k"})"' * head)
            + "/>"
        )

    def dot(self, x: float, y: float, control: bool = False) -> None:
        """Draw the dot where lines join."""
        self._out.append(
            f'<circle cx="{x}" cy="{y}" r="3.2"'
            f' fill="{BLUE if control else LINE}"/>'
        )

    def mixer(self, x: float, y: float) -> None:
        """Draw a multiplier: a circle with a cross."""
        self._out.append(
            f'<circle cx="{x}" cy="{y}" r="15" fill="#fff" stroke="{LINE}"'
            ' stroke-width="1.3"/>'
        )
        self.label(x, y + 6, "×", 19, 500)

    def render(self) -> str:
        """Return the whole SVG document."""
        w, h, title, desc = self._head
        marks = "".join(
            f'<marker id="{i}" viewBox="0 0 10 10" refX="9" refY="5"'
            ' markerWidth="7" markerHeight="7" orient="auto">'
            f'<path d="M0 0L10 5L0 10z" fill="{c}"/></marker>'
            for i, c in (("k", LINE), ("b", BLUE))
        )
        return "\n".join(
            [
                f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}"'
                f' height="{h}" viewBox="0 0 {w} {h}"'
                " font-family=\"system-ui, -apple-system, 'Segoe UI',"
                ' Roboto, sans-serif" role="img" aria-labelledby="t d">',
                f'<title id="t">{escape(title)}</title>',
                f'<desc id="d">{escape(desc)}</desc>',
                f"<defs>{marks}</defs>",
                f'<rect width="{w}" height="{h}" fill="#ffffff"/>',
                *self._out,
                "</svg>",
                "",
            ]
        )
