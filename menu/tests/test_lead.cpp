#include "check.hpp"
#include "game.hpp"

#include "coop/lead.hpp"

using namespace ol;

namespace {

constexpr Ride onFoot = {};

constexpr Ride in(uint16_t vehicle, int8_t seat) {
    return {.vehicle = vehicle, .seat = seat, .unused = 0};
}

} // namespace

TEST(theHostMakesTheStreetsOfThoseOnFoot) {
    const Ride rides[] = {onFoot, onFoot, in(5, seats::driver), onFoot};
    CHECK_EQUAL(leaderOf(0, rides, false), 0);
    CHECK_EQUAL(leaderOf(1, rides, false), 0);
    CHECK_EQUAL(leaderOf(2, rides, false), 2);
    CHECK(isFollowed(0, rides, false));
    CHECK(!isFollowed(2, rides, false));
}

TEST(whoeverDrivesMakesTheStreetsOfTheirPassengers) {
    const Ride rides[] = {in(5, seats::passenger), in(5, seats::driver), onFoot, in(6, seats::passenger)};
    CHECK_EQUAL(leaderOf(0, rides, false), 1);
    CHECK_EQUAL(leaderOf(1, rides, false), 1);
    CHECK_EQUAL(leaderOf(2, rides, false), 1); /* those of the host are those of the driver */
    CHECK_EQUAL(leaderOf(3, rides, false), 1); /* somebody of the street drives */
    CHECK(isFollowed(1, rides, false));
    CHECK(!isFollowed(0, rides, false));
}

TEST(inAMissionTheHostMakesTheStreetsOfAll) {
    const Ride rides[] = {in(5, seats::passenger), in(5, seats::driver), onFoot, onFoot};
    CHECK_EQUAL(leaderOf(0, rides, true), 0);
    CHECK_EQUAL(leaderOf(1, rides, true), 0);
    CHECK(isFollowed(0, rides, true));
}

TEST(theStreetsDoNotChangeForAMoment) {
    test::start();
    Lead lead;
    for (int32_t i = 0; i < 10; i++) {
        test::frame();
        lead.update(1);
    }
    lead.update(0);
    CHECK_EQUAL(lead.leader(), 0);
    for (int32_t i = 0; i < 60; i++) {
        test::frame();
        lead.update(1);
    }
    CHECK_EQUAL(lead.leader(), 1);
}
