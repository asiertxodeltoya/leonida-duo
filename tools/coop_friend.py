#!/usr/bin/env python3
"""Plays the friends on the other consoles, to try the online co-op with a single one.

It joins a host like another console does, and walks around them: standing, walking, running and jumping in turns. With
--host it is the host, for the other way round, with a few people and cars around the player. With --fights they stand
close and hit the player there now and then. With --hurts they hurt the nearest person on the streets of the host. With
--rides they get into the vehicle of the player, also as the host, and with --drives they come in one of their own, wait for the player to
get in, and drive around. From then on the streets are theirs, with --people and --cars around the start. With --gives the player gets that many dollars from them, and with --wanted the police. With
--waypoint they set one on the map, 300 metres to the north of the player. With --shoots they fire a
pistol, with --aims they only point it away from the player, and lower it for 3 of every 12 seconds, with --reloads they reload it, and with --does they do something while they stand. With --robs they threaten whoever is ahead of the player in
a shop, for 15 seconds of every 25. --name gives the first of them another name.

    python tools/coop_friend.py 192.168.1.20 ABCD2345
    python tools/coop_friend.py 192.168.1.20 ABCD2345 --friends 3
    python tools/coop_friend.py 192.168.1.20 ABCD2345 --fights
    python tools/coop_friend.py --host ABCD2345

The packets are those of base/docs/LINK.md. What is in them is PeerState in menu/pages/coop/peer.hpp, and StreetMessage
or PlayerMessage in street.hpp.
"""

from __future__ import annotations

import argparse
import math
import re
import secrets
import socket
import struct
import sys
import time
from pathlib import Path

PORT = 8116
MAGIC = 0x4F55444C
PROTOCOL = 1
HELLO, WELCOME, REFUSE, STATE, BYE = range(1, 6)
HOST, GUEST = range(2)
HEADER = struct.Struct("<IBBBBQIIIHBB")
PEER_STATE = struct.Struct("<3f3f2fQIII16sBBH4H4IIIIIH3hHBBI")
STREET = struct.Struct("<3f4BHbBHH")
STREET_LOOK = struct.Struct("<HBBIIIQ")
STREET_MOVE = struct.Struct("<HBB3h3hIHbB")
MOST_LOOKS, MOST_MOVES, MOST_HARM, MOST_PARTS = 5, 30, 16, 180
GUEST_END = struct.Struct(f"<HbBHH{2 * MOST_HARM}H")
OWN_VEHICLE = struct.Struct(f"<Q3h3hIHBBI{MOST_PARTS}I")
OWN_PLACE = struct.Struct("<Q3h3hIHBBI")  # the same without the parts
FIRST_OWN_VEHICLE = 0xFF00
IDS_OF_EACH = FIRST_OWN_VEHICLE // 4
STREETS_AT = PEER_STATE.size + OWN_PLACE.size
STREET_SIZE = STREETS_AT + STREET.size + MOST_LOOKS * STREET_LOOK.size + MOST_MOVES * STREET_MOVE.size
PLAYER_SIZE = PEER_STATE.size + GUEST_END.size + OWN_VEHICLE.size
BUFFALO = 0x006FB8715D528CAE  # a car
PERSON, VEHICLE = 1, 2
DEAD, STREET_FIGHTING, COWERING = 1, 2, 4
NAMES = ("Alex", "Sam", "Kim")
LUCIA, JASON = 0x6B13B6B43F959856, 0xFBF1DAE41545B75D  # the models
LOOKS = (LUCIA, 0x1AC332332A7E7C3F, 0xEB357E38621B8C2E)  # Lucia, Boobie Ike and Phil Cassidy
MOST_FRIENDS = len(NAMES)
MOST_NAME = 15  # bytes
ALIVE, RIDING, AWAY, FIGHTING, AIMING, RELOADING = 1, 2, 4, 8, 32, 128
PISTOL = 0xB46F4EFE  # a Girardi ES18
NOBODY = 0xFF
THREATENED = 1
SCARES = ("nobody", "threatened", "afraid", "dead")
WHY = {7: "wrong code", 8: "another version of the game", 9: "another version of the mod"}
FULL = 10
MASK = (1 << 64) - 1
PATIENCE = 5.0  # seconds


def rotate(value: int, by: int) -> int:
    return ((value << by) | (value >> (64 - by))) & MASK


