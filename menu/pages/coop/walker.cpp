#include "coop/walker.hpp"

using namespace ol;

namespace {

/* The way from one angle to another, without going the long way round. */
float turnBetween(float a, float b) {
    const float turn = withinTurn(a - b);
    return turn > pi ? fullTurn - turn : turn;
}

float paceOf(float push, bool sprints) {
    constexpr float walk = 1.0F;
    constexpr float run = 2.0F;
    constexpr float sprint = 3.0F;
    constexpr float walksUpTo = 0.6F; /* of the way that the stick can go */
    if (sprints) {
        return sprint;
    }
    return push > walksUpTo ? run : walk;
}

} // namespace

Vec3 stickInWorld(Stick stick, const Vec3 &camera) {
    constexpr float loose = 0.15F; /* a worn stick is never quite in the middle */
    constexpr float whole = 127.0F;
    const Vec3 forward = camera.horizontal().normalized();
    const Vec3 right = {.x = forward.y, .y = -forward.x};
    const Vec3 way =
        (right * (static_cast<float>(stick.x) / whole)) - (forward * (static_cast<float>(stick.y) / whole));
    const float push = way.length();
    if (push < loose) {
        return {};
    }
    return push > 1.0F ? way * (1.0F / push) : way;
}

bool Walker::needsNewPlace(float heading, float pace) const {
    constexpr float soon = 0.1F;  /* seconds: the game needs a moment to begin */
    constexpr float late = 0.35F; /* before they get there, also in a sprint */
    constexpr float bend = 0.12F; /* radians */
    constexpr float corner = 0.6F;
    const float turn = turnBetween(heading, heading_);
    if (!isWalking_ || turn > corner || since_ >= late) {
        return true;
    }
    return since_ >= soon && (turn > bend || pace != pace_);
}

void Walker::steer(const Person &person, const Input &input, const Vec3 &camera, Way way) {
    constexpr float jumpTime = 0.7F; /* seconds in which walking would end the jump */
    constexpr float ahead = 5.0F;    /* metres: a place further away is more often inside of something */
    constexpr int32_t untilTold = -1;
    since_ += frameSeconds();
    if (jump_ > 0.0F) {
        jump_ -= frameSeconds();
        return;
    }
    if (input.isPressed(buttons::square)) {
        menu::natives::pedJump.call(person, false);
        jump_ = jumpTime;
        isWalking_ = false;
        return;
    }
    const Vec3 push = stickInWorld(input.leftStick, camera);
    if (push.lengthSquared() == 0.0F) {
        if (isWalking_) {
            menu::natives::pedStandStill.call(person, untilTold);
            isWalking_ = false;
        }
        return;
    }
    const float heading = headingOf(push.x, push.y);
    const float pace = paceOf(push.length(), input.isHeld(buttons::cross));
    if (needsNewPlace(heading, pace)) {
        const Vec3 place = person.position() + (push.normalized() * ahead);
        if (way == Way::Around) {
            menu::natives::pedGoTo.call(person, place, pace, Handle(), false, 0, 0.0F);
        } else {
            natives::pedWalkTo.call(person, place, pace, 0);
        }
        isWalking_ = true;
        heading_ = heading;
        pace_ = pace;
        since_ = 0.0F;
    }
    /* Turns them at once, and not only when the game looks at the new place. */
    menu::natives::pedWantHeading.call(person, heading);
    menu::natives::pedWantPace.call(person, pace);
}
