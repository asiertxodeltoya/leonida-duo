#include "check.hpp"
#include "coop/hunt.hpp"
#include "fake_missions.hpp"
#include "fake_street.hpp"
#include "recorded.hpp"

/* The game takes the friends for wanted, too. */

using namespace ol;

namespace {

using Street = FakeStreet;
using Group = test::Recorded<menu::natives::pedGroup>;
using SetGroup = test::Recorded<natives::pedSetGroup>;
using Crime = test::Recorded<menu::natives::crimeReport>;
using Seen = test::Recorded<menu::natives::policeCaseSeen>;
using Case = test::Recorded<menu::natives::policeCaseOpen>;
using Active = test::Recorded<menu::natives::policeActive>;
using Level = test::Recorded<natives::wantedLevel>;
using Set = test::Recorded<natives::wantedSet>;
using Max = test::Recorded<natives::wantedMax>;
using Clear = test::Recorded<natives::wantedClear>;
using Health = test::Recorded<natives::entityHealth>;
constexpr uint64_t noCase = 0xffffffff;

Hunt hunt;

Person start() {
    test::start();
    Street::use();
    Group::use();
    SetGroup::use();
    Crime::use();
    Seen::use();
    Case::use();
    Active::use();
    Level::use();
    Set::use();
    Max::use();
    Clear::use();
    Health::use();
    Group::result = 0x6f0783f5;
    Case::result = 3;
    Level::result = 2;
    Max::result = 5;
    Health::result = 200;
    test::putRest(needs<Player::wantedNeeds>);
    hunt.forget();
    Street::addPerson(fake::playerPosition + Vec3{.x = 2.0F});
    return Street::person(0);
}

void frames(const Person &guest, int32_t stars, int32_t count) {
    const Person here[] = {Person(fake::player), guest};
    const int32_t all[] = {0, stars};
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        hunt.update(here, all);
    }
}

} // namespace

TEST(aGuestWithStarsIsWantedByTheGame) {
    const Person guest = start();
    const FakeMissions missions;
    frames(guest, 2, 200);
    CHECK_EQUAL(Crime::count, 1);
    CHECK_EQUAL(Case::count, 1);
    CHECK_EQUAL(Case::args[0].u, guest.handle().lo);
    CHECK_EQUAL(Set::count, 1);
    CHECK_EQUAL(Set::args[0].u, guest.handle().lo);
    CHECK_EQUAL(Set::args[2].i, 2);
    CHECK(Seen::count > 2);
    frames(guest, 3, 10); /* it gets worse */
    CHECK_EQUAL(Set::count, 2);
    CHECK_EQUAL(Set::args[2].i, 3);
    CHECK_EQUAL(Clear::count, 0);
}

TEST(aGuestWithoutStarsIsNotWantedAnyMore) {
    const Person guest = start();
    const FakeMissions missions;
    frames(guest, 0, 60);
    CHECK_EQUAL(Crime::count, 0);
    frames(guest, 2, 60);
    Group::result = 0x1234; /* the game has a group for suspects */
    frames(guest, 0, 60);
    CHECK_EQUAL(Clear::count, 1);
    CHECK_EQUAL(Clear::args[0].u, guest.handle().lo);
    CHECK_EQUAL(static_cast<uint32_t>(SetGroup::args[2].u), 0x6f0783f5U);
    for (int32_t i = 0; i < Set::count; i++) {
        CHECK(Set::args[2].i > 0); /* 0 would end the chase of the player here, too */
    }
}

TEST(nobodyIsWantedAfterTheStreetsAreSomebodyElses) {
    const Person guest = start();
    const FakeMissions missions;
    frames(guest, 2, 60);
    hunt.leave();
    hunt.leave();
    CHECK_EQUAL(Clear::count, 1);
}

TEST(theGameIsNotAskedForEverToWantAGuest) {
    const Person guest = start();
    const FakeMissions missions;
    Case::result = noCase;
    frames(guest, 2, 300);
    CHECK_EQUAL(Crime::count, 1);
    CHECK(Case::count <= 31);
    CHECK_EQUAL(Set::count, 0);
    Case::result = 3;
    frames(guest, 0, 5);
    frames(guest, 2, 60);
    CHECK_EQUAL(Set::count, 1);
}
