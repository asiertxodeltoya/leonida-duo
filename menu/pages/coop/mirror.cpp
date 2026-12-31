#include "coop/mirror.hpp"

using namespace ol;

namespace {

constexpr float standing = 0.3F; /* metres per second */

float turnBetween(float a, float b) {
    const float turn = withinTurn(a - b);
    return turn > pi ? fullTurn - turn : turn;
}

} // namespace

float paceFor(float speed, float behind) {
    constexpr float walks = 2.2F; /* metres per second, up to which they walk */
    constexpr float runs = 5.0F;
    constexpr float slack = 1.5F; /* metres */
    float pace = speed <= walks ? 1.0F : speed <= runs ? 2.0F : 3.0F;
    if (behind > slack) {
        pace += 1.0F;
    } else if (behind < -slack) {
        pace -= 1.0F;
    }
    return pace < 1.0F ? 1.0F : pace > 3.0F ? 3.0F : pace;
}

void Mirror::walk(const Person &person, const Vec3 &place, float heading, float pace) {
    constexpr float corner = 0.2F; /* radians */
    const float each = isOneOfMany_ && pace <= 1.0F ? 1.0F : 0.3F; /* seconds */
    if (!isWalking_ || since_ >= each || turnBetween(heading, heading_) > corner || pace != pace_) {
        menu::natives::pedGoTo.call(person, place, pace, Handle(), false, 0, 0.0F);
        isWalking_ = true;
        since_ = 0.0F;
        heading_ = heading;
        pace_ = pace;
    }
    menu::natives::pedWantHeading.call(person, heading);
    menu::natives::pedWantPace.call(person, pace);
}

void Mirror::stand(const Person &person, float heading) {
    constexpr int32_t untilTold = -1;
    if (isWalking_) {
        menu::natives::pedStandStill.call(person, untilTold);
        isWalking_ = false;
    }
    menu::natives::pedWantHeading.call(person, heading);
}

/* They fight by themselves, close to where the other one is, as blows are too quick to send each of them. Their hits
 * are told by the console of the other one, and these here hurt nobody. Returns false when they have to walk. */
bool Mirror::fight(const Person &person, const Person &opponent, float distance) {
    constexpr float begins = 2.0F; /* metres */
    constexpr float ends = 3.5F;
    if (opponent && distance < (isFighting_ ? ends : begins)) {
        if (!isFighting_) {
            person.attack(opponent);
            isFighting_ = true;
            isWalking_ = false;
        }
        return true;
    }
    if (isFighting_) {
        isFighting_ = false;
        person.stop();
    }
    return false;
}

void Mirror::flinch() {
    constexpr float longEnough = 0.6F; /* seconds */
    flinch_ = longEnough;
}

void Mirror::follow(const Person &person, const PeerState &state, float age, const Person &opponent) {
    constexpr float longestGuess = 0.5F; /* seconds: nobody goes on for longer without saying so */
    constexpr float tooFar = 10.0F;      /* metres: walking there would take too long */
    constexpr float tooHigh = 3.0F;
    constexpr float close = 0.7F;
    constexpr float ahead = 4.0F;
    constexpr float jumpTime = 0.7F;
    since_ += frameSeconds();

    const Vec3 velocity = state.way().horizontal();
    const float speed = velocity.length();
    const Vec3 target = state.place() + (velocity * (age < longestGuess ? age : longestGuess));
    const Vec3 gap = target - person.position();
    const float distance = gap.horizontalLength();
    if (distance > tooFar || gap.z > tooHigh || gap.z < -tooHigh) {
        person.setPosition(target);
        isWalking_ = false;
        isFighting_ = false;
        since_ = 0.0F;
        return;
    }

    const bool hasJumped = knowsJumps_ && jumps_ != state.jumps;
    knowsJumps_ = true;
    jumps_ = state.jumps;
    flinch_ -= flinch_ > 0.0F ? frameSeconds() : 0.0F;
    if (menu::natives::pedRagdoll.call<bool>(person) || menu::natives::pedGettingUp.call<bool>(person)) {
        /* Whatever they are told now would only make them slide over the ground. */
        isWalking_ = false;
        isFighting_ = false;
        return;
    }
    if (fight(person, opponent, distance)) {
        return;
    }
    if (flinch_ > 0.0F) {
        isWalking_ = false;
        return;
    }
    if (hasJumped) {
        menu::natives::pedJump.call(person, false);
        jump_ = jumpTime;
        isWalking_ = false;
        return;
    }
    if (jump_ > 0.0F) {
        jump_ -= frameSeconds();
        return;
    }

    if (speed > standing) {
        const Vec3 way = velocity.normalized();
        /* Not past them, but to where they are going, or the person would slow down each time. */
        const Vec3 place = target + (way * ahead);
        const Vec3 to = place - person.position();
        walk(person, place, headingOf(to.x, to.y), paceFor(speed, gap.dot(way)));
    } else if (distance > close) {
        walk(person, target, headingOf(gap.x, gap.y), paceFor(0.0F, distance - close));
    } else {
        stand(person, headingOf(state.forward[0], state.forward[1]));
    }
}
