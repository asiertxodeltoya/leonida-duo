#include "coop/crowd.hpp"

#include "coop/deeds.hpp"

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
        extra->isInside = move.vehicle == 0 && isInBuilding(place);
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

/* After the connection was made anew it has another id, but the same driver. */
void Crowd::takeKept() {
    constexpr float near = 30.0F; /* metres */
    if (!kept_.vehicle || !kept_.isRidden()) {
        return;
    }
    for (Extra &extra : extras_) {
        const bool isDriven = ride_.vehicle == extra.move.id && ride_.seat == seats::driver &&
                              kept_.vehicle.distanceTo(extra.place) < near;
        if (extra.move.id == 0 || extra.look.kind != StreetLook::Vehicle || extra.entity || extra.isTaken ||
            extra.look.model != kept_.vehicle.model() || (extra.move.id != kept_.number && !isDriven)) {
            continue;
        }
        extra.entity = kept_.take();
        extra.track = {};
        extra.isNews = true;
        return;
    }
}

/* --- The streets of this console --------------------------------------------------------------- */

void Crowd::clearStreet(EntityKind kind) {
    constexpr float radius = 250.0F; /* metres */
    constexpr int32_t mostPerFrame = 6;
    const Vec3 center = Player::current().position();
    int32_t left = mostPerFrame;
    const bool areOwnInside = rooms_ == Rooms::Own || (rooms_ == Rooms::Together && !isSettled_);
    for (const uintptr_t object : EntityList(kind)) {
        if (left == 0) {
            return;
        }
        if (isRemoved(object) || objectPosition(object).distance(center) > radius) {
            continue;
        }
        const Entity entity = Entity::of(object);
        const bool isWanted =
            entity.isStreetLife() &&
            (kind == EntityKind::Vehicle ? isTraffic(entity)
                                         : isPasserby(entity) && idOf(Person(entity.handle())) == 0 &&
                                               !(areOwnInside && isInBuilding(objectPosition(object))));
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
    if (rooms_ == Rooms::Theirs || player.vehicle()) {
        atBuildingFor_ = 0.0F;
        insideFor_ = 0.0F;
        return;
    }
    const Vec3 place = player.position();
    const bool isIn = isInBuilding(place);
    bool isAt = isIn;
    for (const float distance : distances) {
        for (const Vec3 &way : ways) {
            isAt = isAt || isInBuilding(place + (way * distance));
        }
    }
    atBuildingFor_ = isAt ? stays : atBuildingFor_;
    tellInside(isIn);
}

/* --- In a building together ------------------------------------------------------------------- */

void Crowd::shareRooms(Rooms rooms) {
    if (rooms == rooms_) {
        return;
    }
    rooms_ = rooms;
    togetherFor_ = 0.0F;
    isSettled_ = false;
    isRoomTold_ = false;
    for (Extra &extra : extras_) {
        extra.lost = 0;
    }
    for (Refused &each : refused_) { /* it may only have taken too long */
        each = {};
    }
}

/* Nobody of this console goes before all of the other one are there, however long that takes. Somebody too many is
 * better than nobody at the counter. */
void Crowd::settle() {
    constexpr float longEnough = 8.0F; /* seconds, in which the game here puts its own people in there */
    constexpr float stays = 1.0F;
    if (rooms_ != Rooms::Together || atBuildingFor_ <= 0.0F) {
        return;
    }
    togetherFor_ += frameSeconds();
    bool isAnybody = false;
    bool isWhole = togetherFor_ > longEnough;
    for (const Extra &extra : extras_) {
        const bool isSomebody = extra.move.id != 0 && extra.look.kind == StreetLook::Person && extra.isInside;
        isAnybody = isAnybody || isSomebody;
        isWhole = isWhole && (!isSomebody || (extra.entity && extra.hereFor > stays));
    }
    isSettled_ = isSettled_ || (isWhole && isAnybody);
    untilDouble_ -= frameSeconds();
    if (untilDouble_ <= 0.0F) {
        constexpr float each = 0.1F; /* seconds */
        untilDouble_ = each;
        findDouble();
    }
    tellRoom();
}

/* Somebody of this console who can play one of the other one. Both games put the same kind of people into a shop, and
 * often into the same places. They are where the game wants them, which is not sure of somebody whom the menu makes in
 * a building. The same model is best. Later it can also be whoever has the same place, such as the one behind the
 * counter, as somebody with another face is better than nobody. */
void Crowd::findDouble() {
    constexpr int32_t untilTold = -1;
    constexpr float reach = 30.0F; /* metres */
    constexpr float samePlace = 1.5F;
    constexpr float anyLookAfter = 3.0F; /* seconds */
    constexpr float otherLook = 100.0F;  /* more than any distance here */
    constexpr float none = 2.0F * otherLook;
    Extra *best = nullptr;
    Person found;
    float lowest = none;
    for (const uintptr_t object : EntityList(EntityKind::Person)) {
        if (isRemoved(object) || !isInBuilding(objectPosition(object))) {
            continue;
        }
        const Entity entity = Entity::of(object);
        const Person person(entity.handle());
        if (!person || person == Player::current() || !entity.isStreetLife() || !isPasserby(entity) ||
            !person.isAlive() || idOf(person) != 0) {
            continue;
        }
        const uint64_t model = person.model();
        for (Extra &extra : extras_) {
            if (extra.move.id == 0 || extra.look.kind != StreetLook::Person || !extra.isInside || extra.entity) {
                continue;
            }
            const float distance = person.distanceTo(extra.place);
            const bool isSame = extra.look.model == model;
            if (isSame ? distance > reach : distance > samePlace || togetherFor_ < anyLookAfter) {
                continue;
            }
            const float score = distance + (isSame ? 0.0F : otherLook);
            if (score < lowest) {
                lowest = score;
                best = &extra;
                found = person;
            }
        }
    }
    if (!best) {
        return;
    }
    found.keep();
    menu::natives::pedIgnoreEvents.call(found, true);
    menu::natives::entityOnlyHurtByPlayer.call(found, true, 0);
    menu::natives::pedStandStill.call(found, untilTold);
    best->entity = found;
    best->isOwn = true;
    best->hereFor = 0.0F;
    best->health = 0;
    best->mirror.forget();
}

/* They stay where they are, as the game has put them there. */
void Crowd::letGo(Extra &extra) {
    const Person person(extra.entity.handle());
    if (person) {
        menu::natives::pedIgnoreEvents.call(person, false);
        menu::natives::entityOnlyHurtByPlayer.call(person, false, 0);
        if (person.isAlive()) {
            person.stop();
        }
        person.letGo();
    }
    extra.entity = {};
    extra.isOwn = false;
}

/* Once for each visit, so that the log tells when somebody is missing. */
void Crowd::tellRoom() {
    constexpr float after = 12.0F; /* seconds */
    if (isRoomTold_ || togetherFor_ < after) {
        return;
    }
    isRoomTold_ = true;
    int32_t all = 0;
    int32_t own = 0;
    int32_t made = 0;
    int32_t lost = 0;
    int32_t refused = 0;
    for (const Extra &extra : extras_) {
        if (extra.move.id == 0 || extra.look.kind != StreetLook::Person || !extra.isInside) {
            continue;
        }
        all++;
        own += extra.entity && extra.isOwn ? 1 : 0;
        made += extra.entity && !extra.isOwn ? 1 : 0;
        lost += !extra.entity && extra.lost > 0 ? 1 : 0;
        refused += !extra.entity && isRefused(extra.look.model) ? 1 : 0;
    }
    char line[128];
    log(TextWriter(line)
            .append("[street] in the building of a friend with ", all, ": ", own, " played by own ones, ", made,
                    " made, ", lost, " vanished, ", refused, " did not load")
            .text());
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
                       place.distance(Player::current().position()) < near && isInBuilding(place)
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
    settle();
    const bool isAtBuilding = atBuildingFor_ > 0.0F && !isSettled_;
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
    constexpr float first = 20.0F; /* seconds, and longer each time, as some never load */
    for (Refused &each : refused_) {
        if (each.model == model) {
            each.times++;
            each.wait = first * static_cast<float>(each.times * each.times);
            return;
        }
    }
    refused_[nextRefused_] = {.model = model, .times = 1, .wait = first};
    nextRefused_ = (nextRefused_ + 1) % mostRefused;
}

bool Crowd::isRefused(uint64_t model) const {
    for (const Refused &each : refused_) {
        if (each.model == model && each.wait > 0.0F) {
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
    if (extra->isInside) {
        person.setPosition(extra->place); /* so that the game looks for the room that they are in */
    }
    extra->entity = person;
    extra->isOwn = false;
    extra->hereFor = 0.0F;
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
        if (extra->look.variant != 0 && !extra->isPlain) {
            extra->isPlain = true; /* any look is better than none */
        } else if (result == VehicleResult::NotLoaded) {
            asker->refuse(extra->look.model);
        }
        return;
    }
    vehicle.setInvincible(true); /* it breaks only when it does so on the other console */
    vehicle.startEngine();
    clearSpotOf(vehicle);
    if (!extra->isPlain && extra->look.weapon != 0 && areKnown(::needs<Vehicle::partNeeds>)) {
        vehicle.fit(partOf(extra->look.weapon)); /* its paint */
    }
    extra->entity = vehicle;
    beginFade(*extra);
}

/* Whoever lies dead on the street is left out. But in a building the player may look for them. */
bool Crowd::isMissing(const Extra &extra) const {
    constexpr float soon = 1.0F; /* seconds: the others may be gone already */
    constexpr float beforeMade = 4.0F; /* seconds, in which somebody of this console may play them */
    constexpr uint8_t often = 2;
    const bool isRoomOpen = rooms_ == Rooms::Theirs || (rooms_ == Rooms::Together && togetherFor_ > beforeMade);
    const bool isLeftOut = extra.isInside ? !isRoomOpen || extra.lost >= often : extra.move.is(StreetMove::Dead);
    return extra.move.id != 0 && extra.look.kind != 0 && !extra.entity && !extra.isTaken && !isLeftOut &&
           extra.silence <= soon && !isRefused(extra.look.model);
}

/* The game makes one after the other. So the models of the next ones load meanwhile, the nearest first. */
void Crowd::loadAhead() {
    loadAhead(StreetLook::Vehicle, askedVehicle, ahead_);
    loadAhead(StreetLook::Person, askedPerson, peopleAhead_);
}

void Crowd::loadAhead(StreetLook::Kind kind, uint16_t askedId, uint64_t (&ahead)[mostAhead]) {
    constexpr float beforeOthers = 300.0F; /* metres that whoever is in a vehicle counts as nearer */
    const Vec3 center = Player::current().position();
    uint64_t wanted[mostAhead] = {};
    int32_t size = 0;
    if (const Extra *const asked = find(askedId); asked) {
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
    const auto distanceOf = [&](const Extra &extra) {
        return extra.place.distance(center) - (extra.move.vehicle != 0 ? beforeOthers : 0.0F);
    };
    while (size < mostAhead) {
        const Extra *best = nullptr;
        for (const Extra &extra : extras_) {
            if (extra.look.kind == kind && isMissing(extra) && !isIn(wanted, extra.look.model) &&
                (!best || distanceOf(extra) < distanceOf(*best))) {
                best = &extra;
            }
        }
        if (!best) {
            break;
        }
        wanted[size++] = best->look.model;
    }
    for (uint64_t &model : ahead) {
        if (model != 0 && !isIn(wanted, model)) {
            releaseModel(model);
            model = 0;
        }
    }
    for (int32_t i = 0; i < size; i++) {
        for (int32_t j = 0; j < mostAhead && !isIn(ahead, wanted[i]); j++) {
            if (ahead[j] == 0) {
                ahead[j] = wanted[i];
                requestModel(wanted[i]);
            }
        }
    }
}

/* The nearest one of each kind that is not there yet. */
void Crowd::makeNext() {
    constexpr float beforeOthers = 300.0F; /* metres that whoever is in a vehicle counts as nearer */
    constexpr float untilLoaded =
        1000.0F; /* the same the other way: one that loads slowly does not hold up the others */
    const Vec3 center = Player::current().position();
    const Extra *person = nullptr;
    const Extra *vehicle = nullptr;
    const auto distanceOf = [&](const Extra &extra) {
        return extra.place.distance(center) - (extra.move.vehicle != 0 ? beforeOthers : 0.0F) +
               (isModelLoaded(extra.look.model) ? 0.0F : untilLoaded);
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
        const bool hasLook = vehicle->look.variant != 0 && !vehicle->isPlain;
        const VehicleRequest request = {
            .model = static_cast<VehicleModel>(vehicle->look.model),
            .position = vehicle->place,
            .forward = unpackTurn(vehicle->move.turn).forward,
            .look = hasLook ? VehicleVariant{.variant = vehicle->look.variant, .detail = VehicleVariant::whole}
                            : VehicleVariant{},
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
    if (extra.isOwn) {
        letGo(extra);
    }
    if (extra.entity && !extra.isTaken) {
        if (extra.look.kind == StreetLook::Vehicle) {
            kept_.keep(Vehicle(extra.entity.handle()), extra.move.id);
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
    if (extra.isOwn) {
        letGo(extra);
        return;
    }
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

/* Somebody with a gun, such as the police, fights from afar. They do it by themselves as long as they are about where
 * they are on the other console. Returns false when they have to go there. */
bool Crowd::shoot(Extra &extra, const Person &person, const Person &opponent) {
    constexpr float begins = 6.0F; /* metres */
    constexpr float ends = 12.0F;
    constexpr float again = 5.0F; /* seconds */
    const bool canShoot = opponent && opponent.isAlive() && isGun(extra.look.weapon) &&
                          extra.arms.has(extra.look.weapon) && areKnown(::needs<menu::natives::pedInCombat>) &&
                          person.distanceTo(extra.place) < (extra.isShooting ? ends : begins);
    if (!canShoot) {
        if (extra.isShooting) {
            extra.isShooting = false;
            person.stop();
            extra.mirror.forget();
        }
        return false;
    }
    extra.sinceOrder += frameSeconds();
    if (!extra.isShooting || (extra.sinceOrder >= again && !menu::natives::pedInCombat.call<bool>(person, opponent))) {
        extra.isShooting = true;
        extra.sinceOrder = 0.0F;
        person.attack(opponent);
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
    const bool isFighting = extra.move.is(StreetMove::Fighting) && extra.move.opponent < players.size();
    const Person opponent = isFighting ? players[extra.move.opponent] : Person();
    if (shoot(extra, person, opponent)) {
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
    extra.mirror.follow(person, state, extra.age, opponent);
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
    for (Refused &each : refused_) {
        each.wait -= each.wait > 0.0F ? frameSeconds() : 0.0F;
    }
    empty();
    takeOffered();
    offered_ = {};
    takeKept();
    for (Extra &extra : extras_) {
        if (extra.move.id == 0) {
            continue;
        }
        extra.silence += frameSeconds();
        extra.age += frameSeconds();
        if (extra.silence > isGone) {
            remove(extra);
        } else if (!extra.entity) {
            constexpr float rightAfter = 3.0F; /* seconds */
            if (extra.entity.handle() && !extra.isOwn && extra.hereFor < rightAfter) {
                extra.lost++;
            }
            extra.entity = {}; /* the game may have removed it */
            extra.isOwn = false;
            extra.hereFor = 0.0F;
            extra.health = 0;
            extra.arms = {};
            extra.isDown = false;
            extra.isCowering = false;
            extra.isShooting = false;
            extra.fading = -1.0F;
        } else if (extra.look.kind == StreetLook::Vehicle) {
            fadeIn(extra);
            drive(extra);
        } else {
            extra.hereFor += frameSeconds();
            if (rooms_ == Rooms::Own && extra.isOwn) {
                letGo(extra);
                continue;
            }
            if (rooms_ == Rooms::Own && extra.isInside) {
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
    const auto letGoOf = [](const uint64_t (&models)[mostAhead]) {
        for (const uint64_t model : models) {
            if (model != 0) {
                releaseModel(model);
            }
        }
    };
    letGoOf(ahead_);
    letGoOf(peopleAhead_);
    menu::natives::peopleFill.call();
    menu::natives::trafficFill.call();
    log("[street] the streets are the own ones again");
    const KeptRide kept = kept_;
    forget();
    kept_ = kept;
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
    for (int32_t i = 0; i < mostAhead; i++) {
        ahead_[i] = 0;
        peopleAhead_[i] = 0;
    }
    taken_ = 0;
    offered_ = {};
    kept_ = {};
    told_ = 0;
    shareRooms(Rooms::Own);
    for (Refused &each : refused_) {
        each = {};
    }
    isKnown_ = false;
    isShown_ = false;
}
