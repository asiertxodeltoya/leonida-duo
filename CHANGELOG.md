# Changes

Every update gets an entry here before it is pushed, the newest first, so that the other one and their Claude know what
there is. It says what changed, why, how it was tested, and what nobody has tried yet. "Tests" means the pretend game on
a computer. "Console" means a real PS5: say whether a real friend was there or `tools/coop_friend.py`.

## 0.14.2

On the branch `stay-in-seat`, on top of 0.14.1, which is pull request 15.

**What:** a passenger stays in the car of a friend when the connection is gone for a moment, and gets back in after a
crash.

**Why:** two faults in the code, each shown by a test. Nobody has seen in a log that one of them is what players
reported, as the reports have no details.

- After 1.5 seconds without a word about the car of the host, or 3 seconds about that of a guest, the console of the
  passenger gave the car up, with the passenger in it. When the friend was heard again, it made another car in the same
  place. So there were two, one in the other, and the game pushes those apart.
- Whoever was thrown out only got back in when the car was faster than 5 m/s in that moment. After it hit something that
  is only on that console, such as a parked car, it stands.

**How:**

- `KeptRide` in `glide` remembers the car that the player is a passenger of. `Garage` and `Crowd` take that one again,
  also after the connection was made anew. Not when the player took the wheel meanwhile, or sits in another one.
- `passenger` looks at whether the car moved within the last 1.5 seconds. Triangle still lets them get out, and nobody is
  put back into a car that stood before, such as by the police.
- The log tells of both: `[cars] the player still sits in it` and `[cars] thrown out of the vehicle of a friend`.

**Tests:** all pass: 1216 of the menu, 723 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and
`number-types`. The five new ones fail without the change. `aPassengerWhoIsThrownOutGetsBackIn` let the car stop in the
same frame in which the player was out, which is a crash now. There it stands for 2 seconds first.

**Console:** tried on one with firmware 14.42, with a pretend friend at the wheel. The connection was cut for 4 seconds
again and again, at 32 to 65 km/h, and the passenger still sat in the same car after each cut:

- 16 of 16 with the passenger as the host, in the car of a guest.
- 15 of 15 with the passenger as a guest, in the car of the host.

Once on each way they were thrown out without a cut, and were back in at once. The log does not tell why.

**Open:**

- While the connection is gone the car rolls on without the friend. Then it jumps to where they are, 52 to 73 metres on
  the first of these ways.
- Not tried: a real friend, a cut so long that the friend has to join again, and a crash that was made on purpose.

## 0.14.1

On the branch `police-shares`, on top of 0.14.0.

**What:** when several friends are wanted, the police are split between them.

**Why:** since 0.12.9 one of the police only went after a guest who was 5 metres nearer than the host. Friends mostly stand
beside each other, so nearly all of the police went after the host: up to 8, and at most 2 after the guest.

**How:**

- `Shepherd::targetOf` picks for each of them whoever has the fewest of the police so far, among those with stars who are
  within 15 metres of the nearest one. So friends who are apart each have those who are near them. One of the police only
  changes their mind when that evens things out.
- Those who are sent after a guest mind nothing else meanwhile (`pedIgnoreEvents`). Before that, they went back to the
  player here at once: on a console 8 or 9 went after the host and at most 1 after the guest. They mind everything again
  when they are not sent after a guest any more, or when the streets are somebody else's.
- `Hunt` has the game itself take whoever stands for a guest for wanted, with the stars of that guest. It works like "Call
  the police on them", and not during a mission. Orders alone did not last: on a console at most 2 of 3 obeyed, and only
  for some seconds.
- The game may go on to want a guest after it was told to forget them. It is told again until it does, for up to a minute.
- The police leave a guest alone who has no stars any more. On a console one of them went on, and five others came to help.
- The log tells how many were sent, and whom they fight: `[street] police sent after guests`.
- The game lets somebody fight several at once. The others are now told of the one they were sent after.
- The messages are the same as in 0.14.0. The console that makes the streets decides, but all should have the same version.

**Tests:** all pass: 1211 of the menu, 723 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and
`number-types`. The new ones fail without the change.

**Console:** tried on firmware 14.42 with a pretend friend, three times, for 50 seconds to 2 minutes with 2 stars and
40 seconds with 4:

| | |
|---|---|
| The police and a guest | they come for the host, and after about 10 seconds are split: 47 of 100 went after the guest, and 9 and 9 of them with 4 stars |
| Whoever stands for the guest | stays on their feet and shows the shots that hit them |
| A mission that begins | the guest was not wanted any more, and the game went on |
| Without stars, before the last change | once nobody went on, and once 1 to 4 came back to the guest for a minute |
| Without stars, with it | the game forgot the guest within half a second, twice. Once 1 or 2 fought the guest and the host alike some seconds later, and the stars came back for a second; why is not known. After that nobody did for 28 seconds |
| Not known yet | whether they ever arrest the guest, and a real friend |

0.14.0 was tried in the same way:

| As a guest | |
|---|---|
| People and cars of the host | all there, and people walk smoothly |
| A police car | its two officers sit in it |
| One of the police who shoots | aims and fires; whether it hurts is not known, as the player could not be hurt |
| Stars of the host | the guest had them too, and lost them with the host |

| As the host | |
|---|---|
| A friend who reloads | 8 of 9 were seen, and no crash |
| A friend beside the player in a vehicle | stayed in it for two rides of about 2 minutes |
| A shop | nobody was there twice; what a guest sees there is not known |
| The police and a guest | nearly all went after the host, which is what this version is for |

**Open:** a real friend, the clerk as a guest sees them, and being thrown out of vehicles as a guest.

## 0.14.0

On the branch `reload`: 0.13.2 and 0.12.9, which is pull request 14 of jorcer05, together.

**What:** friends reload and aim while they walk, and the streets, vehicles and police are shared better. See the two entries.

**How:** only this file and the version were in conflict. Both changed `mirror.cpp`, but not the same part of it: 0.13.2 is
about friends who aim, and 0.12.9 about how the people of the street walk. **All consoles need this version.**

**Tests:** all pass: 1200 of the menu, 723 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and
`number-types`.

**Console:** not tried yet, neither half.

## 0.13.2

On the branch `reload`, on top of 0.13.1.

