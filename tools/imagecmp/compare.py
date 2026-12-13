"""Compare two images: the offline and screen matches of the display's spec."""

from __future__ import annotations

from collections.abc import Sequence
from dataclasses import dataclass

from tools.imagecmp.ppm import Image

# The share of pixels that must be within the channel limit, and the limit.
MATCHING_SHARE = 0.995
CHANNEL_LIMIT = 16
_CHANNELS = 3

# A rectangle: x, y, width, height.
Rect = tuple[int, int, int, int]


@dataclass(frozen=True)
class Result:
    """How much of the compared area matched."""

    share: float
    matched: bool


def _without(
    left: int, right: int, cuts: Sequence[tuple[int, int]]
) -> list[tuple[int, int]]:
    """The parts of ``left`` to ``right`` that no cut covers, in order."""
    parts: list[tuple[int, int]] = []
    start = left
    for cut_left, cut_right in sorted(cuts):
        if cut_left > start:
            parts.append((start, min(cut_left, right)))
        start = max(start, cut_right)
        if start >= right:
            return parts
    parts.append((start, right))
    return parts


def _rows(
    image: Image, rects: Sequence[Rect], ignore: Sequence[Rect] = ()
) -> list[tuple[int, int, int]]:
    """The row pieces (y, first x, end x) of the rectangles.

    They are cut to the image and leave out the pixels of ``ignore``.
    """
    rows: list[tuple[int, int, int]] = []
    for x, y, width, height in rects:
        left, right = max(x, 0), min(x + width, image.width)
        if left >= right:
            continue
        for row in range(max(y, 0), min(y + height, image.height)):
            cuts = [
                (ix, ix + iw)
                for ix, iy, iw, ih in ignore
                if iy <= row < iy + ih and iw > 0
            ]
            rows.extend((row, a, b) for a, b in _without(left, right, cuts) if a < b)
    return rows


def _share(
    image: Image, reference: Image, rows: Sequence[tuple[int, int, int]]
) -> float:
    """The share of the pixels in ``rows`` within the channel limit."""
    total = good = 0
    for y, left, right in rows:
        start = (y * image.width + left) * _CHANNELS
        end = (y * image.width + right) * _CHANNELS
        total += right - left
        mine, theirs = image.pixels[start:end], reference.pixels[start:end]
        if mine == theirs:
            good += right - left
            continue
        good += sum(
            all(
                abs(mine[i + c] - theirs[i + c]) <= CHANNEL_LIMIT
                for c in range(_CHANNELS)
            )
            for i in range(0, len(mine), _CHANNELS)
        )
    return good / total if total else 1.0


def screen_match(
    image: Image,
    reference: Image,
    regions: Sequence[Rect] = (),
    only: Sequence[Rect] = (),
    ignore: Sequence[Rect] = (),
) -> Result:
    """Compare two images of one size.

    Without ``only``, at least MATCHING_SHARE of all pixels must be within the
    channel limit, and every pixel inside ``regions``. With ``only``, just the
    pixels inside those rectangles are compared, and every one must match.
    Pixels inside ``ignore`` are left out of every one of these.
    """
    if (image.width, image.height) != (reference.width, reference.height):
        return Result(0.0, False)
    if only:
        share = _share(image, reference, _rows(image, only, ignore))
        return Result(share, share == 1.0)
    everything = [(0, 0, image.width, image.height)]
    whole = _share(image, reference, _rows(image, everything, ignore))
    inside = _share(image, reference, _rows(image, regions, ignore))
    return Result(min(whole, inside), whole >= MATCHING_SHARE and inside == 1.0)


def _is_bad(mine: bytes, theirs: bytes, at: int) -> bool:
    """Whether the pixel at byte ``at`` differs by more than the channel limit."""
    return any(
        abs(mine[at + c] - theirs[at + c]) > CHANNEL_LIMIT for c in range(_CHANNELS)
    )


def _bad_over(
    image: Image,
    reference: Image,
    rows: Sequence[tuple[int, int, int]],
    allowed: int,
) -> bool:
    """Whether more than ``allowed`` pixels in ``rows`` are beyond the limit.

    It stops at the pixel that settles it.
    """
    bad = 0
    for y, left, right in rows:
        start = (y * image.width + left) * _CHANNELS
        end = (y * image.width + right) * _CHANNELS
        mine, theirs = image.pixels[start:end], reference.pixels[start:end]
        if mine == theirs:
            continue
        for at in range(0, len(mine), _CHANNELS):
            if _is_bad(mine, theirs, at):
                bad += 1
                if bad > allowed:
                    return True
    return False


def _allowed_bad(total: int) -> int:
    """The most pixels of ``total`` that may differ and keep MATCHING_SHARE."""
    allowed = int(total * (1 - MATCHING_SHARE))
    while (total - allowed - 1) / total >= MATCHING_SHARE:
        allowed += 1
    while allowed > 0 and (total - allowed) / total < MATCHING_SHARE:
        allowed -= 1
    return allowed


def matches(
    image: Image,
    reference: Image,
    regions: Sequence[Rect] = (),
    only: Sequence[Rect] = (),
    ignore: Sequence[Rect] = (),
) -> bool:
    """Whether ``screen_match`` would match, stopping at the first pixel that says.

    The answer is ``screen_match(...).matched`` for every input; only the share
    is not worked out.
    """
    if (image.width, image.height) != (reference.width, reference.height):
        return False
    if only:
        return not _bad_over(image, reference, _rows(image, only, ignore), 0)
    inside = _rows(image, regions, ignore)
    if _bad_over(image, reference, inside, 0):
        return False
    everything = _rows(image, [(0, 0, image.width, image.height)], ignore)
    total = sum(right - left for _, left, right in everything)
    return not _bad_over(
        image, reference, everything, _allowed_bad(total) if total else 0
    )
