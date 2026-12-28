"""The store's command line: python -m tools.store --store <dir> <command>."""

from __future__ import annotations

import os
import sys
from collections.abc import Callable, Sequence
from dataclasses import dataclass
from pathlib import Path

# Each command imports the modules it uses itself: the build runs the store
# thousands of times a gate, a compile or a link at a time, and importing
# every module took some 15 ms of each run more than a compile's own.
from tools.store import entries
from tools.store.errors import CommandNotFoundError, CorpusError, StoreError

_USAGE = "usage: --store <dir> <command>"
_LINK_USAGE = (
    "usage: link --program <file>.key --exe <file> [--archive] [--lazy]"
    " [--key-text <text>]... -- <command>"
)
_RECORDS_USAGE = (
    "usage: records todo|pass|file|key ...\n"
    "  todo --data <file> --image <id> <program>.key...\n"
    "  pass <program>.key --data <file> --image <id> [--file <file>]...\n"
    "  pass --key <key> [--file <file>]...\n"
    "  show --data <file> --image <id> --name <file name> <program>.key...\n"
    "  file <key> <name>\n"
    "  key [--text <text>]... [--file <file>]..."
)
_VENDOR_USAGE = (
    "usage: vendor missing|fill|prune ...\n"
    "  missing <folder>...\n"
    "  fill <folder> -- <command>\n"
    "  prune [--dry-run] --keep <folder>..."
)
_BUILD_USAGE = (
    "usage: build --name <name> --prefix <link> --stamp <file>"
    " [--input <file>]... [--text <text>]... [--tool <command>]..."
    " [--after <file>]... -- <command>"
)
_SEED_USAGE = (
    "usage: seed prepare <commit>\n"
    "       seed publish <commit>\n"
    "       seed abandon\n"
    "       seed prune [--keep <commit>]...\n"
    "       seed list"
)
_FUZZ_USAGE = (
    "usage: fuzz path <harness>\n"
    "       fuzz merge <harness> --inputs <dir> -- <command>"
)
_ROOTFS_USAGE = "usage: rootfs has|stage|commit|abandon|drop <name>"
_TRIM_USAGE = (
    "usage: trim [--cap-gb <n>] [--keep-since <seconds since the epoch>]"
    " [--unless-recent]"
)
_SIZE_USAGE = "usage: size"
_USE_USAGE = "usage: use [--skip <folder name>]... <folder or file>..."
# forget's status when the store has no objects folder, so the caller
# doesn't record the work folder as swept.
_NOT_SWEPT_STATUS = 3
_FORGET_USAGE = "usage: forget [--skip <folder name>]... <folder or file>..."
_TAKE_USAGE = "usage: take --program-key <key> --exe <file>"
_PLAN_USAGE = (
    "usage: plan --image <id> --root <dir> --keys <file> --builds <file>"
    " [--shared <file>]"
)
_NOTES_USAGE = "usage: notes --program <file>.key --into <folder>"
_OBJECTS_USAGE = "usage: objects <unit>.key..."
_INPUTS_USAGE = (
    "usage: inputs --image <id> --root <dir> [--code <lines file>] -- <command>"
)
_NO_INPUTS_KEY = 3
_COMPILE_USAGE = (
    "usage: compile --unit <file>.key --deps <file> [--key-text <text>]...\n"
    "       [--image <id> --root <dir> | --lazy] [--wrap <word>]... -- <command>"
)


@dataclass(frozen=True)
class Parsed:
    """A command's options, switches and the command after ``--``."""

    options: dict[str, list[str]]
    switches: frozenset[str]
    command: list[str]

    def one(self, name: str, usage: str) -> Path:
        """Return the single value of a required option as a path."""
        values = self.options.get(name, [])
        if len(values) != 1 or not self.command:
            raise StoreError(usage)
        return Path(values[0])

    def all(self, name: str) -> list[str]:
        """Return every value of an option that may repeat."""
        return self.options.get(name, [])


