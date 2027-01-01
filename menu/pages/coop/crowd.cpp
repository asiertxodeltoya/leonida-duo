#include "coop/crowd.hpp"

#include "coop/companion.hpp"
#include "misc/other_vehicles.hpp"

using namespace ol;

namespace {

/* What the game is making. It makes one of each kind at a time, and answers with a plain function. */
Crowd *asker;
uint16_t askedPerson; /* its id, or 0 */
uint16_t askedVehicle;

/* Whether the game has all the data of somebody. The others are left alone. */
bool isComplete(uintptr_t person) {
    auto *const partsOf = menu::addresses::personParts.function<uintptr_t(uint32_t number)>();
    return partsOf && partsOf(memory::read<uint32_t>(person + values::entityId.get())) != 0;
}

/* Parked vehicles stay, as the host does not tell about theirs. The one that the player just left stays too. */
bool isTraffic(const Entity &entity) {
    const Vehicle vehicle(entity.handle());
    return !vehicle.isSeatFree(seats::driver) && !isOnRails(vehicle) && vehicle != Player::current().lastVehicle();
}

/* Those in a vehicle go when it is gone, or it would stand there without a driver. */
bool isPasserby(const Entity &entity) {
    return !Person(entity.handle()).vehicle() && isComplete(entity.object());
}

/* Of a building, such as a shop. Without the native, nowhere is. */
bool isInside(const Vec3 &place) {
    return areKnown(needs<menu::natives::interiorAt>) && menu::natives::interiorAt.call<int32_t>(place) != 0;
}

} // namespace

Crowd::Extra *Crowd::find(uint16_t id) {
    for (Extra &extra : extras_) {
        if (id != 0 && extra.move.id == id) {
            return &extra;
        }
    }
    return nullptr;
}

const Crowd::Extra *Crowd::find(uint16_t id) const {
    for (const Extra &extra : extras_) {
        if (id != 0 && extra.move.id == id) {
            return &extra;
        }
    }
    return nullptr;
}

Vehicle Crowd::vehicle(uint16_t id) const {
    const Extra *const extra = find(id);
    return extra && extra->look.kind == StreetLook::Vehicle && !extra->isTaken ? Vehicle(extra->entity.handle())
                                                                                : Vehicle();
}

void Crowd::read(const Street &news) {
    center_ = {.x = news.origin[0], .y = news.origin[1], .z = news.origin[2]};
    ride_ = news.ride;
    isKnown_ = true;
    silence_ = 0.0F;
    for (int32_t i = 0; i < news.moveCount; i++) {
        const StreetMove &move = news.moves[i];
        Extra *extra = find(move.id);
        for (int32_t j = 0; !extra && move.id != 0 && j < most; j++) {
            if (extras_[j].move.id == 0) {
                extra = &extras_[j];
                *extra = {};
            }
        }
        if (!extra) {
            continue;
        }
        extra->move = move;
        extra->silence = 0.0F;
        const Vec3 place = center_ + unpackVector(move.place);
        const Vec3 way = unpackVector(move.way);
        /* The host says each part more than once. By then they are further on, and must not be pulled back. */
        if ((place - extra->place).lengthSquared() > 0.0F || (way - extra->way).lengthSquared() > 0.0F) {
            extra->age = 0.0F;
            extra->isNews = true;
        }
        extra->place = place;
        extra->way = way;
        extra->isInside = !isMission_ && move.vehicle == 0 && isInside(place);
    }
    for (int32_t i = 0; i < news.lookCount; i++) {
        const StreetLook &look = news.looks[i];
        const bool isKind = look.kind == StreetLook::Person || look.kind == StreetLook::Vehicle;
        if (Extra *const extra = find(look.id); extra && isKind) {
            extra->look = look;
        }
    }
}

void Crowd::takeOffered() {
    Extra *const extra = ride_.seat == seats::driver ? find(ride_.vehicle) : nullptr;
    if (!offered_ || !extra || extra->look.kind != StreetLook::Vehicle || extra->entity ||
        extra->look.model != offered_.model()) {
        return;
    }
    offered_.setInvincible(true);
    extra->entity = offered_;
    log("[street] the host drives it now");
}

/* --- The streets of this console --------------------------------------------------------------- */

