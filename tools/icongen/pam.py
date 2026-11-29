"""The PAM (netpbm P7) icon file: straight RGBA, 8 bits a channel."""

from __future__ import annotations


def encode(width: int, height: int, rgba: bytes) -> bytes:
    """Return the PAM file of ``width`` by ``height`` straight RGBA pixels."""
    header = (
        f"P7\nWIDTH {width}\nHEIGHT {height}\nDEPTH 4\nMAXVAL 255\n"
        "TUPLTYPE RGB_ALPHA\nENDHDR\n"
    )
    return header.encode("ascii") + rgba
