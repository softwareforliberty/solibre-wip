from __future__ import annotations

import re
from collections.abc import Sequence
from pathlib import Path

from tools.kdlnodes.nodes import RawNode
from tools.kdlnodes.parse import parse
from tools.pathgen import __main__ as cli
from tools.pathgen.tree import build_entries

PATHS_FILE = Path(__file__).resolve().parents[3] / "config" / "paths.kdl"

# The tree in the spec, with each prefix, each `{a,b,...}` list expanded and
# no trailing slash.
EXPANDED_TREE = [
    "/",
    "/applications",
    "/applications/{app-name}.app",
    "/components",
    "/components/commands",
    "/components/commands/{bundle}",
    "/components/libraries",
    "/components/libraries/{bundle}",
    "/components/libraries/{bundle}/{abi-major}",
    "/components/services",
    "/components/services/{bundle}",
    "/components/fonts",
    "/components/fonts/{bundle}",
    "/components/icons",
    "/components/icons/{bundle}",
    "/components/plugins",
    "/components/plugins/{host-bundle}",
    "/components/plugins/{host-bundle}/{bundle}",
    "/components/drivers",
    "/components/drivers/{edition-id}",
    "/components/drivers/{edition-id}/{bundle}",
    "/library",
    "/library/settings",
    "/library/settings/machine",
    "/library/settings/machine/{bundle}",
    "/library/settings/editions",
    "/library/settings/editions/{edition-id}",
    "/library/settings/editions/{edition-id}/{bundle}",
    "/library/state",
    "/library/state/editions",
    "/library/state/editions/{edition-id}",
    "/library/state/editions/{edition-id}/{bundle}",
    "/library/caches",
    "/library/caches/editions",
    "/library/caches/editions/{edition-id}",
    "/library/caches/editions/{edition-id}/{bundle}",
    "/library/logs",
    "/library/logs/{bundle}",
    "/system",
    "/system/boot",
    "/system/editions",
    "/system/editions/{edition-id}.img",
    "/system/current",
    "/system/current/applications",
    "/system/current/applications/{app-name}.app",
    "/system/current/commands",
    "/system/current/commands/{bundle}",
    "/system/current/libraries",
    "/system/current/libraries/{bundle}",
    "/system/current/libraries/{bundle}/{abi-major}",
    "/system/current/services",
    "/system/current/services/{bundle}",
    "/system/current/fonts",
    "/system/current/fonts/{bundle}",
    "/system/current/icons",
    "/system/current/icons/{bundle}",
    "/system/current/plugins",
    "/system/current/plugins/{host-bundle}",
    "/system/current/plugins/{host-bundle}/{bundle}",
    "/system/current/drivers",
    "/system/current/drivers/{bundle}",
    "/users",
    "/users/{user}",
    "/users/{user}/desktop",
    "/users/{user}/documents",
    "/users/{user}/downloads",
    "/users/{user}/music",
    "/users/{user}/pictures",
    "/users/{user}/videos",
    "/users/{user}/applications",
    "/users/{user}/applications/{app-name}.app",
    "/users/{user}/components",
    "/users/{user}/components/commands",
    "/users/{user}/components/commands/{bundle}",
    "/users/{user}/components/libraries",
    "/users/{user}/components/libraries/{bundle}",
    "/users/{user}/components/libraries/{bundle}/{abi-major}",
    "/users/{user}/components/services",
    "/users/{user}/components/services/{bundle}",
    "/users/{user}/components/fonts",
    "/users/{user}/components/fonts/{bundle}",
    "/users/{user}/components/icons",
    "/users/{user}/components/icons/{bundle}",
    "/users/{user}/components/plugins",
    "/users/{user}/components/plugins/{host-bundle}",
    "/users/{user}/components/plugins/{host-bundle}/{bundle}",
    "/users/{user}/components/drivers",
    "/users/{user}/components/drivers/{edition-id}",
    "/users/{user}/components/drivers/{edition-id}/{bundle}",
    "/users/{user}/library",
    "/users/{user}/library/settings",
    "/users/{user}/library/settings/editions",
    "/users/{user}/library/settings/editions/{edition-id}",
    "/users/{user}/library/settings/editions/{edition-id}/{bundle}",
    "/users/{user}/library/state",
    "/users/{user}/library/state/editions",
    "/users/{user}/library/state/editions/{edition-id}",
    "/users/{user}/library/state/editions/{edition-id}/{bundle}",
    "/users/{user}/library/caches",
    "/users/{user}/library/caches/editions",
    "/users/{user}/library/caches/editions/{edition-id}",
    "/users/{user}/library/caches/editions/{edition-id}/{bundle}",
    "/users/{user}/library/logs",
    "/users/{user}/library/logs/{bundle}",
    "/users/{user}/library/trash",
    "/virtual",
    "/virtual/devices",
    "/virtual/processes",
    "/virtual/kernel",
    "/virtual/runtime",
    "/virtual/runtime/machine",
    "/virtual/runtime/machine/{bundle}",
    "/virtual/runtime/machine/{bundle}/socket",
    "/virtual/runtime/users",
    "/virtual/runtime/users/{user}",
    "/virtual/runtime/users/{user}/{bundle}",
    "/virtual/runtime/users/{user}/temp",
    "/volumes",
    "/volumes/{volume}",
]
FILES = [
    "/system/editions/{edition-id}.img",
    "/virtual/runtime/machine/{bundle}/socket",
]


def convention(path: str) -> str:
    unbraced = re.sub(r"\{([^{}]*)\}", r"\1", path.removeprefix("/"))
    return re.sub(r"[/.]", "-", unbraced)


def files_of(nodes: Sequence[RawNode], parent: str) -> list[str]:
    files: list[str] = []
    for node in nodes:
        path = f"{parent.rstrip('/')}/{node.args[0]}"
        if node.name == "file":
            files.append(path)
        files.extend(files_of(node.children, path))
    return files


# Covers: filesystem-hierarchy R3; file-libraries R29
def test_the_generated_make_values_are_exactly_the_tree(tmp_path: Path) -> None:
    status = cli.main(
        [str(PATHS_FILE), str(tmp_path / "paths.h"), str(tmp_path / "paths.mk")]
    )

    assert status == 0
    lines = (tmp_path / "paths.mk").read_text(encoding="utf-8").splitlines()
    values = [
        line.partition(" := ")[2] for line in lines if line.startswith("SOLIBRE_")
    ]
    assert sorted(values) == sorted(EXPANDED_TREE)
    assert len(set(values)) == len(values)


# Covers: filesystem-hierarchy R3
def test_every_id_follows_the_id_convention() -> None:
    entries = build_entries(parse(PATHS_FILE.read_text(encoding="utf-8")))

    assert [entry.name for entry in entries] == [
        convention(entry.path) for entry in entries
    ]


# Covers: filesystem-hierarchy R3; config-service R67
def test_only_the_edition_image_and_the_config_services_socket_are_files() -> None:
    nodes = parse(PATHS_FILE.read_text(encoding="utf-8"))

    assert files_of(nodes, "/") == FILES