void Crowd::clearStreet(EntityKind kind) {
    constexpr float radius = 250.0F; /* metres */
    constexpr int32_t mostPerFrame = 6;
    const Vec3 center = Player::current().position();
    int32_t left = mostPerFrame;
    for (const uintptr_t object : EntityList(kind)) {
        if (left == 0) {
            return;
        }
        if (isRemoved(object) || objectPosition(object).distance(center) > radius) {
            continue;
        }
        const Entity entity = Entity::of(object);
        const bool isWanted = entity.isStreetLife() &&
                              (kind == EntityKind::Vehicle
                                   ? isTraffic(entity)
                                   : isPasserby(entity) && (isMission_ || !isInside(objectPosition(object))));
        if (isWanted && entity.remove()) {
            left--;
        }
    }
}

/* Whoever works in a shop is there only when the game may put people there, and a robbery works only with them: a copy
 * does not know that it is one. So the game goes on with that while the player is at a building or in it. */
void Crowd::lookForBuilding() {
    constexpr float each = 0.25F; /* seconds */
    constexpr float stays = 3.0F;
    constexpr float distances[] = {4.0F, 8.0F}; /* metres */
    constexpr Vec3 ways[] = {{.x = 1.0F}, {.x = -1.0F}, {.y = 1.0F}, {.y = -1.0F}};
    atBuildingFor_ -= atBuildingFor_ > 0.0F ? frameSeconds() : 0.0F;
    untilLook_ -= frameSeconds();
    if (untilLook_ > 0.0F) {
        return;
    }
    untilLook_ = each;
    const Player player = Player::current();
    if (isMission_ || player.vehicle()) {
        atBuildingFor_ = 0.0F;
        insideFor_ = 0.0F;
        return;
    }
    const Vec3 place = player.position();
    const bool isIn = isInside(place);
    bool isAt = isIn;
    for (const float distance : distances) {
        for (const Vec3 &way : ways) {
            isAt = isAt || isInside(place + (way * distance));
        }
    }
    atBuildingFor_ = isAt ? stays : atBuildingFor_;
    tellInside(isIn);
}

/* Once for each visit, when the game had some time to put them there. */
void Crowd::tellInside(bool isIn) {
    constexpr float each = 0.25F;   /* seconds, as above */
    constexpr float settles = 3.0F; /* seconds */
    constexpr float near = 30.0F;   /* metres */
    const float before = insideFor_;
    insideFor_ = isIn ? insideFor_ + each : 0.0F;
    if (before >= settles || insideFor_ < settles) {
        return;
    }
    int32_t own = 0;
    for (const uintptr_t object : EntityList(EntityKind::Person)) {
        const Vec3 place = objectPosition(object);
        own += !isRemoved(object) && object != Player::current().object() &&
                       place.distance(Player::current().position()) < near && isInside(place)
                   ? 1
                   : 0;
    }
    char line[64];
    log(TextWriter(line).append("[street] in a building with ", own, " others").text());
}

/* The game puts nobody new there as long as it hears this in every frame. */
void Crowd::empty() {
    constexpr float none = 0.0F;
    constexpr float atFirst = 4.0F; /* seconds, in which all the others go */
    constexpr float later = 0.5F;
    lookForBuilding();
    const bool isAtBuilding = atBuildingFor_ > 0.0F;
    if (!isAtBuilding) {
        menu::natives::peopleDensity.call(none);
        menu::natives::streetPeopleDensity.call(none);
        menu::natives::scenarioDensity.call(none);
    }
    menu::natives::trafficDensity.call(none);
    sinceShown_ += frameSeconds();
    untilClear_ -= frameSeconds();
    if (sinceShown_ < atFirst || untilClear_ <= 0.0F) {
        untilClear_ = later;
        clearStreet(EntityKind::Vehicle);
        clearStreet(EntityKind::Person);
    } else if (isAtBuilding) {
        clearStreet(EntityKind::Person); /* whoever comes outside goes before anybody sees them */
    }
}

/* --- Making them ------------------------------------------------------------------------------ */

void Crowd::refuse(uint64_t model) {
    refused_[nextRefused_] = model;
    nextRefused_ = (nextRefused_ + 1) % mostRefused;
}

bool Crowd::isRefused(uint64_t model) const {
    for (const uint64_t each : refused_) {
        if (each == model) {
            return true;
        }
    }
    return false;
}

/* The game may lack what this needs, and then they are there at once. */
void Crowd::beginFade(Extra &extra) {
    if (areKnown(::needs<menu::natives::entitySetAlpha, menu::natives::entityResetAlpha>)) {
        extra.fading = 0.0F;
        menu::natives::entitySetAlpha.call(extra.entity, 0, 0);
    }
}

