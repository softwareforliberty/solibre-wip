import pytest

from tools.imagecmp.compare import screen_match
from tools.imagecmp.ppm import Image


def flat(width: int, height: int, value: int) -> Image:
    return Image(width, height, bytes([value]) * (width * height * 3))


def with_pixel(image: Image, x: int, y: int, value: int) -> Image:
    pixels = bytearray(image.pixels)
    at = (y * image.width + x) * 3
    pixels[at : at + 3] = bytes([value]) * 3
    return Image(image.width, image.height, bytes(pixels))


# A flat reference and the same image with one pixel changed.
PixelOff = tuple[Image, Image]


@pytest.fixture
def pixel_off() -> PixelOff:
    """A flat reference and the same image with the pixel at (2, 2) changed."""
    reference = flat(100, 100, 100)
    return reference, with_pixel(reference, 2, 2, 255)


# Covers: display-core R44
def test_equal_images_match_with_a_whole_share() -> None:
    result = screen_match(flat(10, 10, 5), flat(10, 10, 5))

    assert result.matched
    assert result.share == 1.0


# Covers: display-core R44
def test_every_channel_may_differ_by_16_and_no_more() -> None:
    reference = flat(10, 10, 100)

    assert screen_match(flat(10, 10, 116), reference).matched
    assert not screen_match(flat(10, 10, 117), reference).matched


# Covers: display-core R44
def test_one_pixel_in_two_hundred_may_differ() -> None:
    reference = flat(20, 10, 100)  # 200 pixels

    one = with_pixel(reference, 3, 3, 255)
    two = with_pixel(one, 4, 3, 255)

    assert screen_match(one, reference).matched
    assert screen_match(one, reference).share == 0.995
    assert not screen_match(two, reference).matched


# Covers: display-core R44
def test_a_differing_channel_alone_makes_a_pixel_differ() -> None:
    reference = flat(20, 10, 0)
    pixels = bytearray(reference.pixels)
    pixels[2] = 17  # blue of the first pixel
    pixels[5] = 17  # blue of the second
    changed = Image(20, 10, bytes(pixels))

    assert not screen_match(changed, reference).matched


# Covers: display-core R44
def test_every_pixel_of_a_region_must_match_besides_the_share(
    pixel_off: PixelOff,
) -> None:
    reference, changed = pixel_off

    assert not screen_match(changed, reference, regions=[(0, 0, 10, 10)]).matched
    assert screen_match(changed, reference, regions=[(50, 50, 10, 10)]).matched


# Covers: display-core R44
def test_a_region_hanging_over_the_image_is_cut_to_it() -> None:
    reference = flat(20, 20, 0)
    changed = with_pixel(reference, 19, 19, 255)

    assert not screen_match(changed, reference, regions=[(18, 18, 50, 50)]).matched
    assert screen_match(changed, reference, regions=[(-5, -5, 7, 7)]).matched


# Covers: display-core R44
def test_only_compares_inside_its_rectangles_and_every_pixel_there(
    pixel_off: PixelOff,
) -> None:
    reference, changed = pixel_off

    assert not screen_match(changed, reference, only=[(0, 0, 10, 10)]).matched
    assert screen_match(changed, reference, only=[(50, 50, 10, 10)]).matched
    assert not screen_match(flat(100, 100, 140), reference, only=[(0, 0, 4, 4)]).matched


# Covers: display-core R44
def test_only_ignores_the_share_outside_its_rectangles() -> None:
    reference = flat(100, 100, 100)

    assert screen_match(flat(100, 100, 200), reference, only=[(0, 0, 0, 0)]).matched


# Covers: display-core R44
def test_the_share_is_the_smaller_of_the_whole_image_and_the_region() -> None:
    reference = flat(10, 10, 0)
    changed = with_pixel(reference, 0, 0, 255)

    result = screen_match(changed, reference, regions=[(0, 0, 2, 1)])

    assert result.share == 0.5
    assert not result.matched


# Covers: display-core R44
def test_images_of_other_sizes_never_match() -> None:
    result = screen_match(flat(2, 2, 0), flat(3, 3, 0))

    assert not result.matched
    assert result.share == 0.0


# Covers: toolkit-demo R71
def test_ignore_leaves_its_rectangles_out_of_every_comparison(
    pixel_off: PixelOff,
) -> None:
    reference, changed = pixel_off
    block = (0, 0, 10, 10)

    assert not screen_match(changed, reference, regions=[block]).matched
    assert screen_match(
        changed, reference, regions=[block], ignore=[(0, 0, 5, 5)]
    ).matched
    assert not screen_match(changed, reference, only=[block]).matched
    assert screen_match(changed, reference, only=[block], ignore=[(2, 2, 1, 1)]).matched


# Covers: toolkit-demo R71
def test_ignore_takes_its_pixels_out_of_the_share_and_not_the_rest() -> None:
    reference = flat(20, 20, 100)  # 400 pixels
    three = reference
    for x in (3, 4, 5):
        three = with_pixel(three, x, 3, 255)

    assert not screen_match(three, reference).matched
    assert screen_match(three, reference, ignore=[(3, 3, 3, 1)]).matched
    # One of the three is outside the ignored pixels: the share is 1 in 398.
    result = screen_match(three, reference, ignore=[(3, 3, 2, 1)])
    assert result.matched
    assert result.share == 397 / 398
    # A whole image ignored has nothing left to differ.
    assert screen_match(flat(20, 20, 0), reference, ignore=[(0, 0, 20, 20)]).matched


# Covers: toolkit-demo R71
def test_overlapping_and_overhanging_ignored_rectangles_count_each_pixel_once() -> None:
    reference = flat(10, 10, 0)
    changed = flat(10, 10, 255)

    result = screen_match(
        changed,
        reference,
        ignore=[(0, 0, 10, 5), (0, 3, 20, 20), (-4, -4, 5, 5)],
    )

    assert result.matched
    assert result.share == 1.0
    left = screen_match(changed, reference, ignore=[(0, 0, 10, 9)])
    assert not left.matched
    assert left.share == 0.0
