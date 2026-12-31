#pragma once

#include "coop/street.hpp"

/* Whose game makes the streets that a player sees. Copies come late and close to somebody who drives, so whoever drives
 * has their own streets, and those who ride along have those of the driver. Everybody on foot has those that the host
 * has. During a mission of the host all have the host's, as only that game has the people of the mission.
 *
 * `rides` are those of all players, empty for who is not here. */
int32_t leaderOf(int32_t player, ol::List<const Ride> rides, bool isHostOnMission);

/* Whether somebody else has the streets of this player. */
bool isFollowed(int32_t player, ol::List<const Ride> rides, bool isHostOnMission);

/* The same for the player here, but only once it has been so for a moment. */
class Lead {
  public:
    /* Call it in every frame. */
    void update(int32_t wanted);

    [[nodiscard]] int32_t leader() const { return leader_; }

    void forget() { *this = {}; }

  private:
    int32_t leader_ = 0; /* the host */
    int32_t next_ = 0;
    float since_ = 0.0F; /* seconds */
};