void Crowd::fadeIn(Extra &extra) {
    constexpr float takes = 0.5F; /* seconds */
    constexpr float opaque = 255.0F;
    if (extra.fading < 0.0F) {
        return;
    }
    extra.fading += frameSeconds();
    if (extra.fading >= takes) {
        endFade(extra);
        return;
    }
    menu::natives::entitySetAlpha.call(extra.entity, static_cast<int32_t>(opaque * extra.fading / takes), 0);
}

void Crowd::endFade(Extra &extra) {
    if (extra.fading >= 0.0F && extra.entity) {
        menu::natives::entityResetAlpha.call(extra.entity);
    }
    extra.fading = -1.0F;
}

/* These run also when nobody wants them any more. */
void Crowd::personAppeared(const Person &person) {
    constexpr int32_t untilTold = -1;
    Extra *const extra = asker->find(askedPerson);
    askedPerson = 0;
    if (!extra || !asker->isShown_ || extra->entity) {
        person.remove();
        return;
    }
    if (!person) {
        asker->refuse(extra->look.model);
        return;
    }
    person.keep();
    menu::natives::pedIgnoreEvents.call(person, true); /* or they would do something else than on the other console */
    menu::natives::entityOnlyHurtByPlayer.call(person, true, 0);
    menu::natives::pedStandStill.call(person, untilTold);
    extra->entity = person;
    beginFade(*extra);
}

void Crowd::vehicleAppeared(const Vehicle &vehicle, VehicleResult result) {
    Extra *const extra = asker->find(askedVehicle);
    askedVehicle = 0;
    if (!extra || !asker->isShown_ || extra->entity || extra->isTaken) {
        vehicle.remove();
        return;
    }
    if (!vehicle) {
        if (result == VehicleResult::NotLoaded) {
            asker->refuse(extra->look.model);
        }
        return;
    }
    vehicle.setInvincible(true); /* it breaks only when it does so on the other console */
    vehicle.startEngine();
    clearSpotOf(vehicle);
    extra->entity = vehicle;
    beginFade(*extra);
}

bool Crowd::isMissing(const Extra &extra) const {
    constexpr float soon = 1.0F; /* seconds: the others may be gone already */
    return extra.move.id != 0 && extra.look.kind != 0 && !extra.entity && !extra.isTaken && !extra.isInside && extra.silence <= soon &&
           !extra.move.is(StreetMove::Dead) && !isRefused(extra.look.model);
}

/* The game makes one vehicle after the other. So the models of the next ones load meanwhile, the nearest first. */
void Crowd::loadAhead() {
    const Vec3 center = Player::current().position();
    uint64_t wanted[mostAhead] = {};
    int32_t size = 0;
    if (const Extra *const asked = find(askedVehicle); asked) {
        wanted[size++] = asked->look.model; /* or it would be let go while it loads */
    }
    const auto isIn = [](const uint64_t (&models)[mostAhead], uint64_t model) {
        for (const uint64_t each : models) {
            if (each == model) {
                return true;
            }
        }
        return false;
    };
    while (size < mostAhead) {
        const Extra *best = nullptr;
        for (const Extra &extra : extras_) {
            if (extra.look.kind == StreetLook::Vehicle && isMissing(extra) && !isIn(wanted, extra.look.model) &&
                (!best || extra.place.distance(center) < best->place.distance(center))) {
                best = &extra;
            }
        }
        if (!best) {
            break;
        }
        wanted[size++] = best->look.model;
    }
    for (uint64_t &model : ahead_) {
        if (model != 0 && !isIn(wanted, model)) {
            releaseModel(model);
            model = 0;
        }
    }
    for (int32_t i = 0; i < size; i++) {
        for (int32_t j = 0; j < mostAhead && !isIn(ahead_, wanted[i]); j++) {
            if (ahead_[j] == 0) {
                ahead_[j] = wanted[i];
                requestModel(wanted[i]);
            }
        }
    }
}

