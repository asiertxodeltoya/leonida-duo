#include "coop/companion.hpp"

#include "coop/disguise.hpp"
#include "coop/passenger.hpp"
#include "coop/street.hpp"

using namespace ol;

namespace {

constexpr float nearPlayer = 60.0F;            /* metres */
constexpr float farAway = 150.0F;

Vec3 besidePlayer() {
    constexpr float onFoot = 1.5F; /* metres */
    constexpr float byVehicle = 3.0F;
    const Player player = Player::current();
    return player.position() + (player.right().horizontal().normalized() * (player.vehicle() ? byVehicle : onFoot));
}

} // namespace

Companion companion;

namespace {

/* Who asked for the person that the game is making. It makes one at a time, and answers with a plain function. */
Companion *asker;

} // namespace

bool isInCutscene() {
    return menu::natives::cutscenePlaying.call<bool>();
}

uint64_t otherProtagonist(uint64_t model) {
    return model == lucia ? jason : lucia;
}

bool Companion::hasFailed() const {
    constexpr int32_t most = 3;
    return failures_ >= most;
}

/* Runs also when the co-op was switched off in the meantime. Then nobody wants them any more. */
void Companion::appeared(const Person &person) {
    Companion &companion = *asker;
    constexpr int32_t untilTold = -1;
    if (!companion.isAsked_) {
        person.remove();
        return;
    }
    companion.isAsked_ = false;
    if (!person) {
        companion.failures_++;
        return;
    }
    companion.failures_ = 0;
    if (const Person before = companion.person_; before && companion.isMade_) {
        if (!before.vehicle()) {
            person.setPosition(before.position()); /* they went on while this one loaded */
        }
        before.remove();
    }
    companion.isMade_ = true;
    companion.outfit_ = companion.askedOutfit_;
    person.keep();
    companion.prepare(person);
    natives::pedSetGroup.call(person, groupOfPlayer, 0);
    menu::natives::pedStandStill.call(person, untilTold);
    log("[coop] made somebody who plays along");
}

void Companion::prepare(const Person &person) {
    person_ = person;
    walker_.forget();
    mirror_.forget();
    arms_ = {};
    replay_.forget();
    isHidden_ = false;
    isRiding_ = false;
    isInvincible_ = false;
    isDown_ = false;
    fallen_ = 0.0F;
    untilSeat_ = 0.0F; /* they may belong into a vehicle at once */
    health_ = 0;
    menu::natives::pedIgnoreEvents.call(person, true); /* or they would run away from a shot by themselves */
}

void Companion::make(const Look &look, const Vec3 &place) {
    const PersonRequest request = {
        .model = look.model,
        .position = place,
        .forward = (person_ ? person_.forward() : Player::current().forward()).horizontal().normalized(),
        .outfit = look.outfit,
    };
    if (requestPerson(request, appeared)) {
        asker = this;
        askedOutfit_ = look.outfit;
        isAsked_ = true;
    } else {
        untilLook_ = 0.0F; /* it makes somebody else, so ask again at once */
    }
}

/* They go on with what the story told them, until the second player moves them. */
void Companion::takeStoryPartner(const Person &partner) {
    letGo();
    prepare(partner);
    log("[coop] the partner is there by the story");
}

/* Whether the story has brought its own partner. */
bool Companion::takeNearPartner() {
    const Player player = Player::current();
    const auto partner = menu::natives::pedPartner.call<Person>();
    if (!partner || partner == player || !partner.isAlive() || !partner.isOut() ||
        partner.distanceTo(player) >= nearPlayer) {
        return false;
    }
    if (partner != person_) {
        takeStoryPartner(partner);
    }
    return true;
}

void Companion::look(const Look &look, const Vec3 &place, bool takesPartner) {
    constexpr float each = 1.0F; /* seconds */
    untilLook_ -= frameSeconds();
    if (untilLook_ > 0.0F || isAsked_) {
        return;
    }
    untilLook_ = each;
    if (takesPartner && takeNearPartner()) {
        return;
    }
    const Player player = Player::current();
    /* Such as when the player became this one. */
    const bool isOther = isMade_ && (person_.model() != look.model || outfit_ != look.outfit);
    const bool isLeftBehind = !isMade_ && person_ && person_.distanceTo(player) > farAway;
    if (isMade_ && !person_) {
        isMade_ = false;
        log("[coop] the game took away somebody who plays along");
    } else if (person_ && isOther) {
        log("[coop] somebody who plays along has to look different");
    }
    if (person_ == player) {
        person_ = {};
    } else if (person_ && isLeftBehind) {
        letGo();
    }
    /* Whoever has to look different stays until the new one is there, as that takes a while. */
    if ((!person_ || isOther) && !hasFailed()) {
        make(look, place);
    }
}