def _parse(args: Sequence[str], switches: frozenset[str] = frozenset()) -> Parsed:
    """Split ``--name value`` options and switches from the command."""
    if "--" not in args:
        raise StoreError("missing -- before the command")
    index = list(args).index("--")
    options: dict[str, list[str]] = {}
    found: set[str] = set()
    words = iter(args[:index])
    for word in words:
        if word in switches:
            found.add(word)
            continue
        value = next(words, None)
        if value is None:
            raise StoreError(f"option {word} has no value")
        options.setdefault(word, []).append(value)
    return Parsed(options, frozenset(found), list(args[index + 1 :]))


def _passing_not_found(work: Callable[[], int]) -> int:
    """Run a command, turning a missing compiler into status 127."""
    try:
        return work()
    except CommandNotFoundError as err:
        print(f"store: {err}", file=sys.stderr)
        return entries.COMMAND_NOT_FOUND


def _compile(store: Path, args: Sequence[str]) -> int:
    from tools.store.units import CompileOptions, compile_unit

    parsed = _parse(args, frozenset({"--lazy"}))
    unit = parsed.one("--unit", _COMPILE_USAGE)
    deps = parsed.one("--deps", _COMPILE_USAGE)
    images, roots = parsed.all("--image"), parsed.all("--root")
    if len(images) > 1 or len(roots) > 1 or bool(images) != bool(roots):
        raise StoreError(_COMPILE_USAGE)
    return _passing_not_found(
        lambda: compile_unit(
            store,
            unit,
            deps,
            parsed.command,
            CompileOptions(
                key_text=parsed.all("--key-text"),
                image=images[0] if images else None,
                root=Path(roots[0]) if roots else None,
                lazy="--lazy" in parsed.switches,
                wrap=parsed.all("--wrap"),
            ),
        )
    )


def _inputs(store: Path, args: Sequence[str]) -> int:
    from tools.store import unit_records

    parsed = _parse(args)
    images, roots = parsed.all("--image"), parsed.all("--root")
    code = parsed.all("--code")
    if len(images) != 1 or len(roots) != 1 or len(code) > 1 or not parsed.command:
        raise StoreError(_INPUTS_USAGE)
    # Only with --code is the code key made: it reads every C or C++ file the
    # command read (W102).
    find = unit_records.inputs_keys if code else unit_records.inputs_key
    try:
        found = find(
            store,
            parsed.command,
            Path(roots[0]),
            images[0],
            os.environ,
            unit_records.Values(),
        )
    except unit_records.UnknownInputs as err:
        print(f"store: no inputs key: {err.reason}", file=sys.stderr)
        return _NO_INPUTS_KEY
    except unit_records.CannotReadError as err:
        print(f"store: no inputs key: {err}", file=sys.stderr)
        return _NO_INPUTS_KEY
    if isinstance(found, str):
        print(found)
        return 0
    # The code key, and the lines that say which file changed.
    print(found.inputs)
    print(found.code)
    lines = "".join(f"{line}\n" for line in found.lines)
    Path(code[0]).write_text(lines, encoding="utf-8", errors="surrogateescape")
    return 0


def _read(path: Path) -> bytes:
    try:
        return path.read_bytes()
    except OSError as err:
        raise StoreError(f"cannot read {path}") from err


def _plan(store: Path, args: Sequence[str]) -> int:
    from tools.store.plans import (
        ProgramKeys,
        parse_builds,
        parse_keys,
        parse_shared,
        plan,
    )

    names = frozenset({"--image", "--root", "--keys", "--builds", "--shared"})
    options, rest = _split(args, names, _PLAN_USAGE)
    if rest:
        raise StoreError(_PLAN_USAGE)
    image, root = (
        _one(options, "--image", _PLAN_USAGE),
        _one(options, "--root", _PLAN_USAGE),
    )
    keys = Path(_one(options, "--keys", _PLAN_USAGE))
    builds = Path(_one(options, "--builds", _PLAN_USAGE))
    wanted = parse_builds(_read(builds))
    own = parse_keys(_read(keys).decode("utf-8", "surrogateescape"))
    shared = {}
    if options.get("--shared"):
        shared_file = Path(_one(options, "--shared", _PLAN_USAGE))
        shared = parse_shared(_read(shared_file).decode("utf-8", "surrogateescape"))
    program_keys = {
        name: ProgramKeys(text, *shared.get(name, ("", frozenset())))
        for name, text in own.items()
    }
    for name, key in plan(store, Path(root), image, program_keys, wanted):
        print(name, key if key is not None else "-")
    return 0


