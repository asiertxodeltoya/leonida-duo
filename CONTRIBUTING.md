# Working on this together

Each of us works on our own computer, on our own branch, and only what is tested gets into `main`.

## Every time

1. `git switch main && git pull`, and read [TASKS.md](TASKS.md).
2. Take a free task: write your name beside it and push only that line to `main`. Now it is yours.
3. `git switch -c <task>`, such as `vehicles`. One branch for each task.
4. Commit and push often, so that the other one can see where you are.
5. Every update gets an entry in [CHANGELOG.md](CHANGELOG.md): what changed, why, how it was tested, and what was not
   tried yet. Then push it. The same goes into the text of a pull request or release.
6. When `make test` passes and you tried it on a console, open a pull request. The other one reads it and merges it. A
   small fix to your own task can go to `main` at once, after a `git pull` and `make test`.
7. Take the merged `main` into your branch at least once a day: `git pull origin main`.

## So that we do not get in each other's way

- **A task has its own files.** A new part gets its own `menu/pages/coop/<part>.{hpp,cpp}` and its own tests. Leave the
  files of the other one's task alone: tell them what you need there.
- **Some files belong to nobody:** `peer.hpp`, `online.cpp`, `menu/offsets/`, `menu/VERSION` and
  `tools/coop_friend.py`. Change them in a small pull request of their own, before the rest of the task, and tell the
  other one.
- **`PeerState` is what the consoles tell each other.** Both must have the same one, so each change to it needs a new
  `menu/VERSION`, and the same change in `tools/coop_friend.py`.
- **Play with the same file.** Both consoles need the same build, so play together with one from `main`.

## Rules

- Texts, code and commits are in English.
- Keep the credit to OpenLeonidaMenu. Do not copy code from ViceTwice (AGPL) or 4PlayersCoop (GPL): this project is MIT.
- No game files, saves, addresses, codes or passwords in the repository.
- Check a native's address with `base/tools/natives.py`, and what its arguments do, before the first try on a console.
- Back up the save before trying something new on a console, and never delete anything there.
- The project is public since 0.12.4. Look at what you push: everybody can read it, and it stays in the history.