**What:** friends who walk reload too, and should keep their gun up.

**Why:** see the table of 0.13.1.

**How:**

- `ped_reload` is now for those who walk as well, up to 2.5 metres per second. They stand still for it and catch up later.
  Whoever runs does not reload here, as they would fall too far behind. `ped_make_reload` is gone.
- Each order to aim takes the gun down for a moment. While they walk, they only get one when they turn by 0.6 radians, begin
  or stop walking, or after 3 seconds. Small changes of pace no longer bring one. Standing is as before.

**Tests:** all pass: 1191 of the menu, 722 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and
`number-types`.

**Console:** not tried yet.

**Open:** while they walk, they may aim up to 0.6 radians beside the right way. Their shots still go where the friend aims.

## 0.13.1

On the branch `reload`, on top of 0.13.0.

**What:** the game should no longer crash when a friend reloads.

**Why:** 0.13.0 emptied the magazine with `0x29a34b68232d56cb`, which vi-natives lists as `SET_AMMO_IN_CLIP` with the hash of
a weapon. In 01.003.001 its second argument is a pointer to the 16 bytes of an id, so the game read from an address that is
none. One call deeper the code shows it, and we had not looked there.

**How:** `emptyGun` in `weapon/ammo.cpp` sets the rounds in the gun itself, whose layout the menu knew already. The native is
gone from the offsets. The three others for reloading only take the person, by their code.

**Tests:** all pass: 1191 of the menu, 722 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and
`number-types`. They could not have found the fault, as the pretend game takes any argument.

**Console:** 74 seconds on firmware 14.42 with the pretend friend, with 6 reloads and no crash. The game did 66 shots of 66.

| | reloaded | the gun was up |
|---|---|---|
| standing | 3 times of 3, by the order `ped_reload` | 228 of 257 tenths of a second |
| walking | 0 of 3, as the order was only for those who stand | 80 of 269 |

`ped_make_reload` did nothing in any of the 6.

## 0.13.0

On the branch `reload`, on top of 0.12.8.

**What:** friends are seen reloading, and get their gun up while they walk.

**Why:** they never reloaded here, as their magazine has no end. And in 0.12.8 the gun was still down a second after a friend
who walks had raised it.

**How:**

- `PeerState::Reloading` is a new flag, so **all consoles need this version**. Each console sets it while the game says that
  its player reloads. The size of the messages is the same.
- `Replay::reload` empties the magazine, as the game refuses to reload a full one, and calls `ped_make_reload`. When nothing
  comes of it in 0.3 seconds and they stand, they get the order `ped_reload`. It would stop somebody who walks.
- Nothing else is told to them while they stand and reload. After it the magazine has no end again.
- Each order to aim starts the aiming anew, and somebody who walks got up to seven in a second. Now they have a second to get
  the gun up, and then get one every half second at most.
- The log has more: `a friend aimed for 85 tenths of a second, and their gun was up here for 70`, and whether they reloaded
  here, and by which way.
- `tools/coop_friend.py --reloads` reloads for 2 of every 12 seconds.

**Tests:** four new ones. All pass: 1191 of the menu, 722 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts`
and `number-types`. Without the change, those for a friend fail.

**Console:** on firmware 14.42 with the pretend friend, **the game crashed at the first reload**, 12 seconds after they
came. See 0.13.1. Before that, standing, the gun was up for all of 79 tenths of a second, and the game did 11 shots of 11.

## 0.12.9

On the branch `same-police`, on top of 0.12.8.

**What:** people of the other console appear sooner and stumble less, a police car looks like one, and the police go after
guests too, and shoot.

**Why:** the first players from outside had two consoles next to each other in one network. People were fine for one, and
missing or stuttering for the other one. The police hardly existed for the second player, and a police car was a plain
one without anybody in it. By the code:

- A model that took more than 5 seconds to load was never asked for again on the street. 0.12.4 mended that for buildings
  only.
- People loaded one after the other, and a slow one held up all others. Only vehicles loaded ahead.
- Whoever walked about as fast as the limit between two paces got a new order each time, and began to walk anew.
- Each console gave a vehicle a random look of its model.
- The police of the host only knew of the host. The copies of them on the other console held a gun, but only had orders for
  a fight with fists.

**How:**

- `crowd`: models that did not load are tried again after 20 seconds, then later each time. Four models of people load
  ahead too, those in vehicles first. Whoever has loaded is made before the others.
- `mirror`: for the people of the street, a pace lasts for half a second at least.
- `Vehicle::readyLook` finds the ready-made look that is the most like the one of a vehicle. `StreetLook::variant` and
  `weapon`, which were empty for vehicles, have that and the paint. So the messages stay as long as they were. Without that
  look, the vehicle gets any, as before.
- `Shepherd::chase`: police on foot within 60 metres of a guest with stars, who is nearer than the host, attack that guest.
- `Crowd::shoot`: whoever has a gun and fights a player does it by themselves, as long as they are within 12 metres of their
  place on the other console. **They really hurt the player who is their target.**

**Tests:** nine new ones for the menu and one for the base. Those of the menu fail without the parts that they are for. All
pass: 1196 of the menu, 723 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts-check` and `number-types`.

**Console:** not tried yet.

**Open:**

- Whether the looks of police cars are among the ready-made ones on a console, and whether the police obey `chase`.
- Police in a vehicle do not chase a guest until they get out, and their sirens are not shared.
- A second player thrown out of a vehicle, and the second controller, are not part of this.

## 0.12.8

On the branch `loaded-gun`, on top of 0.12.7.

**What:** friends fire the gun in their hands by another way, which needs no order to aim.

**Why:** `ped_shoot_at` of 0.12.6 and 0.12.7 did next to nothing on a console, also with a loaded gun. We do not know why.

**How:**

- `ped_pull_trigger` at `0x6f6a090` (`_SHOOT_TRIGGER_AT_COORDS`) takes its place. By its code it finds the gun in the hand
  and its muzzle, and fires from there at once.
- It also works while the gun is down, such as while they run. A gun that is being raised still gets up to 0.6 seconds.
- The bullet beside them is only left for vehicles.
- `Mirror` is as in 0.12.5 again, as there is no order any more that a new one could cut off.
- The gun is still loaded, and its bullets still hurt nobody here.