def sip_hash(key: tuple[int, int], data: bytes) -> int:
    a, b = key[0] ^ 0x736F6D6570736575, key[1] ^ 0x646F72616E646F6D
    c, d = key[0] ^ 0x6C7967656E657261, key[1] ^ 0x7465646279746573

    def mix(rounds: int) -> None:
        nonlocal a, b, c, d
        for _ in range(rounds):
            a = (a + b) & MASK
            c = (c + d) & MASK
            b = rotate(b, 13) ^ a
            d = rotate(d, 16) ^ c
            a = rotate(a, 32)
            c = (c + b) & MASK
            a = (a + d) & MASK
            b = rotate(b, 17) ^ c
            d = rotate(d, 21) ^ a
            c = rotate(c, 32)

    whole = len(data) // 8 * 8
    words = [word for (word,) in struct.iter_unpack("<Q", data[:whole])]
    words.append(int.from_bytes(data[whole:], "little") | ((len(data) & 0xFF) << 56))
    for word in words:
        d ^= word
        mix(2)
        a ^= word
    c ^= 0xFF
    mix(4)
    return a ^ b ^ c ^ d


def derive(key: tuple[int, int], purpose: bytes, data: bytes) -> tuple[int, int]:
    return sip_hash(key, b"\0" + purpose + data), sip_hash(key, b"\1" + purpose + data)


def key_of_code(code: str) -> tuple[int, int]:
    return derive((0, 0), b"leonida-duo code", re.sub("[ -]", "", code).upper().encode())


def key_of_session(code: tuple[int, int], guest: int, host: int) -> tuple[int, int]:
    return derive(code, b"leonida-duo session", struct.pack("<QQ", guest, host))


class Street:
    """What the host told about the people and vehicles around it."""

    def __init__(self) -> None:
        self.looks: dict[int, tuple] = {}
        self.moves: dict[int, tuple[float, tuple, tuple]] = {}  # when, where, and the move
        self.ride = 0
        self.seat = 0
        self.taken = 0

    def read(self, content: bytes) -> None:
        now = time.monotonic()
        *origin, looks, moves, _, _, self.ride, self.seat, _, self.taken, _ = STREET.unpack_from(content, STREETS_AT)
        place = STREETS_AT + STREET.size
        for i in range(min(looks, MOST_LOOKS)):
            look = STREET_LOOK.unpack_from(content, place + i * STREET_LOOK.size)
            self.looks[look[0]] = look
        place += MOST_LOOKS * STREET_LOOK.size
        for i in range(min(moves, MOST_MOVES)):
            move = STREET_MOVE.unpack_from(content, place + i * STREET_MOVE.size)
            self.moves[move[0]] = (now, tuple(origin[j] + move[3 + j] / 100 for j in range(3)), move)
        self.moves = {key: value for key, value in self.moves.items() if now - value[0] < 1.5}

    def hear_player(self, told: tuple) -> None:
        self.ride, self.seat, _, self.taken = told[:4]
        self.looks.clear()
        self.moves.clear()

    def known(self, kind: int) -> list[tuple[int, tuple, tuple]]:
        return [(key, place, move) for key, (_, place, move) in self.moves.items()
                if key in self.looks and self.looks[key][1] == kind]

    def text(self) -> str:
        people, vehicles = self.known(PERSON), self.known(VEHICLE)
        moving = sum(math.hypot(*move[6:9]) > 100 for _, _, move in vehicles)
        flags = [sum(bool(move[1] & flag) for _, _, move in people) for flag in (DEAD, STREET_FIGHTING, COWERING)]
        riding = sum(move[10] != 0 for _, _, move in people)
        drivers = {move[10] for _, _, move in people if move[11] == -1}
        empty = sum(key not in drivers for key, _, move in vehicles if math.hypot(*move[6:9]) <= 100)
        return (f"streets: {len(people)} people ({riding} in vehicles, {flags[0]} dead, {flags[1]} fight, "
                f"{flags[2]} cower), {len(vehicles)} vehicles ({moving} drive, "
                f"{empty} stand without a driver), {len(self.moves)} in all")


