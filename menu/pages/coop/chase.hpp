#pragma once

#include "coop/peer.hpp"

/* The police are after all who are together. */
class Chase {
  public:
    /* Call it in every frame. `stars` are those of the other players, or -1 for who is not near. Somebody on the
     * streets of another player has the police of that one, so theirs count: `leader` is their number, or -1. */
    void update(ol::List<const int32_t> stars, int32_t leader);

    /* On the console that makes the streets: people were killed by another player, and somebody saw it. The police here
     * do not notice by themselves. */
    void report(int32_t crimes) { crimes_ += crimes; }

    void forget() { *this = {}; }

    static constexpr auto needs = ol::listOf<ol::Player::wantedNeeds>;

  private:
    int32_t before_[ol::mostPlayers] = {};
    int32_t own_ = 0;
    int32_t crimes_ = 0; /* since they were calm */
    int32_t punished_ = 0;
    float wait_ = 0.0F; /* seconds until the host counts again */
};