def _take(store: Path, args: Sequence[str]) -> int:
    from tools.store.plans import take

    names = frozenset({"--program-key", "--exe"})
    options, rest = _split(args, names, _TAKE_USAGE)
    key, exe = (
        _one(options, "--program-key", _TAKE_USAGE),
        _one(options, "--exe", _TAKE_USAGE),
    )
    if rest:
        raise StoreError(_TAKE_USAGE)
    if take(store, key, Path(exe)):
        return 0
    print(f"store: no program {key}", file=sys.stderr)
    return 1


def _link(store: Path, args: Sequence[str]) -> int:
    from tools.store.programs import link_program

    parsed = _parse(args, frozenset({"--archive", "--lazy"}))
    program = parsed.one("--program", _LINK_USAGE)
    exe = parsed.one("--exe", _LINK_USAGE)
    return _passing_not_found(
        lambda: link_program(
            store,
            program,
            exe,
            parsed.command,
            archive="--archive" in parsed.switches,
            key_text=parsed.all("--key-text"),
            lazy="--lazy" in parsed.switches,
        )
    )


def _build(store: Path, args: Sequence[str]) -> int:
    from tools.store.builds import Build, build_entry

    parsed = _parse(args)
    names = parsed.all("--name")
    if len(names) != 1 or "/" in names[0] or not parsed.command:
        raise StoreError(_BUILD_USAGE)
    build = Build(
        name=names[0],
        prefix=parsed.one("--prefix", _BUILD_USAGE),
        stamp=parsed.one("--stamp", _BUILD_USAGE),
        inputs=[Path(name) for name in parsed.all("--input")],
        texts=parsed.all("--text"),
        tools=parsed.all("--tool"),
        afters=[Path(name) for name in parsed.all("--after")],
        command=parsed.command,
    )
    return _passing_not_found(lambda: build_entry(store, build))


def _objects(store: Path, args: Sequence[str]) -> int:
    from tools.store.units import object_files

    if not args:
        raise StoreError(_OBJECTS_USAGE)
    for found in object_files(store, [Path(name) for name in args]):
        print(found)
    return 0


def _notes(store: Path, args: Sequence[str]) -> int:
    from tools.store.programs import link_notes

    options = dict(zip(args[::2], args[1::2], strict=False))
    if len(args) != 4 or set(options) != {"--program", "--into"}:
        raise StoreError(_NOTES_USAGE)
    link_notes(store, Path(options["--program"]), Path(options["--into"]))
    return 0


def _split(
    args: Sequence[str], names: frozenset[str], usage: str = _RECORDS_USAGE
) -> tuple[dict[str, list[str]], list[str]]:
    """Split ``--name value`` options, which must be known, from the rest."""
    options: dict[str, list[str]] = {}
    rest: list[str] = []
    words = iter(args)
    for word in words:
        if not word.startswith("--"):
            rest.append(word)
            continue
        value = next(words, None)
        if word not in names or value is None:
            raise StoreError(usage)
        options.setdefault(word, []).append(value)
    return options, rest


def _one(options: dict[str, list[str]], name: str, usage: str = _RECORDS_USAGE) -> str:
    values = options.get(name, [])
    if len(values) != 1:
        raise StoreError(usage)
    return values[0]


def _records_todo(store: Path, args: Sequence[str]) -> int:
    from tools.store.records import todo

    options, rest = _split(args, frozenset({"--data", "--image"}))
    data, image = Path(_one(options, "--data")), _one(options, "--image")
    for program in todo(store, [Path(name) for name in rest], data, image):
        print(program)
    return 0


