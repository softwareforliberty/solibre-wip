"""The recorder's rules: which recorded accesses are the program's inputs."""

from __future__ import annotations

from tools.inputtrace.inputs import Access, Event, Input, Kind, inputs


def _inside(path: str) -> bool:
    return path.startswith("/os/")


def _events_to_inputs(*events: Event) -> list[Input]:
    return inputs(events, _inside)


# Covers: gate-speed-3 R15
def test_a_file_read_is_content() -> None:
    assert _events_to_inputs(Event(Kind.READ, "/os/a", True)) == [
        Input(Access.CONTENT, "/os/a")
    ]


# Covers: gate-speed-3 R15
def test_a_program_run_is_content() -> None:
    assert _events_to_inputs(Event(Kind.EXEC, "/os/build/t", True)) == [
        Input(Access.CONTENT, "/os/build/t")
    ]


# Covers: gate-speed-3 R15
def test_a_folder_listed_is_a_listing() -> None:
    assert _events_to_inputs(Event(Kind.LIST, "/os/d", True)) == [
        Input(Access.LISTING, "/os/d")
    ]


# Covers: gate-speed-3 R15
def test_a_stat_is_presence() -> None:
    assert _events_to_inputs(Event(Kind.STAT, "/os/a", True)) == [
        Input(Access.PRESENCE, "/os/a")
    ]


# Covers: gate-speed-3 R30
def test_a_stat_that_did_not_follow_links_is_presence_of_the_link() -> None:
    assert _events_to_inputs(Event(Kind.STAT, "/os/l", True, follow=False)) == [
        Input(Access.PRESENCE_LINK, "/os/l")
    ]


# Covers: gate-speed-3 R15
def test_a_failed_call_of_any_kind_is_presence() -> None:
    failed = [Event(kind, f"/os/{kind.value}", False) for kind in Kind]
    assert _events_to_inputs(*failed) == [
        Input(Access.PRESENCE, f"/os/{name}")
        for name in ("exec", "list", "read", "stat", "write")
    ]


# Covers: gate-speed-3 R15
def test_a_failed_stat_that_did_not_follow_is_presence() -> None:
    assert _events_to_inputs(Event(Kind.STAT, "/os/l", False, follow=False)) == [
        Input(Access.PRESENCE, "/os/l")
    ]


# Covers: gate-speed-3 R15
def test_a_path_a_write_touched_is_no_input_whatever_else_it_did() -> None:
    events = (
        Event(Kind.READ, "/os/a", True),
        Event(Kind.STAT, "/os/a", True),
        Event(Kind.WRITE, "/os/a", True),
        Event(Kind.LIST, "/os/a", True),
        Event(Kind.EXEC, "/os/a", True),
        Event(Kind.READ, "/os/b", True),
    )
    assert _events_to_inputs(*events) == [Input(Access.CONTENT, "/os/b")]


# Covers: gate-speed-3 R30
def test_only_paths_inside_count() -> None:
    events = (
        Event(Kind.READ, "/usr/lib/libc.so.6", True),
        Event(Kind.READ, "/os/a", True),
    )
    assert _events_to_inputs(*events) == [Input(Access.CONTENT, "/os/a")]


# Covers: gate-speed-3 R30
def test_inside_is_asked_of_each_path() -> None:
    def inside(path: str) -> bool:
        return path == "/elsewhere/link"

    assert inputs([Event(Kind.READ, "/elsewhere/link", True)], inside) == [
        Input(Access.CONTENT, "/elsewhere/link")
    ]


# Covers: gate-speed-3 R15
def test_the_same_access_twice_is_one_input_and_they_come_sorted() -> None:
    events = (
        Event(Kind.READ, "/os/b", True),
        Event(Kind.STAT, "/os/b", True),
        Event(Kind.READ, "/os/a", True),
        Event(Kind.READ, "/os/b", True),
    )
    assert _events_to_inputs(*events) == [
        Input(Access.CONTENT, "/os/a"),
        Input(Access.CONTENT, "/os/b"),
        Input(Access.PRESENCE, "/os/b"),
    ]
