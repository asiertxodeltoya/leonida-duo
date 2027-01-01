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

void Visit::update(int32_t building) {
    constexpr float aMoment = 20.0F; /* seconds */
    if (building != 0 && building == building_) {
        inside_ += frameSeconds();
        outside_ = 0.0F;
    } else if (building != 0) {
        *this = {};
        building_ = building;
    } else if (building_ != 0) {
        outside_ += frameSeconds();
        if (outside_ > aMoment) {
            forget();
        }
    }
}

uint32_t Visit::seconds() const {
    constexpr float most = 65000.0F; /* as there are 16 bits for it */
    const float seconds = inside_ < most ? inside_ : most;
    return building_ != 0 ? static_cast<uint32_t>(seconds) + 1 : 0;
}

void SharedRoom::update(const Seen &seen) {
    constexpr float near = 25.0F;    /* metres, for somebody who may go in next */
    constexpr float gone = 60.0F;    /* metres: nobody knows what goes on in there any more */
    constexpr float aMoment = 20.0F; /* seconds */
    const int32_t before = building_;
    const bool isOther = seen.own != 0 && seen.own != building_;
    if (seen.distance > gone || isOther) {
        building_ = 0;
    }
    const bool isTogether = seen.own != 0 ? seen.theirs == seen.own : seen.distance < near;
    if (seen.theirs != 0 && isTogether && seen.distance <= gone) {
        building_ = seen.theirs;
    }
    outside_ = building_ != 0 && seen.own == 0 && seen.theirs != building_ ? outside_ + frameSeconds() : 0.0F;
    if (outside_ > aMoment) {
        building_ = 0;
        outside_ = 0.0F;
    }
    if ((before == 0) != (building_ == 0)) {
        log(building_ != 0 ? "[street] the people in the building are those of a friend"
                           : "[street] the people in buildings are the own ones again");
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
