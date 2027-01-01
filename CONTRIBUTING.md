# Contributing

Leonida Duo lets up to four people play the story of the game together, each on their own jailbroken PS5. It is early
work by two friends in their free time, and help is welcome. You don't need to write code for all of it.

## Ways to help

| You have | You can |
|---|---|
| a console and a friend with one | play the newest version together and tell what you saw |
| a console only | try it with the pretend friend, `tools/coop_friend.py`, who joins from your computer |
| a computer only | write code: the tests run the whole menu in a pretend game, without a console |
| a disassembler and your own copy of the game | look for the functions that are still missing |
| another language | translate the menu, see [LANGUAGES.md](base/docs/LANGUAGES.md) |

The issues with the label **help wanted** are where we are stuck. Those with **good first issue** are small.

## Report what you saw

Open an issue, one for each problem, with:

- the version of the mod, of the game and of the firmware
- who was the host, and how many played
- what you did, what you expected, and what each of you saw on the screen: it is often not the same
- the log of every console, `/data/leonida-duo/loader.log`. Copy it before you send the mod again, as it starts anew

The log has no addresses in it, but look through it before you share it. **Never post the address or the code of a
host.** A short video helps more than any description.

"It works" is a good report too: a lot has only been tried once.

## Before you play

- Back up your save, and don't save while you try something. Money, damage and police are real in your game.
- All consoles need the very same version of the mod, and game version `01.003.001`.
- Story mode only. Nothing here is for the official online mode, and we don't help with that.
- You need your own copy of the game. We don't help with getting one in another way.

## Send code

1. Say in the issue that you take it, so that nobody does the same work twice. For something big, tell us your plan
   first.
2. Fork the repository and make a branch from `main`. One task, one branch, one pull request.
3. Read [CLAUDE.md](CLAUDE.md). It is written for an assistant, but it is also the best overview for people: how it works,
   which file does what, how to build, and what we learned the hard way.
4. Write a test for what you change. For a fault, write one that fails without your fix.
5. Run `make test`. It needs Linux or WSL with LLVM and Python 3. Only building the payload needs the
   [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk).
6. Add an entry at the top of [CHANGELOG.md](CHANGELOG.md): what changed, why, and how you tested it.
7. Open the pull request, and say plainly **what you tried on a console and what you did not**. Not having one is fine.
   We can try it for you.

One of us reads all of it before it gets in, as it runs inside the game on our own consoles. That can take some days.

## Rules for the code

- Texts, code and commits are in English. Keep to the style around you.
- All of the co-op is in `menu/pages/coop/`. `base/` and the rest of `menu/` are from
  [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu). What makes that better belongs there.
- What the consoles tell each other is in `peer.hpp` and `street.hpp`. Ask before you change it: every change needs a new
  `menu/VERSION` and the same change in `tools/coop_friend.py`.
- Check the address of a native with `base/tools/natives.py`, and what its arguments do, before a console sees it.
- This project is MIT. Don't copy code from ViceTwice (AGPL) or 4PlayersCoop (GPL). Looking at what they can do is fine.
- No game files, saves, addresses, codes or passwords.
- You may use AI tools, if you understand what you send and have tested it.

## For the two of us

- Take a task in [TASKS.md](TASKS.md) before you begin, and push that line to `main`.
- Every update gets pushed, with its entry in the changelog.
- When `make test` passes and it was tried on a console, open a pull request. The other one reads and merges it.
- `peer.hpp`, `online.cpp`, `menu/offsets/`, `menu/VERSION` and `tools/coop_friend.py` belong to nobody. Change them in a
  small pull request of their own.
- Play together with the same build.
