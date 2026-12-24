# How-to guides

Each guide does one task and assumes you have read the
[tutorial](tutorial.md).

## Allocate through your own port

Derive from `MemoryPort` and give two calls. `Allocate` returns a block aligned
for any standard type, or nothing when it can't, never a null pointer; `Free`
gives back a block `Allocate` gave, with the size it was asked for.

```cpp
class Arena final : public solibre::memory::MemoryPort {
 public:
  std::optional<void *> Allocate(std::size_t bytes) override;
  void Free(void *memory, std::size_t bytes) override;
};
```

A container keeps a pointer to its port, so the port outlives every container
made over it.

## Test a failed allocation

Make a port that fails the allocation you choose, over the heap, and check the
code under test refuses and changes nothing. A test of the library itself does
this with `FailingMemory` in `tests/support/cxx/failing_memory.h`, which fails
the allocation numbered `fail_at` and every one after it, and counts the memory
live so a test sees a leak.

```cpp
FailingMemory memory(/*fail_at=*/0);
FallibleVector<int> values(memory);
CHECK(!values.PushBack(1));
CHECK(values.size() == 0);
```

## Make room once, then add without failing

`Reserve` makes room for a count in all and says whether it could.
`PushReserved` and `InsertReserved` after it, up to that count, cannot fail,
which is how a caller makes a change that must not stop half way: reserve
first, change after.

```cpp
if (!values.Reserve(values.size() + added.size())) {
  return false;
}
for (const int value : added) {
  values.PushReserved(value);
}
```

## Build a fixed array

`FallibleArray<T>::Build(memory, size, make)` allocates once and calls
`make(index)` for each value; it returns false, keeping the old array, when
there is no memory.
