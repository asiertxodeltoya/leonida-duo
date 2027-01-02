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
    constexpr float soonest = 0.5F; /* seconds: a new order begins with a step that looks like a stumble */
    /* Whoever is just between two paces would change all the time. */
    if (isOneOfMany_ && isWalking_ && since_ < soonest && pace - pace_ <= 1.0F && pace_ - pace <= 1.0F) {
        pace = pace_;
    }
    const float each = !isOneOfMany_ ? 0.3F : pace <= 1.0F ? 1.0F : soonest; /* seconds */
    if (!isWalking_ || since_ >= each || turnBetween(heading, heading_) > corner || pace != pace_) {
        menu::natives::pedGoTo.call(person, place, pace, Handle(), false, 0, 0.0F);
        isWalking_ = true;
        isAiming_ = false;
        since_ = 0.0F;
        heading_ = heading;
        pace_ = pace;
    }
    menu::natives::pedWantHeading.call(person, heading);
    menu::natives::pedWantPace.call(person, pace);
}

void Mirror::stand(const Person &person, float heading) {
    constexpr int32_t untilTold = -1;
    if (isWalking_ || isAiming_) {
        menu::natives::pedStandStill.call(person, untilTold);
        isWalking_ = false;
        isAiming_ = false;
    }
    menu::natives::pedWantHeading.call(person, heading);
}

/* The game has no order to only aim, but one to walk somewhere and aim at something else. Without a pace they stay, and
 * keep the gun up as long as the place is some metres away. `way` leads there. */
void Mirror::aim(const Person &person, const Vec3 &way, const Vec3 &aimed, float pace) {
    constexpr float soonest = 0.15F; /* seconds */
    constexpr float raises = 1.0F; /* each order starts it anew, so let them get it up first */
    constexpr float latest = 1.5F;
    constexpr float latestWalking = 3.0F; /* the place is further away than they get until then */
    constexpr float aside = 0.03F; /* radians, as good as */
    constexpr float turned = 0.6F; /* while they walk, as the gun goes down for a moment with each order */
    constexpr float closeEnough = 0.5F; /* metres */
    constexpr uint32_t neverFires = 0;  /* deeds shows the shots */
    const Vec3 here = person.position();
    const Vec3 gaze = (aimed - here).normalized();
    const float heading = headingOf(way.x, way.y);
    const bool isNew = (pace > 0.0F) != (pace_ > 0.0F) || (pace > 0.0F && turnBetween(heading, heading_) > turned) || gaze.distance(gaze_) > (pace > 0.0F ? turned : aside);
    const bool isUp = !menu::natives::pedAiming.isKnown() || menu::natives::pedAiming.call<bool>(person);
    const float patience = isUp ? soonest : raises;
    if (!isAiming_ || since_ >= (pace > 0.0F ? latestWalking : latest) || (isNew && since_ >= patience)) {
        menu::natives::pedWalkAiming.call(person, here + way, aimed, pace, closeEnough, 0, 0, neverFires, Handle());
        isAiming_ = true;
        isWalking_ = false;
        since_ = 0.0F;
        heading_ = heading;
        pace_ = pace;
        gaze_ = gaze;
    }
    if (pace > 0.0F) {
        menu::natives::pedWantPace.call(person, pace);
    }
}

/* Something else moved them, so the last order is over. */
void Mirror::beginAnew() {
    isWalking_ = false;
    isAiming_ = false;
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
            beginAnew();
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

void Mirror::follow(const Person &person, const PeerState &state, float age, const Person &opponent,
                    const Vec3 *aimed) {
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
        beginAnew();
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
        beginAnew();
        isFighting_ = false;
        return;
    }
    if (fight(person, opponent, distance)) {
        return;
    }
    if (flinch_ > 0.0F) {
        beginAnew();
        return;
    }
    if (hasJumped) {
        menu::natives::pedJump.call(person, false);
        jump_ = jumpTime;
        beginAnew();
        return;
    }
    if (jump_ > 0.0F) {
        jump_ -= frameSeconds();
        return;
    }

    if (aimed && menu::natives::pedWalkAiming.isKnown()) {
        constexpr float fastest = 2.0F; /* nobody sprints with the gun up */
        constexpr float farAhead = 8.0F; /* metres: more than they walk until the next order */
        const Vec3 level = (*aimed - person.position()).horizontal();
        const Vec3 facing = {.x = state.forward[0], .y = state.forward[1]};
        const Vec3 gaze = (level.length() > close ? level : facing).normalized();
        if (speed > standing) {
            const Vec3 way = velocity.normalized();
            const float pace = paceFor(speed, gap.dot(way));
            aim(person, (gap + (way * farAhead)).horizontal(), *aimed, pace < fastest ? pace : fastest);
        } else if (distance > close) {
            aim(person, gap.horizontal(), *aimed, 1.0F);
        } else {
            aim(person, gaze * ahead, *aimed, 0.0F);
        }
        return;
    }
    constexpr float stillGoes = 0.15F; /* metres per second, for whoever is on their way */
    if (speed > (isOneOfMany_ && isWalking_ ? stillGoes : standing)) {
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
