"""Command line: python -m tools.protogen <schema> <output folder>."""

import sys
from collections.abc import Mapping, Sequence
from pathlib import Path

from tools.kdlnodes.nodes import KdlInputError
from tools.kdlnodes.parse import parse
from tools.protogen import render
from tools.protogen.model import Interface
from tools.protogen.schema import SchemaError, check

_USAGE = "usage: python -m tools.protogen <schema> <output folder>"


def main(argv: Sequence[str]) -> int:
    """Generate `<interface>.h` and `<interface>.cc` from the schema.

    Both files are rendered before either is written, and both `.new` files
    are written before either is renamed, so a failure leaves every output as
    it was. A file whose bytes are unchanged is left alone.

    Returns:
        The exit status: 0 on success, 1 when the schema can't be read or
        breaks a rule or an output can't be written, and 2 for the wrong
        arguments.
    """
    if len(argv) != 2:
        print(_USAGE, file=sys.stderr)
        return 2
    source, folder = argv[0], Path(argv[1])
    try:
        interface = _read(source)
    except OSError as error:
        return _fail(source, error.strerror or str(error))
    except (UnicodeDecodeError, KdlInputError) as error:
        return _fail(source, str(error))
    except SchemaError as error:
        return _fail(source, f"{error.where}: {error.problem}")
    try:
        _publish(folder, _render(interface))
    except OSError as error:
        return _fail(str(folder), error.strerror or str(error))
    return 0


def _fail(where: str, problem: str) -> int:
    print(f"{where}: {problem}", file=sys.stderr)
    return 1


def _read(source: str) -> Interface:
    return check(parse(Path(source).read_text(encoding="utf-8")))


def _render(interface: Interface) -> dict[str, bytes]:
    stem = interface.name.replace("-", "_")
    return {
        f"{stem}.h": render.render_header(interface).encode("utf-8"),
        f"{stem}.cc": render.render_source(interface).encode("utf-8"),
    }


def _publish(folder: Path, outputs: Mapping[str, bytes]) -> None:
    """Replace the outputs whose bytes changed, all or none."""
    changed = {
        folder / name: data
        for name, data in outputs.items()
        if not _same(folder / name, data)
    }
    staged: list[Path] = []
    try:
        folder.mkdir(parents=True, exist_ok=True)
        for path, data in changed.items():
            temporary = path.with_name(path.name + ".new")
            staged.append(temporary)
            temporary.write_bytes(data)
        for temporary in staged:
            temporary.replace(temporary.with_suffix(""))
    finally:
        for temporary in staged:
            temporary.unlink(missing_ok=True)


def _same(path: Path, data: bytes) -> bool:
    try:
        return path.read_bytes() == data
    except OSError:
        return False


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
