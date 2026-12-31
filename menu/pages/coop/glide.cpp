#include "coop/glide.hpp"

using namespace ol;

namespace {

Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

} // namespace

void glide(const Vehicle &vehicle, const Vec3 &place, const Vec3 &way, const StreetTurn &turn) {
    constexpr float tooFar = 8.0F;     /* metres */
    constexpr float closesIn = 4.0F;   /* parts of the gap per second */
    constexpr float turnsIn = 5.0F;
    constexpr float isClose = 0.08F;   /* metres */
    constexpr float isStill = 0.1F;    /* metres per second */
    constexpr float isTurned = 0.03F;  /* radians */
    constexpr float mostBehind = -0.2F; /* the cosine: turning that far would take too long */
    const Vec3 forward = vehicle.forward();
    const Vec3 right = vehicle.right();
    const Vec3 gap = place - vehicle.position();
    if (gap.length() > tooFar || forward.dot(turn.forward) < mostBehind || right.dot(turn.right) < mostBehind) {
        vehicle.setPosition(place);
        vehicle.turnTo(turn.forward, turn.right);
        vehicle.setVelocity(way);
        return;
    }
    /* Half of the sum of what each axis lacks, as each one is turned around the other two. */
    const Vec3 roof = cross(right, forward);
    const Vec3 lack = (cross(forward, turn.forward) + cross(right, turn.right) +
                       cross(roof, cross(turn.right, turn.forward))) * 0.5F;
    if (way.length() < isStill && gap.length() < isClose && lack.length() < isTurned) {
        return; /* it may rest */
    }
    vehicle.setVelocity(way + (gap * closesIn));
    vehicle.setSpin(lack * turnsIn);
}

void clearSpotOf(const Vehicle &vehicle) {
    constexpr float tooNear = 2.5F; /* metres */
    const Vec3 place = vehicle.position();
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        if (isRemoved(object) || objectPosition(object).distance(place) > tooNear) {
            continue;
        }
        const Vehicle other(Entity::of(object).handle());
        if (other != vehicle && other.isStreetLife() && other.isSeatFree(seats::driver) &&
            other != Player::current().lastVehicle()) {
            other.remove();
        }
    }
}

void removeOrLeave(const Vehicle &vehicle) {
    if (vehicle && vehicle == Player::current().vehicle()) {
        vehicle.setInvincible(false);
        vehicle.letEngineStop();
        vehicle.letGo();
        return;
    }
    vehicle.remove();
}
