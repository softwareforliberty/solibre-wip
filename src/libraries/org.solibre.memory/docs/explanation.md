# Explanation

## Why not `std::vector`

The system builds with `-fno-exceptions`. A `std::vector` or `std::string` that
can't allocate then aborts the program, which for a document is the user's
unsaved work. The containers here say so instead, and a caller drops the
change and tells the user. That is ADR 0026, and why no `std::` container holds
an app's data.

## Why a port

A test can't make `malloc` fail on the third call. A port can: `FailingMemory`
fails the allocation a test chooses, and every path that reaches it is
checked, with the live bytes counted so a refused change that leaks is a
failed test.

## Why a library of its own

The port began as a toolkit header. The undo library takes its memory through
the port and may name no toolkit header (ADR 0034), and Spreadsheet's sheet
allocates through it too, so it left the toolkit, as ADR 0036 records. It is
header-only: its bundle installs its manifest alone, so no program's list of
needed libraries grows, and the standard library is all it names.

Nothing else is in it, so an app that wants a fallible container pays for a
header, not a toolkit.
