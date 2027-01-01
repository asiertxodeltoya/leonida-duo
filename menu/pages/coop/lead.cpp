#include "coop/lead.hpp"

using namespace ol;

namespace {

/* Who drives the vehicle that a player is in, or -1. */
int32_t driverOf(int32_t player, List<const Ride> rides) {
    const Ride &ride = rides[player];
    if (ride.vehicle == 0) {
        return -1;
    }
    if (ride.seat == seats::driver) {
        return player;
    }
    for (int32_t i = 0; i < rides.size(); i++) {
        if (rides[i].vehicle == ride.vehicle && rides[i].seat == seats::driver) {
            return i;
        }
    }
    return -1;
}

} // namespace

int32_t leaderOf(int32_t player, const Travellers &all) {
    if (all.isHostOnMission || player < 0 || player >= all.rides.size()) {
        return 0;
    }
    if (const int32_t driver = driverOf(player, all.rides); driver >= 0) {
        return driver;
    }
    const int32_t driver = driverOf(0, all.rides);
    return driver >= 0 ? driver : all.ofHost;
}

bool isFollowed(int32_t player, const Travellers &all) {
    for (int32_t i = 0; i < all.rides.size(); i++) {
        if (i != player && leaderOf(i, all) == player) {
            return true;
        }
    }
    return false;
}

void HostLead::update(List<const Ride> rides, float distance, bool isOnMission) {
    constexpr float farthest = 100.0F; /* metres, before the copies would end */
    if (isOnMission) {
        leader_ = 0;
    } else if (const int32_t driver = driverOf(0, rides); driver >= 0) {
        leader_ = driver;
    } else if (distance < 0.0F || distance > farthest) {
        leader_ = 0;
    }
}

void Lead::update(int32_t wanted) {
    constexpr float longEnough = 0.5F; /* seconds */
    since_ = wanted == next_ ? since_ + frameSeconds() : 0.0F;
    next_ = wanted;
    if (leader_ == next_ || since_ < longEnough) {
        return;
    }
    leader_ = next_;
    char line[64];
    log(TextWriter(line).append("[street] now made by player ", leader_ + 1).text());
}
