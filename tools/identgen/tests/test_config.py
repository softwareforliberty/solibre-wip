from __future__ import annotations

from pathlib import Path

from tools.identgen.identities import Identity, check
from tools.kdlnodes.parse import parse

FILE = Path(__file__).resolve().parents[3] / "config" / "identities.kdl"


# Covers: process-identities R1; desktop R11; pinned-folders R24
def test_the_file_declares_exactly_the_identities_in_order() -> None:
    nodes = parse(FILE.read_text(encoding="utf-8"))

    assert check(nodes) == [
        Identity("display", 100, 100),
        Identity("display-worker", 101, 101),
        Identity("app", 102, 102),
        Identity("display-sweeper", 103, 103),
        Identity("config", 104, 104),
        Identity("desktop", 105, 105),
        Identity("pinned-places", 106, 106),
    ]
