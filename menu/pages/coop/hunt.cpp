#include "coop/hunt.hpp"

using namespace ol;

namespace {

void tell(int32_t player, const char *what, int32_t number) {
    char line[64];
    log(TextWriter(line).append("[police] player ", player + 1, what, number).text());
}

/* Not above the highest level, which the game would raise, and never 0, which ends all chases, also the player's. */
int32_t setStars(const Person &person, int32_t stars) {
    const auto most = natives::wantedMax.call<int32_t>(0);
    const int32_t level = most < stars ? most : stars;
    if (level > 0) {
        natives::wantedSet.call(person, level);
    }
    return stars;
}

} // namespace

void Hunt::start(Suspect &suspect, const Person &person, int32_t player) {
    suspect = {.person = person, .group = groupOf(person), .since = frameNumber()};
    reportCrime(person);
    tell(player, " is reported, stars of them so far: ", natives::wantedLevel.call<int32_t>(person));
}

void Hunt::follow(Suspect &suspect, int32_t stars, int32_t player) {
    constexpr uint32_t mostFrames = 30; /* the game may need some before it accepts them as a suspect */
    constexpr uint32_t framesBetween = 60;
    const uint32_t age = frameNumber() - suspect.since;
    const Person &person = suspect.person;
    if (suspect.isRefused) {
        return;
    }
    if (suspect.number < 0) {
        suspect.number = menu::natives::policeCaseOpen.call<int32_t>(person, person.position(), 0, 0, 0, 0, false);
        if (suspect.number < 0 && age >= mostFrames) {
            tell(player, " cannot be wanted here: ", suspect.number);
            clearSuspect(person);
            suspect.isRefused = true;
        }
        if (suspect.number < 0) {
            return;
        }
        suspect.stars = setStars(person, stars);
        menu::natives::policeCaseSeen.call(suspect.number);
        tell(player, " is wanted here, stars: ", stars);
        return;
    }
    if (stars != suspect.stars) {
        suspect.stars = setStars(person, stars);
    }
    if (age % framesBetween == 0) {
        if (!isWanted(person)) {
            setStars(person, stars);
        }
        menu::natives::policeCaseSeen.call(suspect.number); /* or the police would lose them */
    }
}

void Hunt::end(Suspect &suspect) {
    if (suspect.person && !suspect.isRefused) {
        clearSuspect(suspect.person);
    }
    if (suspect.person && groupOf(suspect.person) != suspect.group) {
        setGroup(suspect.person, suspect.group);
    }
    suspect = {};
}

void Hunt::update(List<const Person> players, List<const int32_t> stars) {
    const bool isAllowed = !isAnyMissionRunning(); /* which may have police of its own */
    for (int32_t i = 0; i < mostPlayers; i++) {
        Suspect &suspect = suspects_[i];
        const Person person = i < players.size() && i != ownPlayer() ? players[i] : Person();
        const int32_t theirs = i < stars.size() ? stars[i] : 0;
        const bool canBe = isAllowed && theirs > 0 && person && person.isAlive();
        if (suspect.since != 0 && (!canBe || !(suspect.person == person))) {
            end(suspect);
            if (theirs <= 0) {
                tell(i, " is not wanted any more: ", 0);
            }
        }
        if (!canBe) {
            continue;
        }
        if (suspect.since == 0) {
            start(suspect, person, i);
        } else {
            follow(suspect, theirs, i);
        }
    }
}

void Hunt::leave() {
    for (Suspect &suspect : suspects_) {
        if (suspect.since != 0) {
            end(suspect);
        }
    }
}
