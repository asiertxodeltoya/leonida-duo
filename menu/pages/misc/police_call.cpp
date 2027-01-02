#include "misc/police_call.hpp"

#include "common/people.hpp"
#include "common/suspect.hpp"

using namespace ol;

namespace {

/* With 2 they come by car and try to arrest first. */
constexpr int32_t stars = 2;

int32_t mostStars() {
    return natives::wantedMax.call<int32_t>(0);
}

/* Not above the highest level, which the game would raise, and never 0, which ends all chases, also the player's. */
void makeWanted(const Person &person) {
    const int32_t most = mostStars();
    if (most > 0) {
        natives::wantedSet.call(person, most < stars ? most : stars);
    }
}

} // namespace

/* --- One call -------------------------------------------------------------------------------- */

bool PoliceCalls::Call::update() {
    if (!person || !person.isAlive()) {
        return false;
    }
    return number < 0 ? open() : follow();
}

/* The game may need some frames before it accepts them as a suspect. */
bool PoliceCalls::Call::open() {
    constexpr uint32_t mostFrames = 30;
    number = menu::natives::policeCaseOpen.call<int32_t>(person, person.position(), 0, 0, 0, 0, false);
    if (number >= 0) {
        makeWanted(person);
        menu::natives::policeCaseSeen.call(number);
        showHelp("The police are on their way.");
        return true;
    }
    if (frameNumber() - since < mostFrames) {
        showWorking();
        return true;
    }
    showProblem("The police cannot come here now.");
    cancel();
    return false;
}

bool PoliceCalls::Call::follow() {
    constexpr uint32_t framesBetween = 60;
    constexpr uint32_t startFrames = 300; /* until they have to be wanted */
    constexpr uint32_t tipFrames = 2700;  /* the caller tells the police that long where they are */
    const uint32_t age = frameNumber() - since;
    if (age % framesBetween != 0) {
        return true;
    }
    if (isWanted(person)) {
        wasWanted = true;
        if (age < tipFrames) {
            menu::natives::policeCaseSeen.call(number);
        }
        return true;
    }
    if (!wasWanted && age < startFrames) {
        makeWanted(person);
        return true;
    }
    leaveAlone();
    return false;
}

void PoliceCalls::Call::leaveAlone() const {
    if (groupOf(person) != PersonGroup::Police) {
        setGroup(person, group);
    }
}

void PoliceCalls::Call::cancel() const {
    clearSuspect(person);
    leaveAlone();
}

/* --- All of them ----------------------------------------------------------------------------- */

const char *PoliceCalls::whyNot() {
    if (isAnyMissionRunning()) {
        return "Not during a mission.";
    }
    return mostStars() <= 0 ? "Set \"Max wanted level\" above 0 first." : nullptr;
}

const char *PoliceCalls::whyNot(const Person &person) const {
    const uint64_t model = person.model();
    for (const Call &call : calls_) {
        if (call.person == person) {
            return "The police are already after them.";
        }
    }
    if (calls_.isFull()) {
        return "The police are busy with your other calls.";
    }
    if (!person.isAlive()) {
        return "They are dead.";
    }
    if (person.isAnimal()) {
        return "The police do not arrest animals.";
    }
    if (person == Player::current() || isFriend(person)) {
        return "They are on your side.";
    }
    if (groupOf(person) == PersonGroup::Police || isOfficer(model)) {
        return "They are officers themselves.";
    }
    return isFromStory(model) || isYoung(model) ? "The police leave this one alone." : nullptr;
}

void PoliceCalls::report(const Person &person) {
    const Call call = {.person = person, .group = groupOf(person), .since = frameNumber()};
    if (calls_.add(call)) {
        menu::natives::pedIgnoreEvents.call(person, false); /* or they would not notice the officers */
        reportCrime(person);
    }
}

void PoliceCalls::update() {
    for (int32_t i = calls_.size() - 1; i >= 0; i--) {
        if (!calls_[i].update()) {
            calls_.remove(i);
        }
    }
}

void PoliceCalls::callOff() {
    for (const Call &call : calls_) {
        if (call.person) {
            call.cancel();
        }
    }
    calls_.clear();
}
