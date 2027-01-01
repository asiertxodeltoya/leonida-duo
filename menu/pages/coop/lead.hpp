#pragma once

#include "coop/street.hpp"

/* Whose game makes the streets that a player sees. Copies come late and close to somebody who drives, so whoever drives
 * has their own streets, and those who ride along have those of the driver. Everybody on foot has those that the host
 * has. During a mission of the host all have the host's, as only that game has the people of the mission. */
struct Travellers {
    ol::List<const Ride> rides; /* of all players, empty for who is not here */
    int32_t ofHost = 0;         /* whose streets the host has, see HostLead */
    bool isHostOnMission = false;
};

int32_t leaderOf(int32_t player, const Travellers &company);

/* Whether somebody else has the streets of this player. */
bool isFollowed(int32_t player, const Travellers &company);

/* On the console of the host: whose streets the host has. Those of a driver stay when the host or the driver gets out.
 * Or all that is around them would be taken away and made anew, in front of their eyes. */
class HostLead {
  public:
    /* Call it in every frame. `distance` is that to the player whose streets they are, or below 0 when they left. */
    void update(ol::List<const Ride> rides, float distance, bool isOnMission);

    [[nodiscard]] int32_t leader() const { return leader_; }

    void forget() { leader_ = 0; }

  private:
    int32_t leader_ = 0; /* the host */
};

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