**Tests:** all pass: 1187 of the menu, 722 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and
`number-types`.

**Console:** 60 seconds in a shop on firmware 14.42 with the pretend friend, without a crash or police. **The game did all
55 shots of 55** (`a friend fired 11, seen here: 11`, five times). One second after it was raised, the gun was up 3 times of
5: each time they stood, and neither time they walked. The host
saw the flash, and the shots "quite in sync".

**Open:** whether the arm kicks with each shot, as no animation is asked for. Why the gun is down while they begin to walk.
A real friend, and other guns than the pistol.

## 0.12.7

On the branch `loaded-gun`, on top of 0.12.6.

**What:** the gun of a friend is loaded as soon as they raise it, and they are left alone while they fire.

**Why:** in 0.12.6 the game skipped nearly all of their shots. Two likely reasons, neither proven yet: nobody made sure that
there are rounds in the gun, and a new order to aim came between the shots, which starts the aiming anew.

**How:**

- `loadGun` in `weapon/ammo.cpp` sets the ammo to the most that the gun takes, without an end, and `Replay` fills the
  magazine 0.2 seconds later. The log tells how many rounds there were before: `the gun of a friend had 0 rounds`.
- While they fire, `Mirror` does not tell them to aim anew only because they turn, as each shot turns them. Walking
  another way still does, 0.35 seconds after a shot at the soonest.
- When the game does none of 4 shots within a second, they get the bullets of 0.12.5 until they take another weapon, so that
  shots are always seen. The log says so.

**Tests:** two new ones, for the rounds and for a gun that never fires. All pass: 1189 of the menu, 722 of the base, 194 of
the loader, 20 hidden, and `test-docs`, `texts` and `number-types`.

**Console:** 60 seconds in a shop on firmware 14.42 with the pretend friend, without a crash. The gun had 0 rounds, so that
was one fault. **Loaded, it still did not fire:** the game did none of the first 4 shots, and the bullets took over. See
0.12.8.

## 0.12.6

On the branch `own-gun`, on top of 0.12.5.

**What:** friends fire the gun in their hands, so the flash, the kick and the shot belong together. Before, the mod made a
bullet beside them.

**Why:** the host saw the shots of 0.12.5, but badly out of sync with the gun. The raised gun made that plain.

**How:**

- `ped_shoot_at` at `0x7054be0` (`_TASK_FORCE_SHOOT_AT_COORD_WHILE_AIMING`) has somebody whose gun is up fire once. Each
  shot of the friend is one call.
- A shot waits until the gun is up, for 0.6 seconds at most. After that, and from a vehicle, it is the bullet of before, so
  no shot gets lost. That is also how it goes while they run.
- Their real bullets hurt nobody here: `ped_harm_given` and `ped_harm_to_player` are 0 for them. The console of whoever
  shot tells the harm, as before. They never have to reload.
- `Mirror` gives no new order to aim for 0.35 seconds after a shot, as that would cut it off.
- When the gun goes down, the log tells how many shots it was told and how many the game did: `a friend fired 11, seen
  here: 11`.

**Tests:** four new ones: their own gun without harm, waiting until it is up, the shots of a gun that stays down, and no
new order while they fire. All pass: 1187 of the menu, 722 of the base, 194 of the loader, 20 hidden, and `test-docs`,
`texts` and `number-types`.

**Console:** 60 seconds in a shop on firmware 14.42 with the pretend friend, without a crash. **The shots did not work:** of
the 18 that the log counts, the game did one. The gun was down in 3 of 6 looks. See 0.12.7.

**Open:** they do not reload when the friend does. See `TASKS.md` for what else shows that it is a mod.

## 0.12.5

On the branch `friends-aim`, for the issue "Find the native that makes somebody aim a weapon".

**What:** when a friend aims, you see them raise the gun and point it where they aim, standing and walking. They lower it
when the friend does.

**Why:** they only held it, and the shots came out of lowered hands.

**How:**

