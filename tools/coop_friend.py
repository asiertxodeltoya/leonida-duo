#!/usr/bin/env python3
"""Plays the friends on the other consoles, to try the online co-op with a single one.

It joins a host like another console does, and walks around them: standing, walking, running and jumping in turns. With
--host it is the host, for the other way round. With --fights they stand close and hit the player there now and then.

    python tools/coop_friend.py 192.168.1.20 ABCD2345
    python tools/coop_friend.py 192.168.1.20 ABCD2345 --friends 3
    python tools/coop_friend.py 192.168.1.20 ABCD2345 --fights
    python tools/coop_friend.py --host ABCD2345

The packets are those of base/docs/LINK.md, and what is in them is PeerState in menu/pages/coop/peer.hpp.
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
PEER_STATE = struct.Struct("<3f3f2fQIII16sBxH4H")
NAMES = ("Alex", "Sam", "Kim")
LUCIA, JASON = 0x6B13B6B43F959856, 0xFBF1DAE41545B75D  # the models
LOOKS = (LUCIA, 0x1AC332332A7E7C3F, 0xEB357E38621B8C2E)  # Lucia, Boobie Ike and Phil Cassidy
MOST_FRIENDS = len(NAMES)
ALIVE, RIDING, AWAY, FIGHTING = 1, 2, 4, 8
NOBODY = 0xFF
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
            if len(content) == PEER_STATE.size:
                self.others[speaker] = PEER_STATE.unpack(content)
            return
        self.their_clock, self.player = sent_at, own
        self.ping = self.now() - echo if echo else self.ping
        if kind == BYE:
            print("\nThe other one said goodbye.")
            self.leave()
        elif len(content) == PEER_STATE.size:
            self.theirs = PEER_STATE.unpack(content)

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


class Walk:
    """Stands for some seconds, walks a circle, runs a wider one, and jumps."""

    PARTS = (("stands", 5.0, 0.0), ("walks", 10.0, 1.4), ("runs", 10.0, 4.0), ("sprints", 8.0, 6.5))
    RADIUS = 4.0  # metres
    CLOSE = 1.2
    BLOW, EACH_BLOW = 30, 2.0  # thousandths of a full health, seconds

    def __init__(self, index: int = 0, fights: bool = False) -> None:
        self.index = index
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
        return LOOKS[self.index] if self.index else JASON if theirs[8] == LUCIA else LUCIA

    def fight(self, theirs: tuple, seconds: float, opponent: int) -> bytes:
        self.until_blow -= seconds
        if self.until_blow <= 0:
            self.until_blow = self.EACH_BLOW
            self.harm = (self.harm + self.BLOW) & 0xFFFF
        out = (math.cos(self.angle), math.sin(self.angle))
        x, y = (theirs[i] + out[i] * self.CLOSE for i in range(2))
        harm = [self.harm if player == opponent else 0 for player in range(MOST_FRIENDS + 1)]
        return PEER_STATE.pack(x, y, theirs[2], 0, 0, 0, -out[0], -out[1], self.look(theirs), 0, ALIVE | FIGHTING,
                               self.jumps, NAMES[self.index].encode(), opponent, theirs[14], *harm)

    def step(self, theirs: tuple, seconds: float, opponent: int) -> bytes:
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
        return PEER_STATE.pack(x, y, place[2], *way, *along, self.look(theirs), 0, ALIVE, self.jumps,
                               NAMES[self.index].encode(), NOBODY, theirs[14], 0, 0, 0, 0)

    def name(self) -> str:
        return "fights" if self.fights else self.PARTS[self.part][0]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("address", nargs="?", help="of the console that is the host")
    parser.add_argument("code", help="that the host shows")
    parser.add_argument("--host", action="store_true", help="wait for the console instead")
    parser.add_argument("--friends", type=int, default=1, choices=range(1, MOST_FRIENDS + 1), help="how many to play")
    parser.add_argument("--fights", action="store_true", help="hit the player, for 3 %% of their health every 2 seconds")
    parser.add_argument("--port", type=int, default=PORT)
    parser.add_argument("--game", default="01.003.001")
    parser.add_argument("--seconds", type=float, default=math.inf, help="stop after this time")
    version = Path(__file__).resolve().parent.parent / "menu" / "VERSION"
    parser.add_argument("--menu", default=version.read_text().strip() if version.exists() else "")
    args = parser.parse_args()
    if bool(args.address) == args.host:
        parser.error("give the address of the host, or --host")

    versions = (args.game, args.menu)
    walks = [Walk(i, args.fights) for i in range(args.friends)]
    if args.host:
        links = [Friend(args.code, None, args.port, versions, args.friends)]
        parts = [list(enumerate(walks))]  # the host speaks for all, without the number of the guest
        parts[0] = [(0 if i == 0 else i + 1, walk) for i, walk in parts[0]]
    else:
        links = [Friend(args.code, (args.address, args.port), args.port, versions) for _ in walks]
        parts = [[(None, walk)] for walk in walks]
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


def show(friend: Friend, walkers: list) -> None:
    x, y, z = friend.theirs[:3]
    speed = math.hypot(*friend.theirs[3:5])
    name = NAMES[walkers[0][1].index]
    own = 0 if friend.is_host else friend.player
    others = ", ".join(f"{other[12].rstrip(bytes(1)).decode(errors='replace')} ({player + 1})"
                       for player, other in sorted(friend.others.items()))
    print(f"  {name}: {friend.ping:4} ms | they: {x:.1f} {y:.1f} {z:.1f}, {speed:.1f} m/s, flags {friend.theirs[10]} | "
          f"hit {name} by {friend.theirs[15 + own]} | {name} {walkers[0][1].name()}" + (f", hears {others}" if others else ""), flush=True)


if __name__ == "__main__":
    main()