/* The nearest one of each kind that is not there yet. */
void Crowd::makeNext() {
    constexpr float beforeOthers = 300.0F; /* metres that whoever is in a vehicle counts as nearer */
    const Vec3 center = Player::current().position();
    const Extra *person = nullptr;
    const Extra *vehicle = nullptr;
    const auto distanceOf = [&](const Extra &extra) {
        return extra.place.distance(center) - (extra.move.vehicle != 0 ? beforeOthers : 0.0F);
    };
    for (const Extra &extra : extras_) {
        if (!isMissing(extra)) {
            continue;
        }
        const Extra *&best = extra.look.kind == StreetLook::Vehicle ? vehicle : person;
        /* A driver appears in their seat. */
        const bool isWaiting = extra.move.vehicle != 0 && !this->vehicle(extra.move.vehicle);
        if (!isWaiting && (!best || distanceOf(extra) < distanceOf(*best))) {
            best = &extra;
        }
    }
    asker = this;
    if (vehicle && askedVehicle == 0) {
        const VehicleRequest request = {
            .model = static_cast<VehicleModel>(vehicle->look.model),
            .position = vehicle->place,
            .forward = unpackTurn(vehicle->move.turn).forward,
            .look = {},
            .seenFrom = {},
            .inTheAir = true, /* it is set to its place anyway */
        };
        askedVehicle = requestVehicle(request, vehicleAppeared) ? vehicle->move.id : 0;
    }
    if (person && askedPerson == 0) {
        const PersonRequest request = {
            .model = person->look.model,
            .position = person->place,
            .forward = unpackTurn(person->move.turn).forward.horizontal().normalized(),
            .outfit = person->look.variant,
        };
        askedPerson = requestPerson(request, personAppeared) ? person->move.id : 0;
    }
}

void Crowd::remove(Extra &extra) {
    endFade(extra); /* the player may keep it */
    if (extra.entity && !extra.isTaken) {
        if (extra.look.kind == StreetLook::Vehicle) {
            removeOrLeave(Vehicle(extra.entity.handle()));
        } else {
            extra.entity.remove();
        }
    }
    if (extra.isTaken && taken_ == extra.move.id) {
        taken_ = 0;
    }
    extra = {};
}

/* Not by the player here, but by one of them. */
bool Crowd::isDriven(const Vehicle &vehicle) const {
    for (const Extra &extra : extras_) {
        if (extra.look.kind != StreetLook::Person || !extra.entity) {
            continue;
        }
        const Person person(extra.entity.handle());
        if (person.isAlive() && person.vehicle() == vehicle && seatOf(person) == seats::driver) {
            return true;
        }
    }
    return false;
}

/* A vehicle without a driver would stand in the way. */
bool Crowd::canStay(const Extra &extra) const {
    if (!extra.entity) {
        return false;
    }
    if (extra.look.kind == StreetLook::Vehicle) {
        return isDriven(Vehicle(extra.entity.handle()));
    }
    const Vehicle riding = Person(extra.entity.handle()).vehicle();
    return !riding || isDriven(riding);
}

void Crowd::setFree(Extra &extra) {
    endFade(extra);
    if (extra.look.kind == StreetLook::Vehicle) {
        const Vehicle vehicle(extra.entity.handle());
        vehicle.setInvincible(false);
        vehicle.letEngineStop();
        vehicle.letGo();
        return;
    }
    const Person person(extra.entity.handle());
    menu::natives::pedIgnoreEvents.call(person, false);
    menu::natives::entityOnlyHurtByPlayer.call(person, false, 0);
    if (person.isAlive()) {
        const Vehicle riding = person.vehicle();
        if (!riding) {
            constexpr float anyDirection = -1000.0F;
            menu::natives::pedWander.call(person, anyDirection, 0);
        } else if (seatOf(person) == seats::driver) {
            menu::natives::pedDriveAround.call(person, riding, traffic::driveSpeed, traffic::driveStyle, 0);
        }
    }
    person.letGo();
}

/* The game does not take them for its own, so clearStreet does not find them. */
void Crowd::removeLeft() {
    const Player player = Player::current();
    for (Entity &left : left_) {
        if (left && left.kind() == EntityKind::Vehicle) {
            const Vehicle vehicle(left.handle());
            if (vehicle != player.vehicle() && vehicle != player.lastVehicle()) {
                vehicle.remove();
            }
        } else if (left) {
            left.remove();
        }
        left = {};
    }
}

/* --- What they do ----------------------------------------------------------------------------- */

void Crowd::drive(Extra &extra) {
    const Vehicle vehicle(extra.entity.handle());
    const Player player = Player::current();
    const bool isDriver = player.vehicle() == vehicle && seatOf(player) == seats::driver;
    const bool isHostDriver = ride_.vehicle == extra.move.id && ride_.seat == seats::driver;
    if (isDriver && !isHostDriver) {
        endFade(extra);
        extra.isTaken = true;
        taken_ = extra.move.id;
        vehicle.setInvincible(false);
        vehicle.letEngineStop();
        vehicle.letGo();
        extra.entity = {};
        log("[street] drives away with a vehicle of the host");
        return;
    }
    const Vec3 place = extra.track.follow(extra.place, extra.way, extra.isNews, extra.age);
    extra.isNews = false;
    glide(vehicle, place, extra.way, unpackTurn(extra.move.turn));
}

