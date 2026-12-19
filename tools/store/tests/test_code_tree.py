"""A Python source's code as text: what it covers, and what it leaves out."""

# Covers: mutation-speed R2
from __future__ import annotations

from tools.store.code_tree import code_tree

_SCORER = '''"""Score a report."""

import sys


def score(count: int) -> int:
    """Return the score."""
    return count * 2  # doubled
'''


def test_a_code_tree_leaves_out_comments_docstrings_and_layout() -> None:
    rewritten = '''"""Score a report, with another docstring."""
# A new comment.
import sys



def score(count: int) -> int:
    """Return the score, said again."""

    return count * 2
'''

    assert code_tree(rewritten) == code_tree(_SCORER)


def test_a_code_tree_covers_the_code() -> None:
    changed = _SCORER.replace("count * 2", "count * 3")

    assert code_tree(changed) != code_tree(_SCORER)


def test_a_body_of_only_a_docstring_keys_as_an_empty_one() -> None:
    only = 'def f() -> None:\n    """Nothing."""\n'
    empty = "def f() -> None:\n    pass\n"

    assert code_tree(only) == code_tree(empty)


def test_a_string_that_is_not_first_in_its_body_is_code() -> None:
    first = 'def f() -> None:\n    x = 1\n    "kept"\n'
    second = 'def f() -> None:\n    x = 1\n    "other"\n'

    assert code_tree(first) != code_tree(second)
