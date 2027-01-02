#include "coop/garage.hpp"

#include "coop/shepherd.hpp"

using namespace ol;

namespace {

/* Whose vehicle the game is making. It makes one at a time, and answers with a plain function. */
Garage *asker;
int32_t askedPlayer = -1;
uint16_t askedNumber;

constexpr float inSight = 150.0F; /* metres */

} // namespace

Vehicle Garage::vehicle(uint16_t id) const {
    const int32_t player = id - firstOwnVehicle;
    if (player < 0 || player >= mostPlayers) {
        return {};
    }
    return player == ownPlayer() ? own_ : places_[player].vehicle;
}

uint16_t Garage::idOf(const Vehicle &vehicle) const {
    for (int32_t player = 0; vehicle && player < mostPlayers; player++) {
        const auto id = static_cast<uint16_t>(firstOwnVehicle + player);
        if (this->vehicle(id) == vehicle) {
            return id;
        }
    }
    return 0;
}

void Garage::hear(int32_t player, const OwnVehicle &theirs, const Vec3 &place) {
    places_[player].told = theirs;
    this->place(player, place);
}

void Garage::hearPlace(int32_t player, const OwnVehiclePlace &theirs, const Vec3 &place) {
    OwnVehicle &told = places_[player].told;
    const uint8_t partCount = told.number == theirs.number ? told.partCount : 0;
    static_cast<OwnVehiclePlace &>(told) = theirs;
    told.partCount = partCount;
    this->place(player, place);
}

void Garage::place(int32_t player, const Vec3 &center) {
    Place &their = places_[player];
    const Vec3 now = center + unpackVector(their.told.place);
    const Vec3 way = unpackVector(their.told.way);
    if ((now - their.place).lengthSquared() > 0.0F || (way - their.way).lengthSquared() > 0.0F) {
        their.age = 0.0F;
        their.isNews = true;
    }
    their.place = now;
    their.way = way;
}

/* The last one that they drove, as they may come back to it. */
void Garage::chooseOwn(bool isOfStreet) {
    const Player player = Player::current();
    const Vehicle riding = player.vehicle();
    if (own_ && player.distanceTo(own_) > inSight) {
        own_.letGo();
        own_ = {};
    }
    if (!riding || riding == own_ || isOfStreet || idOf(riding) != 0 || seatOf(player) != seats::driver) {
        return;
    }
    if (own_) {
        own_.letGo();
    }
    own_ = riding;
    own_.keep(); /* or the game takes it away while a friend sits in it */
    number_ = number_ == UINT16_MAX ? 1 : number_ + 1;
}

bool Garage::adopt(int32_t player, const Vehicle &vehicle) {
    constexpr float same = 25.0F; /* metres */
    const Player own = Player::current();
    Place &their = places_[player];
    const bool isTheirs = their.told.isDriven != 0 && their.told.model == vehicle.model() &&
                          vehicle.position().distance(their.place) < same;
    if (!isTheirs || their.vehicle == vehicle || (own.vehicle() == vehicle && seatOf(own) == seats::driver)) {
        return false;
    }
    removeOrLeave(their.vehicle);
    vehicle.keep();
    vehicle.setInvincible(true);
    their.vehicle = vehicle;
    their.made = their.told.number;
    log("[cars] a friend drives it now");
    return true;
}

/* Whoever sits in it gets out first, or they would be gone with it. */
void Garage::removeOwn() {
    constexpr float beside = 2.5F; /* metres */
    const Player player = Player::current();
    if (own_ && player.vehicle() == own_) {
        player.setPosition(own_.position() + (own_.right() * beside));
    }
    if (own_.remove() || !own_) {
        own_ = {};
    }
}

/* Runs also when nobody wants it any more. */
void Garage::appeared(const Vehicle &vehicle, VehicleResult /*result*/) {
    const int32_t player = askedPlayer;
    askedPlayer = -1;
    if (player < 0 || asker->places_[player].told.number != askedNumber || asker->places_[player].vehicle) {
        vehicle.remove();
        return;
    }
    Place &their = asker->places_[player];
    if (!vehicle) {
        their.refused = askedNumber;
        return;
    }
    static VehiclePart parts[OwnVehicle::mostParts];
    int32_t size = 0;
    for (int32_t i = 0; i < their.told.partCount && i < OwnVehicle::mostParts; i++) {
        if (const VehiclePart part = partOf(their.told.parts[i]); part) {
            parts[size++] = part;
        }
    }
    if (size > 0 && size == their.told.partCount && areKnown(::needs<Vehicle::partNeeds>)) {
        vehicle.wear({parts, size});
    }
    vehicle.setInvincible(true); /* it breaks only when it does so on its own console */
    vehicle.startEngine();
    clearSpotOf(vehicle);
    their.vehicle = vehicle;
    their.made = askedNumber;
    log("[cars] the vehicle of a friend is here");
}

