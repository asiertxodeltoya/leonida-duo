#include "coop/glide.hpp"

using namespace ol;

namespace {

Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

} // namespace

Vec3 Track::follow(const Vec3 &told, const Vec3 &way, bool isNews, float age) {
    constexpr float longestGuess = 0.4F; /* seconds */
    constexpr float part = 0.3F;         /* of what the guess is wrong by, for each message */
    constexpr float tooWrong = 1.0F;     /* metres, or as far as it gets in the time below */
    constexpr float mostLate = 0.1F;     /* seconds: messages do not come more unevenly than that */
    constexpr float isStill = 0.1F;      /* metres per second */
    if (age < longestGuess) {
        place_ = place_ + (way * frameSeconds());
    }
    /* Whoever stands still says nothing new, and has to get to the right place all the same. */
    if (isNews || way.length() < isStill) {
        const Vec3 wrong = told - place_;
        const float asLate = way.length() * mostLate;
        const float most = asLate > tooWrong ? asLate : tooWrong;
        place_ = wrong.length() > most ? told : place_ + (wrong * part);
    }
    return place_;
}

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

bool isOnRails(const Vehicle &vehicle) {
    const VehicleInfo *const info = infoOf(static_cast<VehicleModel>(vehicle.model()));
    return info && info->kind == VehicleKind::Train;
}

void clearSpotOf(const Vehicle &vehicle) {
    constexpr float tooNear = 2.5F; /* metres */
    const Vec3 place = vehicle.position();
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        if (isRemoved(object) || objectPosition(object).distance(place) > tooNear) {
            continue;
        }
        const Vehicle other(Entity::of(object).handle());
        if (other != vehicle && other.isStreetLife() && other.isSeatFree(seats::driver) && !isOnRails(other) &&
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

static bool isPassengerOf(const Vehicle &vehicle) {
    const Player player = Player::current();
    return vehicle && player && player.vehicle() == vehicle &&
           menu::natives::pedSeat.call<int32_t>(player) != seats::driver;
}

void KeptRide::keep(const Vehicle &given, uint16_t itsNumber) {
    if (isPassengerOf(given)) {
        *this = {.vehicle = given, .number = itsNumber};
    }
}

bool KeptRide::isRidden() const {
    return isPassengerOf(vehicle);
}

Vehicle KeptRide::take() {
    const Vehicle taken = vehicle;
    taken.keep();
    taken.setInvincible(true);
    taken.startEngine();
    log("[cars] the player still sits in it, so it stays the same one");
    *this = {};
    return taken;
}