void Companion::setHidden(bool on) {
    if (isHidden_ != on) {
        isHidden_ = on;
        person_.setVisible(!on);
    }
}

/* The game forgets it now and then. */
void Companion::protect(bool on) {
    constexpr uint32_t each = 60; /* frames */
    if (on != isInvincible_ || (on && frameNumber() - protected_ >= each)) {
        isInvincible_ = on;
        protected_ = frameNumber();
        person_.setInvincible(on);
    }
}

void Companion::bringHere() {
    if (!person_) {
        failures_ = 0;
        untilLook_ = 0.0F;
        return;
    }
    person_.revive();
    walker_.forget();
    const Vehicle vehicle = Player::current().vehicle();
    const int32_t seat = vehicle ? freeSeat(vehicle) : seats::driver;
    if (vehicle && seat != seats::driver) {
        person_.enter(vehicle, seat);
        return;
    }
    person_.setPosition(besidePlayer());
}

/* Triangle gets them out of a vehicle, or into the one of the player. */
void Companion::useVehicle() {
    constexpr float reach = 10.0F; /* metres */
    constexpr int32_t noLimit = -1;
    constexpr float run = 2.0F;
    if (person_.vehicle()) {
        menu::natives::pedLeaveVehicle.call(person_, 0, 0);
        return;
    }
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle || person_.distanceTo(vehicle) > reach) {
        return;
    }
    const int32_t seat = freeSeat(vehicle);
    if (seat != seats::driver) {
        person_.setStaysInSeat(true);
        menu::natives::pedEnterVehicle.call(person_, vehicle, noLimit, seat, run, 1);
        walker_.forget();
    }
}

void Companion::update(const Input &input, const Options &options) {
    const Player player = Player::current();
    if (!player || !player.isAlive() || Player::isTeleporting()) {
        return;
    }
    if (isInCutscene()) {
        if (person_ && isMade_) {
            setHidden(true); /* the scene does not know of them */
        }
        walker_.forget();
        return;
    }
    look({.model = otherProtagonist(disguise.protagonist())}, besidePlayer(), true);
    if (!person_) {
        return;
    }
    setHidden(false);
    protect(options.isInvincible);
    if (!person_.isAlive()) {
        walker_.forget();
        return;
    }
    if (options.comesAlong && isMade_ && person_.distanceTo(player) > nearPlayer) {
        bringHere();
        return;
    }
    if (input.isPressed(buttons::triangle)) {
        useVehicle();
        return;
    }
    const bool isRiding = static_cast<bool>(person_.vehicle());
    if (isRiding != isRiding_) {
        isRiding_ = isRiding;
        walker_.forget();
    }
    if (!isRiding) {
        walker_.steer(person_, input, cameraForward(), options.way);
    }
}

/* Whether they are alive on both consoles. Their own one decides about that. */
bool Companion::standsUp(const PeerState &state) {
    constexpr float untilTold = 1.5F; /* seconds: the other console has said by then that they died there too */
    if (!state.is(PeerState::Alive)) {
        if (person_ && !isDown_) {
            isDown_ = true;
            person_.kill();
        }
        return false;
    }
    if (isDown_) {
        log("[coop] somebody who plays along lives again");
        letGo(); /* somebody new comes to where they are now */
        isDown_ = false;
        return false;
    }
    if (!person_ || person_.isAlive()) {
        fallen_ = 0.0F;
        return true;
    }
    if (health_ > 0) {
        health_ = 0;
        harm_ = PeerState::fullHealth;
    }
    fallen_ += frameSeconds();
    if (fallen_ >= untilTold) {
        fallen_ = 0.0F;
        person_.revive();
        mirror_.forget();
    }
    return false;
}

/* Only the player here can hurt them, so whatever they lack was the player. They get it back at once. */
void Companion::measureHarm() {
    const int32_t most = person_.maxHealth();
    if (most <= 0) {
        return;
    }
    const int32_t now = person_.health();
    if (now < health_) {
        const int32_t part = (health_ - now) * PeerState::fullHealth / most;
        harm_ = part < 1 ? 1 : part > PeerState::fullHealth ? PeerState::fullHealth : part;
        mirror_.flinch();
    }
    if (now < most) {
        person_.setHealth(most);
    }
    health_ = person_.health();
}

