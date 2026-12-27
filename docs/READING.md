# Brief for readers: finding ACE chances in a listing

For an AI agent (or a person) that reads the disassembly of a game. This is step 1 of the flow in the [README](../README.md).

**Goal:** find places where a *player*, with controllers only from power-on or with a password that can be typed, can make the unmodified game run RAM, the pad bytes or a wrong routine as code. Best of all: a way to the game's own ending. Read the code, not just the output of a search.

**What you have**

- `work/<game>/listing.html` and `listing.json`: rob's listing, made by `./detective scan` or `./detective tables`.
- `./detective tables game.nes`: jumps whose index is not checked. A cheap starting point, not a list of bugs.
- `third_party/rob/ANNOTATING.md`: how to test what a routine or a RAM address does. Names in a label file (`--labels`) make the tables and the scan more useful.

**Four kinds that worked**

1. *Endless reread.* The pad routine runs inside the NMI and reads again without a limit while the two readings differ or opposite directions are held. NMIs nest, each one takes some bytes of stack, the stack wraps, and a return goes to an overwritten address.
2. *Missing direction.* The direction bits index a jump table that has no entry for Left+Right or Up+Down.
3. *Impossible value.* A direction, aim or object type that the game never expects leads past the end of a table, and level data or object positions run as code.
4. *Password.* The check sum is tested, the stage number or object type inside is not.

**Look in this order**

- **A. The pad routine.** Endless loops (compare two readings, reject opposites, rereads against DMC errors). Do they sit in an NMI that can nest? What does the main loop do then?
- **B. Every use of the direction bits as an index** (`AND #$0F`, `#$03`, `#$0C`, then a table, the RTS trick or `JMP (ptr)`). Which entries exist for 3, 7 and 11 to 15? Speeds read past the end of a table count, too, if they move an object out of its range.
- **C. Dispatchers** (RTS trick, `JMP (ptr)`, tables after a `JSR`) with an index from RAM and no check. Who can set it? Password, save, level select, object type, menu cursor, counters that run past a limit.
- **D. Writes without an end.** Name entry, text and sprite buffers, use of the stack for copies, recursion, positions as an index.
- **E. Passwords.** Which decoded bytes are not checked for their range?

Then: where would the jump land? In RAM? Which bytes are there, and are the pads among them? Is there an ending routine to aim at?

**Report honestly**

- "Read" means seen in the code. "Tested" means it was run. Memory writes (`poke:`) only make leads; they prove nothing about what a player can do.
- Follow the bytes. Open the table past its end and give the real address that the game would jump to.
- Do not report an unchecked table whose index you cannot show the player can set. Just count those.
- For each candidate: addresses, how the player does it, where it lands, what is on the way, the ending routine, confidence (high, medium, low), and the next test.
