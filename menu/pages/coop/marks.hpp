#pragma once

#include "ol/link.hpp"
#include "ol/ol.hpp"

/* The map: where the friends are, and one waypoint for all. Whoever sets one sets it for the others too. */
class Marks {
  public:
    struct Spot {
        bool isKnown = false;
        ol::Vec3 place;
        uint32_t waypoint = 0; /* see PeerState::waypoint */
    };

    /* Call it in every frame, with a spot for each player. */
    void showFriends(ol::List<const Spot> friends);
    void shareWaypoint(ol::List<const Spot> friends);

    /* The waypoint that this player set, for the others, or 0. One that came from them is not told again. */
    [[nodiscard]] uint32_t waypoint() const { return chosen_; }
    void stopSharing();

    /* Takes the marks off the map. The waypoint stays. */
    void hideFriends();

    /* Without touching the map, for when the game has begun anew. */
    void forget() { *this = {}; }

    static constexpr auto friendNeeds =
        ol::listOf<menu::natives::mapMarkAdd, menu::natives::mapMarkMove, menu::addresses::mapMarkRemove,
                   ol::addresses::inventoryLock, ol::addresses::lockEnter, ol::addresses::lockLeave>;
    static constexpr auto waypointNeeds = ol::listOf<menu::natives::setWaypoint, menu::addresses::waypoint,
                                                     menu::values::waypointPosition, menu::values::waypointHidden>;

  private:
    uint32_t marks_[ol::mostPlayers] = {}; /* the game's numbers */
    uint32_t heard_[ol::mostPlayers] = {};
    bool isHeard_[ol::mostPlayers] = {};
    ol::Vec3 last_; /* the waypoint here, or 0, 0 */
    uint32_t chosen_ = 0;
    float untilOwn_ = 0.0F; /* seconds in which a change here comes from a friend */
    bool isStarted_ = false;
};

/* In whole metres, and never 0. */
uint32_t packWaypoint(const ol::Vec3 &place);
ol::Vec3 unpackWaypoint(uint32_t packed);
