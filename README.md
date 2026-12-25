# You can play Tetris forever

No hold. No next piece. Someone who wants you dead picks the order of every bag. You still never lose.

**[Try to beat it](https://monism123.github.io/tetris-forever/)**

## The claim

10x20 board, standard 7-bag. Each turn the opponent sends any piece left in the bag. You turn it, pick a column and drop it. There is a way to play that never tops out.

As far as we know this wasn't known before. If it was, open an issue and we'll credit it.

## The proof

A table of 262,077,149 positions. Every piece the opponent can send from any of them has a move to another position in the table. The empty board is in the table, so the game never ends.

The program that checks the table is proven correct in [Rattle](https://github.com/anthropics/rattle). You have to trust Rattle and one file, [`Rules.antt`](never/specs/Rules.antt): 125 lines that say what Tetris is. You don't have to trust the search, the table or us.

```
$ nohold --threads 8 winning.tab
YES. PROVEN: with this strategy the player never loses, without hold or preview (616652116 places in the table).
```

## Check it

Linux, 40 GB of memory. Put [Rattle](https://github.com/anthropics/rattle) in a folder next to this one, then:

```
bazel build //never //nevercli:nohold       # checks the proof, builds the checker

wget https://github.com/monism123/tetris-forever/releases/download/table/winning_262077149.bin.xz
xz -d winning_262077149.bin.xz
g++ -O2 -std=c++20 -pthread nevercli/tools/convert.cpp -o convert
./convert winning_262077149.bin winning.tab           # adds mirror images and replies
bazel-bin/nevercli/nohold --threads 8 winning.tab
```

The last step takes 2 minutes on 8 threads, the one before it 20.

Don't trust Rattle? `fullcheck.cpp` is a second checker in plain C++. It went through all 818,526,045 questions and agrees:

```
g++ -O3 -std=c++17 -pthread fullcheck.cpp -o fullcheck
./fullcheck winning_262077149.bin 8
```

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
