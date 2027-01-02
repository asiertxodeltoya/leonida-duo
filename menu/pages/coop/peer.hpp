#pragma once

#include "coop/cast.hpp"
#include "ol/link.hpp"

/* What each console tells the others about its player, many times per second. Both have the same menu, or they would
 * not be connected. */
struct PeerState {
    enum Flags : uint32_t {
        Alive = 1U << 0U,
        Riding = 1U << 1U,    /* in or on a vehicle */
        Away = 1U << 2U,      /* in a cutscene, or on the way to another place */
        Fighting = 1U << 3U,  /* with their hands */
        OnMission = 1U << 4U, /* only said by the host */
        Aiming = 1U << 5U,
        Crouching = 1U << 6U,
        Reloading = 1U << 7U,
    };

    static constexpr uint32_t visitShift = 16; /* above it in the flags: for how many seconds they are in a building */

    float position[3];
    float velocity[3];
    float forward[2];
    uint64_t model;  /* one in castGroups */
    uint32_t outfit; /* one of its variants, or 0 */
    uint32_t flags;
    uint32_t jumps; /* how many so far */
    char name[16];  /* as they typed it, or empty */
    uint8_t opponent; /* whom they fight: the number of a player, or anything else for nobody who is known here */
    uint8_t stars; /* how much the police want them */
    uint16_t minutes; /* the time of day where they are, since midnight */
    /* How much they hurt each player so far, in thousandths of a full health. It goes on after the highest number at
     * 0, and only ever grows, so that nothing is lost with a message. */
    uint16_t harm[ol::mostPlayers];
    uint32_t given[ol::mostPlayers]; /* dollars that each player got from them so far, as above */
    uint32_t weapon; /* in their hands, or 0 */
    uint32_t waypoint; /* that they set on the map, see packWaypoint, or 0 */
    /* What they do, see deeds.hpp: the file of an animation and the clip in it, or 0 and a thing to do, or twice 0. */
    uint32_t act[2];
    uint16_t shots; /* how many so far */
    int16_t aim[3]; /* where they aim or shot last, in centimetres from them */
    uint16_t foe;   /* somebody on the streets whom they fight, by the id there, or 0 */
    uint8_t leader; /* only said by the host: whose streets those on foot have, by the number of the player */
    uint8_t scaredId; /* somebody in a building whom they frighten, see robbery.hpp: a number of their own, or 0 */
    uint32_t scared;  /* how and where, see packScare. One after the other, when there are more */

    static constexpr uint8_t nobody = 0xff;
    static constexpr int32_t fullHealth = 1000; /* in the unit of `harm` */

    [[nodiscard]] bool is(Flags flag) const { return (flags & flag) != 0; }
    [[nodiscard]] uint32_t visit() const { return flags >> visitShift; }
    [[nodiscard]] ol::Vec3 place() const { return {.x = position[0], .y = position[1], .z = position[2]}; }
    [[nodiscard]] ol::Vec3 way() const { return {.x = velocity[0], .y = velocity[1], .z = velocity[2]}; }

    /* Whether all of it can be true. It comes from another console, so nothing is certain. */
    [[nodiscard]] bool makesSense() const;
};

static_assert(sizeof(PeerState) == 128, "tools/coop_friend.py has the same");

/* Somebody who is frightened, and where they are. */
struct Scare {
    enum Kind : uint8_t { Nobody, Threatened, Afraid, Dead };

    Kind kind = Nobody;
    ol::Vec3 place;
};

/* To 5 centimetres, as seen from the player. 0 for nobody, and when they are too far away. */
uint32_t packScare(const Scare &scare, const ol::Vec3 &from);
Scare unpackScare(uint32_t packed, const ol::Vec3 &from);

struct OwnLook {
    const char *name;
    uint64_t model; /* one in castGroups, or 0 for the protagonist that is played */
    uint32_t outfit;
};

/* Of the player on this console. What they do to the others is left empty. */
PeerState ownState(uint32_t jumps, const OwnLook &look);

/* Without what the game would take for a code. */
bool isPlainName(const char *name, size_t size);