void Garage::make(int32_t player) {
    const Place &their = places_[player];
    if (askedPlayer >= 0 || their.refused == their.told.number) {
        return;
    }
    const VehicleRequest request = {
        .model = static_cast<VehicleModel>(their.told.model),
        .position = their.place,
        .forward = unpackTurn(their.told.turn).forward,
        .look = {},
        .seenFrom = {},
        .inTheAir = true, /* it is set to its place anyway */
    };
    asker = this;
    if (requestVehicle(request, appeared)) {
        askedPlayer = player;
        askedNumber = their.told.number;
    }
}

void Garage::drive(int32_t player) {
    Place &their = places_[player];
    const Player own = Player::current();
    const bool isDriver = own.vehicle() == their.vehicle && seatOf(own) == seats::driver;
    if (isDriver && their.told.isDriven == 0) {
        their.vehicle.setInvincible(false);
        their.vehicle.letEngineStop();
        their.vehicle.letGo();
        their.vehicle = {};
        their.refused = their.made;
        taken_ = static_cast<uint16_t>(firstOwnVehicle + player);
        log("[cars] drives away with the vehicle of a friend");
        return;
    }
    const Vec3 place = their.track.follow(their.place, their.way, their.isNews, their.age);
    their.isNews = false;
    glide(their.vehicle, place, their.way, unpackTurn(their.told.turn));
}

void Garage::show(int32_t player) {
    constexpr float isGone = 3.0F; /* seconds */
    Place &their = places_[player];
    their.silence = playerSilence(player);
    their.age += frameSeconds();
    const bool isWanted = their.told.model != 0 && their.silence < isGone &&
                          Player::current().distanceTo(their.place) < inSight;
    if (their.told.number != their.refused && taken_ == firstOwnVehicle + player) {
        taken_ = 0; /* they have understood */
    }
    if (!isWanted || (their.vehicle && their.made != their.told.number)) {
        kept_[player].keep(their.vehicle, their.made);
        removeOrLeave(their.vehicle);
        their.vehicle = {};
    }
    if (!isWanted) {
        return;
    }
    if (KeptRide &kept = kept_[player]; !their.vehicle && kept.isRidden() && kept.number == their.told.number &&
                                        kept.vehicle.model() == their.told.model) {
        their.vehicle = kept.take();
        their.made = their.told.number;
        their.track = {};
        their.isNews = true;
    }
    if (their.vehicle) {
        drive(player);
    } else {
        make(player);
    }
}

void Garage::update(bool isGuest, bool isOfStreet) {
    if (!Player::current() || Player::isTeleporting()) {
        return;
    }
    if (isGuest) {
        chooseOwn(isOfStreet);
    }
    for (int32_t player = 1; player < mostPlayers; player++) {
        if (player != ownPlayer()) {
            show(player);
        }
    }
}

void Garage::write(OwnVehicle &own) const {
    own = {};
    if (!own_) {
        return;
    }
    const Player player = Player::current();
    static VehiclePart room[mostWornParts];
    static uint16_t writtenNumber;
    static OwnVehicle look; /* the parts take a while to read, so this is done now and then */
    static uint32_t readAt;
    constexpr uint32_t each = 120; /* frames */
    if (writtenNumber != number_ || frameNumber() - readAt >= each) {
        writtenNumber = number_;
        readAt = frameNumber();
        look = {};
        look.model = own_.model();
        if (areKnown(::needs<Vehicle::partNeeds>)) {
            const List<VehiclePart> parts = own_.parts(room);
            /* With only some of them, it would lose the others. */
            look.partCount = parts.size() <= OwnVehicle::mostParts ? static_cast<uint8_t>(parts.size()) : 0;
            for (int32_t i = 0; i < look.partCount; i++) {
                look.parts[i] = parts[i].id;
            }
        }
    }
    own = look;
    packVector(own.place, own_.position() - player.position());
    packVector(own.way, own_.velocity());
    own.turn = packTurn({.forward = own_.forward(), .right = own_.right()});
    own.number = number_;
    own.isDriven = own_.isSeatFree(seats::driver) ? 0 : 1;
}

void Garage::leave(int32_t player) {
    Place &their = places_[player];
    kept_[player].keep(their.vehicle, their.made);
    removeOrLeave(their.vehicle);
    their = {};
    if (askedPlayer == player) {
        askedPlayer = -1;
    }
}

void Garage::leave() {
    for (int32_t player = 0; player < mostPlayers; player++) {
        leave(player);
    }
    if (own_) {
        own_.letGo();
    }
    own_ = {};
    taken_ = 0;
}

void Garage::forget() {
    for (Place &each : places_) {
        each = {};
    }
    for (KeptRide &each : kept_) {
        each = {};
    }
    askedPlayer = -1;
    own_ = {};
    taken_ = 0;
}
