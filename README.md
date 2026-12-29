```text
  $0300  00 62 00 3F BA 00 00 EF 00 00 C3 04 B1 BD A5 7A
  $0310  0E 00 34 00 00 00 70 .------------. 81 71 42 EB
  $0320  00 61 00 44 00 00  .'              '.  12 53 1D
  $0330  00 78 00 00 74 00 /     41 43 45     \ 4C D7 82
  $0340  00 1C 00 00 F6   |      A  C  E       |   66 00
  $0350  3A AB 14 00 00 26 \                  / 15 00 E2
  $0360  18 00 00 00 6A 00  '.              .'  01 A0 07
  $0370  00 00 EC AC 00 4B 00 '------------'\\  57 87 1E
  $0380  00 00 F5 00 1A 29 E7 AA 00 00 00   \\  AF 00 AD
                                             \\     PC = $0338
                                              \\    You are not supposed to be in here.
                                               \_\

  A C E - V E N T U R A - N E S - D E T E C T I V E
  Arbitrary code execution, sniffed out one wild jump at a time.
```

The three bytes under the magnifying glass, `41 43 45`, are "ACE" in ASCII.

# ace-ventura-nes-detective

Plays NES games with random button presses and reports when the processor runs code it should not.

**What is ACE?** Arbitrary code execution means that a game runs data as if it were part of its program. If the player controls that data, with the controllers, a password or the positions of enemies, the player can write a small program into the running game and, for example, jump straight to the ending. This happens in the unmodified game, without a cheat device; it needs a bug that sends the processor to the wrong place, and this program looks for such bugs.

Made by AI agents (Claude) under human direction. You need your own legally made copies of the games; none are included. Not affiliated with or endorsed by Nintendo, and not connected with the Ace Ventura films.

## Quick start

You need Linux, Python 3.8 or later, `make`, `git`, `patch` and a C++17 compiler (`g++`). No Python packages.

```sh
git clone --recursive https://github.com/sadovsky/ace-ventura-nes-detective
cd ace-ventura-nes-detective
make            # builds the fast part
make test       # finds planted bugs in tiny test games; no game files needed
./detective scan game.nes
```

`scan` does three things:

