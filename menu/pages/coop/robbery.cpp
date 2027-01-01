#include "coop/robbery.hpp"

#include "coop/companion.hpp"
#include "coop/crowd.hpp"
#include "coop/street.hpp"
#include "ol/nearby.hpp"
#include "ol/world.hpp"

using namespace ol;

namespace {

constexpr float eachLook = 0.1F; /* seconds */
constexpr float patience = 3.0F; /* seconds without a word about somebody */

/* Somebody of the game itself, in a building, or one of the copies. Whoever belongs to a mission or to a menu is left
 * alone. */
Person personInside(uintptr_t object, const Vec3 &near, float reach, const Crowd *copies = nullptr) {
    if (isRemoved(object)) {
        return {};
    }
    const Vec3 place = objectPosition(object);
    if (place.distance(near) > reach || !isInBuilding(place)) {
        return {};
    }
    const Person person(Entity::of(object).handle());
    if (copies) {
        return person && copies->idOf(person) != 0 ? person : Person();
    }
    return person && person != Player::current() && person.isStreetLife() && person.isOut() ? person : Person();
}

bool isAfraid(const Person &person) {
    return isDoing(person, TaskKind::Cower) || isDoing(person, TaskKind::Flee);
}

} // namespace

/* --- Whom the player here frightens ---------------------------------------------------------- */

bool Robbery::isThreatened(const Person &person) const {
    for (const Victim &victim : victims_) {
        if (victim.id != 0 && victim.kind == Scare::Threatened && victim.person == person) {
            return true;
        }
    }
    return false;
}

bool Robbery::isEcho(const Person &person) const {
    for (const Echo &echo : echoes_) {
        if (echo.id != 0 && echo.person == person) {
            return true;
        }
    }
    return false;
}

void Robbery::remember(const Person &person, Scare::Kind kind) {
    Victim *slot = nullptr;
    for (Victim &victim : victims_) {
        if (victim.id != 0 && victim.person == person) {
            slot = &victim;
            break;
        }
        slot = victim.id == 0 && !slot ? &victim : slot;
    }
    if (!slot) {
        return;
    }
    if (slot->id == 0 || slot->person != person) {
        lastId_ = lastId_ == UINT8_MAX ? 1 : lastId_ + 1;
        *slot = {.person = person, .place = {}, .kind = kind, .id = lastId_};
        log(kind == Scare::Threatened ? "[rob] the player threatens somebody"
            : kind == Scare::Dead     ? "[rob] somebody is dead"
                                      : "[rob] somebody is afraid");
    }
    /* Aiming at them says more than that they are afraid of it. */
    const bool isLess = kind == Scare::Afraid && slot->kind == Scare::Threatened;
    slot->kind = isLess ? slot->kind : kind;
    slot->silence = isLess ? slot->silence : 0.0F;
    slot->place = person.position();
}

/* What the game has them do while they are robbed is not known yet, so the log tells it. */
void Robbery::watch(const Person &person) {
    constexpr float each = 0.5F; /* seconds */
    constexpr uint32_t kinds = 0x200;
    constexpr int32_t mostLines = 12;
    untilWatch_ -= eachLook;
    if (untilWatch_ > 0.0F || lines_ >= mostLines) {
        return;
    }
    untilWatch_ = each;
    char line[128];
    TextWriter out(line);
    out.append("[rob] they do");
    uint32_t doing = 1;
    for (uint32_t kind = 0; kind < kinds; kind++) {
        if (isDoing(person, static_cast<TaskKind>(kind))) {
            out.append(" ", kind);
            doing = (doing * 31) + kind;
        }
    }
    if (doing != doing_) {
        doing_ = doing;
        lines_++;
        log(out.text());
    }
}

void Robbery::look(const PeerState &state) {
    constexpr float reach = 20.0F; /* metres */
    constexpr float beside = 0.7F; /* metres from the line of sight */
    const bool isAiming = state.is(PeerState::Aiming);
    const Vec3 camera = cameraPosition();
    const Vec3 forward = cameraForward();
    Person aimedAt;
    float nearest = reach;
    for (const uintptr_t object : EntityList(EntityKind::Person)) {
        const Person person = personInside(object, state.place(), reach, copies_);
        if (!person) {
            continue;
        }
        const Vec3 way = person.position() - camera;
        const float ahead = way.dot(forward);
        const bool isAlive = person.isAlive();
        if (isAiming && isAlive && ahead > 0.0F && ahead < nearest && (way - (forward * ahead)).length() < beside) {
            aimedAt = person;
            nearest = ahead;
        }
        /* Whoever is afraid because of a friend is told by that friend, or it would never end. So are the copies. */
        if (!copies_ && !isEcho(person) && (!isAlive || isAfraid(person))) {
            remember(person, isAlive ? Scare::Afraid : Scare::Dead);
        }
    }
    if (aimedAt) {
        remember(aimedAt, Scare::Threatened);
        watch(aimedAt);
    }
}