class Friend:
    def __init__(self, code: str, address: tuple[str, int] | None, port: int, versions: tuple[str, str],
                 friends: int = 1):
        self.code = key_of_code(code)
        self.address = address
        self.is_host = address is None
        self.friends = friends  # for whom the host speaks, with itself
        self.greeting = struct.pack("<16s16sQ", *(version.encode() for version in versions), secrets.randbits(63) + 1)
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(("0.0.0.0", port if self.is_host else 0))
        self.socket.setblocking(False)
        self.start = time.monotonic()
        self.guest = secrets.randbits(63) + 1
        self.pending: tuple[int, int] | None = None
        self.leave()

    def leave(self) -> None:
        self.session = 0
        self.key = (0, 0)
        self.sent = self.their_clock = 0
        self.received = [0] * (MOST_FRIENDS + 1)
        self.player = 0
        self.others: dict[int, tuple] = {}
        self.heard_at = 0.0
        self.ping = 0
        self.theirs: tuple | None = None
        self.street = Street()

    def now(self) -> int:
        return int((time.monotonic() - self.start) * 1000) + 1

    def send(self, key: tuple[int, int], kind: int, session: int, content: bytes, number: int = 0, echo: int = 0,
             player: int = 0):
        sender = HOST if self.is_host else GUEST
        # The guest is player 1, and the friends of the host come after them.
        players = (1 | 2 | sum(4 << i for i in range(self.friends - 1))) if self.is_host else 0
        header = HEADER.pack(MAGIC, PROTOCOL, kind, sender, player, session, number, self.now(), echo, len(content),
                             players, int(self.is_host))
        signature = struct.pack("<Q", sip_hash(key, header + content))
        try:
            self.socket.sendto(header + content + signature, self.address)
        except OSError:
            pass  # such as no network for a moment

    def poll(self) -> None:
        while True:
            try:
                data, sender = self.socket.recvfrom(2048)
            except BlockingIOError:
                break
            except ConnectionResetError:
                continue  # Windows tells here that nobody listened to an earlier packet
            self.take(data, sender)
        if self.session and time.monotonic() - self.heard_at > PATIENCE:
            print("\nThe other one says nothing any more.")
            self.leave()

    def take(self, data: bytes, sender: tuple[str, int]) -> None:
        if len(data) < HEADER.size + 8:
            return
        magic, _, kind, side, player, session, number, sent_at, echo, size, _, own = HEADER.unpack_from(data)
        if magic != MAGIC or len(data) != HEADER.size + size + 8 or side == (HOST if self.is_host else GUEST):
            return
        body, content = data[:-8], data[HEADER.size : -8]
        signature = struct.unpack("<Q", data[-8:])[0]
        if kind in (HELLO, WELCOME, REFUSE):
            if signature == sip_hash(self.code, body):
                self.greet(kind, session, content, sender)
            return
        if self.is_host and self.pending and session == self.pending[1]:
            key = key_of_session(self.code, *self.pending)
            if signature == sip_hash(key, body):
                self.leave()
                self.key, self.session, self.pending = key, session, None
                self.address = sender
                print("A guest is connected.")
        speaker = 1 if self.is_host else player
        if session != self.session or signature != sip_hash(self.key, body) or speaker >= len(self.received):
            return
        if number <= self.received[speaker]:
            return
        self.received[speaker], self.heard_at, self.address = number, time.monotonic(), sender
        if speaker > 1 or (speaker == 1 and not self.is_host):  # another guest, passed on by the host
            if len(content) in (PLAYER_SIZE, STREET_SIZE):
                self.others[speaker] = PEER_STATE.unpack_from(content)
            return
        self.their_clock, self.player = sent_at, own
        self.ping = self.now() - echo if echo else self.ping
        if kind == BYE:
            print("\nThe other one said goodbye.")
            self.leave()
        elif len(content) in (PLAYER_SIZE, STREET_SIZE):
            self.theirs = PEER_STATE.unpack_from(content)
            if len(content) == STREET_SIZE:
                self.street.read(content)
            else:  # the streets are those of somebody else
                self.told = GUEST_END.unpack_from(content, PEER_STATE.size)
                self.street.hear_player(self.told)

    def greet(self, kind: int, session: int, content: bytes, sender: tuple[str, int]) -> None:
        if self.is_host and kind == HELLO:
            self.address = sender if not self.session else self.address
            if self.pending is None or self.pending[0] != session:
                self.pending = (session, secrets.randbits(63) + 1)
            self.send(self.code, WELCOME, session, struct.pack("<Q", self.pending[1]))
        elif not self.is_host and session == self.guest and not self.session:
            if kind == REFUSE:
                if struct.unpack("<I", content)[0] == FULL:
                    return  # until somebody leaves
                sys.exit("The host refuses: " + WHY.get(struct.unpack("<I", content)[0], "unknown reason"))
            if kind == WELCOME:
                self.session = struct.unpack("<Q", content)[0]
                self.key = key_of_session(self.code, self.guest, self.session)
                self.heard_at = time.monotonic()
                print("Connected to the host.")

    def call(self) -> None:
        self.send(self.code, HELLO, self.guest, self.greeting)

    def tell(self, content: bytes, player: int) -> None:
        self.sent += 1
        silence = int((time.monotonic() - self.heard_at) * 1000)
        is_own = player == (0 if self.is_host else self.player)
        echo = self.their_clock + silence if self.their_clock and is_own else 0
        self.send(self.key, STATE, self.session, content, self.sent, echo, player)


