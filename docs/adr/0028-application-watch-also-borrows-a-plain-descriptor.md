# 28. Application::Watch also borrows a plain descriptor

A toolkit app must watch descriptors it doesn't own, such as a Config's,
which the config library owns and closes, and the library sits below the
toolkit, so it can't hand out an `OwnedFd` (ADR 0026). So `Application`
gains `Watch(int descriptor, on_readable)`, which borrows a descriptor
owned elsewhere that must outlive the watch, beside the `OwnedFd` form,
which now calls it. `OwnedFd` stays the one public owned-descriptor class
(toolkit-parts R59): an app still holds its own descriptors in one.

## Considered options

- **A `BorrowedFd` type for `Watch`:** a second descriptor type in the
  public API that carries nothing an `int` doesn't, and that the
  owned-descriptor gate rule would have to tell apart from an owner.
- **`dup` the Config's descriptor into an `OwnedFd`:** the copy could
  outlive the Config, and keeps the epoll open after the Config closes.
- **Wrap the Config's descriptor in an `OwnedFd` and `Release` it before
  destruction:** every path that misses the release closes the library's
  descriptor under it.