void Robbery::tell(PeerState &state) {
    constexpr float threatStays = 5.0F; /* seconds after the last time that the player aimed at them */
    constexpr float eachTold = 0.2F;    /* seconds: some messages get lost */
    const bool isThere = state.is(PeerState::Alive) && !state.is(PeerState::Riding) && !state.is(PeerState::Away) &&
                         !isMission_ && isInBuilding(state.place());
    if (!isThere) {
        for (Victim &victim : victims_) {
            victim = {};
        }
        lines_ = 0;
        doing_ = 0;
        return;
    }
    const float seconds = frameSeconds();
    for (Victim &victim : victims_) {
        victim.silence += seconds;
        if (victim.silence > (victim.kind == Scare::Threatened ? threatStays : 1.0F)) {
            victim = {};
        }
    }
    untilLook_ -= seconds;
    if (untilLook_ <= 0.0F) {
        untilLook_ = eachLook;
        look(state);
    }
    untilNext_ -= seconds;
    const bool isNext = untilNext_ <= 0.0F;
    untilNext_ = isNext ? eachTold : untilNext_;
    for (int32_t i = 0; i < most && (isNext || victims_[told_].id == 0); i++) {
        told_ = (told_ + 1) % most;
        if (victims_[told_].id != 0) {
            break;
        }
    }
    const Victim &victim = victims_[told_];
    if (victim.id != 0) {
        state.scaredId = victim.id;
        state.scared = packScare({.kind = victim.kind, .place = victim.place}, state.place());
    }
}

/* --- Whom the others frighten ---------------------------------------------------------------- */

void Robbery::hear(int32_t player, const PeerState &state) {
    const Scare scare = unpackScare(state.scared, state.place());
    if (state.scaredId == 0 || scare.kind == Scare::Nobody) {
        return;
    }
    Echo *slot = nullptr;
    for (Echo &echo : echoes_) {
        if (echo.id == state.scaredId && echo.player == player) {
            slot = &echo;
            break;
        }
        slot = echo.id == 0 && !slot ? &echo : slot;
    }
    if (!slot) {
        return;
    }
    if (slot->id == 0) {
        *slot = {};
        slot->id = state.scaredId;
        slot->player = player;
    }
    slot->place = scare.place;
    slot->kind = scare.kind;
    slot->silence = 0.0F;
}

/* The nearest one here, as the same clerk may stand at another end of the counter. When the people are the same on both
 * consoles, it is the one in that very place: also when they were frightened before, and nobody when they are of a
 * mission, such as whoever goes along with the player. */
void Robbery::search(Echo &echo) {
    constexpr float reach = 4.0F; /* metres */
    constexpr float same = 1.0F;  /* metres that they can walk until the others hear of it */
    Person found;
    float nearest = reach;
    for (const uintptr_t object : EntityList(EntityKind::Person)) {
        const float distance = isRemoved(object) ? reach : objectPosition(object).distance(echo.place);
        if (distance >= nearest || Entity::of(object) == Player::current()) {
            continue;
        }
        const Person person = personInside(object, echo.place, reach);
        const bool isTaken = !person || isEcho(person);
        if ((isTaken && distance > same) || (person && !person.isAlive())) {
            continue;
        }
        found = person;
        nearest = distance;
    }
    if (found) {
        for (Echo &before : echoes_) {
            if (&before != &echo && before.person == found && before.silence > patience) {
                before = {};
            }
        }
        echo.person = found;
        echo.hasFound = true;
    }
    if (found || !echo.hasLogged) {
        echo.hasLogged = true;
        char line[96];
        TextWriter out(line);
        out.append("[rob] player ", echo.player + 1, " frightens somebody: ");
        log(out.append(found ? "one here does the same" : "nobody is there on this console").text());
    }
}

void Robbery::act(Echo &echo) const {
    constexpr int32_t untilTold = -1;
    if (!echo.person || !echo.person.isAlive()) {
        return;
    }
    if (echo.kind == Scare::Dead) {
        echo.isCowering = false;
        echo.person.kill();
        return;
    }
    if (isThreatened(echo.person)) {
        letGo(echo); /* so that the game can go on with a robbery of its own */
        echo.isLeft = true;
    }
    if (!echo.isLeft && !echo.isCowering) {
        echo.isCowering = true;
        if (!isHeldByAnother(echo)) {
            menu::natives::pedCower.call(echo.person, untilTold, Handle(), 0);
        }
    }
}

/* Two friends can aim at the same one. */
bool Robbery::isHeldByAnother(const Echo &echo) const {
    for (const Echo &other : echoes_) {
        if (&other != &echo && other.isCowering && other.person == echo.person) {
            return true;
        }
    }
    return false;
}

void Robbery::letGo(Echo &echo) const {
    if (echo.isCowering && !isHeldByAnother(echo) && echo.person && echo.person.isAlive()) {
        echo.person.stop();
    }
    echo.isCowering = false;
}

void Robbery::update() {
    constexpr float near = 40.0F;       /* metres: further away the game has nobody in there */
    constexpr float eachSearch = 0.5F;  /* seconds */
    constexpr float remembers = 20.0F;  /* seconds: meanwhile their fear is still not that of the player here */
    const Player player = Player::current();
    const bool canAct = player && !isMission_ && !copies_ && !Player::isTeleporting() && !isInCutscene();
    const float seconds = frameSeconds();
    for (Echo &echo : echoes_) {
        if (echo.id == 0) {
            continue;
        }
        echo.silence += seconds;
        if (!canAct || echo.silence > patience) {
            letGo(echo);
            if (echo.silence > remembers) {
                echo = {};
            }
            continue;
        }
        echo.untilSearch -= seconds;
        if (!echo.hasFound && echo.untilSearch <= 0.0F && player.distanceTo(echo.place) < near) {
            echo.untilSearch = eachSearch;
            search(echo);
        }
        act(echo);
    }
}

void Robbery::leave() {
    for (Echo &echo : echoes_) {
        letGo(echo);
    }
    forget();
}
