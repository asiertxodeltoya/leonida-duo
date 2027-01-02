# Leonida Duo: guide for Claude

Two friends build this together, each with their own computer, console and Claude. This file says what it is, how it
works and how to try things. Read it whole before the first task, and then the files below. [CHANGELOG.md](CHANGELOG.md)
tells what each version brought and what was tried: read its newest entries each time, and add one for each update.

@CONTRIBUTING.md
@TASKS.md

Talk to your user in their own language. They play the game, and may not write code: say what they will see, not only
what you changed. Code, texts in the menu, commits and pull requests are in English.

## What it is

A mod for the story mode of **GTA VI on a jailbroken PS5**, so that up to four friends play it together. Each one has
their own console, their own copy of the game and their own camera. One is the **host**, the others are **guests**, and
they connect over the internet. It is no split screen and no streaming.

The goal is the whole story together, each one as Jason, Lucia or somebody else, also in missions that are for one of
them only. The way there:

1. See each other and move: done.
2. The same world: blows, traffic, people, vehicles, money and police. Most of it is there, see `TASKS.md`.
3. Missions for all, with the same enemies and targets: not begun. **This is the big one.**
4. Cutscenes together.

The repository is public since 0.12.4, so whatever gets pushed can be read by everybody, and stays in the history. It is
made for people who own the game, in story mode, and never for the official online mode.

**It has to feel real.** Whoever plays should forget that it is a mod, and feel that somebody else is there. Something that
works but looks odd is not done: look at timing, animations, sound and sudden jumps. Have the game's own people do it with
the game's own animations, and only make effects beside them when there is no other way.

## How it works

The payload is one file, `leonida-duo.elf`. It has two parts:

- **The loader** (`base/loader`) is a process of its own on the console. It puts the menu into the running game, and
  owns the network: UDP port 8116, described in `base/docs/LINK.md`.
- **The menu** (`menu/`, on top of `base/core`) runs inside the game, once in each frame. It calls the game's own
  functions, the *natives*. All of the co-op is in `menu/pages/coop/`.

The rest of `menu/` is the menu of OpenLeonidaMenu 0.8.0, as it is there: `pages/` without `coop`, `common/`, `tree/`,
and most of `tests/`. It opens with R3 + D-pad Left, and ours with R3 + D-pad Right: see `MenuDefinition::ownPage`.
Leave those files alone where you can, so that a newer version can take their place. Their tests find rows with
`rows::choose()`, wherever they stand.

`base/` is OpenLeonidaMenu and its API. Change it only when there is no other way, as that makes updates from there
hard.

Each console runs a full game. Nothing is copied from memory to memory: every console tells the others what matters,
many times per second, and the others act it out with people and vehicles of their own game.

| File in `menu/pages/coop/` | What it does |
|---|---|
| `online` | the page, and what happens in each frame: it reads all messages, calls all the others and sends |
| `peer` | `PeerState`: what every console tells about its player |
| `street` | `HostMessage` and `GuestMessage`: all that is sent. The sizes are checked while compiling |
| `friend`, `companion`, `mirror`, `walker` | the person who stands for a friend here: made, moved, hit, seated |
| `shepherd` | **host:** picks the people and vehicles around, tells about them, and lets guests hurt them |
| `crowd` | **guest:** empties the own streets and shows those of the host |
| `garage`, `glide` | the vehicles that guests drive, and who has the wheel; how a remote vehicle moves |
| `passenger` | Triangle beside a friend's car: into a free seat, without pulling the driver out |
| `loot`, `chase` | sharing the money and the police |
| `robbery` | whoever one of them frightens in a building is afraid on all consoles |
| `marks` | friends on the map, and one waypoint for all |
| `arms`, `disguise`, `cast`, `outfits` | weapons in the hands, characters and clothes |
| `coop` | the other way to play: two controllers on one console |

**Who decides:** each player about themselves (place, health, money), the host about the streets, and whoever sits at
the wheel about that vehicle. A guest never changes somebody on the streets directly: it tells the host how much it hurt
them, and shows what the host answers. Keep to this for everything new, or the worlds drift apart.

