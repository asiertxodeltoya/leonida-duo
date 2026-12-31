#pragma once

#include "coop/peer.hpp"

/* Whatever a player earns is split between all who are near. Everybody only changes their own money: the one who earns
 * it gives a part away, tells how much, and the others get it on their consoles. */
class Loot {
  public:
    /* Call it in every frame. `isNear` is for each player whether they get a part. */
    void update(ol::List<const bool> isNear);

    /* What another player said they gave to this one so far, in dollars. */
    void hear(int32_t player, uint32_t given);

    /* What this player gave to another one so far. */
    [[nodiscard]] uint32_t given(int32_t player) const { return given_[player]; }

    void leave(int32_t player) { isHeard_[player] = false; }
    void forget() { *this = {}; }

    static constexpr auto needs = ol::listOf<ol::Player::moneyNeeds>;

  private:
    void count(ol::List<const bool> isNear);
    void split(int64_t earned, ol::List<const bool> isNear);
    void receive();

    const void *owner_ = nullptr; /* whose money it is: Jason and Lucia have their own */
    int64_t last_ = 0;
    int64_t settled_ = 0;  /* the last time that it had come to rest */
    float quiet_ = 0.0F;   /* seconds since it changed */
    int64_t received_ = 0; /* and not in the pocket yet */
    int64_t adding_ = 0;   /* that the game was just told to add */
    uint32_t given_[ol::mostPlayers] = {};
    uint32_t heard_[ol::mostPlayers] = {};
    bool isHeard_[ol::mostPlayers] = {};
};
