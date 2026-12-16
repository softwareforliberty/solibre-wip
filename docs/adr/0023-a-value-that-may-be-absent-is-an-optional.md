# 23. A value that may be absent is an optional

In the toolkit's public API, a value that may be absent is a
`std::optional`, and a reference that may be absent a
`std::optional<std::reference_wrapper<T>>`, since C++23 has no
`optional<T&>`. It is never a null pointer, a sentinel such as `-1` or an
empty string, or a `bool` with an out value. `std::expected` stays where
an error says why. So a dialog answers `std::optional` of the app's own
value, every way of choosing nothing answering none, and a dialog that
couldn't be shown is a `std::expected` error, never a cancel (toolkit-parts
R37 to R41).

## Considered options

- **Null pointers and sentinels, as on master:** the type doesn't say a
  value may be missing, so a caller forgets to check, and each call picks
  its own sentinel.
- **A button index as a dialog's answer** (GTK's `-1`, Qt's `bool *ok`):
  reordering buttons changes what code reads, and cancel has several
  spellings.

## Consequences

- The calls on master that broke the rule change, as toolkit-parts'
  design lists them, and every app calling them follows.
- A reviewer refuses a new public call that takes or gives a nullable
  pointer or a sentinel.
