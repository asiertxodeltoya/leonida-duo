#pragma once

#include "coop/peer.hpp"

/* The people and vehicles on the streets of one console, on their way to the others. See lead.hpp for which one. All of
 * a message has to fit into LinkParcel::mostBytes. A message may get lost, so each one can be read without those before
 * it. */

/* Who or what somebody is. It stays the same, so each message has only a few of them, in turns. */
struct StreetLook {
    enum Kind : uint8_t { Person = 1, Vehicle = 2 };

    uint16_t id; /* see idsOfEach */
    uint8_t kind;
    uint8_t unused1;
    uint32_t variant; /* of the outfit, or the ready-made look of a vehicle, or 0 */
    uint32_t weapon;  /* in the hands, or the part that is the paint of a vehicle, or 0 */
    uint32_t unused2;
    uint64_t model;
};

/* What somebody does. */
struct StreetMove {
    enum Flags : uint8_t {
        Dead = 1U << 0U,
        Fighting = 1U << 1U,
        Cowering = 1U << 2U, /* they are afraid, and hide where they are */
    };

    uint16_t id;
    uint8_t flags;
    uint8_t opponent; /* the number of a player, or PeerState::nobody */
    int16_t place[3]; /* centimetres from the origin of the message */
    int16_t way[3];   /* centimetres per second */
    uint32_t turn;    /* see packTurn */
    uint16_t vehicle; /* the id of the one they are in, or 0 */
    int8_t seat;
    uint8_t unused;

    [[nodiscard]] bool is(Flags flag) const { return (flags & flag) != 0; }
};

/* The own vehicle of a guest has this number and that of the player as its id. */
inline constexpr uint16_t firstOwnVehicle = 0xff00;

/* So many ids below it belong to each player, for when the streets are theirs. So one id never means two things while
 * the streets go from one console to another one. */
inline constexpr uint16_t idsOfEach = firstOwnVehicle / ol::mostPlayers;

/* The vehicle that a player is in. */
struct Ride {
    uint16_t vehicle; /* its id, or 0 */
    int8_t seat;
    uint8_t unused;
};

struct Street {
    static constexpr int32_t mostLooks = 5;
    static constexpr int32_t mostMoves = 30;

    float origin[3];
    uint8_t lookCount;
    uint8_t moveCount;
    uint8_t total; /* how many are shared in all */
    uint8_t unused1;
    Ride ride;      /* of the player who says this */
    uint16_t taken; /* as in PlayerMessage */
    uint16_t unused2;
    StreetLook looks[mostLooks];
    StreetMove moves[mostMoves];

    /* Whether all of it can be true. */
    [[nodiscard]] bool makesSense() const;
};

/* How much a player hurt somebody so far, in the unit of PeerState::harm. */
struct StreetHarm {
    uint16_t id; /* or 0 for nobody */
    uint16_t harm;
};

/* What a guest drives, or drove last. */
struct OwnVehiclePlace {
    uint64_t model;   /* or 0 for none */
    int16_t place[3]; /* centimetres from the player */
    int16_t way[3];   /* centimetres per second */
    uint32_t turn;    /* see packTurn */
    uint16_t number;  /* another one for each vehicle */
    uint8_t partCount; /* or 0 when it has too many */
    uint8_t isDriven;
    uint32_t unused;
};

struct OwnVehicle : OwnVehiclePlace {
    static constexpr int32_t mostParts = 180;

    uint32_t parts[mostParts]; /* its paint too */
};

/* What the consoles send. The state of the player comes first in both. This one is of whoever makes the streets. The
 * parts of their vehicle do not fit, so a guest says them in a PlayerMessage before. */
struct StreetMessage {
    PeerState player;
    OwnVehiclePlace vehicle; /* empty for the host, whose vehicle is on the streets */
    Street street;
};

/* And this one of everybody else. */
struct PlayerMessage {
    static constexpr int32_t mostHarm = 16;

    PeerState player;
    Ride ride;
    uint16_t taken; /* the id of a vehicle that they drive away with, or 0 */
    uint16_t unused;
    StreetHarm harm[mostHarm];
    OwnVehicle vehicle;
};

static_assert(sizeof(StreetLook) == 24, "tools/coop_friend.py has the same");
static_assert(sizeof(StreetMove) == 24, "tools/coop_friend.py has the same");
static_assert(sizeof(StreetMessage) == 1024, "tools/coop_friend.py has the same");
static_assert(sizeof(OwnVehicle) == 752, "tools/coop_friend.py has the same");
static_assert(sizeof(PlayerMessage) == 952, "tools/coop_friend.py has the same");

/* Such as a shop. Without the native, nowhere is. */
bool isInBuilding(const ol::Vec3 &place);

/* A number for the building there, or 0. Only this console knows it by that number. */
int32_t buildingAt(const ol::Vec3 &place);

/* Where the front and the right side of something point. */
struct StreetTurn {
    ol::Vec3 forward;
    ol::Vec3 right;
};

/* To about a third of a degree. */
uint32_t packTurn(const StreetTurn &turn);
StreetTurn unpackTurn(uint32_t packed);

int16_t packLength(float metres);
float unpackLength(int16_t packed);
void packVector(int16_t (&packed)[3], const ol::Vec3 &vector);
ol::Vec3 unpackVector(const int16_t (&packed)[3]);
