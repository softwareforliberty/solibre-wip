# Tutorial: a list of names that can run out of memory

You will keep a list of names in a `FallibleVector` and a `FallibleText`, and see
what a full memory does to them. It takes about five minutes. You need the source
tree.

## 1. Include the header

```cpp
#include <solibre/memory/memory.h>

using solibre::memory::FallibleText;
using solibre::memory::FallibleVector;
using solibre::memory::HeapMemory;
```

## 2. Make a vector over the heap

`HeapMemory()` is the process's heap as a port. A container takes the port it
allocates from, which must outlive it.

```cpp
FallibleVector<int> ages(HeapMemory());
```

## 3. Add values, and read the answer

Every call that may allocate says whether it did.

```cpp
if (!ages.PushBack(41)) {
  // No memory: `ages` is as it was. Tell the user; do not carry on.
}
```

A refused call changes nothing, so you can drop the work and go on.

## 4. Keep text

```cpp
FallibleText name(HeapMemory());
if (!name.Assign("Ada")) {
  // `name` still holds what it held before.
}
```

## 5. Read the values

The containers have the standard ones' lower-case `begin`, `end`, `size` and
`data`, so a range-for and the standard algorithms work.

```cpp
for (const int age : ages) { /* ... */ }
```

## Next

- [The how-to guides](how-to.md) show your own port and a failing one for tests.
- [The reference](reference.md) lists every type and call.