/* Once for each time, as only the console shows whether the game does it. */
void Companion::tellAim(bool aims) {
    if (aims) {
        aimsFor_ += frameSeconds();
        const bool isUp = menu::natives::pedAiming.isKnown() && menu::natives::pedAiming.call<bool>(person_);
        gunUpFor_ += isUp ? frameSeconds() : 0.0F;
        return;
    }
    if (aimsFor_ > 0.0F) {
        constexpr float tenths = 10.0F;
        char line[96];
        log(TextWriter(line).append("[coop] a friend aimed for ", static_cast<int32_t>(aimsFor_ * tenths),
                                    " tenths of a second, and their gun was up here for ",
                                    static_cast<int32_t>(gunUpFor_ * tenths)).text());
    }
    aimsFor_ = 0.0F;
    gunUpFor_ = 0.0F;
}

void Companion::sit(const Company &company) {
    constexpr float again = 2.0F; /* seconds */
    untilSeat_ -= untilSeat_ > 0.0F ? frameSeconds() : 0.0F;
    const bool isThere = person_.vehicle() == company.vehicle &&
                         menu::natives::pedSeat.call<int32_t>(person_) == company.seat;
    if (!isThere && untilSeat_ <= 0.0F && company.vehicle.isSeatFree(company.seat)) {
        untilSeat_ = again;
        person_.enter(company.vehicle, company.seat);
    }
}

void Companion::mirror(const PeerState &state, float age, const Company &company) {
    constexpr float inSight = 150.0F; /* metres: further away the world is not there, and they would fall */
    constexpr float settles = 1.0F;   /* seconds */
    harm_ = 0;
    const Player player = Player::current();
    if (!player || Player::isTeleporting()) {
        return;
    }
    if (player.distanceTo(state.place()) >= inSight) {
        letGo();
        return;
    }
    if (!standsUp(state)) {
        return;
    }
    const Look wanted = {.model = state.model, .outfit = state.outfit};
    if (wanted != wanted_) {
        wanted_ = wanted;
        isRefused_ = false;
        failures_ = 0;
        if (person_) {
            untilLook_ = settles; /* they may still be choosing */
        }
    }
    if (hasFailed() && !isRefused_) {
        isRefused_ = true; /* somebody else will do */
        failures_ = 0;
    }
    if (isRefused_) {
        look({.model = jason}, state.place(), false);
    } else {
        const bool hasOutfit = Outfit::exists(wanted.model, wanted.outfit);
        look({.model = wanted.model, .outfit = hasOutfit ? wanted.outfit : 0}, state.place(), false);
    }
    if (!person_) {
        return;
    }
    const bool isRiding = state.is(PeerState::Riding);
    const bool isGone = (isRiding && !company.vehicle) || state.is(PeerState::Away) || isInCutscene();
    setHidden(isGone);
    if (isGone || isRiding) {
        protect(true);
        health_ = 0;
        mirror_.forget();
        if (!isGone) {
            sit(company);
            if (state.is(PeerState::Aiming)) {
                arms_.hold(person_, state.weapon);
            }
            replay_.shoot(person_, state, false);
        }
        return;
    }
    untilSeat_ = 0.0F;
    if (person_.vehicle()) {
        person_.setPosition(state.place()); /* which takes them out of it */
    }
    protect(false);
    if (health_ == 0) {
        menu::natives::entityOnlyHurtByPlayer.call(person_, true, 0);
    }
    measureHarm();
    const uint32_t tool = toolOf(state);
    if (replay_.act(person_, state, arms_.isDone(tool))) {
        arms_.hold(person_, tool);
        mirror_.forget();
        return;
    }
    arms_.hold(person_, state.weapon);
    replay_.crouch(person_, state.is(PeerState::Crouching));
    const bool aims = state.is(PeerState::Aiming) && isGun(state.weapon) && arms_.has(state.weapon);
    const Vec3 aimed = state.place() + unpackVector(state.aim);
    tellAim(aims);
    const bool reloads = replay_.reload(person_, state);
    replay_.shoot(person_, state, aims);
    if (reloads) {
        mirror_.forget();
        return;
    }
    mirror_.follow(person_, state, age, company.opponent, aims ? &aimed : nullptr);
}

void Companion::letGo() {
    if (person_ && isMade_) {
        person_.remove();
    } else if (person_) {
        if (isInvincible_) {
            person_.setInvincible(false);
        }
        menu::natives::pedIgnoreEvents.call(person_, false);
        if (!person_.vehicle()) {
            person_.stop();
        }
    }
    person_ = {};
    isMade_ = false;
}

void Companion::leave() {
    letGo();
    forget();
}
