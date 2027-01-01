#include "check.hpp"
#include "game.hpp"

#include "coop/lead.hpp"

using namespace ol;

namespace {

constexpr Ride onFoot = {};

constexpr Ride in(uint16_t vehicle, int8_t seat) {
    return {.vehicle = vehicle, .seat = seat, .unused = 0};
}

Travellers with(List<const Ride> rides, bool isHostOnMission, int32_t ofHost = 0) {
    return {.rides = rides, .ofHost = ofHost, .isHostOnMission = isHostOnMission};
}

} // namespace

TEST(theHostMakesTheStreetsOfThoseOnFoot) {
    const Ride rides[] = {onFoot, onFoot, in(5, seats::driver), onFoot};
    CHECK_EQUAL(leaderOf(0, with(rides, false)), 0);
    CHECK_EQUAL(leaderOf(1, with(rides, false)), 0);
    CHECK_EQUAL(leaderOf(2, with(rides, false)), 2);
    CHECK(isFollowed(0, with(rides, false)));
    CHECK(!isFollowed(2, with(rides, false)));
}

TEST(whoeverDrivesMakesTheStreetsOfTheirPassengers) {
    const Ride rides[] = {in(5, seats::passenger), in(5, seats::driver), onFoot, in(6, seats::passenger)};
    CHECK_EQUAL(leaderOf(0, with(rides, false)), 1);
    CHECK_EQUAL(leaderOf(1, with(rides, false)), 1);
    CHECK_EQUAL(leaderOf(2, with(rides, false)), 1); /* those of the host are those of the driver */
    CHECK_EQUAL(leaderOf(3, with(rides, false)), 1); /* somebody of the street drives */
    CHECK(isFollowed(1, with(rides, false)));
    CHECK(!isFollowed(0, with(rides, false)));
}

TEST(inAMissionTheHostMakesTheStreetsOfAll) {
    const Ride rides[] = {in(5, seats::passenger), in(5, seats::driver), onFoot, onFoot};
    CHECK_EQUAL(leaderOf(0, with(rides, true)), 0);
    CHECK_EQUAL(leaderOf(1, with(rides, true)), 0);
    CHECK(isFollowed(0, with(rides, true)));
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

TEST(theStreetsOfADriverStayWhenSomebodyGetsOut) {
    const Ride together[] = {in(5, seats::passenger), in(5, seats::driver), onFoot, onFoot};
    const Ride out[] = {onFoot, onFoot, onFoot, in(6, seats::driver)};
    const Ride hostDrives[] = {in(7, seats::driver), onFoot, onFoot, onFoot};
    HostLead lead;
    lead.update(out, 0.0F, false);
    CHECK_EQUAL(lead.leader(), 0);
    lead.update(together, 0.0F, false);
    CHECK_EQUAL(lead.leader(), 1);
    lead.update(out, 20.0F, false);
    CHECK_EQUAL(lead.leader(), 1);
    CHECK_EQUAL(leaderOf(0, with(out, false, lead.leader())), 1);
    CHECK_EQUAL(leaderOf(1, with(out, false, lead.leader())), 1);
    CHECK_EQUAL(leaderOf(2, with(out, false, lead.leader())), 1);
    CHECK_EQUAL(leaderOf(3, with(out, false, lead.leader())), 3);
    CHECK(isFollowed(1, with(out, false, lead.leader())));
    CHECK(!isFollowed(0, with(out, false, lead.leader())));

    lead.update(hostDrives, 20.0F, false);
    CHECK_EQUAL(lead.leader(), 0);
    lead.update(together, 0.0F, false);
    lead.update(out, 150.0F, false); /* they went away */
    CHECK_EQUAL(lead.leader(), 0);
    lead.update(together, 0.0F, false);
    lead.update(out, -1.0F, false); /* they left the game */
    CHECK_EQUAL(lead.leader(), 0);
    lead.update(together, 0.0F, false);
    lead.update(together, 0.0F, true);
    CHECK_EQUAL(lead.leader(), 0);
}
