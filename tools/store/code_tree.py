"""A Python source's code, as text: its syntax tree less what doesn't run.

Comments, blank lines, layout and the docstrings of the module, its classes
and its functions leave the text as it was; any change of the code changes
it (mutation-speed R2). The store keys it with ``key.python_key``, which
stays pure: it hashes text and parses nothing.
"""

from __future__ import annotations

import ast

_DOCUMENTED = (ast.Module, ast.ClassDef, ast.FunctionDef, ast.AsyncFunctionDef)


def _without_docstring(body: list[ast.stmt]) -> list[ast.stmt]:
    first = body[0] if body else None
    if (
        isinstance(first, ast.Expr)
        and isinstance(first.value, ast.Constant)
        and isinstance(first.value.value, str)
    ):
        return body[1:] or [ast.Pass()]
    return body


def code_tree(source: str) -> str:
    """Return the text of a source's syntax tree, less its docstrings.

    Raises:
        SyntaxError: The source doesn't parse.
    """
    tree = ast.parse(source)
    for node in ast.walk(tree):
        if isinstance(node, _DOCUMENTED):
            node.body = _without_docstring(node.body)
    return ast.dump(tree, include_attributes=False)