def _records_pass(store: Path, args: Sequence[str]) -> int:
    from tools.store.records import pass_key, record_pass

    names = frozenset({"--data", "--image", "--file", "--key"})
    options, rest = _split(args, names)
    files = [Path(name) for name in options.get("--file", [])]
    if "--key" in options:
        if rest or len(options["--key"]) != 1 or "--data" in options:
            raise StoreError(_RECORDS_USAGE)
        record_pass(store, options["--key"][0], files)
        return 0
    if len(rest) != 1:
        raise StoreError(_RECORDS_USAGE)
    data, image = Path(_one(options, "--data")), _one(options, "--image")
    record_pass(store, pass_key(Path(rest[0]), data, image), files)
    return 0


def _records_show(store: Path, args: Sequence[str]) -> int:
    from tools.store.records import show

    options, rest = _split(args, frozenset({"--data", "--image", "--name"}))
    data, image = Path(_one(options, "--data")), _one(options, "--image")
    name = _one(options, "--name")
    for program, key, found in show(
        store, [Path(path) for path in rest], data, image, name
    ):
        print(program, key, found if found is not None else "-")
    return 0


def _records_file(store: Path, args: Sequence[str]) -> int:
    from tools.store.records import record_file

    if len(args) != 2:
        raise StoreError(_RECORDS_USAGE)
    found = record_file(store, args[0], args[1])
    if found is not None:
        print(found)
    return 0


def _records_key(args: Sequence[str]) -> int:
    from tools.store.records import text_key

    options, rest = _split(args, frozenset({"--text", "--file"}))
    if rest:
        raise StoreError(_RECORDS_USAGE)
    files = [Path(name) for name in options.get("--file", [])]
    print(text_key(options.get("--text", []), files))
    return 0


def _records(store: Path, args: Sequence[str]) -> int:
    if not args:
        raise StoreError(_RECORDS_USAGE)
    command, rest = args[0], args[1:]
    if command == "todo":
        return _records_todo(store, rest)
    if command == "pass":
        return _records_pass(store, rest)
    if command == "show":
        return _records_show(store, rest)
    if command == "file":
        return _records_file(store, rest)
    if command == "key":
        return _records_key(rest)
    raise StoreError(_RECORDS_USAGE)


def _vendor_prune(store: Path, args: Sequence[str]) -> int:
    from tools.store.vendor import prune

    dry_run = "--dry-run" in args
    rest = [word for word in args if word != "--dry-run"]
    if "--keep" not in rest:
        if rest:
            raise StoreError(_VENDOR_USAGE)
        keep: list[str] = []
    else:
        if rest.index("--keep") != 0:
            raise StoreError(_VENDOR_USAGE)
        keep = rest[1:]
        if not keep:
            raise StoreError(_VENDOR_USAGE)
    for name in prune(store, keep, dry_run=dry_run):
        print(f"vendor {name}")
    return 0


def _vendor(store: Path, args: Sequence[str]) -> int:
    from tools.store.vendor import fill, missing

    if not args:
        raise StoreError(_VENDOR_USAGE)
    command, rest = args[0], args[1:]
    if command == "missing":
        for name in missing(store, rest):
            print(name)
        return 0
    if command == "fill":
        if len(rest) < 3 or rest[1] != "--":
            raise StoreError(_VENDOR_USAGE)
        return _passing_not_found(lambda: fill(store, rest[0], rest[2:]))
    if command == "prune":
        return _vendor_prune(store, rest)
    raise StoreError(_VENDOR_USAGE)


def _seed_prune(store: Path, args: Sequence[str]) -> int:
    from tools.store import seeds

    if len(args) % 2 or not set(args[::2]) <= {"--keep"}:
        raise StoreError(_SEED_USAGE)
    for commit in seeds.seed_prune(store, args[1::2]):
        print(f"seed {commit}")
    return 0


def _seed_list(store: Path, args: Sequence[str]) -> int:
    from tools.store import seeds

    if args:
        raise StoreError(_SEED_USAGE)
    for commit in seeds.seed_list(store):
        print(commit)
    return 0


def _seed_prepare(store: Path, args: Sequence[str]) -> int:
    from tools.store import seeds

    if len(args) != 1:
        raise StoreError(_SEED_USAGE)
    seeds.seed_prepare(store, args[0], sys.stdin.buffer)
    return 0


