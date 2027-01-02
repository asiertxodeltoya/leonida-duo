# Tasks

Take one by writing your name. See [CONTRIBUTING.md](CONTRIBUTING.md).

| Task | Who | Its files in `menu/pages/coop/` | State |
|---|---|---|---|
| Blows and damage between friends | A | `mirror`, `companion`, `friend` | in 0.5.0, both ways work with `coop_friend.py` |
| Streets of the host: traffic, people and what they do | A | `street`, `shepherd`, `crowd`, `glide` | in 0.6.0, the side of the host works with `coop_friend.py`, that of a guest is not tried yet |
| Vehicles together: ride along, change the driver, see the one of a guest with its paint | A | `garage`, `passenger` | riding with a friend works on a console with 0.7.0; changing the driver is not tried yet |
| Whoever drives makes the traffic, not always the host | jorcer05 | `lead` (new), `street`, `shepherd`, `crowd`, `garage` | in 0.10.0, driving works on a console with the pretend host; so does getting out with 0.10.1; not tried with a real friend |
| Money and police together | A | `loot`, `chase` | played on two consoles with 0.7.2, see below |
| Robbing a place together | A | `robbery` | in 0.11.0, played by two friends: the people were not the same, see the next one; hands up is next, its native is sure since 0.12.5 |
| The same people for all in a building: the console of whoever goes in first makes them | jorcer05 | `lead`, `crowd`, `shepherd`, `robbery` | in 0.12.0, the side of the host works with `coop_friend.py`; not tried with a real friend |
| Doors of buildings that a friend opens | jorcer05 | `doors` (new) | next, after the one above: how they swing is not known yet |
| Friends and one waypoint on the map | A | `marks` | in 0.8.0, not tried on a console yet |
| All of OpenLeonidaMenu, with buttons of its own | A | not there: `menu/tree`, `menu/common`, `base/core` | in 0.9.0, not tried on a console yet |
| Its changes of looks and clothes, shown to friends | | `disguise`, `peer` | free |
| Parked vehicles of the host | | `shepherd`, `crowd` | free: they are different ones on each console |
| Shots, crouching, fishing, eating and other things that friends do | jorcer05 | `deeds` (new), `companion` | in 0.10.0, tried on a console with the pretend friend; shots from a vehicle and a real friend are not |
| The pose of aiming, and shots of their own gun | A | `mirror`, `companion`, `deeds` | in 0.12.8, works on a console with the pretend friend; the gun is still down a second after they raise it while they walk; not tried with a real one |
| Weapons: aiming out of a vehicle, what is thrown, and what explodes | | `deeds` | free: natives for it are in vi-natives, see 0.12.5 |
| Vehicles: damage, doors, lights and colors of those of the host | | `garage`, `crowd` | free |
| Friends look natural: reload, look at whom they talk to, take cover, climb, use the phone | | `deeds`, `mirror` | free, one at a time: vi-natives has a native for each |
| Friends get into a car by its door, and do not just sit there | | `companion`, `garage` | free |
| Weather of the host | | `weather` (new) | free |
| Missions: tell which one the host plays, start it for all | | `missions` (new) | free |
| Missions: shared enemies and targets | | `missions`, `enemies` (new) | after the one above |
| Cutscenes together | | `scenes` (new) | after the missions |

A good first split: one takes damage, weapons and missions, and the other one takes vehicles and weather.

## Found while playing

| What | Version | Who looks at it |
|---|---|---|
| Fighting a friend looks out of step | 0.4.1 | A, see 0.5.0 |
| Everybody has their own missions | 0.4.1 | see the tasks |
| Everybody has their own traffic and people | 0.5.0 | A, see 0.6.0 |
| A part of the money was split again | 0.7.0 | A, see 0.7.1 |
| D-pad Left of a passenger throws the driver out, as the game has it | 0.7.0 | A, see 0.7.2 |
| Nobody runs away or calls the police when a guest hurts somebody | 0.7.0 | A, see 0.7.1 |
| The world of a guest looks odd: parked vehicles counted as traffic | 0.7.2 | A, see 0.8.0 |
| Money from a friend counted twice | 0.7.2 | A, see 0.8.0 |
| The cars of the host move in jerks for a guest | 0.7.2 | jorcer05, see 0.8.1 |
| The cars of friends and of the host still shake a little | 0.8.1 | jorcer05, see 0.9.1 |
| Getting in pushes the driver away, and passengers fall out of moving cars | 0.8.1 | jorcer05, see 0.9.1 |
| A friend vanishes for a moment when they choose another look | 0.7.2 | jorcer05, see 0.10.2: not tried on a console yet |
| New cars of the host pop up in front of a guest | 0.9.1 | jorcer05: 0.9.2 did not help on the screen, see 0.10.0 |
| The game closed by itself, maybe as both menus change the looks | 0.9.1 | A, see 0.9.2 |
| Trains lie in a heap, and cars change when somebody gets out | 0.10.0 | jorcer05: put right in 0.10.1, the trains were not looked at again |
| The host may not get the star for what a guest did | 0.9.2 | A, see 0.9.2 |
| One of two friends sees nobody in a place that they want to rob | 0.10.2 | A, see 0.10.3: both had people in a bank with 0.11.0 |
| Friends see other people in a bank, and not those whom the other one killed | 0.11.0 | jorcer05, see 0.12.0: not tried on a console yet |
| Friends do not see that somebody is afraid, as the native for it is empty | 0.12.0 | A, see 0.12.1 |
| The second threat at somebody frightens another one | 0.12.2 | A, see 0.12.3: works on a console with the pretend friend |
| In incognito mode, people are scared on the consoles of the friends only | 0.12.2 | A |
| Scared people do something else on the console of the friend: there they cower | 0.12.2 | A: see 0.12.3 for what the game has them do |
| Doors of a bank that a friend opens stay shut | 0.11.0 | jorcer05 |
| Whoever comes second into a shop sees no clerk | 0.12.3 | jorcer05, see 0.12.4: not tried on a console yet |
| People vanish or stutter for one of two players, and the police are missing or a plain empty car | 0.12.8 | jorcer05, see 0.12.9: with 0.14.0 a guest saw all of them on a console with the pretend host |
| The police go after the host only when a friend stands beside them | 0.14.0 | jorcer05, see 0.14.1: tried for a minute with a pretend friend |
| The second player is still thrown out of vehicles | 0.12.8 | jorcer05, see 0.14.2: stays in with a pretend friend, not tried with a real one |
| The second controller on one console does nothing | 0.12.8 | free |
| Planes and helicopters together do not work | 0.9.1 | free: what goes wrong is not known in detail |
