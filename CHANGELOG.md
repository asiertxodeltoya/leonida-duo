# Changes

Every update gets an entry here before it is pushed, the newest first, so that the other one and their Claude know what
there is. It says what changed, why, how it was tested, and what nobody has tried yet. "Tests" means the pretend game on
a computer. "Console" means a real PS5: say whether a real friend was there or `tools/coop_friend.py`.

## 0.9.0

**What:** all of OpenLeonidaMenu 0.8.0 is in the same file.

- **R3 + D-pad Left** opens the whole menu: vehicles, weapons, teleport, clothes, weather, missions and the rest.
- **R3 + D-pad Right** opens the co-op menu at once, without "Co-op Menu" before "Online". Circle closes it.
- The quick wheel of OpenLeonidaMenu has R3 + D-pad Down here, as it used the ones above.
- Either pair of buttons closes the menu that is open. **Settings > Buttons** changes them.
- Our own short pages "Misc", "Settings" and "About" gave way to theirs.

**Why:** the two payloads cannot be in the game together, so whoever played with friends had to do without the other
one.

**How:** `menu/pages`, `common`, `tree`, `tests` and `languages` are from OpenLeonidaMenu, commit 7f29652 (MIT).
Its addresses are joined with ours in `menu/offsets`. In the base, `MenuDefinition::ownPage` names a page that opens by
itself, and `Navigation` treats it as a menu of its own. Three names of ours were also theirs, and are now
`castOutfits`, `CastOutfit` and `StreetTurn`. No message changed.

**Tests:** all of theirs run together with ours, and pass: 1125 of the menu, 722 of the base, 193 of the loader, 20 of
the hidden parts, 50 of the tools, the examples of the docs and the number types. New: `aPageCanBeAMenuOfItsOwn` and
`bothMenusHaveTheirOwnButtons`. The connection between simulated consoles works as before. All 297 natives were found
in the game file at the same addresses.

**Console:** not tried yet. Look first at whether both pairs of buttons open the right menu, whether the frame rate
stays, and whether friends still connect and move as before.

**Open:** friends do not see looks and clothes that were chosen in OpenLeonidaMenu, only those of the page "Online".
Money that somebody gives themselves is split like any other. Vehicles that a guest makes are only seen while they
drive them.

## 0.8.1

**What:** the traffic and people of the host move more smoothly for a guest.

- A message that says the same place again does not pull anybody back any more.
- The host tells about its streets more often when the game runs at 30 frames per second.

**Why:** two real consoles played 0.7.2 together. The guest saw the cars of the host move in jerks, but not their own
ones with "Streets of the host" switched off. A third player from a computer moved well at the same time.

**How:** each part of the streets reaches a guest more than once. `crowd` took each repetition for news and guessed on
from the old place, which is half a metre back at 15 m/s. Now `age` counts from the first message with a place, and
`silence` still tells who is gone. In `shepherd`, a part that was late made the next one late too: 67 ms between two of
them instead of 40 ms. In a model with 65 people and vehicles, each one is told about every 83 ms instead of 135 ms. No
message changed. The version is a new one all the same, so that everybody plays with the same file.

**Tests:** three new ones in `test_streets.cpp`. Two of them failed before the change; the third makes sure that whoever
stands still stays. All pass on top of 0.8.0: 107 of the menu, 721 of the base, 193 of the loader, 20 of the hidden
parts, 50 of the tools, the examples of the docs, the texts and the number types.

**Console:** not tried yet. Look at the cars of the host on a straight road and in a bend, first with only the guest on
this build, and then with both.

**Open:** when two messages arrive within one frame, only the newest is read and the other part is lost, as `LinkBox`
keeps one for each player. Bends may still look a little rough, as nobody guesses how a vehicle turns.

**Review:** the new tests were run without the two changes too, and they fail then, as they should. A simulation of the
sending, with the loader looking every 10 ms, agrees that each one is told about more often: every 96 ms on average
instead of 135 ms with a host at 30 frames per second. But 11 to 16 of 100 parts get lost now, and none did before, as
parts are made about as often as they are sent. So the longest waits grow: one in 20 is over 160 to 206 ms, instead of
102 to 136 ms. If somebody still stops for a moment, look there first.

## After 0.8.0, only the tools

**What:** `tools/coop_friend.py --name "Somebody"` gives the first pretend friend another name than Alex, of at most 15
bytes. That tells apart whose test it is when several people try something in one game.

**Tests:** the connection between simulated consoles works as before, and names that are too long are turned down. The
mod did not change, so 0.8.0 stays the version to play with.

## 0.8.0

**What:**

- Parked vehicles are no traffic any more. The host does not share them, and a guest keeps their own ones.
- When a vehicle of another console appears where this one has a parked one, the parked one goes.
- A dot on the map for each friend, wherever they are.
- One waypoint for all: whoever sets one sets it for the others. Removing it does not remove theirs.
- Money that the game tells in both the cash and the bank counts once.
- Two new switches on the page **Online**: "Friends on the map" and "Share the waypoint".

**Why:** two real consoles played 0.7.2 together, and the world of the guest looked odd. A third player from a computer
measured what the host shares: 29 of 42 vehicles in 40 seconds never moved and had nobody inside. The game has no list
of riders for a parked vehicle, and `isSeatFree()` took that for a taken seat. So parked ones filled the 24 places that
traffic has, and the guest lost all of their own parked ones. The log also showed that each amount from a friend changed
the sum of cash and bank by twice as much: 14 by 28, and 107 by 214.

**How:** the seat is mended in `base/core/src/vehicle.cpp`. `marks` is new, and shows dots like OpenLeonidaMenu does.
The waypoint has the last free number in `PeerState`, so its size stays the same. A waypoint that came from a friend is
not told again, or two of them would go to and fro. `loot` finds out by itself whether the bank includes the cash, and
the log tells both numbers.

**Tests:** seven new ones, in `test_marks.cpp`, `test_streets.cpp` and `test_sharing.cpp`. All pass: 104 of the menu,
721 of the base, 193 of the loader, 20 of the hidden parts, the examples of the docs, the texts and the number types.
The new natives were found in the game file at the same addresses.

**Console:** it loads on one, in place of 0.7.2, and finds all 146 natives. Nobody has played it yet. Look at these
first: whether the dots and the waypoint show up, whether the guest still sees odd things, and whether the amounts in
the lines `[loot]` are right now.

**Open:** parked vehicles are different ones on each console. A friend may seem to drive through one.

## 0.7.2

**What:** D-pad Left does nothing for a passenger while a friend drives. When the friend gets out, it works again.

**Why:** on a console, the player pressed it by mistake and threw the friend out. The game itself lets a passenger take
the wheel with that button. It was no bug of the mod, as 0.7.1 assumed.

**How:** `passenger.cpp`, `stay()` hides the button from the game in each frame. The way back to the other seat from
0.7.1 stays, in case the game moves the player for another reason.

**Tests:** all pass: 97 of the menu, 721 of the base, 193 of the loader, 20 of the hidden parts, the examples of the
docs, the texts and the number types. New: `theHostRidesWithAGuest` also presses D-pad Left, with the friend at the wheel
and after they got out. The connection was tried between simulated consoles, as host and as guest.

**Console:** two real consoles played it together, and a third player from a computer joined. They connect, see and hit
each other, ride together, and share the money and the police. For what was wrong, see 0.8.0. Whether D-pad Left is
harmless now was not looked at.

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