def _seed_publish(store: Path, args: Sequence[str]) -> int:
    from tools.store import seeds

    if len(args) != 1:
        raise StoreError(_SEED_USAGE)
    seeds.seed_publish(store, args[0])
    return 0


def _seed_abandon(store: Path, args: Sequence[str]) -> int:
    from tools.store import seeds

    if args:
        raise StoreError(_SEED_USAGE)
    seeds.seed_abandon(store)
    return 0


_SEED_COMMANDS: dict[str, Callable[[Path, Sequence[str]], int]] = {
    "list": _seed_list,
    "prune": _seed_prune,
    "prepare": _seed_prepare,
    "publish": _seed_publish,
    "abandon": _seed_abandon,
}


def _seed(store: Path, args: Sequence[str]) -> int:
    handler = _SEED_COMMANDS.get(args[0]) if args else None
    if handler is None:
        raise StoreError(_SEED_USAGE)
    return handler(store, args[1:])


def _fuzz_path(store: Path, args: Sequence[str]) -> int:
    from tools.store import corpora

    if len(args) != 1:
        raise StoreError(_FUZZ_USAGE)
    found = corpora.current(store, args[0])
    if found is not None:
        print(found)
    return 0


def _fuzz_merge(store: Path, args: Sequence[str]) -> int:
    from tools.store import corpora

    if not args or args[0].startswith("-"):
        raise StoreError(_FUZZ_USAGE)
    parsed = _parse(args[1:])
    inputs = parsed.one("--inputs", _FUZZ_USAGE)
    try:
        done = corpora.merge(store, args[0], inputs, parsed.command)
    except CorpusError as err:
        print(f"store: {err}", file=sys.stderr)
        return 1
    print(f"added {done.added} inputs {done.total} over {int(done.over)}")
    return 0


def _fuzz(store: Path, args: Sequence[str]) -> int:
    if args and args[0] == "path":
        return _fuzz_path(store, args[1:])
    if args and args[0] == "merge":
        return _fuzz_merge(store, args[1:])
    raise StoreError(_FUZZ_USAGE)


def _rootfs(store: Path, args: Sequence[str]) -> int:
    from tools.store import seeds

    if len(args) != 2:
        raise StoreError(_ROOTFS_USAGE)
    command, name = args
    if command == "has":
        return 0 if seeds.rootfs_has(store, name) else 1
    if command == "stage":
        seeds.rootfs_stage(store, name, sys.stdin.buffer)
    elif command == "commit":
        seeds.rootfs_commit(store, name)
    elif command == "abandon":
        seeds.rootfs_abandon(store, name)
    elif command == "drop":
        seeds.rootfs_drop(store, name)
    else:
        raise StoreError(_ROOTFS_USAGE)
    return 0


def _cap_gb(args: Sequence[str], usage: str) -> int:
    """Return the cap from ``--cap-gb`` or the environment, or the default."""
    from tools.store import trim

    if args and (len(args) != 2 or args[0] != "--cap-gb"):
        raise StoreError(usage)
    value = args[1] if args else os.environ.get(trim.CAP_VARIABLE)
    return trim.parse_cap(value)


def _trim_options(args: Sequence[str]) -> tuple[int, float | None, bool]:
    """Return the cap, the keep-since time and the --unless-recent flag."""
    options: dict[str, str] = {}
    rest = list(args)
    unless_recent = "--unless-recent" in rest
    if unless_recent:
        rest.remove("--unless-recent")
    while rest:
        if len(rest) < 2 or rest[0] not in ("--cap-gb", "--keep-since"):
            raise StoreError(_TRIM_USAGE)
        if rest[0] in options:
            raise StoreError(_TRIM_USAGE)
        options[rest[0]] = rest[1]
        rest = rest[2:]
    cap_args = ["--cap-gb", options["--cap-gb"]] if "--cap-gb" in options else []
    cap = _cap_gb(cap_args, _TRIM_USAGE)
    since = options.get("--keep-since")
    if since is None:
        return cap, None, unless_recent
    if not since.isdecimal() or not since.isascii():
        raise StoreError(_TRIM_USAGE)
    return cap, float(since), unless_recent


