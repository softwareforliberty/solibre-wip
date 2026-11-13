import pytest

from tools.imagecmp.ppm import Image, parse, serialize


# Covers: display-core R44
def test_a_ppm_round_trips() -> None:
    image = Image(3, 2, bytes(range(18)))

    assert parse(serialize(image)) == image


# Covers: display-core R44
def test_the_header_may_have_comments_and_any_whitespace() -> None:
    data = b"P6\n# made by QEMU\n2\t1\n255\n" + bytes(range(6))

    assert parse(data) == Image(2, 1, bytes(range(6)))


@pytest.mark.parametrize(
    ("data", "message"),
    [
        (b"P3\n1 1\n255\n", "P6"),
        (b"P6\n1 1\n65535\n", "255"),
        (b"P6\n1\n", "header"),
        (b"P6\nx 1\n255\n", "header"),
        (b"P6\n2 2\n255\n" + bytes(11), "pixels"),
        (b"P6\n0 2\n255\n", "size"),
    ],
)
def test_it_rejects_what_is_not_an_8_bit_p6_image(data: bytes, message: str) -> None:
    with pytest.raises(ValueError, match=message):
        parse(data)
