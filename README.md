# You can play Tetris forever

No hold. No next piece. Someone who wants you dead picks the order of every bag. You still never lose.

**[Try to beat it](GAME_LINK)**

## The claim

10x20 board, standard 7-bag. Each turn the opponent sends any piece left in the bag. You turn it, pick a column and drop it. There is a way to play that never tops out.

As far as we know this wasn't known before. If it was, open an issue and we'll credit it.

## The proof

A table of 262,077,149 positions. Every piece the opponent can send from any of them has a move to another position in the table. The empty board is in the table, so the game never ends.

The program that checks the table is proven correct in [Rattle](RATTLE_LINK). You have to trust Rattle and one file, [`Rules.antt`](never/specs/Rules.antt): 125 lines that say what Tetris is. You don't have to trust the search, the table or us.

```
$ nohold --threads 8 winning.tab
YES. PROVEN: with this strategy the player never loses, without hold or preview (616652116 places in the table).
```

## Check it

```
bazel build //never //nevercli:nohold       # checks the proof, builds the checker
./convert winning.bin winning.tab           # adds mirror images and replies
bazel-bin/nevercli/nohold --threads 8 winning.tab
```

Needs 40 GB of memory. The last step takes 2 minutes on 8 threads, the one before it 20.

`fullcheck.cpp` is a second checker that shares no code with the first.

## How it was found

1. Take a billion Tetris stacks, picked by a small neural net.
2. Throw out every stack where the opponent can force you off the list.
3. Repeat until nothing gets thrown out. 10 million were left, and the empty board was one of them.
4. Shrink.

It took about 80 rounds on one rented graphics card.

For most of that day the answer was "nothing survives". The code had banned a legal move: a piece may cover a hole if the same drop clears the row on top of it. Fixing that flipped the answer.

## Who did it

A person picked the question and turned down the easier versions. Claude did the search, the code and the proof.

Related: [tetris-killer](https://github.com/PabloRaigoza/tetris-killer) plays forever scoring only Tetrises, with hold. [Hatetris](https://qntm.org/hatetris) sends you the worst piece it can.