/* Only the player here can hurt them, and the console of the host decides what comes of it. */
void Crowd::measureHarm(Extra &extra, const Person &person) {
    const int32_t most = person.maxHealth();
    const int32_t now = person.health();
    if (most > 0 && now < extra.health) {
        const int32_t part = now > 0 ? (extra.health - now) * PeerState::fullHealth / most : PeerState::fullHealth;
        extra.harm = static_cast<uint16_t>(extra.harm + (part < 1 ? 1 : part));
        extra.mirror.flinch();
    }
    extra.health = now;
}

bool Crowd::standsUp(Extra &extra, const Person &person) {
    constexpr float untilTold = 2.0F; /* seconds: the host has said by then that they died there too */
    if (extra.move.is(StreetMove::Dead)) {
        if (!extra.isDown && person.isAlive()) {
            person.kill();
        }
        extra.isDown = true;
        return false;
    }
    measureHarm(extra, person);
    if (person.isAlive()) {
        extra.fallen = 0.0F;
        return true;
    }
    extra.fallen += frameSeconds();
    if (extra.fallen >= untilTold) {
        extra.fallen = 0.0F;
        person.revive();
        extra.health = 0;
        extra.mirror.forget();
    }
    return false;
}

/* Returns whether they belong into a vehicle. */
bool Crowd::sit(Extra &extra, const Person &person) {
    constexpr float again = 5.0F; /* seconds: the player here may have pulled them out */
    extra.untilSeat -= extra.untilSeat > 0.0F ? frameSeconds() : 0.0F;
    const Vehicle riding = person.vehicle();
    const Vehicle wanted = vehicle(extra.move.vehicle);
    if (!wanted) {
        if (riding && extra.untilSeat <= 0.0F) {
            menu::natives::pedLeaveVehicle.call(person, 0, 0);
            extra.untilSeat = again;
            extra.mirror.forget();
        }
        return static_cast<bool>(riding);
    }
    if (riding != wanted && extra.untilSeat <= 0.0F && wanted.isSeatFree(extra.move.seat)) {
        person.enter(wanted, extra.move.seat);
        extra.untilSeat = again;
        extra.mirror.forget();
    }
    return true;
}

void Crowd::act(Extra &extra, List<const Person> players) {
    constexpr int32_t untilTold = -1;
    const Person person(extra.entity.handle());
    if (!standsUp(extra, person) || sit(extra, person)) {
        return;
    }
    if (extra.look.weapon != 0) {
        extra.arms.hold(person, extra.look.weapon);
    }
    const bool isCowering = extra.move.is(StreetMove::Cowering);
    if (isCowering != extra.isCowering) {
        extra.isCowering = isCowering;
        extra.mirror.forget();
        if (isCowering) {
            menu::natives::pedCower.call(person, untilTold, Handle(), 0);
        } else {
            person.stop();
        }
    }
    if (isCowering) {
        return;
    }
    const Vec3 forward = unpackTurn(extra.move.turn).forward;
    PeerState state = {};
    state.position[0] = extra.place.x;
    state.position[1] = extra.place.y;
    state.position[2] = extra.place.z;
    state.velocity[0] = extra.way.x;
    state.velocity[1] = extra.way.y;
    state.velocity[2] = extra.way.z;
    state.forward[0] = forward.x;
    state.forward[1] = forward.y;
    extra.mirror.beOneOfMany();
    const bool isFighting = extra.move.is(StreetMove::Fighting) && extra.move.opponent < players.size();
    extra.mirror.follow(person, state, extra.age, isFighting ? players[extra.move.opponent] : Person());
}

void Crowd::tellCount() {
    constexpr int32_t matters = 15;
    int32_t now = 0;
    for (const Extra &extra : extras_) {
        now += extra.entity.handle() ? 1 : 0;
    }
    if ((now == 0) != (told_ == 0) || now - told_ > matters || told_ - now > matters) {
        char line[64];
        log(TextWriter(line).append("[street] ", now, " of the host are here").text());
        told_ = now;
    }
}