def _trim(store: Path, args: Sequence[str]) -> int:
    from tools.store import trim

    cap, keep_since, unless_recent = _trim_options(args)
    if unless_recent and trim.trimmed_lately(store, cap_gb=cap):
        return 0
    done = trim.trim(store, cap_gb=cap, keep_since=keep_since)
    if done.removed:
        print(
            f"store: trimmed {done.removed} entries, {trim.format_gb(done.freed)} GB;"
            f" {trim.format_gb(done.size)} GB of {cap} GB"
        )
    if done.over:
        print(
            f"store: {trim.format_gb(done.size)} GB is over the cap of {cap} GB in"
            f" pass records and entries used in the last hour;"
            f" raise {trim.CAP_VARIABLE}",
            file=sys.stderr,
        )
    return 0


def _roots_and_skip(
    args: Sequence[str], usage: str
) -> tuple[list[Path], frozenset[str]]:
    """Return the folders or files given and the folder names to skip."""
    skip: set[str] = set()
    roots: list[Path] = []
    words = iter(args)
    for word in words:
        if word == "--skip":
            name = next(words, None)
            if name is None:
                raise StoreError(usage)
            skip.add(name)
        else:
            roots.append(Path(word))
    if not roots:
        raise StoreError(usage)
    return roots, frozenset(skip)


def _use(store: Path, args: Sequence[str]) -> int:
    from tools.store.marks import mark_used

    roots, skip = _roots_and_skip(args, _USE_USAGE)
    mark_used(store, roots, skip)
    return 0


def _forget(store: Path, args: Sequence[str]) -> int:
    from tools.store.marks import forget_gone

    roots, skip = _roots_and_skip(args, _FORGET_USAGE)
    if forget_gone(store, roots, skip) is None:
        return _NOT_SWEPT_STATUS
    return 0


def _size(store: Path, args: Sequence[str]) -> int:
    from tools.store import trim

    if args:
        raise StoreError(_SIZE_USAGE)
    cap = trim.parse_cap(os.environ.get(trim.CAP_VARIABLE))
    print(f"store {trim.format_gb(trim.size(store))} GB of {cap} GB")
    return 0


_PYTHON_KEY_USAGE = "usage: python-key <file>"


def _python_key(_store: Path, args: Sequence[str]) -> int:
    """Print the key of a Python file's code (mutation-speed R2)."""
    from tools.store.code_tree import code_tree
    from tools.store.key import python_key

    if len(args) != 1:
        raise StoreError(_PYTHON_KEY_USAGE)
    text = _read(Path(args[0])).decode("utf-8", "surrogateescape")
    try:
        print(python_key(code_tree(text)))
    except SyntaxError as err:
        raise StoreError(f"{args[0]} does not parse: {err.msg}") from err
    return 0


_COMMANDS: dict[str, Callable[[Path, Sequence[str]], int]] = {
    "compile": _compile,
    "inputs": _inputs,
    "link": _link,
    "plan": _plan,
    "take": _take,
    "build": _build,
    "notes": _notes,
    "objects": _objects,
    "records": _records,
    "vendor": _vendor,
    "seed": _seed,
    "fuzz": _fuzz,
    "rootfs": _rootfs,
    "trim": _trim,
    "use": _use,
    "forget": _forget,
    "size": _size,
    "python-key": _python_key,
}


def _run(store: Path, command: str, args: Sequence[str]) -> int:
    handler = _COMMANDS.get(command)
    if handler is None:
        raise StoreError(f"unknown command '{command}'")
    return handler(store, args)


def main(argv: Sequence[str]) -> int:
    """Run one command of the store.

    Returns:
        The command's status, which a failed command passes through, or 2
        for a usage error, after printing ``store: <message>``.
    """
    try:
        if len(argv) < 3 or argv[0] != "--store":
            raise StoreError(_USAGE)
        store = Path(argv[1])
        entries.make_top_folders(store)
        return _run(store, argv[2], argv[3:])
    except StoreError as err:
        print(f"store: {err}", file=sys.stderr)
        return 2