class Hurt:
    """Hurts the nearest person on the streets of the host, a third of their health at a time."""

    EACH = 3.0  # seconds

    def __init__(self) -> None:
        self.harm: dict[int, int] = {}
        self.left = self.EACH
        self.victim = 0
        self.start: tuple = ()
        self.watched = 0.0

    def step(self, street: Street, place: tuple, seconds: float) -> dict[int, int]:
        self.left -= seconds
        self.watched -= seconds
        people = {key: (where, move) for key, where, move in street.known(PERSON) if not move[10]}
        if self.victim and self.watched <= 0:
            self.watched = 0.5
            self.tell(people)
        if self.left <= 0 and people:
            self.left = self.EACH
            if self.victim not in people or people[self.victim][1][1] & DEAD:
                alive = [key for key, (_, move) in people.items() if not move[1] & DEAD]
                self.victim = min(alive, key=lambda key: math.dist(people[key][0], place), default=0)
                self.start = people[self.victim][0] if self.victim else ()
            if self.victim:
                self.harm[self.victim] = self.harm.get(self.victim, 0) + 334
                distance = math.dist(people[self.victim][0], place)
                print(f"  hurts person {self.victim}, {distance:.0f} m away: {self.harm[self.victim]}")
        self.harm = {key: harm for key, harm in self.harm.items() if key in street.moves}
        return self.harm

    def tell(self, people: dict[int, tuple]) -> None:
        """What becomes of the one who was hurt last."""
        if self.victim not in people:
            print(f"    person {self.victim} is not on foot here any more")
            self.victim = 0
            return
        where, move = people[self.victim]
        does = [name for flag, name in ((DEAD, "dead"), (STREET_FIGHTING, "fights"), (COWERING, "cowers"))
                if move[1] & flag]
        print(f"    person {self.victim}: {math.hypot(*move[6:9]) / 100:.1f} m/s, {math.dist(where, self.start):.0f} m "
              f"from there{', ' if does else ''}{', '.join(does)}")


def guest_end(harm: dict[int, int], ride: tuple[int, int] = (0, 0), vehicle: bytes = b"") -> bytes:
    pairs = [part for pair in list(harm.items())[:MOST_HARM] for part in pair]
    return (GUEST_END.pack(*ride, 0, 0, 0, *pairs, *[0] * (2 * MOST_HARM - len(pairs)))
            + vehicle.ljust(OWN_VEHICLE.size, b"\0"))


class Drive:
    """Waits beside the player in a car, and drives in circles once they are in it, or after some time."""

    WAITS, SPEED, RADIUS = 25.0, 7.0, 18.0  # seconds, metres per second, metres

    def __init__(self, car: int) -> None:
        self.car = car or BUFFALO
        self.left = self.WAITS
        self.angle = 0.0
        self.center: tuple | None = None

    def step(self, friend: Friend, seconds: float) -> tuple[tuple, tuple, tuple]:
        """Where the car is, its way, and its front."""
        own = FIRST_OWN_VEHICLE + friend.player
        place = friend.theirs[:3]
        if self.center is None:
            self.center = (place[0] + 5 - self.RADIUS, place[1], place[2])  # it stands to the east of them
        if friend.street.ride == own and self.left > 0:
            print("  the player is in the car")
            self.left = 0.0
        self.left -= seconds
        speed = self.SPEED if self.left <= 0 else 0.0
        self.angle += speed / self.RADIUS * seconds
        out = (math.cos(self.angle), math.sin(self.angle))
        front = (-out[1], out[0], 0.0)
        where = (self.center[0] + out[0] * self.RADIUS, self.center[1] + out[1] * self.RADIUS, self.center[2])
        return where, tuple(part * speed for part in front), front

    def vehicle(self, way: tuple) -> bytes:
        heading = round((self.angle % (2 * math.pi)) / (2 * math.pi) * 4096) & 0xFFF
        return OWN_VEHICLE.pack(self.car, 0, 0, 0, *(int(part * 100) for part in way), heading, 1, 0, 1, 0,
                                *[0] * MOST_PARTS)


