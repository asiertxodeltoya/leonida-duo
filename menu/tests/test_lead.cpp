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

TEST(aFewStepsOutsideAreStillTheSameVisit) {
    test::start();
    Visit visit;
    const auto stay = [&visit](int32_t building, int32_t frames) {
        for (int32_t i = 0; i < frames; i++) {
            test::frame();
            visit.update(building);
        }
        return visit.seconds();
    };
    CHECK_EQUAL(stay(0, 10), 0U);
    CHECK_EQUAL(stay(7, 1), 1U);
    const uint32_t before = stay(7, 300);
    CHECK(before > 3);
    CHECK_EQUAL(stay(0, 100), before);
    CHECK(stay(7, 300) > before);
    CHECK_EQUAL(stay(8, 1), 1U); /* another one */
    CHECK_EQUAL(stay(0, 2000), 0U);
}

TEST(aRoomIsSharedUntilOneOfThemIsGone) {
    test::start();
    SharedRoom room;
    const auto see = [&room](const SharedRoom::Seen &seen, int32_t frames = 1) {
        for (int32_t i = 0; i < frames; i++) {
            test::frame();
            room.update(seen);
        }
        return room.isShared();
    };
    CHECK(!see({.own = 7, .theirs = 0, .distance = 5.0F}));  /* they pass by outside */
    CHECK(!see({.own = 7, .theirs = 8, .distance = 20.0F})); /* next door */
    CHECK(!see({.own = 0, .theirs = 7, .distance = 40.0F}));
    CHECK(see({.own = 0, .theirs = 7, .distance = 10.0F})); /* the player may go in next */
    CHECK(see({.own = 7, .theirs = 7, .distance = 10.0F}));
    CHECK(see({.own = 7, .theirs = 0, .distance = 30.0F}, 2000)); /* they wait outside */
    CHECK(see({.own = 0, .theirs = 0, .distance = 5.0F}, 100));
    CHECK(!see({.own = 0, .theirs = 0, .distance = 5.0F}, 2000));
    CHECK(see({.own = 7, .theirs = 7, .distance = 50.0F}));
    CHECK(!see({.own = 7, .theirs = 0, .distance = 70.0F}));
    CHECK(see({.own = 7, .theirs = 7, .distance = 5.0F}));
    CHECK(!see({.own = 8, .theirs = 7, .distance = 5.0F}));
}
