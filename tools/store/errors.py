"""The store's errors."""

from __future__ import annotations


class StoreError(Exception):
    """A misuse of the store."""


class CommandNotFoundError(StoreError):
    """The command the store was asked to run does not exist."""


class CorpusError(Exception):
    """A fuzz corpus could not be kept; the merge published nothing."""
