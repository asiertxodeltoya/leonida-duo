#pragma once

#include "coop/peer.hpp"

/* The police are after all who are together. */
class Chase {
  public:
    /* Call it in every frame. `stars` are those of the other players, or -1 for who is not near. A guest on the streets
     * of the host has the police of the host, so theirs count: `followsHost`. */
    void update(ol::List<const int32_t> stars, bool followsHost);

    /* On the console of the host: people were killed by a guest, and somebody saw it. The police here do not notice by
     * themselves. */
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