class Extras:
    """The streets of a pretend host: people who walk around the player, and cars that drive around them."""

    # Models of the story, as those are there in each version of the game.
    PEOPLE = (0x1AC332332A7E7C3F, 0xEB357E38621B8C2E)

    def __init__(self, people: int, cars: int, car: int) -> None:
        self.people, self.cars, self.car = people, cars, car or BUFFALO
        self.angle = 0.0
        self.center: tuple[float, ...] | None = None

    @staticmethod
    def move(key: int, angle: float, radius: float, speed: float, vehicle: int = 0) -> bytes:
        out = (math.cos(angle), math.sin(angle))
        way = (int(-out[1] * speed * 100), int(out[0] * speed * 100), 0)
        heading = round((angle % (2 * math.pi)) / (2 * math.pi) * 4096) & 0xFFF
        place = (int(out[0] * radius * 100), int(out[1] * radius * 100), 0)
        return STREET_MOVE.pack(key, 0, NOBODY, *place, *way, heading, vehicle, -1 if vehicle else 0, 0)

    def step(self, theirs: tuple, seconds: float, player: int = 0, ride: tuple[int, int] = (0, 0)) -> bytes:
        first = player * IDS_OF_EACH
        if self.center is None or math.dist(self.center, theirs[:3]) > 60:
            self.center = theirs[:3]
        self.angle += seconds
        looks, moves = [], []
        for i in range(self.cars):
            radius, speed = 14.0 + 4 * i, 8.0
            angle = self.angle * speed / radius + i
            looks.append(STREET_LOOK.pack(first + 1 + i, VEHICLE, 0, 0, 0, 0, self.car))
            moves.append(self.move(first + 1 + i, angle, radius, speed))
        for i in range(self.people):
            radius, speed = 6.0 + i, 1.4
            model = self.PEOPLE[i % len(self.PEOPLE)]
            looks.append(STREET_LOOK.pack(first + 101 + i, PERSON, 0, 0, 0, 0, model))
            moves.append(self.move(first + 101 + i, self.angle * speed / radius + 2 * i, radius, speed))
        looks, moves = looks[:MOST_LOOKS], moves[:MOST_MOVES]
        head = STREET.pack(*self.center, len(looks), len(moves), len(moves), 0, *ride, 0, 0, 0)
        return (head + b"".join(looks).ljust(MOST_LOOKS * STREET_LOOK.size, b"\0")
                + b"".join(moves).ljust(MOST_MOVES * STREET_MOVE.size, b"\0"))