Counters such as `harm` and `given` only ever grow, because messages get lost and come more than once. Do the same for
anything that must happen exactly once.

## Build and test on the computer

It builds on Linux. On Windows, use WSL with Ubuntu, and keep a copy of the repository on the Linux side, as building on
`/mnt/c` is slow. It needs:

- LLVM with `clang++` and `lld`. Version 21 is known to work: `export PATH=/usr/lib/llvm-21/bin:$PATH`
- the [PS5 payload SDK](https://github.com/ps5-payload-dev/sdk): `export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk`
  Firmware 14.40 and 14.42 need a build of it from 23 December 2026 or later (commit `dfcd88c5`). With v0.50, the
  loader ends with a SIGILL before its first line in the log.
- `make` and Python 3

```sh
make -j$(nproc)          # build/leonida-duo.elf
make test                # everything; or test-menu, test-base and test-docs one by one
make texts number-types  # after changing texts, and to find numbers that go wrong only on the console
make release             # the file to give away, in build/release/
```

Run one `make` at a time in a folder. `make test-menu` is the one that you need all the time.

The tests run the real menu in a pretend game: `menu/tests/test_coop.cpp` (friends), `test_streets.cpp` (streets,
vehicles, seats) and `test_sharing.cpp` (money, police). **Every change gets a test, and every bug that was found on a
console first gets a test that shows it.** What the pretend game cannot tell is whether a native does what its name
says.

## Try it on a console

Only the console shows whether it works. Say plainly what was tried there and what only passed the tests.

**Before you send anything:**

- Ask your user first, each time. Say what the test will do in their game.
- They need a copy of their save, and must not save during a test. Money, damage and police are real in their game.
- **Never delete or replace anything on the console**, and do not touch other payloads there.
- Never write addresses, codes, passwords or names of people into the repository, an issue or a log that you share.

**Send it:** the game is open, the story is loaded and not paused. Then send the ELF to the ELF loader of the console,
usually port 9021: `make deploy PS5_HOST=<address>`, or any payload sender. A new version takes the place of the old one
while the game runs, there is no need to restart it. In the pause menu or the home screen it waits until the game goes
on.

**Read the log:** `/data/leonida-duo/loader.log` over FTP. A good start ends with `ready to play`. The line `probe:` has
to say that all natives were found, such as `natives 143/143`. The co-op writes lines with `[coop]`, `[street]`,
`[cars]`, `[loot]` and `[police]`. Add such a line for each new thing that happens rarely, never for each frame.

**Alone, with a pretend friend.** Your user opens **R3 + D-pad Right > Online > Be the host**, and the
computer joins. The version in `menu/VERSION` has to be the one on the console.

```sh
python tools/coop_friend.py <address> <code> --seconds 40           # walks, runs and jumps around the player
python tools/coop_friend.py <address> <code> --rides                # gets into the car of the player
python tools/coop_friend.py <address> <code> --drives               # brings a car: press Triangle, and it drives off
python tools/coop_friend.py <address> <code> --hurts                # hurts people, and tells what they do then
python tools/coop_friend.py <address> <code> --fights               # hits the player
python tools/coop_friend.py <address> <code> --gives 100 --wanted 1 # money and police
python tools/coop_friend.py <address> <code> --robs                 # in a shop: threatens whoever is ahead of the player
python tools/coop_friend.py <address> <code> --waypoint             # sets a waypoint 300 m to the north
python tools/coop_friend.py --host <code> --cars 2                  # is the host, to try the side of a guest
```

It prints what the console tells each second. Compare that with what your user saw, and with the log: ask them what
happened on the screen, as numbers alone have been misleading. Try one thing at a time, for about a minute each.

**With both friends:** both need the very same file. Agree on who is the host, and go through this list:

1. Both see each other walk, run and jump without jerks.
2. The guest sees the traffic and people of the host within about 120 metres.
3. The guest gets into the host's car, and the other way round. The driver stays at the wheel.
4. The driver gets out, the passenger takes the wheel, and the car stays where it is.
5. One robs a shop: both get half, and both are wanted.
6. The guest hits somebody: they fall or run on both consoles.

Write into `TASKS.md` what went wrong, with the version, and keep both logs.

## What we learned the hard way

- Both consoles need the same `menu/VERSION`. After any change of a message, raise it, and change
  `tools/coop_friend.py` too.
- A message may not be larger than `LinkParcel::mostBytes`, 1024. `HostMessage` has 1016, so something new for it
  needs room from something else, or a turn of its own.
- The game makes one person and one vehicle at a time. Ask, and wait for the answer in a later frame.
- Handles are used again. Look whether an entity is still there in every frame, and never keep one over a loading
  screen: `forget()` is for when the game removed everything, `leave()` for when you have to do it.
- `insideSeatCount()` counts the driver, whose seat is -1. The last seat is the count minus two.
- People in buildings are only copied for friends who are in there together, see `SharedRoom`: a robbery needs the own
  person of a game. Whoever is alone in there has those of their own console.
- For a parked vehicle, the game has no list of who sits in it. That means nobody, and not that a seat is taken.
- The number for the bank can include the cash. Look at the lines `[loot]` before you add both.
- D-pad Left of a passenger is how the game lets them take the wheel, and it throws the driver out. `passenger` hides
  it while a friend drives. Look for such buttons of the game before you blame the mod.
- While the game adds money, the sum can be too high for some frames. `loot` waits until it is at rest.
- `pedDamage` hurts somebody, but they do not notice who did it. They have to be told to run or to fight.
- The arguments in vi-natives can be wrong. Follow each one in the code of the game until it is used, also through a call:
  a hash where it wants a pointer closed the game in 0.13.0.
- To have somebody fire, use `ped_pull_trigger`. The order to shoot while aiming (`0xf3b516b4becdc0b1`) did 1 shot of 18 on
  a console, and a gun that the mod gives has 0 rounds: see `loadGun`.
- People who stand for a friend must ignore events, or they run away from a shot by themselves.
- A native can be empty in the game and always answer 0, as `ped_cowering` did. Look at its code before you build on its
  answer, and do not let the pretend game answer better than the real one.
- Before you look for a bug in what people do, ask which switches of the menu are on. With Incognito mode nobody minds a
  weapon, and that looked like a fault of the co-op.
- Most natives have a name in [vi-natives](https://github.com/ragetools/vi-natives), by their uid. Look there before you
  search the code of the game.
- Check each new native with `make natives EBOOT=<your own eboot.bin>`, and look up its arguments, before a console sees
  it. Known game: **01.003.001**. No file of the game may get into the repository.

## Every update goes to GitHub

This holds for both of us and both Claudes. An update that is only on your computer does not exist for the other one.

1. `git pull` first, and read what the other one added to `CHANGELOG.md` and `TASKS.md`.
2. Add the entry at the top of `CHANGELOG.md`: **what** changed, **why**, **how** if it is not plain from the code, the
   **tests** with their results, and what was tried on a **console**, by whom and with whom.
3. Be honest in it. Write "not tried yet" where that is so, and what failed or is still open. The other Claude builds on
   what you write here.
4. Bring `TASKS.md` up to date, and this file when you learned something that would save the other one time.
5. Commit with a message that says what and why, and push. For a new version, also make a prerelease `v<version>`
   with the ELF, so that both play with the very same file. Its text is the entry of `CHANGELOG.md`.

Never push something that breaks the tests to `main`, and never force a push: the work of the other one may be there.

## Working in this repository

- Take a free task in `TASKS.md` first, so that both Claudes never do the same one. One task, one branch, one pull
  request.
- Keep to the style around you: `auto` only where the type is plain, constants with their unit in a comment, comments
  that say why, texts for the player in short plain sentences.
- Do not add yourself as an author: no `Co-Authored-By` for Claude, and no "Generated with" line. Keep the credit to
  OpenLeonidaMenu and to all in the README.
- Do not copy code from ViceTwice (AGPL) or 4PlayersCoop (GPL). Looking at what they can do is fine.
- Ask your user before you merge or change the work of the other one, and before you make anything public.
