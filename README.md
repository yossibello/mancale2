# Mancale 2

Mancala in the terminal: you against the computer.

```
make          # builds ./mancala
./mancala     # you play pits 7-12 and move first; type -N to undo your last N moves
make test     # builds and runs ./tests
```

Needs a C++17 compiler (g++ or clang++). Plain C++ only, so it also builds with Visual Studio.

## Rules

```
       12  11  10   9   8   7    <- your pits
   13                          6  <- stores (13 is yours, 6 the computer's)
        0   1   2   3   4   5    <- computer
```

- 6 stones in each pit. Sow one stone per pocket counter-clockwise, skipping the other side's store.
  With 13 or more stones the starting pit gets a stone on each lap.
- Last stone lands in one of your own pits that already had stones: pick them all up and keep sowing.
- Last stone lands in one of your own empty pits: it and the pit across go to your store.
- Last stone lands in a store or on the other side: the move ends (no extra turns).
- A side with no stones passes. The game ends when a store has more than 36 stones, or no stones are left in the pits.

## How it works

**A move without a loop over stones** ([board.cpp](board.cpp)). For every starting pit and stone count, a table built
at compile time holds how many stones each pocket receives and where the last one lands. The board is 16 bytes
(14 pockets + 2 spare), so a whole sowing is: empty the pit, then add the table row with two 64-bit additions.
No pocket can exceed 72, so no byte ever carries into the next.

**The computer** ([search.cpp](search.cpp)) uses alpha-beta search, one ply deeper at a time until 1 second is used
(about 17-20 plies). Moves that bank the most stones are tried first, which lets alpha-beta skip most of the tree.

**Threads**: at each node the first move is searched alone; its score is the bound the other moves need. Only then
are the other moves shared with free threads ("young brothers wait"). Threads come from a pool started once per
move, a thread waiting for helpers lends its place to another, and a cutoff stops all searches below that node.
On a 32-core machine, 16 threads reach depth 19 about 5 times faster than one thread.

**Tests** ([tests.cpp](tests.cpp)) compare the move with a stone-by-stone version (whole game tree to depth 8,
1M random boards), and the search with plain minimax on 1, 2 and 8 threads.