- There is no native in 01.003.001 that only aims. `ped_walk_aiming` at `0x70615f0`, uid `0xc7a4753feecea54c`, sends
  somebody to a place while they aim at another one. In the public database
  [vi-natives](https://github.com/ragetools/vi-natives) it is `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`. That list has names
  for nearly all natives: look there first. Hands up is in it too, as `TASK_HANDS_UP`, so the guess of 0.12.1 was right.
- To stand, the pace is 0 and the place is 4 metres ahead. With a place where they already are, the order ends at once.
  Other co-op mods found this out. None of their code is used.
- `Mirror::aim` gives the order again when they turn, go another way or change their pace, at most every 0.15 seconds.
- Only with a gun that really is in their hands. The messages are the same as before, as they had the aim since 0.10.0.
- The log says one second after a friend raised it whether the game did it: `a friend aims, and their gun is up here`.
- `tools/coop_friend.py` has `--aims`: a pistol that points away from the player, and is down for 3 of every 12 seconds.

**Tests:** four new ones: standing and turning, walking to the side, only a gun in the hands, and again after a fall. All
pass: 1183 of the menu, 722 of the base, 194 of the loader, 20 hidden, and `test-docs`, `texts` and `number-types`.

**Console:** 0.12.5 with a real host and the pretend friend, twice, without a crash:

- 75 seconds on the street with `--aims`, which also runs and sprints. The host saw the gun go up and said that it looked
  good. By the log, it was up 4 times of 7, one second after it was raised.
- 60 seconds in a shop, only standing and walking, with about 50 shots. It was up 5 times of 5. People got scared, and no
  police came. The host saw
  the shots, but badly out of sync with the gun: see 0.12.6.

So it is most likely the running that keeps the gun down. Players do not run while they aim, so nothing was changed for it.

**Open:**

- A real friend who aims, and the look of the shots.
- Aiming out of a vehicle is not shown.

## 0.12.4

From the branch `clerk-stays`, on top of 0.12.3. With it, all since 0.9.2 is in `main`: pull requests 4, 5, 6 and 7, and
what came between them. The repository is public from here on.

**What:** whoever comes second into a shop keeps their own clerk until all the people of the other console are there.
When both consoles have somebody of the same kind, the own one plays the other.

**Why:** three friends played 0.12.3. The guest saw nobody in a building where the host saw people. In another shop it was
the friend who came second and saw no clerk at all. 0.12.0 took the own people out first, and only then asked the game
for the others. When those did not come, nobody was left. Why they did not come is not known for sure. Two faults in the
code can do it:

- A model that took more than 5 seconds to load once was never asked for again in the whole game.
- The menu makes everybody as if on the street (`outside` in `person_spawner.cpp`), also in a building. The game may take
  them away, or not draw them.

**How:** in `crowd`:

- `Crowd::Rooms` tells a building where both are (`Together`) from a mission of the host (`Theirs`), which is as before.
- `settle` lets the own people go only after 8 seconds, and when everybody of the other console is there for a second. If
  that never happens, they stay: then there may be somebody too many.
- `findDouble` takes somebody of this console with the same model, up to 30 metres away, or after 3 seconds whoever is
  within 1.5 metres of the same place, even with another face. The game has put them there, so they are in the right
  room. They stay when the friend leaves.
- Only after 4 seconds the menu makes those who are still missing, and sets them to their place once more. Whoever is gone
  twice right after that is not made again in this visit.
- Models that did not load are tried again at each visit.
- After 12 seconds the log has one line for each visit: `in the building of a friend with 5: 3 played by own ones, 1 made,
  1 vanished, 0 did not load`. If somebody is missing again, it says which of these it is.

**Tests:** seven new ones, from `theOwnClerkPlaysTheOneOfTheFriend` to `theOwnPeopleStayWhenTheOthersVanish`, and two older
ones now expect the own clerk to stay. They fail without `findDouble`, without the wait for the others, without trying
models again, and without the limit for those who vanish. All pass: 1179 of the menu, and all of `test-base`, `test-docs`,
`texts-check` and `number-types`.

**Console:** it loads on a console with all natives found. What it changes in a shop is not tried yet.

**Open:**

- Whether the people whom the menu makes in a building can be seen there. The line in the log and a look at the screen
  tell.
- With another face, a clerk does not look the same for both.
- Whether the own clerk still pays when a friend's clerk is played by them.

## 0.12.3

On the branch `try-0.12.3`, on top of 0.12.2.

**What:** whoever a friend aims at is the one who gets frightened, also the second time. Tommy is out of the list again.

**Why:** tried on a console with 0.12.2 and the pretend friend, in a place with ten people:

- 0.12.1 and 0.12.2 do tell the friend now that somebody cowers.
- The first threat frightened the right one. The second threat at the same one, 8 seconds later, frightened somebody 2.2
  metres away. `robbery` looked only for people whom nobody had frightened in the last 20 seconds.
- A threat at the partner of the player, who is of the story and left alone, frightened somebody 3.8 metres away.
- Tommy did not show up. By LeonidaPedia, `cs_thomas_kid` is 16 x 22 x 18 centimetres, so it is only a head, and
  `cs_thomas_toddler` is not whole either. The game must put the rest together for its scenes.

**How:** `Robbery::search` takes the person in that very place, within a metre, also when they were frightened before, or
when another friend aims at them too. Then they calm down only when both stop. If the one in that place is not for us,
nobody is frightened. Only when nobody is that near, it looks up to 4 metres, as before.

**Tests:** three new ones, `theSameOneIsAfraidAgain`, `twoFriendsAimAtTheSameOne` and
`nobodyIsAfraidInsteadOfSomebodyOfAMission`. They fail with the search of 0.12.2. All pass: 1172 of the menu, and all of
`test-base`, `test-docs`, `texts-check` and `number-types`.

**Console:** tried with 0.12.3, a real host and the pretend friend, who aimed at one person, 8 seconds later at the same
one again, and then at another one. Each time the right one cowered, and calmed down about 5 seconds after the friend
stopped. Two friends who aim at the same person, and a real friend, are not tried yet. Before that, with 0.12.2, the host drew a pistol in two places while the pretend friend
looked on:

- Nobody minded, as **Incognito mode** of the menu was on. People then do 1 5 46 113 114 116 119 164, as always.
- With it off, the host saw them get scared. Aimed at, they do 5 18 113 114 116 119 201 338 343 358 361, and then
  5 113 114 116 119 358 366 367. Neither 130 (cower) nor 207 (flee) is among them, so our `ped_cower` on the other
  console is not what the game itself does. 358 is in all of these.
- Still open: in incognito mode the friends are told of a threat all the same, so people get scared only on their
  consoles.


## 0.12.2

On the branch `try-0.12.2`, on top of 0.12.1.

**What:** Tommy, the son of Lucia, is in the list: Online > Character > Story Characters > "Tommy Caminos", and "Tommy
Caminos (Toddler)". `coop_friend.py --model cs_thomas_kid` comes as him, or as anybody else in `cast.cpp`.

**Why:** the player asked for him. The game calls him Thomas, so a search for Tommy or Tomas finds nothing: the models are
`cs_thomas_baby`, `cs_thomas_toddler` and `cs_thomas_kid`. The names are from the list of models on LeonidaPedia, which
is from version 1.0.2.1 of the game. The baby is left out, as he can't walk.

**How:** every console has to know a character, or it does not take the message. So this needs the same version on all.

**Tests:** the ones for the lists. All pass: 1169 of the menu, and all of `test-base`, `test-docs`, `texts-check` and
`number-types`.

**Console:** 0.12.1 loaded without an error, with 410 of 410 natives, but nobody joined it yet. 0.12.2 is not tried.

**Open:** whether the two models are in 01.003.001, and how they walk, sit and hold things with the movements of a grown
person. When a model does not load, the friend looks like Jason.

## 0.12.1

On the branch `try-0.12.1`, on top of 0.12.0. It changes `shepherd` of jorcer05's task, as the fault was found there.

**What:** friends in a building see that somebody there is afraid, also when the host is the one who aims. Niko Bellic is
in the list of characters, beside Jason and Lucia.

**Why:** the native `ped_cowering` is empty in the game: its code at `0x6f560d0` writes 0 for everybody. So no console
ever knew that somebody cowers. Since 0.12.0 a friend sees copies, and would have seen a calm clerk in a robbery. On the
street it was the same since 0.6.0.

**How:**

- `TaskKind::Cower` is 0x82, the kind that `ped_cower` gives the task that it makes. `shepherd` and `robbery` look for
  that task, and `ped_cowering` is gone from the offsets, so that nobody uses it again.
- Somebody whom the player aims at does something else, which the game has for robberies: `5 46 119` in the log of the
  bank. What that looks like is not known, so the friends see them cower. Not when they fight back or run away.
- Niko is the model `cs_hitman`. The player who tried it says so. `cs_the_hitman` is somebody else. He was under "Story
  Characters" as "Hitman", and is under "Main Characters" now.

**Tests:** a new one, `theOthersSeeThatTheClerkIsAfraid`. The pretend game answers with the task now, and no longer with
the native, so it can't hide this again. Without the task, without the
one about aiming, and without the one about running away, it fails. All pass: 1169 of the menu, and all of `test-base`,
`test-docs`, `texts-check` and `number-types`.

**Console:** 0.12.0 with `coop_friend.py` as the guest, in a place with five people, where the host was first. It
threatened two of them for 12 seconds each. The log had `one here does the same` both times, and the player saw both get
frightened and calm down later. But the console told the guest that all five were calm, which led to the cause. 0.12.1
itself is not tried on a console yet.

**Open:**

- Whether the friend sees the clerk cower with 0.12.1, and whether the clerk pays when only the second one aims.
- **Hands up** is most likely the native at `0x7037620`, uid `0x865806ef0d154ce6`: ped, milliseconds or -1, whom they
  face, milliseconds for the turn, and a flag. It makes a task of the kind 0, which is the one for hands up in the games
  before. Nobody called it yet.
- How it was found helps with others: a native that gives somebody an order calls `0x36c7b50`, with the number of the
  order in `ecx`. Those numbers are in the order of the alphabet: 28 is cower, 41 duck, 97 hands up, 112 jump, 151 play
  an animation, 176 shuffle to a seat, 180 stand still, 251 wander.
- **The pose of aiming** should have a number between 3 and 11 then. Only 4 (`0x703a280`, just a ped) and 5 (`0x7037020`,
  ped, somebody, milliseconds) were found there, and neither is sure to be it: 5 looks more like an attack. So friends
  still do not raise their gun on the screen.

## 0.12.0

The work of jorcer05, on the branch `same-people`, on top of 0.11.0. The messages have a new number in them, so all
consoles need this version.

**What:** friends who are in a building together see the same people there, and the same dead.

**Why:** two friends robbed a bank with 0.11.0, and did not see the same people, nor those whom the other one had killed.
The log of the guest says why: of four people whom the friend frightened, one had somebody within 4 metres on the other
console, and for three `nobody is there on this console`. Each game puts its own people into a bank, in places of its own.

**How:** the console of whoever goes in first makes the people in there.

- `SharedRoom` in `lead` says when the people in a building are copies of those of another console, as it was in a mission
  of the host already. It begins when the one who makes the streets is in there and the player comes within 25 metres, so
  the own people are gone before the player is inside. It ends when one of them is more than 60 metres away, goes into
  another building, or when both are outside for 20 seconds.
- Whoever is in a building alone has people of their own there, as since 0.10.3.
- When the host comes into a building where a guest was first, they get the streets of that guest, as after a ride
  (`HostLead::joinGuest`). Each player tells for how many seconds they are in a building, in the upper half of
  `PeerState::flags`. A few steps outside do not count.
- Whoever lies dead in there is made too, also when they died before the player came.
- `robbery` tells when the player aims at a copy, and the console with the real one frightens them. What the player does to
  a copy counts there as on the street.

**Tests:** 7 new ones: two in `test_lead.cpp`, and five in `test_streets.cpp`, three of which go through the page Online.
Without the joining, the sharing, the dead or the copies in `robbery`, they fail. All pass: 1168 of the menu, and all of
`test-base`, `test-docs`, `texts-check` and `number-types`.

**Console:** not tried yet. Go into a shop and a bank together, once the host first and once the guest. Look at whether
both see the same people, and the same dead. `[street] the people in the building are those of a friend` is in the log of
one of them, and `[street] a guest was in this building first` in that of the host.

**Open:**

- The game of whoever went in first has the robbery. Whether the clerk gives the money when only the other one aims is not
  known. They may have to do the aiming.
- When the second one goes in, the people there change once. That may be seen through a window.
- A body lies in the same place, but not in the same pose.
- Two guests in a building without the host have people of their own each, as before.
- Hands up are still shown as cowering. In the bank the log had `[rob] they do 1 5 46 113 114 116 119 164`, and later 141,
  233 and 447.
- Doors of buildings that a friend opens stay shut for the others. That is the next task.
- If a building counts as more than one for the game, such as a bank with its vault, the sharing may end between them.
  Then the log says `the people in buildings are the own ones again` while both are still in there.

**Review:** read and built on the other computer, as the branch `try-0.12.0`, without a change to the code. All tests pass
there too, and so does the connection with `coop_friend.py`. Without the joining, the sharing, the dead and the copies in
`robbery`, 11 checks fail. A prerelease for both to play, not in `main` yet.

## 0.11.0

On the branch `rob-together`, on top of `try-0.10.2`. `PeerState` has two new fields, so all consoles need this version.

**What:** friends rob a place together. Whoever one of them frightens in a building is afraid for all of them, and
whoever is killed there is dead for all. "Rob places together" on the page Online switches it off.

**Why:** since 0.10.3 each console has its own person behind the counter, as the robbery is between that person and the
game there. So one friend saw them with their hands up, and the other one saw them go on with their work.

**How:** the new part `robbery`.

- Each console looks ten times per second whom its player aims at inside a building, and who cowers, flees or is dead
  there. It tells one of them in each message, in turns: a number, the kind, and the place to 5 centimetres
  (`PeerState::scaredId` and `scared`). That took the place of unused bytes, so no message got larger.
- The others look for their own person within 4 metres of that place, and let them cower or die. They stop three seconds
  after the last word about them.
- Whoever aims at their own one as well gets them back: the mod lets go, and the game can begin a robbery of its own.
- Who is afraid only because of a friend is not told again, or both consoles would go on with it for ever.
- Only people of the game itself count. Those of missions are left alone, and nothing of this happens in a mission of the
  host.
- The log says `[rob] player 2 frightens somebody: one here does the same`, or that nobody is there.

**Tests:** 8 new ones, 7 in `test_streets.cpp` and `friendsRobAShopTogether` in `test_coop.cpp`, which goes from the
message to the clerk and back. Without the rule about friends, without letting go, without the one about the dead, and
without the one about missions, they fail. All pass: 1161 of the menu, 722 of the base, 194 of the loader, 20 of the
hidden parts, 50 of the tools, the examples of the docs and the number types.

**Console:** two friends robbed a bank with it, and both had people in there, so 0.10.3 works. But they were not the same
people, see 0.12.0. The log of the host has `one here does the same` 5 times, and `nobody is there` 8 times. The one whom the host threatened did `5 46 119`, and once `439` too. Money went from one to the other: `got 60`,
and then `changed by 120, from friends 60`. Such a sum is not split again, so if the other 60 were earned by the host at
the same moment, the friend got nothing of them. With a single console: `python tools/coop_friend.py <address> <code> --robs`, and stand in a shop, facing the counter.

**Open:**

- They cower instead of holding their hands up, as the native for that is not known. So the log of whoever robs says what
  the game has the clerk do: `[rob] they do 164 207`, as kinds of `TaskKind`. Keep that line, it leads to the right one.
- If both rob at the same time, each game pays for its own robbery, and both sums are split. So they may get twice as much.
- The robberies of the story are missions, and those are not shared yet.

## 0.10.3

On top of 0.10.2, on the branch `try-0.10.2`. No message changed, but all consoles need the same version as always.

**What:** whoever has the streets of somebody else has the people in shops and other buildings again.

**Why:** two friends played 0.10.2, and one of them saw nobody when they went to rob a place. The console that has the
streets of another one lets its own game put nobody anywhere, and takes away whoever is there, also behind a counter. A
copy of the one on the other console would not help: the robbery is a script of each game, and needs its own person.
That this is why is concluded from the code. The pretend game shows the same, but no console has confirmed it yet.

**How:** in `crowd`.

- `clearStreet` leaves whoever is inside a building, by the native `interior_at`.
- While the player is in a building, or within 8 metres of one, the game may put people there again. Those who come out on
  the street meanwhile go in the next frame.
- No copies are made of people who are inside a building on the other console, or they would be there twice.
- During a mission of the host all stays as it was, as only that game has the people of the mission.
- The log says once for each visit: `[street] in a building with 3 others`.

**Tests:** `thePeopleInAShopAreTheOwnOnes` is new, and fails without the change. All pass: 1153 of the menu, 722 of the
base, 194 of the loader, 20 of the hidden parts, 50 of the tools, the examples of the docs and the number types.

**Console:** 0.10.2 was played by two friends. The pretend friend listened for 45 seconds: the host shared 64 to 66
people, 44 to 52 of them on foot. This change is not tried yet.

**Open:**

- Each player has their own person behind the counter. So one may see them with their hands up, and the other one not.
- If the game only puts them there from further away than 8 metres, a shop may still be empty. The line in the log tells.
- The host shares the 64 people nearest to them. In a busy street that may leave out those around a friend further away.

## 0.10.2

The work of jorcer05, on top of 0.10.1. No message changed, but all consoles need the same version as always.

**What:** a friend who chooses another look does not vanish any more.

**Why:** the one who stands for them was taken away first, and only then the game began to load the new one. And while
somebody tried one character after the other, the friends made each of them: 5 times in 40 seconds on a console.

**How:** in `companion`. The old one stays, and goes on with what the friend does, until the new one is there and takes
their place within one frame. And a new look only counts once the friend has kept it for a second. So fewer people are
made, which may also help against the game that closed by itself once while characters were chosen. That is a guess.

**Tests:** `theFriendStaysUntilTheOtherOneIsThere` and `aFriendWhoIsChoosingIsMadeOnce` are new, and fail without the
change. All of `make test`, `texts-check` and `number-types` pass.

**Console:** not tried yet. Look at a friend who changes on foot, while they walk, and in a vehicle.

**Review of 0.10.0 to 0.10.2** (pull requests 4 and 5, read together by A): nothing found that speaks against trying them.
All tests pass: 1152 of the menu, 722 of the base, 194 of the loader, 20 of the hidden parts, 50 of the tools, the
examples of the docs and the number types. Simulated consoles connect as before, also with the new sizes. Taking out the
change of the look, of the trains, of the streets when somebody gets out, or of the old message makes the new tests fail.

It waits on the branch `try-0.10.2`, and not in `main`, until two real friends have played it.

## 0.10.1

The work of jorcer05, on top of 0.10.0. All consoles need this version, as the messages changed.

**What:** trains are left alone, and the streets stay as they are when somebody gets out of a car.

**Why:** tried on a console with 0.10.0. The player drove for five minutes as the guest, with the pretend host beside
them: "when I drive, it goes well". But each time they got out, cars appeared out of nothing and moved in jerks. And the
cars of several trains lay in a heap at a level crossing, and were thrown into the air.

**How:**

- `isOnRails` in `glide`: a console that has the streets of somebody else took away all vehicles with a driver. Of a train
  that is only the engine. Its cars stayed on the rails, and the game made the next train in the same place. Nobody
  takes trains away now, and nobody tells about theirs. So each console has trains of its own.
- `HostLead` in `lead`: once the host rode with a guest, the streets stay those of that guest, also when one of them gets
  out. Before, they became those of the host at once, and all that was around was taken away and made anew. They become
  those of the host when the host takes a wheel, is more than 100 m away from that guest, or a mission begins.
- The host says in `PeerState::leader` whose streets those on foot have, so that all consoles agree.
- `coop_friend.py --host --rides` gets into the car of the guest, and keeps their streets.

**Tests:** `nobodyTakesATrainApart`, `theStreetsOfADriverStayWhenSomebodyGetsOut` and
`theHostTakesACarFromTheStreetsOfAGuest` are new, and two others go on until both got out. They fail without the change.
All of `make test`, `texts-check` and `number-types` pass.

**Console:** tried on one with the pretend host for six minutes, by the player who saw the faults. Driving is fine, at up
to 154 km/h, and "when I get out, everything is in its place". They got out three times, and the log has no change of the
streets there any more.

Then the other way round, with the player as the host and the pretend friend as a guest. The player liked what they saw,
without a word on each part. According to the logs, the friend ate, drank, crouched and hit somebody on the street, who
lost health each time. They rode along twice, and then drove the player 1.2 km back on the same road, at 20 to 33 km/h,
with three cars ahead that the console of the friend told about. The player stayed in the seat all the way.

Not tried: a real friend, two consoles over the internet, and the usual traffic as a passenger sees it. Nobody has said
yet that they saw a train pass by.

**Open:**

- A guest who comes alone in a car, and gets out near the host, still changes to the streets of the host in plain sight.
- Two players near each other may see a train in different places, or only one of them sees it.
- That the trains come from this is concluded from the code and a picture of the heap, not from the log.
- Whether the copies of the cars of a host move in jerks by themselves is not known. The pretend host has cars that drive
  in small circles, through walls too, so they say little about it.

## 0.10.0

The work of jorcer05, on top of 0.9.2. All consoles need this version, as the messages changed.

**What:** whoever drives makes the traffic, and not always the host. And friends see more of what a player does: shots,
crouching, fishing, eating and drinking, animations, and blows at people on the street.

### Traffic

- Whoever drives sees the streets of their own game, so no car comes late and pops up in front of them.
- Those who ride along see copies of the streets of the driver. Also the host, when they are a passenger of a guest.
- Everybody on foot sees what the host sees, as before. That is the streets of the driver while the host rides along.
- During a mission of the host, all see the streets of the host, also a driver: only that game has the people of the
  mission.

**Why:** with 0.9.2 the player who drives saw no difference on the screen: "the same or worse". Cars still pop up, and
textures load slowly. The host was a passenger in all of these tries, and new cars were first told at 62 m (median), as
the game makes them for the place and the view of the host. Sending them sooner cannot change that.

**How:**

- `lead` (new) says whose streets each player has, from who sits where. Every console works it out by itself. It has to
  be so for half a second before it changes.
- `HostMessage` is `StreetMessage` now, and `GuestMessage` is `PlayerMessage`. Whoever others follow sends the first
  one, and all others the second one, also the host.
- `StreetMessage` has the place of the own vehicle too. So it has 30 moves instead of 32, and is 1024 bytes, which is all
  there is room for. The parts of the vehicle do not fit: the driver says them for a second before, and again when they
  change the vehicle or somebody joins.
- The ids of people and vehicles are different ones for each player.
- `Crowd::release`: when a player takes the wheel, the copies around them stay and drive on by themselves, instead of
  all vanishing at once. They go when the player has the streets of somebody else again.
- The police of a passenger follow those of the driver.
- `coop_friend.py --drives` makes the streets too, once the player is in the car: try it with `--cars 2 --people 3`.

**Tests:** four in `test_lead.cpp` and four in `test_streets.cpp` are new. `theHostRidesWithAGuest` changed, as the host
does not tell about the streets there any more. All of `make test`, `texts-check` and `number-types` pass.

**Console:** a guest drove for five minutes with the pretend host beside them, at up to 150 km/h. Cars did not pop up any
more, says the player. Getting out broke it, see 0.10.1. Not tried with a real friend. Look at:

- what a passenger sees
- the moment in which somebody takes the wheel or gets out: some cars change then
- `[street] now made by player` in the log, and `[street] a mission`, which must not come without a mission

**Open:**

- Two players who drive two cars have different traffic, so one may see the other drive through a car.
- A car that the host left does not stay visible for the others while a guest drives the host around.
- Passengers still see cars pop up.

### What friends do

**Why:** a player shot, and nobody else saw it.

**How:** `deeds` (new) is both sides of it. `PeerState` has 24 bytes more: what they do, how many shots they fired, where
they aim, and whom on the street they fight.

- **Shots:** the one who stands for the friend fires a real bullet of the same weapon, with the native `bullet`. It does
  1 point of harm, as the console of the shooter tells what it really hurts. Also from a vehicle. No launchers and
  nothing thrown, as an explosion would hurt people a second time.
- **Crouching:** with what "Stay crouched" uses, which is in `common/crouch` now.
- **Fishing and binoculars:** by what they hold, with `ped_do`. They first take the rod or the binoculars, and only begin
  once they have it, or after 2.5 seconds.
- **Nothing in their hands:** when they do not put a weapon away within 1.5 seconds, it is hidden.
- **Eating, drinking, smoking:** when there is one less in the bag. Nothing tells which animation the game plays, so
  others see the usual one for 6 seconds. `stand_eat` is a guess: if the game has no such thing, they drink instead.
- **Animations of the menu,** and those of the game that are in the lists of the menu, such as sitting somewhere.
- **Blows at people on the street:** the one who stands for the friend fights the same person. They do no harm of their
  own.
- What comes from another console is only played when this menu has it in its lists.
- `coop_friend.py` has `--shoots` and `--does stand_fishing`.

- **Who connects later hears nothing old:** the loader of the host sent the last message of the connection before, so a
  friend could appear at the old place for a moment. It skips that one now.

**Tests:** six new ones in `test_coop.cpp`, one in `test_streets.cpp`, and one in `test_link.cpp`.

**Building:** on firmware 14.42, a file made with v0.50 of the PS5 payload SDK ends before it does anything, as that version
only knows firmwares up to 14.22. The build of 23 December (`dfcd88c5`) knows it. `CLAUDE.md` says so now.

**Console:** tried on firmware 14.42 with one console and the pretend friend.

- Seen on the screen: the friend with their looks and the pistol in their hands, the flashes, the bullets, and the hits
  on the player. They put the pistol away and fish with the rod: at first they had kept the pistol, until the change above.
- Told by the console: crouching, aiming, three shots, and the harm of a hit.
- The new build took the place of the old one without a restart of the game.
- **Not tried yet:** the traffic of the driver, eating and the other things, blows at people on the street, shots from a
  car, whether people here lose more health than they should, and all of it with a second console.

**Open:**

- They do not raise the gun to aim. No native for that is known, and finding it needs the game's own file.
- Grenades, rockets, reloading, phone calls, and what is special to a mission or a shop are not shown.
- While a friend fights somebody on the street, the blows of a second player at the same person may not count.

## 0.9.2

The work of jorcer05, pull request 3, on top of 0.9.1.

**What:** new vehicles of the host get to a guest sooner, and fade in instead of popping up.

**Why:** a guest who drives saw cars appear out of nothing. `tools/coop_friend.py` listened to two consoles with 0.9.1
for 75 seconds, with the host in the car of the guest. Half of the 99 new vehicles were told about at less than 79 m,
and 72 of them were ahead. Then it took 240 ms (median) until their model was told too, and up to 1 second.

**How:**

- `shepherd` looks for new ones each 0.25 seconds instead of 0.5: the vehicles and the people in turns.
- New ones go first in a part, twice in case that one gets lost: vehicles, whoever is in them, then people on foot.
- Each new one has its place and its look in the same part. A look that came before its place was thrown away, and the
  guest had to wait for the next turn.
- `crowd` lets the models of the next vehicles load while the game makes one. Drivers are made before people on foot.
- People and vehicles fade in for half a second, with `entity_set_alpha`.

No message changed.

**Tests:** four new ones in `test_streets.cpp`, which fail without the change. In the pretend game with 60 people around,
five new cars were told about after 0.1 seconds on average, instead of 0.32.

**Console:** not tried yet. Look at new cars ahead while a guest drives, at the frame rate of the host, and at whether
each car is all there half a second later, also one that a guest gets into at once. How long models take to load there is
not known.

**Open:** the game of the host makes many cars at about 80 m, so some will still appear in sight. People on foot come
even later: half of them at less than 37 m.

**Seen with 0.9.1:** the host stayed in the moving car of the guest for all of the 75 seconds. Getting into cars seems to
work, says a player. Planes and helicopters do not work yet. The log says why a friend was made again: six times, as they
"had to look different".

**Review:** the four new tests were run without the changes too, and they fail then. With them all pass: 1132 of the
menu, 722 of the base, 193 of the loader, 20 of the hidden parts, 50 of the tools, the examples of the docs and the
number types. The connection between simulated consoles works as before.

One thing to keep in mind: the game counts a model as wanted or not, not by how many. If a car of the host goes away
while `garage` loads the same model for a friend, `loadAhead` lets it go for both. That should be rare. If the car of a
friend stays away, look there first.

**The console of the host with 0.9.1:** 411 of 411 natives, and three players at once. A friend was made again 5 times in
40 seconds while they chose characters, and not once in 40 seconds after that.

**Console, with 0.9.2:** three players and the pretend friend sat in one car for 75 seconds, a guest at the wheel, at up
to 146 km/h. Nobody lost their seat, and nobody jumped. The host shared up to 84 people and vehicles. Each was told anew
after 0.1 seconds on average, and 0.42 at worst.

**Open, the police:** a guest hurt two people, and the log of the host says `stars like the others: 1`. But the host told
0 stars to the others until the pretend friend left. It may have come just then, or the game did not take it.

**Open, the game closed by itself once with 0.9.1.** Nobody was connected yet. The log ends without an error. The last
rows used were "Be the host", and then "Who" on the page "Clothes & looks" of OpenLeonidaMenu, while a character from the
page "Online" was chosen. `disguise` and `self/model` both dress the player and do not know of each other. Whether that
is why is not known. Until then, choose characters on the page "Online" only.

## 0.9.1

The work of jorcer05, pull request 2, on top of 0.9.0.

**What:**

- The vehicles of friends and of the host do not speed up and slow down with each message any more.
- Whoever gets in from the side of the driver, or while the car moves, sits down at once and does not push the friend
  out of the way.
- A passenger who is thrown out of the moving car of a friend gets back in, unless they pressed Triangle.
- The log tells why somebody who stands for a friend is made again.

**Why:** two consoles played 0.8.1, and `tools/coop_friend.py` listened for two minutes from a computer while the host
rode in the car of a guest. The messages come every 34 to 68 ms, so the place in them is now a bit ahead and now a bit
behind of where the vehicle is shown.

**How:** `Track` in `glide` goes on from its own guess, and each message corrects only 30 % of what it is wrong by. When
that is more than a metre, or than the vehicle gets in 0.1 seconds, it takes the new place at once. `garage` also takes
a repeated message for a repetition now, as `crowd` does since 0.8.1. No message changed.

**Tests:** a new one in `test_streets.cpp`: the speed of a car at 20 m/s went up and down by 6.2 m/s before the change,
and by 1.6 m/s with it. The recording was played again in a model at 30 frames per second, without the bumps and the
physics of the game. The change of speed per frame that is not the car's own:

| | before | with this | the farthest 1 % is off by |
|---|---|---|---|
| the car of the guest | 0.59 m/s | 0.21 m/s | 2.1 m before, 2.2 m now |
| 80 vehicles of the host | 0.22 m/s | 0.08 m/s | 3.9 m before, 4.2 m now |

**Console:** this change is not tried yet. 0.8.1 starts on one, finds all 146 natives, and two real consoles played it.

**Getting in:** a guest drove a stolen car, and the host got in. The players saw the friend vanish, or the one who got in
push the driver away to reach the seat beside them. `passenger` asked the game to walk to that seat, and from the side
of the driver the way leads over theirs. The host also fell out of the moving car twice, at about 31 and 21 m/s, without
touching a button. The game probably threw them out as the car jerked, but that is a guess: the recording does not say
why. So `passenger` puts them back, for one second at most, and not when the car is slower than 5 m/s.

**Tests of that:** `whoeverStandsAtTheDoorOfTheDriverSitsAtOnce` and `aPassengerWhoIsThrownOutGetsBackIn`. Both failed
before the change.

**Open:** why a friend vanishes is not known. The log of 0.8.1 has 16 lines "made somebody who plays along" in a row,
and that of 0.7.2, before the game closed by itself, has 54. Look for the new lines with "plays along" in the log. A
friend is also hidden while their car is still loading here.

**Review:** the new tests were run without the changes too, and they fail then, as they should. With 0.9.0 in it, all
pass: 1128 of the menu, 722 of the base, 193 of the loader, 20 of the hidden parts, 50 of the tools, the examples of the
docs and the number types. The connection between simulated consoles works as before.

**A clue for the open one:** with 0.7.2, a pretend friend heard another model or outfit from the guest 10 times in 30
seconds, a few seconds apart. Each of them makes somebody new here, and the friend is gone until it has loaded. That
fits a player who tries one after another on the page "Online". It explains those lines only while somebody does that.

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