class Walk:
    """Stands for some seconds, walks a circle, runs a wider one, and jumps."""

    PARTS = (("stands", 5.0, 0.0), ("walks", 10.0, 1.4), ("runs", 10.0, 4.0), ("sprints", 8.0, 6.5))
    RADIUS = 4.0  # metres
    CLOSE = 1.2
    BLOW, EACH_BLOW = 30, 2.0  # thousandths of a full health, seconds
    EACH_SHOT = 0.5  # seconds

    def __init__(self, index: int = 0, fights: bool = False, gives: int = 0, stars: int = 0,
                 waypoint: bool = False, title: str = "", shoots: bool = False, does: str = "",
                 robs: bool = False, aims: bool = False, reloads: bool = False) -> None:
        self.reloads = reloads
        self.aims = aims
        self.robs = robs
        self.index = index
        self.leader = 0  # whose streets the host has
        self.title = title or NAMES[index]
        self.gives, self.stars = gives, stars
        self.weapon = PISTOL if shoots or aims or reloads else 0
        self.shoots = shoots
        self.shots, self.until_shot = 0, self.EACH_SHOT
        self.thing = hash_of(does) if does else 0
        self.model = 0  # or the usual one
        self.sets_waypoint = waypoint
        self.waypoint = 0
        self.time = 0.0
        self.fights = fights
        self.harm = 0
        self.until_blow = self.EACH_BLOW
        self.center: tuple[float, float, float] | None = None
        self.angle = index * 2 * math.pi / MOST_FRIENDS
        self.jumps = 0
        self.part = 0
        self.left = self.PARTS[0][1]

    def look(self, theirs: tuple) -> int:
        # The other protagonist first, and then somebody else of the story.
        return self.model or (LOOKS[self.index] if self.index else JASON if theirs[8] == LUCIA else LUCIA)

    def fight(self, theirs: tuple, seconds: float, opponent: int) -> bytes:
        self.until_blow -= seconds
        if self.until_blow <= 0:
            self.until_blow = self.EACH_BLOW
            self.harm = (self.harm + self.BLOW) & 0xFFFF
        out = (math.cos(self.angle), math.sin(self.angle))
        x, y = (theirs[i] + out[i] * self.CLOSE for i in range(2))
        return self.pack(theirs, (x, y, theirs[2]), (0, 0, 0), (-out[0], -out[1]), ALIVE | FIGHTING, opponent)

    def pack(self, theirs: tuple, place: tuple, way: tuple, front: tuple, flags: int, opponent: int = NOBODY) -> bytes:
        harm = [self.harm if player == opponent else 0 for player in range(MOST_FRIENDS + 1)]
        # Some seconds after the start, as what they said at first is from before.
        given, stars = (self.gives, self.stars) if self.time > 8 else (0, 0)
        if self.sets_waypoint and self.time > 8 and not self.waypoint:
            self.waypoint = (round(theirs[1] + 300) & 0xFFFF) << 16 | round(theirs[0]) & 0xFFFF
        scare = (0, 0)
        if self.robs and self.time % 25 > 10:
            ahead = (theirs[0] + theirs[6] * 2, theirs[1] + theirs[7] * 2, theirs[2])
            scare = (int(self.time // 25) % 255 + 1, pack_scare(THREATENED, ahead, place))
        return PEER_STATE.pack(*place, *way, *front[:2], self.look(theirs), 0, flags, self.jumps,
                               self.title.encode(), opponent, stars, theirs[15], *harm,
                               *[given] * (MOST_FRIENDS + 1), self.weapon, self.waypoint, 0, self.thing, self.shots,
                               *(round(part * 1500) for part in front[:2]), 0, 0, self.leader, *scare)

    def step(self, theirs: tuple, seconds: float, opponent: int) -> bytes:
        self.time += seconds
        self.until_shot -= seconds
        reloads = self.reloads and self.time % 12 > 10
        if self.shoots and self.until_shot <= 0 and not reloads:
            self.until_shot = self.EACH_SHOT
            self.shots = (self.shots + 1) & 0xFFFF
        if self.fights:
            return self.fight(theirs, seconds, opponent)
        place = theirs[:3]
        if self.center is None or math.dist(self.center, place) > 25.0:
            self.center = place  # comes along
        self.left -= seconds
        if self.left <= 0:
            self.part = (self.part + 1) % len(self.PARTS)
            self.left = self.PARTS[self.part][1]
            self.jumps += self.part == 0
        speed = self.PARTS[self.part][2]
        self.angle += speed / self.RADIUS * seconds
        out = (math.cos(self.angle), math.sin(self.angle))
        along = (-out[1], out[0])
        x, y = (self.center[i] + out[i] * self.RADIUS for i in range(2))
        way = (along[0] * speed, along[1] * speed, 0.0)
        raises = self.shoots or self.aims and self.time % 12 < 9
        flags = ALIVE | (AIMING if raises else 0) | (RELOADING if reloads else 0)
        return self.pack(theirs, (x, y, place[2]), way, out if self.aims else along, flags)

    def name(self) -> str:
        return "fights" if self.fights else self.PARTS[self.part][0]


def pack_scare(kind: int, place: tuple, origin: tuple) -> int:
    """See packScare in menu/pages/coop/peer.cpp."""
    way = [place[i] - origin[i] for i in range(3)]
    if max(map(abs, way)) > 25:
        return 0
    x, y, z = (round(part / 0.05) + 512 for part in way)
    return kind << 30 | z << 20 | y << 10 | x


def scare_text(state: tuple) -> str:
    """Whom somebody frightens in a building, and where that is from them."""
    number, packed = state[-2:]
    if not number or not packed:
        return ""
    way = [((packed >> shift & 1023) - 512) * 0.05 for shift in (0, 10, 20)]
    return f", frightens {number}: {SCARES[packed >> 30]} at {way[0]:.1f} {way[1]:.1f} {way[2]:.1f}"


def hash_of(text: str) -> int:
    """What the game calls something, see textKeyOf in base/include/ol/hash.hpp."""
    value = 0
    for byte in text.lower().encode():
        value = (value + byte) & 0xFFFFFFFF
        value = (value + (value << 10)) & 0xFFFFFFFF
        value ^= value >> 6
    value = (value + (value << 3)) & 0xFFFFFFFF
    value ^= value >> 11
    return (value + (value << 15)) & 0xFFFFFFFF


def model_of(text: str) -> int:
    """The game's hash for the name of a model, see hashOf in base/include/ol/hash.hpp. Or a number as it is."""
    if text.startswith("0x"):
        return int(text, 16)
    most = (1 << 64) - 1
    first, second = 0x87C37B91114253D5, 0x4CF5AD432745937F
    data = text.lower().encode()

    def turn(value: int, bits: int) -> int:
        return (value << bits | value >> (64 - bits)) & most

    def mix(value: int) -> int:
        value = (value ^ value >> 33) * 0xFF51AFD7ED558CCD & most
        value = (value ^ value >> 33) * 0xC4CEB9FE1A85EC53 & most
        return value ^ value >> 33

    low = high = 0
    for at in range(0, len(data), 16):
        words = [int.from_bytes(data[i:i + 8], "little") for i in (at, at + 8)]
        low ^= turn(words[0] * first & most, 31) * second & most
        other = turn(words[1] * second & most, 33) * first & most
        if at + 16 > len(data):
            high ^= other
            break
        low = ((turn(low, 27) + high) * 5 + 0x52DCE729) & most
        high ^= other
        high = ((turn(high, 31) + low) * 5 + 0x38495AB5) & most
    low, high = low ^ len(data), high ^ len(data)
    low = (low + high) & most
    high = (high + low) & most
    return (mix(low) + mix(high)) & most


def plain_name(text: str) -> str:
    """As the console wants it, see isPlainName in menu/pages/coop/peer.cpp."""
    if len(text.encode()) > MOST_NAME or "~" in text or not text.isprintable():
        raise argparse.ArgumentTypeError(f"at most {MOST_NAME} bytes, and without ~")
    return text


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("address", nargs="?", help="of the console that is the host")
    parser.add_argument("code", help="that the host shows")
    parser.add_argument("--host", action="store_true", help="wait for the console instead")
    parser.add_argument("--friends", type=int, default=1, choices=range(1, MOST_FRIENDS + 1), help="how many to play")
    parser.add_argument("--fights", action="store_true", help="hit the player, for 3 %% of their health every 2 seconds")
    parser.add_argument("--hurts", action="store_true", help="hurt people on the streets of the host")
    parser.add_argument("--rides", action="store_true", help="get into the vehicle of the host, or of the guest")
    parser.add_argument("--drives", action="store_true", help="come in a car, and take the host along")
    parser.add_argument("--gives", type=int, default=0, help="how many dollars everybody gets")
    parser.add_argument("--wanted", type=int, default=0, choices=range(7), help="how many stars they have")
    parser.add_argument("--waypoint", action="store_true", help="set one on the map")
    parser.add_argument("--shoots", action="store_true", help="fire a pistol twice a second, ahead of them")
    parser.add_argument("--aims", action="store_true", help="point a pistol away from the player, and lower it now and then")
    parser.add_argument("--reloads", action="store_true", help="reload a pistol for 2 of every 12 seconds")
    parser.add_argument("--robs", action="store_true", help="threaten whoever is ahead of the player in a shop")
    parser.add_argument("--does", default="", help="a thing to do while they stand, such as stand_fishing")
    parser.add_argument("--name", type=plain_name, default="", help="of the first friend, instead of " + NAMES[0])
    parser.add_argument("--model", type=model_of, default=0, help="of the first friend, one in cast.cpp: cs_hitman")
    parser.add_argument("--people", type=int, default=3, choices=range(4), help="with --host or --drives: how many walk around")
    parser.add_argument("--cars", type=int, default=0, choices=range(3), help="with --host or --drives: how many drive around")
    parser.add_argument("--car", type=lambda text: int(text, 0), default=0, help="their model, as a number")
    parser.add_argument("--port", type=int, default=PORT)
    parser.add_argument("--game", default="01.003.001")
    parser.add_argument("--seconds", type=float, default=math.inf, help="stop after this time")
    version = Path(__file__).resolve().parent.parent / "menu" / "VERSION"
    parser.add_argument("--menu", default=version.read_text().strip() if version.exists() else "")
    args = parser.parse_args()
    if bool(args.address) == args.host:
        parser.error("give the address of the host, or --host")

    versions = (args.game, args.menu)
    walks = [Walk(i, args.fights, args.gives, args.wanted, args.waypoint and i == 0, args.name if i == 0 else "",
                  args.shoots, args.does, args.robs, args.aims, args.reloads)
             for i in range(args.friends)]
    walks[0].model = args.model
    if args.host:
        links = [Friend(args.code, None, args.port, versions, args.friends)]
        parts = [list(enumerate(walks))]  # the host speaks for all, without the number of the guest
        parts[0] = [(0 if i == 0 else i + 1, walk) for i, walk in parts[0]]
    else:
        links = [Friend(args.code, (args.address, args.port), args.port, versions) for _ in walks]
        parts = [[(None, walk)] for walk in walks]
    hurt = Hurt()
    drive = Drive(args.car)
    extras = Extras(args.people, args.cars, args.car)
    each = 1 / 30
    next_call = last_line = 0.0
    end = time.monotonic() + args.seconds
    print("Waiting for a guest." if args.host else "Calling the host.")
    try:
        while time.monotonic() < end:
            now = time.monotonic()
            is_calling = now >= next_call
            is_telling = now - last_line >= 1
            next_call = now + 0.5 if is_calling else next_call
            last_line = now if is_telling else last_line
            for friend, walkers in zip(links, parts):
                friend.poll()
                if friend.session:
                    for player, walk in walkers:
                        content = walk.step(friend.theirs, each, 1 if args.host else 0) if friend.theirs else b""
                        if content and player == 0 and args.rides and friend.street.ride and friend.street.seat == -1:
                            walk.leader = 1  # also once they got out
                            content = walk.pack(friend.theirs, friend.theirs[:3], friend.theirs[3:6],
                                                friend.theirs[6:8], ALIVE | RIDING)
                            content += guest_end({}, (friend.street.ride, 0))
                        elif content and player == 0 and walk.leader:
                            content += guest_end({})
                        elif content and player == 0:
                            content += bytes(OWN_PLACE.size) + extras.step(friend.theirs, each)
                        elif content:
                            harm, ride, vehicle, streets = {}, (0, 0), b"", b""
                            if walk is walks[0]:
                                harm = hurt.step(friend.street, friend.theirs[:3], each) if args.hurts else {}
                                if args.rides and friend.street.ride and friend.street.seat == -1:
                                    ride = (friend.street.ride, 0)
                                    content = walk.pack(friend.theirs, friend.theirs[:3], friend.theirs[3:6],
                                                        friend.theirs[6:8], ALIVE | RIDING)
                                elif args.drives:
                                    ride = (FIRST_OWN_VEHICLE + friend.player, -1)
                                    where, way, front = drive.step(friend, each)
                                    vehicle = drive.vehicle(way)
                                    content = walk.pack(friend.theirs, where, way, front, ALIVE | RIDING)
                                    if friend.street.ride == ride[0]:
                                        streets = extras.step(friend.theirs, each, friend.player, ride)
                            content += vehicle[:OWN_PLACE.size] + streets if streets else guest_end(harm, ride, vehicle)
                        friend.tell(content, friend.player if player is None else player)
                    if friend.theirs and is_telling:
                        show(friend, walkers)
                elif not args.host and is_calling:
                    friend.call()
            time.sleep(each)
    except KeyboardInterrupt:
        pass
    for friend in links:
        if friend.session:
            friend.send(friend.key, BYE, friend.session, b"", friend.sent + 1)


def waypoint_text(packed: int) -> str:
    x, y = struct.unpack("<2h", struct.pack("<I", packed))
    return f"{x} {y}" if packed else "none"


def show(friend: Friend, walkers: list) -> None:
    x, y, z = friend.theirs[:3]
    speed = math.hypot(*friend.theirs[3:5])
    name = walkers[0][1].title
    own = 0 if friend.is_host else friend.player
    others = ", ".join(f"{other[12].rstrip(bytes(1)).decode(errors='replace')} ({player + 1})"
                       for player, other in sorted(friend.others.items()))
    print(f"  {name}: {friend.ping:4} ms | they: {x:.1f} {y:.1f} {z:.1f}, {speed:.1f} m/s, flags {friend.theirs[10]} | "
          f"hit {name} by {friend.theirs[16 + own]}, gave {friend.theirs[20 + own]}, {friend.theirs[14]} stars, "
          f"weapon {friend.theirs[24]:#x}, waypoint {waypoint_text(friend.theirs[25])}{scare_text(friend.theirs)} | "
          f"{name} {walkers[0][1].name()}" + (f", hears {others}" if others else ""),
          flush=True)
    if not friend.is_host and walkers[0][1].index == 0:
        print(f"  {friend.street.text()}, the host is in {friend.street.ride:#x} at {friend.street.seat}", flush=True)


if __name__ == "__main__":
    main()
