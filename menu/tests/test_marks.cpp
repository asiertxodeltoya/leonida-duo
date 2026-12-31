#include "check.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "coop/marks.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <map>

/* What friends see on the map. */

using namespace ol;

namespace {

std::map<uint32_t, Vec3> dots;
uint32_t lastDot;
int32_t waypointsSet;
alignas(8) uint8_t waypoint[0x20];
const void *waypointPointer = waypoint;
constexpr size_t positionField = 0x8;
constexpr size_t hiddenField = 0x18;

Marks marks;
Marks::Spot spots[mostPlayers];

void setHere(float x, float y) {
    std::memcpy(waypoint + positionField, &x, sizeof x);
    std::memcpy(waypoint + positionField + 4, &y, sizeof y);
    waypoint[hiddenField] = 0;
}

float here(int32_t axis) {
    float value = 0.0F;
    std::memcpy(&value, waypoint + positionField + (static_cast<size_t>(axis) * 4), sizeof value);
    return value;
}

void startMap() {
    test::start();
    test::putRest(needs<Marks::friendNeeds, Marks::waypointNeeds>);
    dots.clear();
    waypointsSet = 0;
    std::memset(waypoint, 0, sizeof waypoint);
    waypoint[hiddenField] = 1;
    test::put(menu::addresses::waypoint, &waypointPointer);
    test::put(menu::values::waypointPosition, positionField);
    test::put(menu::values::waypointHidden, hiddenField);
    test::put(addresses::lockEnter, +[](uintptr_t) {});
    test::put(addresses::lockLeave, +[](uintptr_t) {});
    test::put(menu::addresses::mapMarkRemove, +[](int32_t kind, uint32_t mark) {
        CHECK_EQUAL(kind, 16);
        CHECK_EQUAL(dots.erase(mark), 1U);
    });
    test::put(menu::natives::mapMarkAdd, +[](NativeContext *context) {
        std::memcpy(&dots[++lastDot], context->args + 1, sizeof(Vec3));
        context->result[0].u = lastDot;
    });
    test::put(menu::natives::mapMarkMove, +[](NativeContext *context) {
        const auto found = dots.find(context->args[0].u);
        context->result[0].u = found != dots.end() ? 1 : 0;
        if (found != dots.end()) {
            std::memcpy(&found->second, context->args + 1, sizeof(Vec3));
        }
    });
    test::put(menu::natives::setWaypoint, +[](NativeContext *context) {
        waypointsSet++;
        setHere(context->args[0].f + 0.3F, context->args[1].f); /* it may move it a bit */
    });
    marks.forget();
    for (Marks::Spot &each : spots) {
        each = {};
    }
}

void mapFrames(int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        marks.showFriends(spots);
        marks.shareWaypoint(spots);
    }
}

} // namespace

TEST(aWaypointSurvivesTheWay) {
    for (const Vec3 &place : {Vec3{.x = 1122.4F, .y = -6150.6F}, Vec3{.x = -2688.0F, .y = 57.0F}}) {
        CHECK(unpackWaypoint(packWaypoint(place)).distance(place) < 1.0F);
    }
    CHECK(packWaypoint({}) != 0);
}

TEST(friendsAreOnTheMap) {
    startMap();
    mapFrames(10);
    CHECK_EQUAL(dots.size(), 0U);
    spots[1] = {.isKnown = true, .place = {.x = 5.0F}};
    spots[2] = {.isKnown = true, .place = {.x = 9.0F}};
    mapFrames(10);
    CHECK_EQUAL(dots.size(), 2U);
    spots[1].place.x = 700.0F;
    mapFrames(10);
    CHECK_EQUAL(dots.size(), 2U);
    CHECK_EQUAL(dots.begin()->second.x, 700.0F);
    dots.erase(dots.begin()); /* the game removed it */
    mapFrames(10);
    CHECK_EQUAL(dots.size(), 2U);
    spots[2].isKnown = false;
    mapFrames(10);
    CHECK_EQUAL(dots.size(), 1U);
    marks.hideFriends();
    CHECK_EQUAL(dots.size(), 0U);
}

TEST(whoeverSetsAWaypointSetsItForAll) {
    startMap();
    setHere(50.0F, 60.0F); /* from before */
    spots[1] = {.isKnown = true, .place = {}, .waypoint = packWaypoint({.x = 1.0F, .y = 900.0F})};
    mapFrames(20);
    CHECK_EQUAL(marks.waypoint(), 0U);
    CHECK_EQUAL(waypointsSet, 0);
    setHere(-300.0F, 60.0F);
    mapFrames(5);
    CHECK_EQUAL(marks.waypoint(), packWaypoint({.x = -300.0F, .y = 60.0F}));
    spots[1].waypoint = packWaypoint({.x = 400.0F, .y = -80.0F});
    mapFrames(120);
    CHECK_EQUAL(waypointsSet, 1);
    CHECK(here(0) > 399.0F && here(0) < 401.0F);
    CHECK_EQUAL(here(1), -80.0F);
    CHECK_EQUAL(marks.waypoint(), 0U); /* it is not told back */
    setHere(-300.0F, 60.0F);           /* the same one as before is a new one again */
    mapFrames(5);
    CHECK_EQUAL(marks.waypoint(), packWaypoint({.x = -300.0F, .y = 60.0F}));
    waypoint[hiddenField] = 1; /* they are there */
    mapFrames(5);
    CHECK_EQUAL(marks.waypoint(), 0U);
    spots[1].waypoint = 0;
    mapFrames(5);
    CHECK_EQUAL(waypointsSet, 1);
}
