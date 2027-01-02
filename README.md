# Leonida Duo

Story co-op for **Miami Simulator 6** on jailbroken PS5s. Up to four people play on their own consoles, each with their
own game and camera, or two on one console with two controllers.

> **Early work.** Online, you see each other walk, run, jump and fight around the city, and can hurt each other.
> Near the host, everybody has the same traffic and people on the streets. You can ride in one car, split the money and
> run from the police together. The map shows your friends and has one waypoint for all. Missions are not shared yet.
> Only for your own console and game, in story mode. Back up your save first.

- **Download:** `leonida-duo.elf` from the [releases](https://github.com/asiertxodeltoya/leonida-duo/releases). All are
  versions to try: the [changelog](CHANGELOG.md) tells what was seen on a console and what was not.
- **Supported:** `PPSA01547` and `PPSA38500`, game version `01.003.001`.
- **No server:** the consoles talk directly to each other, and never to PSN. See [LINK.md](base/docs/LINK.md).

## On several consoles

All need the same version of the game and of this mod.

1. The host opens the menu with **R3 + D-pad Right**, then **Online > Be the host**, and tells their
   friends the address of the console and the code.
2. Each friend types both on the same page and chooses **Join the host**.
3. **Go to a friend** brings you to one of them, and to the next one each time.

**In one car:** when a friend is at the wheel, press **Triangle** beside the car. You get into a free seat, and they stay
where they are. Whoever takes the wheel later drives on, with the others inside.

**A robbery together:** whatever one of you earns is split between all who are within 250 metres, and when the police are
after one of you, they are after all. **Share the money** and **Share the police** switch that off.

What you do to a friend hurts them on their console, and they can die of it. **Friends can hurt me** switches that off
for you, such as for a mission. The others go by the clock of the host, unless they switch off **Time of the host**.

Everybody can type a name, and choose whom the others see: about 780 characters of the story and its missions, each with
the ready-made outfits that the game has for them. You see yourself like that too, or not, as you like. The game still
takes you for Jason or Lucia, so the story goes on.

At home, the address is the one that the console shows in its network settings. Over the internet it is the public
address of the host, whose router has to send UDP port 8116 to the console. Only give it to somebody you trust.

Only the host needs the open port. To try it with a single console, `python tools/coop_friend.py <address> <code>` plays
a friend on a computer, and three of them with `--friends 3`. With `--fights` they hit you, and with `--hurts` they hurt
people on your streets. `--host <code> --cars 2` is a host with a few people and cars, for a console that joins.
With `--rides` the friend gets into your car, and with `--drives` they come in their own and take you along. `--gives 100`
and `--wanted 2` try the money and the police: both are real in your game, so do not save.

## On one console

In missions with both protagonists, the second player gets the partner that the story already has there. In all others,
the mod makes the missing one. Both share one screen.

> No test with two controllers on a console is written down yet, so expect faults. The second player cannot fight or shoot.
> Tell us how it goes.

1. Sign in a second user on the console and give them a controller.
2. Send `build/leonida-duo.elf` to the console and load the story.
3. Open the menu with **R3 + D-pad Right**, then **Second player**.

| Second controller | |
|---|---|
| Left stick | walk and run |
| Cross | sprint |
| Square | jump |
| Triangle | get into the player's vehicle, or out of it |

**Swap characters** gives the protagonist to the second player, and the other one to you.

## All of OpenLeonidaMenu

**R3 + D-pad Left** opens the whole menu of OpenLeonidaMenu 0.8.0: vehicles, weapons, teleport, clothes, weather, missions
and the rest. Its quick wheel is on **R3 + D-pad Down** here. Its settings are its own, in `/data/leonida-duo`.

While you play together, what it does to you and to your vehicles works as always, but not all of it reaches the others:

- Money that you give yourself is split with friends who are near, as **Share the money** cannot tell where it is from.
- Choose whom you play in **Online**. The other ways to be somebody else or to dress are not shown to friends.
- Only the host changes the traffic, the people and the time for all.

OpenLeonidaMenu itself and this mod cannot be in the game together. Sending this one takes the place of OpenLeonidaMenu, which
stays out until the game is restarted without this mod. Radio 305 can stay: then this menu makes no sounds of its own.

## Build

```sh
make          # build/leonida-duo.elf; needs LLVM and the PS5 payload SDK
make test     # runs the tests on your computer
```

## Credits

- [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu) by jamesst20 (MIT) is the base: the loader, the menu,
  the API, and most of what this knows about the game. See [base/docs](base/docs) for how it all works.
- The names of the game's functions are from the NativeDB of ScriptHook VI (CC BY 4.0).
- 4PlayersCoop for PC showed that the game's own walking tasks can be steered with a controller. None of its code is used.

License: MIT, see `LICENSE`.
