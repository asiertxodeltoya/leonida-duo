#include "coop/street.hpp"

using namespace ol;

namespace {

constexpr uint32_t headingBits = 12;
constexpr uint32_t otherBits = 10;

uint32_t packAngle(float angle, uint32_t bits) {
    const auto steps = static_cast<float>(1U << bits);
    const auto step = static_cast<uint32_t>((withinTurn(angle) / fullTurn * steps) + 0.5F);
    return step & ((1U << bits) - 1U);
}

float unpackAngle(uint32_t packed, uint32_t shift, uint32_t bits) {
    const uint32_t step = (packed >> shift) & ((1U << bits) - 1U);
    return static_cast<float>(step) / static_cast<float>(1U << bits) * fullTurn;
}

} // namespace

bool isInBuilding(const Vec3 &place) {
    return buildingAt(place) != 0;
}

int32_t buildingAt(const Vec3 &place) {
    return areKnown(needs<menu::natives::interiorAt>) ? menu::natives::interiorAt.call<int32_t>(place) : 0;
}

uint32_t packTurn(const StreetTurn &turn) {
    const Vec3 &forward = turn.forward;
    const Vec3 &right = turn.right;
    const float roofUp = (right.x * forward.y) - (right.y * forward.x);
    const float heading = headingOf(forward.x, forward.y);
    const float pitch = headingOf(-forward.z, forward.horizontalLength()); /* the angle between two lengths */
    const float roll = headingOf(right.z, roofUp);
    return packAngle(heading, headingBits) | (packAngle(pitch, otherBits) << headingBits) |
           (packAngle(roll, otherBits) << (headingBits + otherBits));
}

StreetTurn unpackTurn(uint32_t packed) {
    const float heading = unpackAngle(packed, 0, headingBits);
    const float pitch = unpackAngle(packed, headingBits, otherBits);
    const float roll = unpackAngle(packed, headingBits + otherBits, otherBits);
    const Vec3 ahead = {.x = -sin(heading), .y = cos(heading)};
    const Vec3 level = {.x = cos(heading), .y = sin(heading)};
    Vec3 forward = ahead * cos(pitch);
    forward.z = sin(pitch);
    Vec3 roof = ahead * -sin(pitch); /* without the roll */
    roof.z = cos(pitch);
    return {.forward = forward, .right = (level * cos(roll)) - (roof * sin(roll))};
}

int16_t packLength(float metres) {
    constexpr float most = 327.0F;
    const float within = metres > most ? most : metres > -most ? metres : -most;
    return static_cast<int16_t>(within * 100.0F);
}

float unpackLength(int16_t packed) {
    return static_cast<float>(packed) / 100.0F;
}

void packVector(int16_t (&packed)[3], const Vec3 &vector) {
    packed[0] = packLength(vector.x);
    packed[1] = packLength(vector.y);
    packed[2] = packLength(vector.z);
}

Vec3 unpackVector(const int16_t (&packed)[3]) {
    return {.x = unpackLength(packed[0]), .y = unpackLength(packed[1]), .z = unpackLength(packed[2])};
}

bool Street::makesSense() const {
    constexpr float edge = 20000.0F; /* metres: the map ends sooner */
    for (const float place : origin) {
        if (!(place >= -edge && place <= edge)) {
            return false;
        }
    }
    return lookCount <= mostLooks && moveCount <= mostMoves;
}
