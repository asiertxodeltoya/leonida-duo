#include "coop/marks.hpp"

using namespace ol;

namespace {

constexpr uint32_t dotStyle = 0xac3a2a2b; /* the game itself has no marks like this */

/* The native for this removes only the marks of the script it is called from, which is not always the same one. */
void removeMark(uint32_t number) {
    constexpr int32_t markKind = 16;
    using Lock = void(uintptr_t lock);
    auto *const enter = addresses::lockEnter.function<Lock>();
    auto *const leave = addresses::lockLeave.function<Lock>();
    auto *const remove = menu::addresses::mapMarkRemove.function<void(int32_t kind, uint32_t mark)>();
    if (enter && leave && remove) {
        const uintptr_t lock = addresses::inventoryLock.get();
        enter(lock);
        remove(markKind, number);
        leave(lock);
    }
}

/* Its height is not known. Returns 0, 0 when there is none. */
Vec3 findWaypoint() {
    const uintptr_t waypoint = memory::readPointer(menu::addresses::waypoint.get());
    if (!waypoint || memory::read<uint8_t>(waypoint + menu::values::waypointHidden.get()) != 0) {
        return {};
    }
    const uintptr_t position = waypoint + menu::values::waypointPosition.get();
    return {.x = memory::read<float>(position), .y = memory::read<float>(position + sizeof(float))};
}

bool isSet(const Vec3 &waypoint) {
    return waypoint.x != 0.0F || waypoint.y != 0.0F;
}

int16_t wholeMetres(float value) {
    constexpr float most = 32000.0F;
    const float inside = value > most ? most : value < -most ? -most : value;
    return static_cast<int16_t>(inside + (inside < 0.0F ? -0.5F : 0.5F));
}

} // namespace

uint32_t packWaypoint(const Vec3 &place) {
    const auto x = static_cast<uint16_t>(wholeMetres(place.x));
    const auto y = static_cast<uint16_t>(wholeMetres(place.y));
    const uint32_t packed = (static_cast<uint32_t>(y) << 16U) | x;
    return packed != 0 ? packed : 1;
}

Vec3 unpackWaypoint(uint32_t packed) {
    return {.x = static_cast<float>(static_cast<int16_t>(packed & 0xffffU)),
            .y = static_cast<float>(static_cast<int16_t>(packed >> 16U))};
}

void Marks::showFriends(List<const Spot> friends) {
    constexpr uint32_t each = 4; /* frames */
    if (frameNumber() % each != 0) {
        return;
    }
    for (int32_t i = 0; i < friends.size(); i++) {
        uint32_t &mark = marks_[i];
        if (!friends[i].isKnown) {
            if (mark != 0) {
                removeMark(mark);
                mark = 0;
            }
        } else if (mark == 0 || !menu::natives::mapMarkMove.call<bool>(mark, friends[i].place)) {
            mark = menu::natives::mapMarkAdd.call<uint32_t>(dotStyle, friends[i].place);
        }
    }
}

void Marks::hideFriends() {
    for (uint32_t &mark : marks_) {
        if (mark != 0) {
            removeMark(mark);
            mark = 0;
        }
    }
}

void Marks::stopSharing() {
    chosen_ = 0;
    isStarted_ = false;
    for (bool &each : isHeard_) {
        each = false;
    }
}

void Marks::shareWaypoint(List<const Spot> friends) {
    constexpr float same = 2.0F;    /* metres */
    constexpr float settles = 1.0F; /* seconds */
    const Vec3 now = findWaypoint();
    untilOwn_ -= untilOwn_ > 0.0F ? frameSeconds() : 0.0F;
    if (!isStarted_) {
        isStarted_ = true;
        last_ = now; /* one from before is nothing new to the others */
    } else if (untilOwn_ <= 0.0F && !isSet(now)) {
        last_ = {};
        chosen_ = 0;
    } else if (isSet(now) && now.distance(last_) > same) {
        last_ = now;
        chosen_ = untilOwn_ <= 0.0F ? packWaypoint(now) : 0;
    }
    for (int32_t i = 0; i < friends.size(); i++) {
        const uint32_t told = friends[i].isKnown ? friends[i].waypoint : 0;
        const bool isNew = isHeard_[i] && told != heard_[i] && told != 0;
        isHeard_[i] = friends[i].isKnown;
        heard_[i] = told;
        const Vec3 place = unpackWaypoint(told);
        if (!isNew || place.distance(last_) <= same) {
            continue;
        }
        menu::natives::setWaypoint.call(place.x, place.y, 0.0F, 0);
        last_ = place;
        chosen_ = 0;
        untilOwn_ = settles;
        showHelp("A friend set a waypoint for all of you.");
        log("[map] the waypoint of a friend");
    }
}
