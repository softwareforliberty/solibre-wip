"""Unit records: what a unit's preprocessing read, and the object it led to.

A unit record finds a unit's object without preprocessing the unit again
(ADR 0012). This module reaches the inputs recorder only through its
library, the one import below.
"""

from __future__ import annotations

from tools.inputtrace import library

Inputs = list[library.Input]
