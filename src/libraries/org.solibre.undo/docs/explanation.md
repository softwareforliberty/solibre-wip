# Explanation

## Why a library with no toolkit

An undo stack is a list of reversals and some rules about naming and
grouping. Nothing in it needs a window, a menu or an event loop, so it is its
own public library: an app that wants undo with no toolkit links it alone, and
the toolkit, which used to hold the stack, now links the same one. What was
the toolkit's dependency on a stack is the toolkit's use of it: it ends each
turn, shows the names in its Edit menu, and lets a window's fields share the
stack of the window.

## Turns

The stack knows no event loop, so the owner ends each turn with `EndTurn`.
Registrations of one turn join into one step, so one user action is one undo
however many changes it made. The toolkit ends the turn of every stack in use
at the end of each of its own turns.

## A reversal registers its opposite

An undo is a change, and a change registers its own reversal. So the reversal
of a step registers, while it runs, the step that reverses it: the redo. The
stack holds the room for that step before it runs the reversal, so an undo
that has begun cannot fail for want of memory.

## Stand-ins

A component other than the app may keep steps on the app's stack, such as the
toolkit's text fields. `StandIns` is the hook for it: steps that are never
grouped or paused, are named by a key the component chooses and can drop by
key, and an `OnBreak` handler that runs when the app registers a step of its
own, so the component ends its own run of typing. The component calls `Reset`
before it goes, since its steps' reversals name it.

## Ownership

The owner of a stack outlives whatever uses it. A toolkit window lets go of
its stack when it closes, so a document's stack may go once its window has
closed.