void Crowd::update(const Street *news, List<const Person> players) {
    constexpr float begins = 120.0F; /* metres to the host */
    constexpr float ends = 170.0F;
    constexpr float longestSilence = 3.0F; /* seconds */
    constexpr float isGone = 1.5F;         /* somebody that the host does not mention any more */
    silence_ += frameSeconds();
    if (news) {
        read(*news);
    }
    const Player player = Player::current();
    const bool isNear = isKnown_ && player && player.distanceTo(center_) < (isShown_ ? ends : begins);
    if (!isNear || silence_ > longestSilence || Player::isTeleporting() || isInCutscene()) {
        leave();
        return;
    }
    if (!isShown_) {
        isShown_ = true;
        sinceShown_ = 0.0F;
        removeLeft();
        log("[street] the streets are those of the host now");
    }
    empty();
    takeOffered();
    offered_ = {};
    for (Extra &extra : extras_) {
        if (extra.move.id == 0) {
            continue;
        }
        extra.silence += frameSeconds();
        extra.age += frameSeconds();
        if (extra.silence > isGone) {
            remove(extra);
        } else if (!extra.entity) {
            extra.entity = {}; /* the game may have removed it */
            extra.health = 0;
            extra.arms = {};
            extra.isDown = false;
            extra.isCowering = false;
            extra.fading = -1.0F;
        } else if (extra.look.kind == StreetLook::Vehicle) {
            fadeIn(extra);
            drive(extra);
        } else {
            if (extra.isInside) {
                extra.entity.remove(); /* they went in, where the own ones are */
                continue;
            }
            fadeIn(extra);
            act(extra, players);
        }
    }
    makeNext();
    loadAhead();
    tellCount();
}

void Crowd::write(PlayerMessage &message) const {
    message.taken = taken_;
    int32_t size = 0;
    for (int32_t i = 0; i < most; i++) {
        /* From another one on each time, as there may be more than fit. */
        const Extra &extra = extras_[(frameNumber() + static_cast<uint32_t>(i)) % most];
        if (extra.harm != 0 && size < PlayerMessage::mostHarm) {
            message.harm[size++] = {.id = extra.move.id, .harm = extra.harm};
        }
    }
}

uint16_t Crowd::idOf(const Vehicle &vehicle) const {
    for (const Extra &extra : extras_) {
        if (vehicle && extra.look.kind == StreetLook::Vehicle && extra.entity == vehicle) {
            return extra.move.id;
        }
    }
    return 0;
}

uint16_t Crowd::idOf(const Person &person) const {
    for (const Extra &extra : extras_) {
        if (person && extra.look.kind == StreetLook::Person && extra.entity == person) {
            return extra.move.id;
        }
    }
    return 0;
}

Person Crowd::person(uint16_t id) const {
    const Extra *const extra = find(id);
    return extra && extra->look.kind == StreetLook::Person ? Person(extra->entity.handle()) : Person();
}

void Crowd::release() {
    if (!isShown_) {
        return;
    }
    if (!areKnown(::needs<menu::natives::pedWander, menu::natives::pedDriveAround>)) {
        leave();
        return;
    }
    static Entity staying[most];
    int32_t size = 0;
    for (int32_t i = 0; i < most; i++) {
        staying[i] = {};
    }
    bool stays[most];
    for (int32_t i = 0; i < most; i++) {
        stays[i] = canStay(extras_[i]); /* before anybody is gone */
    }
    for (int32_t i = 0; i < most; i++) {
        if (stays[i]) {
            staying[size++] = extras_[i].entity;
            setFree(extras_[i]);
            extras_[i] = {};
        }
    }
    leave(); /* the others go */
    for (int32_t i = 0; i < size; i++) {
        left_[i] = staying[i];
    }
}

void Crowd::leave() {
    if (!isShown_) {
        return;
    }
    for (Extra &extra : extras_) {
        remove(extra);
    }
    for (const uint64_t model : ahead_) {
        if (model != 0) {
            releaseModel(model);
        }
    }
    menu::natives::peopleFill.call();
    menu::natives::trafficFill.call();
    log("[street] the streets are the own ones again");
    forget();
}

void Crowd::forget() {
    for (Extra &extra : extras_) {
        extra = {};
    }
    for (Entity &left : left_) {
        left = {};
    }
    askedPerson = 0; /* whoever comes now is not wanted any more */
    askedVehicle = 0;
    for (uint64_t &model : ahead_) {
        model = 0;
    }
    taken_ = 0;
    offered_ = {};
    told_ = 0;
    isKnown_ = false;
    isShown_ = false;
}
