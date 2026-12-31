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

int32_t leaderOf(int32_t player, List<const Ride> rides, bool isHostOnMission) {
    if (isHostOnMission || player < 0 || player >= rides.size()) {
        return 0;
    }
    if (const int32_t driver = driverOf(player, rides); driver >= 0) {
        return driver;
    }
    const int32_t driver = driverOf(0, rides);
    return driver >= 0 ? driver : 0;
}

bool isFollowed(int32_t player, List<const Ride> rides, bool isHostOnMission) {
    for (int32_t i = 0; i < rides.size(); i++) {
        if (i != player && leaderOf(i, rides, isHostOnMission) == player) {
            return true;
        }
    }
    return false;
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