1. [rob](https://github.com/sadovsky/rob) plays the game and writes a listing, so that the program knows which bytes are code. That takes some minutes, once per game.
2. The scanner plays 250,000 frames with random pads, on both controllers, impossible directions included, in the fast core of [multitap](https://github.com/sadovsky/multitap).
3. It plays every suspicious jump again from power-on and prints the hits, the most promising first.

What to expect: with nothing but the game file and these default settings, the scanner finds the wild jump in BurgerTime (US cartridge, Left and Right together) and the stack overflow in the pad routine of Championship Pool. In Mad Max it finds nothing, because random play does not get to the mine where the glitch is. That takes a script; see below. Each of these runs took 7 to 10 minutes on a busy computer.

Everything is written to the folder `work`. The same game, listing, options and `--seed` give the same result; another seed plays differently.

## How to read a hit

This is the first hit in our test game, whose jump table has no entry for Left and Right together:

```
  1. ram: RAM runs as code (score 120)
     JMP () at c043 (L_c035+e) goes to RAM $0310, bytes there 0b000000000000000000000000000000
     seen 19 times, at the earliest 60 frames after power-on; CPU stopped 17 times; undocumented opcodes 19 times
     again from power-on: yes; with changed pads 15 of 48, 1 targets, 2 of the 16 bytes change
     started from: idle*2400
```

- **Kind.** `ram` and `saveram`: memory runs as code. `io`: registers or addresses where nothing answers. `rommid`: the middle of an instruction. `romdata`: ROM that the listing does not know as code, very often just code that rob did not find. `jam`: an opcode that stops the CPU. `stack`: the stack wrapped around. `ramfar`: code in RAM jumps far away inside RAM.
- **Where.** The jump, as an address in the listing (`work/<game>/listing.html`; bank and address in larger games), and where it goes.
- **Bytes there.** What the CPU is about to run. Here `0b` is the state of controller 1.
- **CPU stopped, undocumented opcodes.** Signs of a real accident. A jump that is seen often and never does harm is ranked low.
- **Probably a false alarm.** Such hits come last, with the reason, but none is left out, and the numbers stay. Two rules, both only if the CPU did not stop and no undocumented opcode ran: the stack wraps in this game even when nobody presses anything; or a jump other than `JMP ()` goes from ROM to ROM that the listing does not know, and it is not near a jump that `tables` reports. We tried a private version of these rules on 426 causes that we had sorted by hand: 249 of the 344 false ones moved down, and none of the 24 real or partly real ones. A new find can still be among them.
- **Again from power-on.** "Yes" means that the pads file alone brings the jump back.
- **With changed pads.** 48 tries with other presses just before the jump. Many targets, or many changing bytes, mean that the player has a say in what runs. That is what makes a crash interesting.

Then look closer:

```sh
./detective replay game.nes 1 --ram 0002 0310 --picture end.png   # every event of hit 1, with these RAM bytes
./detective trace game.nes 1                                      # each instruction from the jump into RAM on
./detective movie game.nes 1 hit1.fm2                             # the same presses for other emulators
./detective show game.nes --all -n 50                             # the low ranks, too
```

Buttons are bits: A 80, B 40, Select 20, Start 10, Up 08, Down 04, Left 02, Right 01.

## Getting deeper into a game

Random presses rarely get past the first stages. Show the way with a script in rob's format or with an `.fm2` or `.bk2` movie; random play then starts from many moments along it:

```sh
./detective scan game.nes --script "idle*300 start*4 idle*200 right+b*400" --movie run.fm2
```

What happens in these scripts counts as normal and is not reported. In scripts that write to memory (`poke:`, `hold:`) hits are marked, because a player may not be able to get there. Movies drift out of sync sooner or later, and Reset presses in them are ignored. `--frames` plays longer; `--labels` takes a rob label file with names.

## Jump tables without a check

```sh
./detective tables game.nes
```

This only reads the listing: jumps through a table whose index comes from RAM and is not compared or masked just before. Most of them are fine, because the index is checked elsewhere. The list is a place to start reading.

## Passwords

Random play does not type passwords. The fuzzer stops the game at the start of its password check, writes random letters into the bytes that the check reads, and plays on. You have to find that routine in the listing first and give a script that reaches it:

```sh
./detective passwords game.nes --check 03:8123 --script "idle*300 start*4 idle*60 a*4 idle*20 start*4 idle*60"
```

Its report is plain text. `tries`, `played` and `accepted` say how many passwords were tried, played on, and led somewhere new. A line that starts with `HIT` has the kind and the jump, and after `pw` the bytes in memory. **These are bytes, not letters.** Turn them back into letters with the listing, make sure that each can be typed, and type them from power-on. The `.pads` file next to the report ends before the password. If the guess for the buffer (`buf`) is wrong, use `--buffer ADDRESS`.

## The five steps

The scanner is one part of the work. The whole flow:

1. **Read.** Agents read the listing for places where a player could make the game run RAM, the pads or a wrong routine. This finds what random play cannot reach, such as passwords and late levels. Our brief for them: [docs/READING.md](docs/READING.md).
2. **Play.** The scanner plays the game and reports wild jumps. This finds what nobody thought of reading.
3. **Aim.** A lead from step 1 becomes a script for a targeted scan. A hit from step 2 goes back to the listing: what is the cause, and which bytes can the player set?
4. **Confirm.** From power-on, with pads only, in accurate emulators, better in two or three: BizHawk (NesHawk), Mesen 2, FCEUX. A memory write proves nothing.
5. **Use.** A way to the ending or a program of your own. Then controls: change one press, and it must fail. And a web search: is it known already?

## Limits

- **Silence proves nothing.** Random play sees a small part of a game. A game without hits is not a game without bugs.
- **A hit is only a lead until an accurate emulator confirms it.** The scanner's core is fast but not perfect: in short runs, multitap's own comparison with Mesen finds differences in about one game in seven. We have been fooled ourselves: in Rampart, the core delivered a scanline interrupt of the MMC3 board at the end of the picture instead of near the top, and a convincing hit followed that does not exist in the real game. Only the check in an accurate emulator showed it. That cause is fixed here (`patches/`, with a test), but some MMC3 interrupts still come at a slightly different time than in NesHawk. The timing can also be off by some frames, so a movie may need a small shift.
- **The core follows NesHawk closely, but not always.** `patches/` has our corrections; the four `neshawk` ones follow NesHawk's source. We compared RAM after every frame in 23 movies, up to 4,000 frames each and 35,599 in all: 54% of the frames are identical and 87% differ in at most 8 bytes (without the four `neshawk` patches 24% and 74%). The rest is not evenly spread: Crackout still runs quite differently, with 4 of 4,000 frames identical. It draws its random numbers from a loop that counts spare CPU time, and there the core is off by about 110 cycles from the third frame on; we do not know why yet. The patches make the core about 10% slower. Games with sampled sound (DMC) can still drift, and then a wild jump may land on other bytes. Replay every hit in NesHawk (BizHawk).
- **Power-on.** The console starts on the same PPU dot and with the same DMC timer as NesHawk. `--old-start` brings multitap's own start back.
- **RAM at power-on** is all zeros here, or FCEUX's pattern after a movie. Real consoles have leftovers there, and some hits depend on them. Try both with `--ram-start`.
- **RAM at $6000-$7FFF.** The core gives it to every cartridge, also to those that have none, and that can make a false hit; it happened to us. Some emulators do the same when they do not know a game. If the header does not promise such RAM, the scan plays each checked hit again without it and marks the hit as DOUBTFUL if the jump is gone. `--no-cart-ram` leaves that RAM out from the start.
- **Boards.** Both rob and multitap have to know the cartridge's board. multitap plays mappers 0-5, 7-9, 11, 13, 34, 41, 47, 64, 66, 68, 69, 71, 79, 105, 113, 118, 119, 144, 158, 206, 228, 232, 234 and 241. A wrong header gives wrong results.
- **No PAL mode.** Every game runs at NTSC speed. Games made only for PAL consoles can go wrong here, with a garbled picture or false hits: International Cricket does.
- Only two standard controllers, no Reset, no Zapper, no Power Pad. A normal controller cannot press opposite directions; check the pads in `replay` if that matters to you.
- Presses change once per frame. Tricks that change them within a frame are out of reach.
- A bug that shows up in ordinary play or in your own scripts counts as normal and is not reported.
- No Famicom Disk System games.

## Results

Our videos of this kind of glitch. They came out of all five steps, some from reading alone, and Godzilla is older than this program. All are emulator runs with exact button presses, not played by hand; the descriptions say where each was checked.

| Game | Video | Earlier work and thanks |
|---|---|---|
| Godzilla: Monster of Monsters! | [playing as Angilas](https://www.youtube.com/watch?v=AF5wXj4Z7Ng), [a music demo](https://www.youtube.com/watch?v=ib8cPzg2c0k), [neural network Pong](https://www.youtube.com/watch?v=Xeli8xRRwiE), [known password against ACE](https://www.youtube.com/watch?v=1V-rJVxaZK4) | Thanks to [RailFan08](https://www.youtube.com/watch?v=DyVeQkVABqI) for the inspiration. Inputs up to the password screen by or based on SpaceColonizer, [TASVideos 5003M](https://tasvideos.org/5003M). Playing as Angilas was shown before with a RAM cheat. |
| Mad Max | [three gunmen become code](https://www.youtube.com/watch?v=T_JKBtDYfZ0) | Twisted_Eye, author of [TASVideos 2197M](https://tasvideos.org/2197M), noted that shooting with Up+Down crashes the game. |
| Championship Pool | [champion without hitting a ball](https://www.youtube.com/watch?v=9bERlsa4gCA) | |
| BurgerTime (Famicom Disk System) | [typing in Donkey Kong](https://www.youtube.com/watch?v=bCJHc4VFuBU) | |
| Bomberman | [three bombs become code](https://www.youtube.com/watch?v=2AESfkRZ8QY) | Stages past 50 by password were known (Bomberpedia, GameFAQs), and so was the freeze there (pidlio.com). [maxxthunder](https://github.com/maxxthunder/bomberman) wrote down the missing range check. Address names: [picosonic](https://github.com/picosonic/bomberman-nes). |
| Dr. Chaos | [a password that runs the ending](https://www.youtube.com/watch?v=sV-Gs91oQfM) | |
| Tombs & Treasure | [a password that calls the ending](https://www.youtube.com/watch?v=MyVyie03tUc) | |
| Metroid | [33.48 seconds](https://www.youtube.com/watch?v=OLnCMFAutKo), [1.86 and 1.68 seconds](https://www.youtube.com/watch?v=G7gbHmAaSJg) | That passwords can hold invalid start areas and crash the game [was known](https://games.technoplaza.net/mpg/password.txt). SelflessVanity's TASVideos submission 10327 already used a password to restart the game. |
| Solar Jetman | [ten buttons that are a program](https://www.youtube.com/watch?v=eWlqGQCWfR8) | ChucJo's [TASVideos 7461M](https://tasvideos.org/7461M) showed that this game can run its memory as code and jump to the ending; the Reset trick is from there, too. Odd passwords were known (GameFAQs, Bisqwit). |
| Rambo | [a code of 3 characters, then a program](https://www.youtube.com/watch?v=HwCvIGyOQN8) | Compared with the run by Memory and dave_dfwm, [TASVideos 4216M](https://tasvideos.org/4216M). |
| Snake's Revenge | [a password that is a program](https://www.youtube.com/watch?v=B1CGtUWZRYY) | For the game played normally: Dammit's run, [TASVideos 1171M](https://tasvideos.org/1171M). |
| Mr. Gimmick | [good ending, sub-frame input](https://www.youtube.com/watch?v=yELBFoZ2-gs) (a game end glitch, not ACE in the strict sense) | The technique is from TaoTao's SWAT run, [TASVideos 8807S](https://tasvideos.org/8807S). |

If you know of an earlier find that we missed, please tell us.

## The code

| | |
|---|---|
| `detective` | the command |
| `lib/listing.py`, `lib/tables.py` | the listing and code marks from rob; the jump table search |
| `src/console.h`, `src/detector.h` | the console and the watch on every instruction |
| `src/pads.h`, `src/scan.h`, `src/hits.h` | random presses, the search, the ranking |
| `src/passwords.h`, `src/replay.h`, `src/job.h` | password fuzzer; replay and trace; the file between Python and C++ |
| `tests/` | small games of our own with planted bugs, with the bugs fixed, and with traps for the core |
| `third_party/` | rob and multitap as git submodules, at fixed commits and unchanged; BizHawk's license |
| `patches/` | our fixes to multitap's core; `make` applies them to a copy in `build/` |

If you cloned without `--recursive`: `git submodule update --init`.

## License

[MIT](LICENSE). rob and multitap have their own MIT licenses in their folders. One patch retells a part of BizHawk's NesHawk, also MIT: [third_party/BizHawk-LICENSE.txt](third_party/BizHawk-LICENSE.txt). The games belong to their owners.
