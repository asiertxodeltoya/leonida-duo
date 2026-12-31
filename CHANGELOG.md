# Changes

Every update gets an entry here before it is pushed, the newest first, so that the other one and their Claude know what
there is. It says what changed, why, how it was tested, and what nobody has tried yet. "Tests" means the pretend game on
a computer. "Console" means a real PS5: say whether a real friend was there or `tools/coop_friend.py`.

## 0.7.2

**What:** D-pad Left does nothing for a passenger while a friend drives. When the friend gets out, it works again.

**Why:** on a console, the player pressed it by mistake and threw the friend out. The game itself lets a passenger take
the wheel with that button. It was no bug of the mod, as 0.7.1 assumed.

**How:** `passenger.cpp`, `stay()` hides the button from the game in each frame. The way back to the other seat from
0.7.1 stays, in case the game moves the player for another reason.

**Tests:** all pass: 97 of the menu, 721 of the base, 193 of the loader, 20 of the hidden parts, the examples of the
docs, the texts and the number types. New: `theHostRidesWithAGuest` also presses D-pad Left, with the friend at the wheel
and after they got out. The connection was tried between simulated consoles, as host and as guest.

**Console:** not tried yet.

## 0.7.1

**What:**

- What a friend gives you is not split again. `loot` only counts once the money has been at rest for 1.5 seconds.
- A passenger who ends up at the wheel while a friend drives goes back to another seat.
- People who are hurt by a guest run away, and so do those within 12 metres. Whoever has a weapon fights back.
- When a guest kills somebody and another person is within 30 metres, the police come: one star, and up to three.

**Why:** all four were seen on a console with 0.7.0. The game does not notice who did it when `pedDamage` hurts somebody.

**Tests:** five new ones, in `test_streets.cpp` and `test_sharing.cpp`. All pass.

**Console:** not tried yet.

## 0.7.0

**What:** friends ride in one vehicle: Triangle beside the car of a friend takes a free seat and leaves the driver where
they are. Everybody sees the vehicles that guests drive, and whoever takes the wheel drives on. What one earns is split
between all within 250 metres, the police are after all of them, and everybody has the right weapon in their hands.

**Console, as the host with `coop_friend.py`:**

- Works: the player rode with the friend, and the friend sat beside the player. 100 $ and a star from the friend arrived.
  All 12 blows against people arrived, and so did their deaths. Sharing took 3 to 38 ms.
- Did not work: the money was split again, nobody ran away, no police. See 0.7.1.
- Open: only 4 to 17 people were in vehicles while up to 15 of the 24 shared vehicles were moving. Some may be without a
  driver for a guest.

**Not tried on a console:** the side of a guest, changing the driver, and two real consoles.

## 0.6.0

**What:** guests near the host have its traffic and people instead of their own, and can hurt them. Parked vehicles stay
those of each console.

**Console, as the host with `coop_friend.py`:** the streets are shared. The side of a guest was not tried.

## 0.5.0

**What:** friends can hit and hurt each other, and have the same time of day. First version in this repository.

**Console:** both ways work with `coop_friend.py`. Before that, two real consoles played 0.4.1 together: seeing each
other worked, fights were out of step, which this version is for.
