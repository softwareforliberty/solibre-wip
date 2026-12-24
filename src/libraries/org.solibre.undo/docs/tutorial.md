# Tutorial: a number you can undo

You will keep a number, change it, and undo and redo the changes with an
`UndoStack`. It takes about ten minutes. You need a C++23 compiler and the
library's include folder.

## 1. Make a stack

```cpp
#include <solibre/undo/undo_stack.h>

solibre::undo::UndoStack stack;   // takes memory from the heap
```

A stack needs no application and no window. Give it a `memory::MemoryPort` to
control where it allocates, such as a fake that fails on demand in a test.

## 2. Change the number and register how to restore it

A step is a reversal: a function that undoes a change and gives
`UndoResult::kChanged`. The reversal registers the change back, so what was
the undo becomes the redo.

```cpp
struct Number {
  solibre::undo::UndoStack *stack;
  int value = 0;

  void Set(int next) {
    [[maybe_unused]] const auto kept =
        stack->Register("Set", Restorer(value));
    value = next;
  }
  std::function<solibre::undo::UndoResult()> Restorer(int old) {
    return [this, old] {
      [[maybe_unused]] const auto again =
          stack->Register("Set", Restorer(value));
      value = old;
      return solibre::undo::UndoResult::kChanged;
    };
  }
};
```

`Register` gives a `std::expected<void, Error>`: `kNoMemory` when the stack
cannot hold the step, `kOutOfRange` for a name that is not 1 to 59 bytes of
display text.

## 3. End the turn

Registrations in one turn join into one step, named for the first. The app
ends the turn:

```cpp
number.Set(5);
number.Set(6);
stack.EndTurn();   // one step, named "Set"
```

The toolkit ends the turn of every stack its windows use, so an app with the
toolkit never calls `EndTurn` itself.

## 4. Undo and redo

```cpp
stack.Undo();      // value is 0 again; CanRedo() is true
stack.Redo();      // value is 6
```

Both give `std::expected<void, Error>`.

## Next

[The how-to guides](how-to.md) show groups, limits and the clean mark.
