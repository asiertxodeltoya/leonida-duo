#include "check.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "coop/cast.hpp"
#include "coop/crowd.hpp"
#include "coop/friend.hpp"
#include "coop/garage.hpp"
#include "coop/passenger.hpp"
#include "coop/robbery.hpp"
#include "coop/shepherd.hpp"
#include "core/link_box.hpp"
#include "core/outfit_abi.hpp"
#include "core/shared.hpp"
#include "core/spawn_abi.hpp"
#include "ol/ol.hpp"

#include <algorithm>
#include <cstring>
#include <map>

using namespace ol;

namespace {

/* A small city: people and vehicles in the lists of the game, with all that natives tell about them. */
struct Thing {
    Vec3 position;
    Vec3 velocity;
    int32_t health = 200;
    int32_t riding = -1; /* the slot of the vehicle */
    int32_t seat = 0;
    int32_t foe = -1;    /* 0 for the player */
    bool isCowering = false;
};

constexpr int32_t mostPeopleHere = 80;
constexpr int32_t mostVehiclesHere = 40;
constexpr int32_t mostThings = mostPeopleHere + mostVehiclesHere;
constexpr size_t objectSize = 0x200;
constexpr size_t originField = 0x90;
constexpr size_t archetypeField = 0x20;
constexpr size_t modelField = 0x60;
constexpr size_t numberField = 0x9c;
constexpr size_t placeField = 0xa0;
constexpr size_t cellField = 0xb0;
constexpr size_t rightField = 0x60;
constexpr size_t seatsField = 0x10;
constexpr uint32_t outInWorld = 0x4;
constexpr uint32_t ofStreet = 1U << 18U;
constexpr uint32_t ofMenu = 7U << 18U;
constexpr uint64_t walkerModel = lucia; /* so that a friend can be made, too */
constexpr uint64_t carModel = 0x2222;
constexpr uint64_t trainModel = static_cast<uint64_t>(VehicleModel::AML205);
constexpr uint64_t firstHandle = 0x100;

struct Pool {
    const void *items;
    uint32_t stride;
    uint32_t count;
    uint8_t unknown[0x10];
    const void *flags;
};

alignas(16) uint8_t objects[mostThings][objectSize];
uint32_t flags[mostThings];
Thing things[mostThings];
alignas(8) uint8_t archetypes[3][0x80]; /* of people, of vehicles and of trains */
uint8_t riders[mostVehiclesHere][0x40];
bool hasNoRiders[mostVehiclesHere]; /* the game has no list for a parked one */
const Pool peoplePool = {.items = objects, .stride = objectSize, .count = mostPeopleHere, .unknown = {}, .flags = flags};
const Pool vehiclePool = {.items = objects[mostPeopleHere],
                          .stride = objectSize,
                          .count = mostVehiclesHere,
                          .unknown = {},
                          .flags = flags + mostPeopleHere};
const void *lists[5];
int32_t playerRides; /* the slot, or -1 */
int32_t playerSeat;
int32_t removed;
uint32_t outside;
std::map<uint64_t, int32_t> damaged; /* by the handle */
int32_t cowerCalls;

Handle handleOf(int32_t slot) {
    return {.lo = firstHandle + static_cast<uint64_t>(slot), .hi = 1};
}

int32_t slotOf(const void *handle) {
    Handle value;
    std::memcpy(&value, handle, sizeof value);
    const uint64_t slot = value.lo - firstHandle;
    return value.hi == 1 && slot < mostThings && flags[slot] != 0 ? static_cast<int32_t>(slot) : -1;
}

template <typename T> void set(int32_t slot, size_t field, const T &value) {
    std::memcpy(objects[slot] + field, &value, sizeof value);
}

void moveTo(int32_t slot, const Vec3 &position) {
    things[slot].position = position;
    set(slot, placeField, position);
}

int32_t put(EntityKind kind, const Vec3 &position, uint32_t origin) {
    const bool isVehicle = kind == EntityKind::Vehicle;
    int32_t slot = isVehicle ? mostPeopleHere : 0;
    const int32_t end = isVehicle ? mostThings : mostPeopleHere;
    while (slot < end - 1 && flags[slot] != 0) {
        slot++;
    }
    CHECK_EQUAL(flags[slot], 0U);
    static uint32_t number;
    const void *const archetype = archetypes[isVehicle ? 1 : 0];
    std::memset(objects[slot], 0, objectSize);
    flags[slot] = 0x1ffff;
    things[slot] = {};
    moveTo(slot, position);
    set(slot, fake::kindField, kind);
    set(slot, fake::presenceField, uint8_t{0x3});
    set(slot, fake::forwardField, Vec3{.y = 1.0F});
    set(slot, rightField, Vec3{.x = 1.0F});
    set(slot, archetypeField, archetype);
    set(slot, originField, origin | outInWorld);
    set(slot, numberField, (++number * 1000U) + static_cast<uint32_t>(slot));
    if (isVehicle) {
        std::memset(riders[slot - mostPeopleHere], 0xff, sizeof riders[0]);
        hasNoRiders[slot - mostPeopleHere] = false;
    }
    return slot;
}

int32_t putPerson(float x, float y = 0.0F, uint32_t origin = ofStreet) {
    return put(EntityKind::Person, fake::playerPosition + Vec3{.x = x, .y = y}, origin);
}

int32_t putCar(float x, float y = 0.0F, uint32_t origin = ofStreet) {
    return put(EntityKind::Vehicle, fake::playerPosition + Vec3{.x = x, .y = y}, origin);
}

int32_t putParked(float x, float y = 0.0F) {
    const int32_t slot = putCar(x, y);
    hasNoRiders[slot - mostPeopleHere] = true;
    return slot;
}

int32_t putTrain(float x, float y = 0.0F) {
    const int32_t slot = putCar(x, y);
    const void *const archetype = archetypes[2];
    set(slot, archetypeField, archetype);
    return slot;
}

void sit(int32_t person, int32_t car, int32_t seat) {
    things[person].riding = car;
    things[person].seat = seat;
    const uint32_t number = 1;
    std::memcpy(riders[car - mostPeopleHere] + seatsField + (static_cast<size_t>(seat + 1) * 4), &number, 4);
}

uintptr_t findObject(const Handle *handle) {
    const int32_t slot = slotOf(handle);
    return slot >= 0 ? reinterpret_cast<uintptr_t>(objects[slot]) : fake::entityObject(handle);
}

void findHandle(uintptr_t object, Handle *out, int32_t /*mode*/) {
    *out = handleOf(static_cast<int32_t>((object - reinterpret_cast<uintptr_t>(objects)) / objectSize));
}

void removeThing(uintptr_t object) {
    const auto slot = static_cast<int32_t>((object - reinterpret_cast<uintptr_t>(objects)) / objectSize);
    CHECK(flags[slot] != 0);
    flags[slot] = 0;
    removed++;
}

uintptr_t ridersOf(uint32_t number) {
    const uint32_t car = (number % 1000) - mostPeopleHere;
    return hasNoRiders[car] ? 0 : reinterpret_cast<uintptr_t>(riders[car]);
}

/* What the game keeps about each vehicle: all have four seats. */
constexpr uint8_t layout[] = {4};
const void *const layouts[2] = {layout, nullptr};

uintptr_t dataOf(uint32_t /*number*/) {
    return reinterpret_cast<uintptr_t>(layouts);
}

uintptr_t partsOf(uint32_t number) {
    return number;
}

void answer(NativeContext *context, const Handle &value) {
    std::memcpy(context->result, &value, sizeof value);
}

/* A native about one of them. The player is nobody of them. */
template <auto tell> void about(NativeContext *context) {
    if (const int32_t slot = slotOf(context->args); slot >= 0) {
        tell(things[slot], context);
    }
}

void tellPosition(NativeContext *context) {
    const int32_t slot = slotOf(context->args);
    const Vec3 &position = slot >= 0 ? things[slot].position : fake::playerPosition;
    std::memcpy(context->result, &position, sizeof position);
}

void tellVehicle(NativeContext *context) {
    const int32_t slot = slotOf(context->args);
    const int32_t riding = slot >= 0 ? things[slot].riding : playerRides;
    answer(context, riding >= 0 ? handleOf(riding) : Handle());
}

void tellSeat(NativeContext *context) {
    const int32_t slot = slotOf(context->args);
    context->result[0].i = slot >= 0 ? things[slot].seat : playerSeat;
}

void tellCombat(NativeContext *context) {
    const int32_t slot = slotOf(context->args);
    const bool isPlayer = std::memcmp(context->args + 2, &fake::player, sizeof fake::player) == 0;
    context->result[0].u = slot >= 0 && isPlayer && things[slot].foe == 0 ? 1 : 0;
}

void damage(NativeContext *context) {
    Handle handle;
    std::memcpy(&handle, context->args, sizeof handle);
    damaged[handle.lo] += static_cast<int32_t>(context->args[2].i);
}

void enter(NativeContext *context) {
    const int32_t person = slotOf(context->args);
    const int32_t car = slotOf(context->args + 2);
    CHECK(person >= 0 && car >= mostPeopleHere);
    sit(person, car, static_cast<int32_t>(context->args[4].i));
}

using RequestModel = test::Recorded<natives::modelRequest>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using OutfitLoaded = test::Recorded<natives::outfitLoaded>;
using MaxHealth = test::Recorded<natives::pedMaxHealth>;
using Traffic = test::Recorded<menu::natives::trafficDensity>;
using People = test::Recorded<menu::natives::peopleDensity>;
using FillTraffic = test::Recorded<menu::natives::trafficFill>;
using FillPeople = test::Recorded<menu::natives::peopleFill>;
using OnlyHurtByPlayer = test::Recorded<menu::natives::entityOnlyHurtByPlayer>;
using GoTo = test::Recorded<menu::natives::pedGoTo>;
using Flee = test::Recorded<menu::natives::pedFlee>;
using Attack = test::Recorded<natives::pedAttack>;
using Cutscene = test::Recorded<menu::natives::cutscenePlaying>;

uintptr_t createPerson(const detail::PersonOptions *request) {
    Vec3 position;
    std::memcpy(&position, request->position, sizeof position);
    return reinterpret_cast<uintptr_t>(objects[put(EntityKind::Person, position, ofMenu)]);
}

int32_t createVehicle(const detail::VehicleOptions *request, const void * /*extras*/, detail::VehicleAnswer *result) {
    CHECK_EQUAL(request->model, carModel);
    const Vec3 position = {.x = request->position[0], .y = request->position[1], .z = request->position[2]};
    put(EntityKind::Vehicle, position, ofMenu);
    *result = detail::VehicleAnswer::Queued;
    return 1;
}

/* The game's hash table of models. */
constexpr uint32_t modelPlaces[] = {0x77, 0x78};
constexpr uint64_t models[] = {walkerModel, carModel};
struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1;
    uint32_t unknown2 = 0;
    uint32_t count = 2;
    const uint64_t *names = models;
    uint64_t unknown3 = 0;
    const uint32_t *places = modelPlaces;
    uint8_t unknown4[0x38] = {};
};
ModelTable modelTable;

detail::GameOutfit findOutfit(uint64_t /*wanted*/, uint32_t variant) {
    return {.id = 0xabcd00000001, .variant = variant};
}

void loadOutfit(const detail::GameOutfit * /*clothes*/, int32_t, void *, detail::OutfitLoadOptions) {}
void releaseOutfit(const detail::GameOutfit * /*clothes*/) {}
void addPerson(uintptr_t, uint32_t, bool, uintptr_t, int32_t, int32_t, bool, bool, bool) {}

/* What the city needs in a game that has just begun. */
void startCityAgain() {
    test::putRest(needs<Crowd::needs, Shepherd::needs, Garage::needs, Passenger::needs, menu::natives::cutscenePlaying>);
    std::memset(flags, 0, sizeof flags);
    std::memcpy(archetypes[0] + modelField, &walkerModel, sizeof walkerModel);
    std::memcpy(archetypes[1] + modelField, &carModel, sizeof carModel);
    std::memcpy(archetypes[2] + modelField, &trainModel, sizeof trainModel);
    lists[static_cast<int32_t>(EntityKind::Person)] = &peoplePool;
    lists[static_cast<int32_t>(EntityKind::Vehicle)] = &vehiclePool;
    playerRides = -1;
    playerSeat = seats::driver;
    removed = 0;
    cowerCalls = 0;
    damaged.clear();
    test::put(addresses::entityLists, lists);
    test::put(addresses::entityObject, findObject);
    test::put(addresses::entityHandle, findHandle);
    test::put(addresses::entityDelete, removeThing);
    test::put(addresses::vehicleDelete, removeThing);
    test::put(addresses::vehicleRiders, ridersOf);
    test::put(addresses::vehicleData, dataOf);
    test::put(values::vehicleLayout, 0);
    test::put(values::layoutSeats, 0);
    test::remove(natives::vehicleInsideSeats);
    test::put(menu::addresses::personParts, partsOf);
    test::put(values::vehicleSeats, seatsField);
    test::put(values::entityPresence, fake::presenceField);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::archetypeModel, modelField);
    test::put(values::entityOrigin, originField);
    test::put(values::entityId, numberField);
    test::put(values::entityPlace, placeField);
    test::put(values::entityCell, cellField);
    test::put(values::entityRight, rightField);
    test::put(addresses::modelTable, &modelTable.buckets);
    test::put(addresses::outside, &outside);
    test::put(addresses::outfitFind, findOutfit);
    test::put(addresses::outfitLoad, loadOutfit);
    test::put(addresses::outfitRelease, releaseOutfit);
    test::put(addresses::personCreate, createPerson);
    test::put(addresses::personAdd, addPerson);
    test::put(addresses::vehicleCreate, createVehicle);

    test::put(natives::entityPosition, tellPosition);
    test::put(natives::pedVehicle, tellVehicle);
    test::put(menu::natives::pedSeat, tellSeat);
    test::put(menu::natives::pedInCombat, tellCombat);
    test::put(menu::natives::pedDamage, damage);
    test::put(natives::pedIntoVehicle, enter);
    test::put(
        natives::entityHealth, +[](NativeContext *context) {
            const int32_t slot = slotOf(context->args);
            context->result[0].i = slot >= 0 ? things[slot].health : 200;
        });
    test::put(natives::entitySetHealth, about<+[](Thing &thing, NativeContext *context) {
                  thing.health = static_cast<int32_t>(context->args[2].i);
              }>);
    test::put(natives::entityVelocity, about<+[](Thing &thing, NativeContext *context) {
                  std::memcpy(context->result, &thing.velocity, sizeof thing.velocity);
              }>);
    test::put(natives::entitySetVelocity, about<+[](Thing &thing, NativeContext *context) {
                  std::memcpy(&thing.velocity, context->args + 2, sizeof thing.velocity);
              }>);
    test::put(natives::entityMove, about<+[](Thing &thing, NativeContext *context) {
                  Vec3 position;
                  std::memcpy(&position, context->args + 2, sizeof position);
                  moveTo(static_cast<int32_t>(&thing - things), position);
              }>);
    /* The game's lists of tasks are 0x650 and 0x660 bytes in it. Here the first one is the person. */
    test::put(menu::addresses::personTasks, +[](uint32_t number) {
        static uintptr_t tasks[mostThings][0x668 / sizeof(uintptr_t)];
        uintptr_t *const own = tasks[number % 1000U];
        own[0x650 / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(&things[number % 1000U]);
        return reinterpret_cast<uintptr_t>(own);
    });
    test::put(
        menu::addresses::taskFind, +[](uintptr_t first, uintptr_t /*second*/, TaskKind kind, bool /*inBoth*/) {
            const bool isCowering = reinterpret_cast<const Thing *>(first)->isCowering;
            return kind == TaskKind::Cower && isCowering ? first : uintptr_t{0};
        });
    test::put(menu::natives::pedCower, about<+[](Thing &thing, NativeContext * /*context*/) {
                  thing.isCowering = true;
                  cowerCalls++;
              }>);
    RequestModel::use();
    ModelLoaded::use();
    OutfitLoaded::use();
    MaxHealth::use();
    Traffic::use();
    People::use();
    FillTraffic::use();
    FillPeople::use();
    OnlyHurtByPlayer::use();
    GoTo::use();
    Attack::use();
    Flee::use();
    Cutscene::use();
    ModelLoaded::result = 1;
    OutfitLoaded::result = 1;
    MaxHealth::result = 200;
}

void startCity() {
    test::start();
    startCityAgain();
}

List<const Person> players(int32_t own) {
    static Person all[mostPlayers];
    for (Person &each : all) {
        each = {};
    }
    all[own] = Person(fake::player);
    return all;
}

Shepherd shepherd;
Crowd crowd;
Garage garage;
Passenger passenger;

/* All that the host tells within some frames. */
struct Told {
    std::map<uint16_t, StreetLook> looks;
    std::map<uint16_t, StreetMove> moves;
    Street last = {};
};

Told hostFrames(int32_t count) {
    Told told;
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        const Vehicle theirs[] = {{}, garage.vehicle(firstOwnVehicle + 1)};
        shepherd.update(players(0), theirs);
        shepherd.write(told.last);
        CHECK(told.last.makesSense());
        for (int32_t j = 0; j < told.last.lookCount; j++) {
            told.looks[told.last.looks[j].id] = told.last.looks[j];
        }
        for (int32_t j = 0; j < told.last.moveCount; j++) {
            told.moves[told.last.moves[j].id] = told.last.moves[j];
        }
    }
    return told;
}

Street streetWith(List<const StreetLook> looks, List<const StreetMove> moves, const Vec3 &origin = fake::playerPosition) {
    Street street = {};
    street.origin[0] = origin.x;
    street.origin[1] = origin.y;
    street.origin[2] = origin.z;
    for (const StreetLook &look : looks) {
        street.looks[street.lookCount++] = look;
    }
    for (const StreetMove &move : moves) {
        street.moves[street.moveCount++] = move;
    }
    return street;
}

StreetLook lookOf(uint16_t id, StreetLook::Kind kind) {
    return {.id = id,
            .kind = kind,
            .unused1 = 0,
            .variant = 0,
            .weapon = 0,
            .unused2 = 0,
            .model = kind == StreetLook::Vehicle ? carModel : walkerModel};
}

StreetMove moveOf(uint16_t id, float x, float y = 0.0F) {
    return {.id = id,
            .flags = 0,
            .opponent = PeerState::nobody,
            .place = {packLength(x), packLength(y), 0},
            .way = {},
            .turn = 0,
            .vehicle = 0,
            .seat = 0,
            .unused = 0};
}

void guestFrames(const Street *street, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        crowd.update(street, players(1));
    }
}

int32_t countOf(EntityKind kind, uint32_t origin) {
    int32_t count = 0;
    for (int32_t slot = 0; slot < mostThings; slot++) {
        uint32_t made = 0;
        std::memcpy(&made, objects[slot] + originField, sizeof made);
        const bool isVehicle = slot >= mostPeopleHere;
        count += flags[slot] != 0 && isVehicle == (kind == EntityKind::Vehicle) && made == (origin | outInWorld) ? 1 : 0;
    }
    return count;
}

/* The one that this menu made. */
Vehicle findOnly(EntityKind kind) {
    for (int32_t slot = kind == EntityKind::Vehicle ? mostPeopleHere : 0; slot < mostThings; slot++) {
        uint32_t made = 0;
        std::memcpy(&made, objects[slot] + originField, sizeof made);
        if (flags[slot] != 0 && made == (ofMenu | outInWorld)) {
            return Vehicle(handleOf(slot));
        }
    }
    return {};
}

PlayerMessage guestSays() {
    PlayerMessage message = {};
    crowd.write(message);
    return message;
}

bool isAbout(const Vec3 &a, const Vec3 &b, float slack = 0.02F) {
    return a.distance(b) < slack;
}

void startHost() {
    startCity();
    shepherd.forget();
    garage.forget();
}

void startGuest() {
    startCity();
    crowd.forget();
    garage.forget();
}

/* A car on the streets of the host, with a driver, and somebody on foot. */
constexpr uint16_t car = 7;
constexpr uint16_t driver = 8;
constexpr uint16_t walker = 9;

Street usualStreet() {
    const StreetLook looks[] = {lookOf(car, StreetLook::Vehicle), lookOf(driver, StreetLook::Person),
                                lookOf(walker, StreetLook::Person)};
    StreetMove moves[] = {moveOf(car, 20.0F), moveOf(driver, 20.0F), moveOf(walker, 5.0F)};
    moves[1].vehicle = car;
    moves[1].seat = seats::driver;
    return streetWith(looks, moves);
}

int32_t onFoot() {
    for (int32_t slot = 0; slot < mostPeopleHere; slot++) {
        if (flags[slot] != 0 && things[slot].riding < 0) {
            return slot;
        }
    }
    return -1;
}

} // namespace

TEST(aTurnSurvivesTheWay) {
    const StreetTurn turns[] = {
        {.forward = {.y = 1.0F}, .right = {.x = 1.0F}},
        {.forward = {.x = 1.0F}, .right = {.y = -1.0F}},
        {.forward = {.x = -0.6F, .y = -0.8F}, .right = {.x = -0.8F, .y = 0.6F}},
        {.forward = {.y = 0.8F, .z = 0.6F}, .right = {.x = 1.0F}},            /* up a hill */
        {.forward = {.y = 1.0F}, .right = {.x = 0.8F, .z = -0.6F}},           /* on its side */
        {.forward = {.y = 1.0F}, .right = {.x = -1.0F}},                      /* on its roof */
        {.forward = {.x = 0.48F, .y = 0.64F, .z = -0.6F}, .right = {.x = 0.8F, .y = -0.6F}},
    };
    for (const StreetTurn &turn : turns) {
        const StreetTurn there = unpackTurn(packTurn(turn));
        CHECK(isAbout(there.forward, turn.forward));
        CHECK(isAbout(there.right, turn.right));
    }
    CHECK_EQUAL(packLength(1.25F), 125);
    CHECK_EQUAL(packLength(1000.0F), 32700);
    CHECK_EQUAL(packLength(-1000.0F), -32700);
    CHECK_EQUAL(packLength(__builtin_nanf("")), -32700);
}

TEST(nonsenseAboutTheStreetsIsLeftOut) {
    Street street = usualStreet();
    CHECK(street.makesSense());
    street.moveCount = Street::mostMoves + 1;
    CHECK(!street.makesSense());
    street = usualStreet();
    street.lookCount = 200;
    CHECK(!street.makesSense());
    street = usualStreet();
    street.origin[1] = __builtin_nanf("");
    CHECK(!street.makesSense());
}

TEST(theHostTellsWhoIsThere) {
    startHost();
    const int32_t person = putPerson(10.0F, 5.0F);
    const int32_t moving = putCar(30.0F);
    const int32_t parked = putCar(12.0F);
    const int32_t atWheel = putPerson(30.0F);
    putPerson(500.0F); /* too far away */
    sit(atWheel, moving, seats::driver);
    things[moving].velocity = {.y = 12.5F};
    things[person].isCowering = true;
    static_cast<void>(parked);
    const Told told = hostFrames(60);
    CHECK_EQUAL(told.moves.size(), 3U);
    CHECK_EQUAL(told.looks.size(), 3U);
    CHECK_EQUAL(told.last.total, 3);
    uint16_t carId = 0;
    for (const auto &[id, look] : told.looks) {
        if (look.kind == StreetLook::Vehicle) {
            carId = id;
            CHECK_EQUAL(look.model, carModel);
            CHECK_EQUAL(told.moves.at(id).way[1], 1250);
            CHECK_EQUAL(told.moves.at(id).place[0], 3000);
        }
    }
    CHECK(carId != 0);
    int32_t riding = 0;
    for (const auto &[id, look] : told.looks) {
        const StreetMove &move = told.moves.at(id);
        if (look.kind == StreetLook::Person && move.vehicle != 0) {
            riding++;
            CHECK_EQUAL(move.vehicle, carId);
            CHECK_EQUAL(move.seat, seats::driver);
        } else if (look.kind == StreetLook::Person) {
            CHECK_EQUAL(look.model, walkerModel);
            CHECK(move.is(StreetMove::Cowering));
            CHECK_EQUAL(move.place[1], 500);
        }
    }
    CHECK_EQUAL(riding, 1);
    CHECK(shepherd.vehicle(carId) == Entity(handleOf(moving)));
}

TEST(theOnesOfTheHostKeepTheirNumbers) {
    startHost();
    const int32_t person = putPerson(10.0F);
    const Told before = hostFrames(60);
    moveTo(person, fake::playerPosition + Vec3{.x = 14.0F});
    putPerson(5.0F);
    const Told after = hostFrames(60);
    CHECK_EQUAL(after.moves.size(), 2U);
    CHECK(after.moves.contains(before.moves.begin()->first));
    things[person].health = 0;
    CHECK(hostFrames(20).moves.at(before.moves.begin()->first).is(StreetMove::Dead));
    flags[person] = 0;
    hostFrames(60);
    CHECK(!hostFrames(60).moves.contains(before.moves.begin()->first));
}

TEST(aCrowdedStreetFitsInTurns) {
    startHost();
    for (int32_t i = 0; i < 70; i++) {
        putPerson(5.0F + static_cast<float>(i));
    }
    const int32_t hired = putPerson(88.0F, 0.0F, ofMenu); /* of a mission: before all the others */
    for (int32_t i = 0; i < 30; i++) {
        sit(putPerson(20.0F + static_cast<float>(i), 40.0F), putCar(20.0F + static_cast<float>(i), 40.0F), seats::driver);
        if (countOf(EntityKind::Person, ofStreet) + 1 >= mostPeopleHere) {
            break;
        }
    }
    const Told told = hostFrames(120);
    CHECK(told.moves.size() >= static_cast<size_t>(Shepherd::mostPeople));
    CHECK(told.moves.size() <= static_cast<size_t>(Shepherd::mostPeople + Shepherd::mostVehicles));
    CHECK_EQUAL(told.looks.size(), told.moves.size());
    bool isHiredThere = false;
    for (const auto &[id, move] : told.moves) {
        isHiredThere = isHiredThere || move.place[0] == 8800;
    }
    CHECK(isHiredThere);
    static_cast<void>(hired);
}

/* In a crowd too, the others hear of a new car soon, and of its place and its look at once: one is of no use without the
 * other. */
TEST(aNewCarIsToldAboutBeforeTheCrowd) {
    constexpr int32_t soon = 8; /* frames, of 30 in a second */
    startHost();
    for (int32_t i = 0; i < 60; i++) {
        putPerson(5.0F + static_cast<float>(i));
    }
    hostFrames(240);
    for (int32_t wait = 0; wait < 5; wait++) {
        hostFrames(7); /* at any time */
        const int32_t slot = putCar(80.0F, static_cast<float>(wait * 5));
        const int32_t driving = putPerson(80.0F, static_cast<float>(wait * 5));
        sit(driving, slot, seats::driver);
        int32_t frames = 0;
        bool isTold = false;
        while (!isTold && frames < 200) {
            frames++;
            const Street now = hostFrames(1).last;
            const uint16_t id = shepherd.idOf(Vehicle(handleOf(slot)));
            for (int32_t i = 0; id != 0 && i < now.lookCount; i++) {
                isTold = isTold || now.looks[i].id == id;
            }
            bool isPlaced = false;
            for (int32_t i = 0; i < now.moveCount; i++) {
                isPlaced = isPlaced || now.moves[i].id == id;
            }
            CHECK(!isTold || isPlaced);
        }
        CHECK(frames <= soon);
    }
}

/* With 30 frames per second too, there are 25 parts in each one. */
TEST(slowFramesDoNotHoldTheStreetsUp) {
    startHost();
    test::put(natives::frameTime, +[](NativeContext *context) { context->result[0].f = 1.0F / 30.0F; });
    for (int32_t i = 0; i < 64; i++) {
        putPerson(5.0F + static_cast<float>(i));
    }
    hostFrames(30);
    int32_t parts = 0;
    uint16_t first = 0;
    for (int32_t i = 0; i < 60; i++) {
        const uint16_t now = hostFrames(1).last.moves[0].id;
        parts += now != first ? 1 : 0;
        first = now;
    }
    CHECK(parts >= 48);
    CHECK(parts <= 52);
}

TEST(noVehicleDrivesWithoutItsDriver) {
    startHost();
    for (int32_t i = 0; i < 70; i++) {
        putPerson(5.0F + static_cast<float>(i) / 2.0F);
    }
    for (int32_t i = 0; i < 9; i++) {
        const float far = 100.0F + static_cast<float>(i);
        sit(putPerson(far), putCar(far), seats::driver);
    }
    const Told told = hostFrames(120);
    int32_t vehicles = 0;
    int32_t drivers = 0;
    for (const auto &[id, look] : told.looks) {
        vehicles += look.kind == StreetLook::Vehicle ? 1 : 0;
        drivers += told.moves.at(id).vehicle != 0 && told.moves.at(id).seat == seats::driver ? 1 : 0;
    }
    CHECK_EQUAL(vehicles, 9);
    CHECK_EQUAL(drivers, 9);
}

TEST(theHostKeepsTheParkedOnesToItself) {
    startHost();
    putParked(10.0F);
    putParked(14.0F);
    sit(putPerson(20.0F), putCar(20.0F), seats::driver);
    const Told told = hostFrames(120);
    CHECK_EQUAL(told.moves.size(), 2U);
    CHECK_EQUAL(told.last.total, 2);
}

TEST(theHostTellsWhomTheyFight) {
    startHost();
    things[putPerson(10.0F)].foe = 0;
    const Told told = hostFrames(60);
    CHECK_EQUAL(told.moves.size(), 1U);
    CHECK(told.moves.begin()->second.is(StreetMove::Fighting));
    CHECK_EQUAL(told.moves.begin()->second.opponent, 0);
}

TEST(theHostTellsWhichVehicleTheyDrive) {
    startHost();
    playerRides = putCar(0.0F);
    const Told told = hostFrames(60);
    CHECK_EQUAL(told.moves.size(), 1U); /* although nobody else is in it */
    CHECK_EQUAL(told.last.ride.vehicle, told.moves.begin()->first);
    CHECK_EQUAL(told.last.ride.seat, seats::driver);
}

TEST(whatAGuestDoesHurtsThemOnTheHost) {
    startHost();
    const int32_t person = putPerson(10.0F);
    const Told told = hostFrames(60);
    const uint16_t id = told.moves.begin()->first;
    const Person guest(handleOf(putPerson(8.0F, 0.0F, ofMenu)));
    StreetHarm harm[] = {{.id = id, .harm = 100}, {.id = 999, .harm = 500}, {}};
    shepherd.takeHarm(1, harm, guest);
    CHECK_EQUAL(damaged[handleOf(person).lo], 20);
    shepherd.takeHarm(1, harm, guest); /* the same message again */
    CHECK_EQUAL(damaged[handleOf(person).lo], 20);
    shepherd.takeHarm(2, harm, guest); /* another guest */
    CHECK_EQUAL(damaged[handleOf(person).lo], 40);
    harm[0].harm = 1100;
    shepherd.takeHarm(1, harm, guest);
    CHECK_EQUAL(damaged[handleOf(person).lo], 240);
    CHECK_EQUAL(damaged.size(), 1U);
    harm[0].harm = 60000; /* that cannot be */
    shepherd.takeHarm(1, harm, guest);
    CHECK_EQUAL(damaged[handleOf(person).lo], 240);
}

TEST(whoeverAGuestHurtsRunsAway) {
    startHost();
    const int32_t victim = putPerson(10.0F);
    putPerson(15.0F);                    /* sees it */
    putPerson(40.0F);                    /* is too far away to run */
    putPerson(12.0F, 0.0F, 6U << 18U);   /* of the story */
    const Told told = hostFrames(120);
    uint16_t id = 0;
    for (const auto &[each, move] : told.moves) {
        id = move.place[0] == 1000 ? each : id;
    }
    const Person guest(handleOf(putPerson(8.0F, 0.0F, ofMenu)));
    StreetHarm harm[] = {{.id = id, .harm = 100}};
    shepherd.takeHarm(1, harm, guest);
    CHECK_EQUAL(Flee::count, 2);
    CHECK(Flee::argument<Handle>(2) == guest.handle());
    harm[0].harm = 200;
    hostFrames(10);
    shepherd.takeHarm(1, harm, guest);
    CHECK_EQUAL(Flee::count, 2); /* they are on their way */
    CHECK_EQUAL(shepherd.takeCrimes(), 0);
    things[victim].health = 0;
    hostFrames(60);
    CHECK_EQUAL(shepherd.takeCrimes(), 1);
    hostFrames(60);
    CHECK_EQUAL(shepherd.takeCrimes(), 0);
}

TEST(aGuestDrivesAwayWithAVehicle) {
    startHost();
    const int32_t stolen = putCar(10.0F);
    const int32_t victim = putPerson(10.0F);
    sit(victim, stolen, seats::driver);
    const Told told = hostFrames(60);
    uint16_t id = 0;
    for (const auto &[each, look] : told.looks) {
        id = look.kind == StreetLook::Vehicle ? each : id;
    }
    shepherd.giveAway(id);
    CHECK_EQUAL(removed, 0); /* it stays, for the guest */
    CHECK(flags[stolen] != 0);
    CHECK(!shepherd.vehicle(id));
    CHECK(flags[victim] != 0);
    CHECK(!isAbout(things[victim].position, fake::playerPosition + Vec3{.x = 10.0F}, 1.0F));
    shepherd.giveAway(id);
    shepherd.giveAway(0);
    CHECK_EQUAL(removed, 0);
}

TEST(theGuestHasTheStreetsOfTheHost) {
    startGuest();
    const int32_t parked = putCar(6.0F);
    const int32_t ownCar = putCar(40.0F);
    sit(putPerson(40.0F), ownCar, seats::driver);
    for (int32_t i = 0; i < 20; i++) {
        putPerson(20.0F + static_cast<float>(i), 9.0F);
    }
    const int32_t ofStory = putPerson(4.0F, 4.0F, 6U << 18U);
    guestFrames(nullptr, 30); /* nothing happens until the host has said something */
    CHECK_EQUAL(removed, 0);
    CHECK_EQUAL(Traffic::count, 0);
    CHECK(!crowd.isShown());

    const Street street = usualStreet();
    guestFrames(&street, 60);
    CHECK(crowd.isShown());
    CHECK(Traffic::count >= 59);
    CHECK_EQUAL(Traffic::args[0].f, 0.0F);
    CHECK_EQUAL(People::args[0].f, 0.0F);
    CHECK(flags[parked] != 0);
    CHECK(flags[ofStory] != 0);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofStreet), 1);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
    CHECK(crowd.vehicle(car).object() != 0);
    CHECK(OnlyHurtByPlayer::count >= 2);

    crowd.leave(); /* and back */
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 0);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    CHECK_EQUAL(FillTraffic::count, 1);
    CHECK_EQUAL(FillPeople::count, 1);
    CHECK(!crowd.isShown());
}

/* Or the game makes a new one in the place of the cars that are left. */
TEST(nobodyTakesATrainApart) {
    startGuest();
    sit(putPerson(40.0F), putTrain(40.0F), seats::driver); /* the engine */
    const int32_t wagon = putTrain(60.0F);
    hasNoRiders[wagon - mostPeopleHere] = true;
    const int32_t atCar = putTrain(20.0F); /* where a car of the host appears */
    hasNoRiders[atCar - mostPeopleHere] = true;
    const Street street = usualStreet();
    guestFrames(&street, 400);
    CHECK(crowd.vehicle(car));
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofStreet), 3);
    CHECK_EQUAL(countOf(EntityKind::Person, ofStreet), 1);

    startHost(); /* who does not tell about theirs */
    sit(putPerson(40.0F), putTrain(40.0F), seats::driver);
    const Told told = hostFrames(60);
    CHECK_EQUAL(told.last.total, 0);
}

TEST(theGuestKeepsTheirOwnParkedOnes) {
    startGuest();
    const int32_t parked = putParked(35.0F);
    const Street street = usualStreet();
    guestFrames(&street, 60);
    const Vehicle theirs = crowd.vehicle(car);
    CHECK(theirs);
    CHECK(flags[parked] != 0);
    CHECK_EQUAL(removed, 0);
}

TEST(theDriverSitsInTheirCar) {
    startGuest();
    const Street street = usualStreet();
    guestFrames(&street, 60);
    int32_t riding = 0;
    for (int32_t slot = 0; slot < mostPeopleHere; slot++) {
        if (flags[slot] != 0 && things[slot].riding >= 0) {
            riding++;
            CHECK_EQUAL(things[slot].seat, seats::driver);
            CHECK(crowd.vehicle(car) == Entity(handleOf(things[slot].riding)));
        }
    }
    CHECK_EQUAL(riding, 1);
}

TEST(theCarMovesLikeOnTheHost) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    const int32_t slot = slotOf(&crowd.vehicle(car).handle());
    street.moves[0].way[1] = 1000;
    guestFrames(&street, 1);
    CHECK(things[slot].velocity.y > 9.0F);
    street.moves[0].place[0] = packLength(60.0F); /* it is far away at once */
    guestFrames(&street, 1);
    CHECK(isAbout(things[slot].position, fake::playerPosition + Vec3{.x = 60.0F}, 0.5F));
}

/* The host says each part more than once, and by then the car is further on. */
TEST(anOldPartDoesNotHoldACarBack) {
    constexpr float speed = 15.0F;     /* metres per second */
    constexpr int32_t eachMessage = 2; /* frames */
    constexpr int32_t eachPart = 4;
    startGuest();
    Street street = usualStreet();
    street.moves[0].way[1] = packLength(speed);
    guestFrames(&street, 60);
    const int32_t slot = slotOf(&crowd.vehicle(car).handle());
    const float start = things[slot].position.y - fake::playerPosition.y;
    float slowest = speed;
    float fastest = speed;
    for (int32_t i = 0; i < 180; i++) {
        if (i % eachPart == 0) {
            street.moves[0].place[1] = packLength(start + (speed * static_cast<float>(i) * frameSeconds()));
        }
        guestFrames(i % eachMessage == 0 ? &street : nullptr, 1);
        moveTo(slot, things[slot].position + (things[slot].velocity * frameSeconds()));
        if (i >= 60) {
            slowest = std::min(slowest, things[slot].velocity.y);
            fastest = std::max(fastest, things[slot].velocity.y);
        }
    }
    CHECK(slowest > speed - 0.3F);
    CHECK(fastest < speed + 0.3F);
}

/* Somebody who stands still is told with the same words each time, and stays. */
TEST(whoeverStandsStillStays) {
    startGuest();
    const Street street = usualStreet();
    guestFrames(&street, 300);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
}

TEST(theGuestRidesAlong) {
    startGuest();
    const Street street = usualStreet();
    guestFrames(&street, 60);
    CHECK_EQUAL(crowd.idOf(Player::current().vehicle()), 0);
    playerRides = slotOf(&crowd.vehicle(car).handle());
    playerSeat = seats::passenger;
    guestFrames(&street, 5);
    CHECK_EQUAL(crowd.idOf(Player::current().vehicle()), car);
    CHECK_EQUAL(guestSays().taken, 0);
}

/* The connection is gone for a moment. Another car in the same place would throw the player out. */
TEST(aPassengerKeepsTheirCarWhenTheHostIsSilent) {
    for (const int32_t silence : {120, 300}) { /* frames: only the car is forgotten, or all of the street */
        startGuest();
        const Street street = usualStreet();
        guestFrames(&street, 60);
        const Vehicle ridden = crowd.vehicle(car);
        playerRides = slotOf(&ridden.handle());
        playerSeat = seats::passenger;
        guestFrames(&street, 5);
        guestFrames(nullptr, silence);
        CHECK(!crowd.vehicle(car));
        CHECK(flags[slotOf(&ridden.handle())] != 0);
        guestFrames(&street, 120);
        CHECK(crowd.vehicle(car) == ridden);
        CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    }
}

/* After the connection was made anew, the host tells of all with other numbers. */
TEST(aPassengerKeepsTheirCarWhenItHasAnotherNumber) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    const Vehicle ridden = crowd.vehicle(car);
    playerRides = slotOf(&ridden.handle());
    playerSeat = seats::passenger;
    guestFrames(&street, 5);
    crowd.leave();
    constexpr uint16_t other = 47;
    street.looks[0].id = street.moves[0].id = street.moves[1].vehicle = other;
    street.ride = {.vehicle = other, .seat = seats::driver, .unused = 0};
    guestFrames(&street, 120);
    CHECK(crowd.vehicle(other) == ridden);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
}

/* But not when they went on with another one meanwhile, or have the wheel. */
TEST(aCarThatThePlayerDrivesStaysTheirs) {
    startGuest();
    const Street street = usualStreet();
    guestFrames(&street, 60);
    const Vehicle ridden = crowd.vehicle(car);
    playerRides = slotOf(&ridden.handle());
    playerSeat = seats::passenger;
    guestFrames(&street, 5);
    guestFrames(nullptr, 120);
    playerSeat = seats::driver;
    guestFrames(&street, 120);
    CHECK(crowd.vehicle(car) != ridden);
}

TEST(whoTakesTheWheelKeepsTheCarsAround) {
    startGuest();
    test::putRest(needs<menu::natives::pedDriveAround, menu::natives::pedWander>);
    using DriveAround = test::Recorded<menu::natives::pedDriveAround>;
    using Wander = test::Recorded<menu::natives::pedWander>;
    DriveAround::use();
    Wander::use();
    Street street = usualStreet();
    street.looks[3] = lookOf(20, StreetLook::Vehicle); /* it has no driver */
    street.moves[3] = moveOf(20, -20.0F);
    street.lookCount = street.moveCount = 4;
    guestFrames(&street, 120);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 2);
    crowd.release();
    CHECK(!crowd.isShown());
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
    CHECK_EQUAL(DriveAround::count, 1);
    CHECK_EQUAL(Wander::count, 1);
    guestFrames(&street, 1); /* and they go when the streets are those of the host again */
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 0);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
}

TEST(theGuestTakesACar) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    const int32_t slot = slotOf(&crowd.vehicle(car).handle());
    playerRides = slot;
    playerSeat = seats::driver;
    street.ride = {.vehicle = car, .seat = seats::driver, .unused = 0}; /* the host drives it */
    guestFrames(&street, 5);
    CHECK_EQUAL(guestSays().taken, 0);
    street.ride = {};
    guestFrames(&street, 5);
    CHECK_EQUAL(guestSays().taken, car);
    CHECK(!crowd.vehicle(car));
    guestFrames(&street, 200); /* nobody makes it a second time */
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    street.moveCount = 0;
    guestFrames(&street, 200); /* the host does not have it any more */
    CHECK_EQUAL(guestSays().taken, 0);
    CHECK(flags[slot] != 0); /* but the player does */
}

/* A robbery needs somebody of this console behind the counter. */
TEST(thePeopleInAShopAreTheOwnOnes) {
    constexpr uint32_t atTheCounter = 5U << 18U;
    startGuest();
    test::put(menu::natives::interiorAt, +[](NativeContext *context) { /* a shop from 4 to 12 metres away */
        Vec3 asked;
        std::memcpy(&asked, context->args, sizeof asked);
        const float x = asked.x - fake::playerPosition.x;
        context->result[0].i = x > 4.0F && x < 12.0F ? 7 : 0;
    });
    const int32_t clerk = putPerson(9.0F, 0.0F, atTheCounter);
    putPerson(-9.0F, 0.0F, atTheCounter); /* on the street */
    const StreetLook looks[] = {lookOf(1, StreetLook::Person), lookOf(2, StreetLook::Person)};
    StreetMove moves[] = {moveOf(1, 9.0F), moveOf(2, -5.0F)};
    guestFrames(nullptr, 1);
    Street street = streetWith(looks, moves);
    guestFrames(&street, 300);
    CHECK(flags[clerk] != 0);
    CHECK_EQUAL(countOf(EntityKind::Person, atTheCounter), 1);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1); /* the one on the street, and nobody twice */
    const int32_t calls = People::count;
    guestFrames(&street, 30);
    CHECK_EQUAL(People::count, calls); /* so the game may put somebody in there */
    putPerson(-9.0F, 0.0F, atTheCounter);
    guestFrames(&street, 2);
    CHECK_EQUAL(countOf(EntityKind::Person, atTheCounter), 1); /* but nobody on the street */
    moves[1] = moveOf(2, 9.0F); /* they go in */
    street = streetWith(looks, moves);
    guestFrames(&street, 5);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);

    crowd.shareRooms(Crowd::Rooms::Theirs); /* as in a mission of the host, or when both are in there */
    guestFrames(&street, 120);
    CHECK_EQUAL(countOf(EntityKind::Person, atTheCounter), 0);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
    CHECK(People::count > calls);
    crowd.shareRooms(Crowd::Rooms::Own);
    guestFrames(&street, 5);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
}

/* Somebody may have died there before the player came. */
TEST(theDeadInASharedShopLieThere) {
    startGuest();
    test::put(
        menu::natives::interiorAt, +[](NativeContext *context) {
            Vec3 asked;
            std::memcpy(&asked, context->args, sizeof asked);
            context->result[0].i = asked.x > fake::playerPosition.x ? 7 : 0;
        });
    const StreetLook looks[] = {lookOf(1, StreetLook::Person), lookOf(2, StreetLook::Person)};
    StreetMove moves[] = {moveOf(1, 9.0F), moveOf(2, -5.0F)};
    moves[0].flags = moves[1].flags = StreetMove::Dead;
    const Street street = streetWith(looks, moves);
    guestFrames(&street, 120);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    crowd.shareRooms(Crowd::Rooms::Theirs);
    guestFrames(&street, 120);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1);
    CHECK_EQUAL(Person(findOnly(EntityKind::Person).handle()).health(), 0);
    crowd.shareRooms(Crowd::Rooms::Own);
}

/* --- Robbing together --- */

Robbery robbery;
int32_t stopped; /* how many were told to stop what they do */

/* A shop around the player, 12 metres to each side, who looks along x. */
void startShop() {
    static Vec3 ahead;
    ahead = {.x = 1.0F};
    startCity();
    test::putRest(needs<Robbery::needs>);
    stopped = 0;
    test::put(addresses::cameraForward, &ahead);
    test::put(natives::cameraPosition, +[](NativeContext *context) {
        std::memcpy(context->result, &fake::playerPosition, sizeof fake::playerPosition);
    });
    test::put(menu::natives::interiorAt, +[](NativeContext *context) {
        Vec3 asked;
        std::memcpy(&asked, context->args, sizeof asked);
        context->result[0].i = asked.distance(fake::playerPosition) < 12.0F ? 7 : 0;
    });
    test::put(natives::pedStopTasks, about<+[](Thing &thing, NativeContext * /*context*/) {
                  thing.isCowering = false;
                  stopped++;
              }>);
    robbery.forget();
}

PeerState robber(uint32_t flags = 0) {
    const Vec3 place = fake::playerPosition;
    PeerState state = {};
    state.position[0] = place.x;
    state.position[1] = place.y;
    state.position[2] = place.z;
    state.flags = PeerState::Alive | flags;
    return state;
}

/* A friend at the same place, who frightens somebody that far along x. */
PeerState friendFrightens(float x, Scare::Kind kind = Scare::Threatened, uint8_t id = 1) {
    PeerState state = robber();
    state.scaredId = id;
    state.scared = packScare({.kind = kind, .place = state.place() + Vec3{.x = x}}, state.place());
    return state;
}

/* Returns what this console tells in the last frame. */
PeerState shopFrames(int32_t count, uint32_t flags = 0, const PeerState *heard = nullptr) {
    PeerState told = {};
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        told = robber(flags);
        robbery.tell(told);
        if (heard) {
            robbery.hear(2, *heard);
        }
        robbery.update();
    }
    return told;
}

TEST(aScareIsPackedToSomeCentimetres) {
    const Vec3 from = {.x = 1000.0F, .y = -2000.0F, .z = 12.0F};
    const Vec3 way = {.x = 3.21F, .y = -24.9F, .z = -1.02F};
    const Scare scare = unpackScare(packScare({.kind = Scare::Dead, .place = from + way}, from), from);
    CHECK(scare.kind == Scare::Dead);
    CHECK(scare.place.distance(from + way) < 0.06F);
    CHECK_EQUAL(packScare({.kind = Scare::Dead, .place = from + Vec3{.x = 26.0F}}, from), 0U);
    CHECK_EQUAL(packScare({.kind = Scare::Nobody, .place = from}, from), 0U);
    CHECK(unpackScare(0, from).kind == Scare::Nobody);
}

TEST(thePlayerTellsWhomTheyThreaten) {
    startShop();
    putPerson(6.0F);
    putPerson(4.0F, 3.0F); /* beside the line of sight */
    putPerson(14.0F);      /* on the street */
    CHECK_EQUAL(shopFrames(30).scaredId, 0);
    const PeerState told = shopFrames(30, PeerState::Aiming);
    const Scare scare = unpackScare(told.scared, told.place());
    CHECK(told.scaredId != 0);
    CHECK(scare.kind == Scare::Threatened);
    CHECK(scare.place.distance(told.place() + Vec3{.x = 6.0F}) < 0.1F);
    CHECK_EQUAL(shopFrames(120).scaredId, told.scaredId); /* they do not calm down at once */
    CHECK_EQUAL(shopFrames(400).scaredId, 0);
}

TEST(somebodyAfraidOrDeadIsToldToo) {
    startShop();
    const int32_t slot = putPerson(-5.0F);
    things[slot].isCowering = true;
    PeerState told = shopFrames(30);
    CHECK(unpackScare(told.scared, told.place()).kind == Scare::Afraid);
    things[slot].health = 0;
    told = shopFrames(30);
    CHECK(unpackScare(told.scared, told.place()).kind == Scare::Dead);
    robbery.setMission(true); /* then they are those of the host */
    CHECK_EQUAL(shopFrames(30).scaredId, 0);
}

TEST(theClerkHereIsAfraidOfAFriend) {
    startShop();
    const int32_t clerk = putPerson(6.5F);
    const int32_t customer = putPerson(-4.0F);
    const PeerState heard = friendFrightens(5.0F);
    PeerState told = shopFrames(60, 0, &heard);
    CHECK(things[clerk].isCowering);
    CHECK(!things[customer].isCowering);
    CHECK_EQUAL(cowerCalls, 1);
    CHECK_EQUAL(told.scaredId, 0); /* or both consoles would go on with it for ever */
    told = shopFrames(300);
    CHECK(!things[clerk].isCowering); /* it is over */
    CHECK_EQUAL(stopped, 1);
    CHECK_EQUAL(told.scaredId, 0);
}

/* They calmed down, and then the friend aims at them again. */
TEST(theSameOneIsAfraidAgain) {
    startShop();
    const int32_t clerk = putPerson(6.0F);
    const int32_t customer = putPerson(7.5F);
    PeerState heard = friendFrightens(6.0F);
    shopFrames(60, 0, &heard);
    shopFrames(300);
    CHECK(!things[clerk].isCowering);
    heard = friendFrightens(6.0F, Scare::Threatened, 2);
    shopFrames(60, 0, &heard);
    CHECK(things[clerk].isCowering);
    CHECK(!things[customer].isCowering);
    shopFrames(300);
    CHECK(!things[clerk].isCowering);
}

TEST(twoFriendsAimAtTheSameOne) {
    startShop();
    const int32_t clerk = putPerson(6.0F);
    const int32_t customer = putPerson(7.5F);
    const PeerState first = friendFrightens(6.0F);
    const PeerState second = friendFrightens(6.0F, Scare::Threatened, 9);
    for (int32_t i = 0; i < 60; i++) {
        robbery.hear(3, second);
        shopFrames(1, 0, &first);
    }
    CHECK(things[clerk].isCowering);
    CHECK(!things[customer].isCowering);
    CHECK_EQUAL(cowerCalls, 1);
    shopFrames(240, 0, &first); /* one of them stops */
    CHECK(things[clerk].isCowering);
    CHECK_EQUAL(stopped, 0);
    shopFrames(300);
    CHECK(!things[clerk].isCowering);
    CHECK_EQUAL(stopped, 1);
}

/* Such as the partner of the player. */
TEST(nobodyIsAfraidInsteadOfSomebodyOfAMission) {
    startShop();
    putPerson(6.0F, 0.0F, ofMenu);
    const int32_t customer = putPerson(7.5F);
    const PeerState heard = friendFrightens(6.0F);
    shopFrames(60, 0, &heard);
    CHECK(!things[customer].isCowering);
    CHECK_EQUAL(cowerCalls, 0);
}

/* With one on the streets, whether the others hear that they cower. */
bool isToldToCower() {
    const Told told = hostFrames(60);
    CHECK_EQUAL(told.last.moveCount, 1);
    return told.last.moves[0].is(StreetMove::Cowering);
}

/* The friends have copies of the clerk, and see only what this console tells about them. */
TEST(theOthersSeeThatTheClerkIsAfraid) {
    startShop();
    shepherd.forget();
    shepherd.setRobbery(&robbery);
    const int32_t clerk = putPerson(6.0F);
    CHECK(!isToldToCower());
    const PeerState heard = friendFrightens(6.0F);
    shopFrames(60, 0, &heard);
    CHECK(isToldToCower());
    shopFrames(300);
    CHECK(!isToldToCower());

    shopFrames(30, PeerState::Aiming); /* now the player here does it */
    CHECK(!things[clerk].isCowering);
    CHECK(isToldToCower());
    things[clerk].velocity = {.x = 3.0F}; /* they run away */
    CHECK(!isToldToCower());
    things[clerk].velocity = {};
    CHECK(isToldToCower());
    shopFrames(400);
    CHECK(!isToldToCower());
    shepherd.forget();
}

/* The game here needs them for a robbery of its own. */
TEST(bothFriendsRobTheSameShop) {
    startShop();
    const int32_t clerk = putPerson(6.0F);
    const PeerState heard = friendFrightens(6.0F);
    shopFrames(60, 0, &heard);
    CHECK(things[clerk].isCowering);
    const PeerState told = shopFrames(60, PeerState::Aiming, &heard);
    CHECK(!things[clerk].isCowering);
    CHECK_EQUAL(stopped, 1);
    CHECK_EQUAL(cowerCalls, 1);
    CHECK(unpackScare(told.scared, told.place()).kind == Scare::Threatened);
}

/* The clerk is a copy of the one on the console of a friend, who has to hear of it. */
TEST(aCopyIsThreatenedForAFriend) {
    startShop();
    crowd.forget();
    crowd.shareRooms(Crowd::Rooms::Theirs);
    const StreetLook looks[] = {lookOf(1, StreetLook::Person), lookOf(2, StreetLook::Person)};
    StreetMove moves[] = {moveOf(1, 6.0F), moveOf(2, -6.0F)};
    moves[1].flags = StreetMove::Cowering;
    const Street street = streetWith(looks, moves);
    guestFrames(&street, 60);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
    CHECK_EQUAL(shopFrames(30, PeerState::Aiming).scaredId, 0); /* not one of the game */
    robbery.setCopies(&crowd);
    CHECK_EQUAL(shopFrames(30).scaredId, 0); /* the friend knows who cowers there */
    const PeerState told = shopFrames(30, PeerState::Aiming);
    const Scare scare = unpackScare(told.scared, told.place());
    CHECK(scare.kind == Scare::Threatened);
    CHECK(scare.place.distance(told.place() + Vec3{.x = 6.0F}) < 0.5F);
    const int32_t before = cowerCalls;
    const PeerState heard = friendFrightens(6.0F);
    shopFrames(60, 0, &heard);
    CHECK_EQUAL(cowerCalls, before); /* that comes with the copies */
    robbery.forget();
    crowd.forget();
}

TEST(whoeverAFriendKillsIsDeadHereToo) {
    startShop();
    const int32_t clerk = putPerson(6.0F);
    const int32_t other = putPerson(7.5F);
    const PeerState heard = friendFrightens(6.0F, Scare::Dead);
    shopFrames(120, 0, &heard);
    CHECK_EQUAL(things[clerk].health, 0);
    CHECK(things[other].health > 0);
    flags[clerk] = 0; /* the game takes the body away */
    shopFrames(120, 0, &heard);
    CHECK(things[other].health > 0);
}

TEST(aFriendFrightensNobodyInAMission) {
    startShop();
    putPerson(6.0F);
    const PeerState heard = friendFrightens(6.0F);
    robbery.setMission(true);
    shopFrames(60, 0, &heard);
    CHECK_EQUAL(cowerCalls, 0);
    robbery.setMission(false);
    shopFrames(60, 0, &heard);
    CHECK_EQUAL(cowerCalls, 1);
    robbery.leave();
    CHECK_EQUAL(stopped, 1);
}

TEST(whoeverTheHostForgetsIsGone) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    street.moveCount = 2;
    guestFrames(&street, 40);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
    guestFrames(&street, 60);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
}

TEST(theGuestHurtsSomebody) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    const int32_t slot = onFoot();
    CHECK_EQUAL(guestSays().harm[0].id, 0);
    things[slot].health -= 50;
    guestFrames(&street, 1);
    CHECK_EQUAL(guestSays().harm[0].id, walker);
    CHECK_EQUAL(guestSays().harm[0].harm, 250);
    things[slot].health = 0;
    guestFrames(&street, 1);
    CHECK_EQUAL(guestSays().harm[0].harm, 1250);

    street.moves[2].flags = StreetMove::Dead;
    guestFrames(&street, 200);
    CHECK_EQUAL(things[slot].health, 0);
    CHECK_EQUAL(guestSays().harm[0].harm, 1250);
}

TEST(theyDieAndHideAsOnTheHost) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    const int32_t slot = onFoot();
    street.moves[2].flags = StreetMove::Cowering;
    guestFrames(&street, 30);
    CHECK_EQUAL(cowerCalls, 1);
    street.moves[2].flags = StreetMove::Dead;
    guestFrames(&street, 2);
    CHECK_EQUAL(things[slot].health, 0);
    CHECK_EQUAL(guestSays().harm[0].id, 0); /* it was not the guest */
}

TEST(theyFightThePlayerWhomTheyFightThere) {
    startGuest();
    Street street = usualStreet();
    street.moves[2] = moveOf(walker, 1.0F);
    guestFrames(&street, 60);
    CHECK_EQUAL(Attack::count, 0);
    street.moves[2].flags = StreetMove::Fighting;
    street.moves[2].opponent = 1;
    guestFrames(&street, 2);
    CHECK_EQUAL(Attack::count, 1);
    CHECK(Attack::argument<Handle>(2) == fake::player);
    street.moves[2].opponent = 77; /* no such player */
    guestFrames(&street, 2);
    CHECK_EQUAL(Attack::count, 1);
}

TEST(theyWalkWithoutAskingForAWayAllTheTime) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    street.moves[2].way[1] = 140;
    GoTo::use();
    guestFrames(&street, 120);
    CHECK(GoTo::count >= 1);
    CHECK(GoTo::count <= 4);
}

TEST(farFromTheHostTheStreetsAreTheOwnOnes) {
    startGuest();
    Street street = usualStreet();
    street.origin[0] += 140.0F;
    guestFrames(&street, 30);
    CHECK(!crowd.isShown());
    street.origin[0] = fake::playerPosition.x + 100.0F;
    guestFrames(&street, 30);
    CHECK(crowd.isShown());
    street.origin[0] = fake::playerPosition.x + 150.0F;
    guestFrames(&street, 30);
    CHECK(crowd.isShown()); /* not to and fro at the edge */
    street.origin[0] = fake::playerPosition.x + 200.0F;
    guestFrames(&street, 30);
    CHECK(!crowd.isShown());
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    CHECK_EQUAL(FillPeople::count, 1);
}

TEST(theStreetsComeBackWhenTheHostIsSilentOrInAScene) {
    startGuest();
    const Street street = usualStreet();
    guestFrames(&street, 60);
    guestFrames(nullptr, 240);
    CHECK(!crowd.isShown());
    guestFrames(&street, 60);
    CHECK(crowd.isShown());
    Cutscene::result = 1;
    guestFrames(&street, 2);
    CHECK(!crowd.isShown());
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
}

TEST(theDriverComesBeforeThePeopleOnFoot) {
    startGuest();
    constexpr int32_t walkers = 3;
    StreetLook looks[walkers + 2] = {lookOf(car, StreetLook::Vehicle), lookOf(driver, StreetLook::Person)};
    StreetMove moves[walkers + 2] = {moveOf(car, 60.0F), moveOf(driver, 60.0F)};
    moves[1].vehicle = car;
    moves[1].seat = seats::driver;
    for (int32_t i = 0; i < walkers; i++) {
        const auto id = static_cast<uint16_t>(50 + i);
        looks[i + 2] = lookOf(id, StreetLook::Person);
        moves[i + 2] = moveOf(id, 5.0F + static_cast<float>(i));
    }
    const Street carOnly = streetWith({looks, 1}, {moves, 1});
    guestFrames(&carOnly, 30);
    CHECK(crowd.vehicle(car));
    const Street street = streetWith(looks, moves);
    for (int32_t i = 0; i < 60 && crowd.vehicle(car).isSeatFree(seats::driver); i++) {
        guestFrames(&street, 1);
    }
    CHECK(!crowd.vehicle(car).isSeatFree(seats::driver));
    CHECK(countOf(EntityKind::Person, ofMenu) <= 2); /* the driver, and the next one at most */
}

/* They do not pop up. */
TEST(aCarOfTheHostFadesIn) {
    using Alpha = test::Recorded<menu::natives::entitySetAlpha>;
    using Opaque = test::Recorded<menu::natives::entityResetAlpha>;
    startGuest();
    Alpha::use();
    Opaque::use();
    const StreetLook looks[] = {lookOf(car, StreetLook::Vehicle)};
    const StreetMove moves[] = {moveOf(car, 40.0F)};
    const Street street = streetWith(looks, moves);
    int32_t frames = 0;
    while (!crowd.vehicle(car) && frames++ < 60) {
        guestFrames(&street, 1);
    }
    CHECK(Alpha::count >= 1);
    CHECK(Alpha::args[2].i < 60);
    guestFrames(&street, 7);
    CHECK(Alpha::args[2].i > 60);
    CHECK(Alpha::args[2].i < 255);
    CHECK_EQUAL(Opaque::count, 0);
    guestFrames(&street, 60);
    CHECK_EQUAL(Opaque::count, 1); /* and then the game has it as any other one */
    const int32_t calls = Alpha::count;
    guestFrames(&street, 60);
    CHECK_EQUAL(Alpha::count, calls);
}

TEST(aModelThatDoesNotLoadDoesNotHoldUpTheOthers) {
    startGuest();
    ModelLoaded::result = 0;
    const Street street = usualStreet();
    guestFrames(&street, 320);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    const int32_t requests = RequestModel::count;
    guestFrames(&street, 700);
    CHECK(RequestModel::count <= requests + 6); /* they are not asked for again and again */
}

TEST(whoeverLoadedTooSlowlyIsTriedAgainOnTheStreet) {
    startGuest();
    ModelLoaded::result = 0;
    const Street street = usualStreet();
    guestFrames(&street, 400);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    ModelLoaded::result = 1;
    guestFrames(&street, 1800);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);
}

TEST(aSlowModelDoesNotHoldUpTheOthers) {
    startGuest();
    test::put(
        natives::modelLoaded,
        +[](NativeContext *context) { context->result[0].u = context->args[0].u == carModel ? 0 : 1; });
    StreetLook looks[] = {lookOf(1, StreetLook::Person), lookOf(2, StreetLook::Person)};
    looks[0].model = carModel; /* any that does not load */
    const StreetMove moves[] = {moveOf(1, 5.0F), moveOf(2, 30.0F)};
    const Street street = streetWith(looks, moves);
    guestFrames(&street, 60);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1);
}

namespace {

uint64_t askedLook;
int32_t wholeLooks;
bool makesLooks;

int32_t createLook(const detail::VehicleOptions *request, const void *extras, detail::VehicleAnswer *result) {
    askedLook = request->model;
    if (!request->isWholeVariant) {
        return createVehicle(request, extras, result);
    }
    wholeLooks++;
    if (makesLooks) {
        put(EntityKind::Vehicle, {.x = request->position[0], .y = request->position[1], .z = request->position[2]},
            ofMenu);
    }
    *result = detail::VehicleAnswer::Queued;
    return 1;
}

Street streetWithPoliceCar() {
    startGuest();
    test::put(addresses::vehicleCreate, createLook);
    wholeLooks = 0;
    makesLooks = true;
    StreetLook looks[] = {lookOf(1, StreetLook::Vehicle)};
    looks[0].variant = 0x55;
    const StreetMove moves[] = {moveOf(1, 12.0F)};
    return streetWith(looks, moves);
}

} // namespace

TEST(aPoliceCarLooksLikeOne) {
    const Street street = streetWithPoliceCar();
    guestFrames(&street, 60);
    CHECK_EQUAL(wholeLooks, 1);
    CHECK_EQUAL(askedLook, 0x55U);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
}

TEST(aCarWithoutItsLookIsBetterThanNone) {
    const Street street = streetWithPoliceCar();
    makesLooks = false;
    guestFrames(&street, 1500);
    CHECK_EQUAL(wholeLooks, 1);
    CHECK_EQUAL(askedLook, carModel);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
}

namespace {

constexpr auto gun = static_cast<uint32_t>(Weapon::GirardiES18);

/* Somebody 10 metres away with a gun, who fights the player. */
Street streetWithShooter() {
    startGuest();
    test::putRest(needs<Inventory::weaponNeeds, menu::addresses::weaponFind>);
    test::put(natives::pedHasWeapon, +[](NativeContext *context) { context->result[0].u = 1; });
    test::put(
        natives::pedCurrentWeapon,
        +[](NativeContext *context) { *reinterpret_cast<uint32_t *>(context->args[2].u) = gun; });
    test::put(menu::addresses::weaponFind, +[](Weapon /*weapon*/) { return uintptr_t{1}; });
    StreetLook looks[] = {lookOf(1, StreetLook::Person)};
    looks[0].weapon = gun;
    StreetMove moves[] = {moveOf(1, 10.0F)};
    moves[0].flags = StreetMove::Fighting;
    moves[0].opponent = 1;
    return streetWith(looks, moves);
}

} // namespace

TEST(thePoliceShootFromAfar) {
    Street street = streetWithShooter();
    guestFrames(&street, 120);
    CHECK_EQUAL(Attack::count, 1); /* and not again and again */
    CHECK(Attack::argument<Handle>(2) == fake::player);
    street.moves[0] = moveOf(1, 25.0F); /* they are somewhere else by then, and do not fight any more */
    GoTo::use();
    guestFrames(&street, 30);
    CHECK_EQUAL(Attack::count, 1);
}

TEST(whoeverFightsSomewhereElseGoesThere) {
    Street street = streetWithShooter();
    guestFrames(&street, 60);
    CHECK_EQUAL(Attack::count, 1);
    street.moves[0].place[1] = packLength(9.0F);
    guestFrames(&street, 60);
    CHECK_EQUAL(Attack::count, 1); /* a little further they shoot on */
    street.moves[0].place[1] = packLength(40.0F);
    guestFrames(&street, 3);
    const Vec3 there = fake::playerPosition + Vec3{.x = 10.0F, .y = 40.0F};
    CHECK(isAbout(crowd.person(1).position(), there, 1.0F));
}

namespace {

int32_t copSlot;

/* The police are 22 metres from the player here, and 2 metres from a guest with that many stars. */
void policeFrames(int32_t stars, int32_t count) {
    startHost();
    copSlot = putPerson(22.0F);
    test::put(
        menu::natives::pedGroup, +[](NativeContext *context) {
            constexpr uint32_t police = 0xa49e591c;
            context->result[0].u = slotOf(context->args) == copSlot ? police : 0;
        });
    const Person guest(handleOf(putPerson(20.0F, 0.0F, ofMenu)));
    putPerson(21.0F); /* anybody else */
    const Person here[] = {Person(fake::player), guest};
    const int32_t all[] = {0, stars};
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        shepherd.setStars(all);
        shepherd.update(here, {});
    }
}

} // namespace

TEST(thePoliceGoAfterAGuestToo) {
    policeFrames(2, 100);
    CHECK_EQUAL(Attack::count, 1);
    CHECK(Attack::argument<Handle>(0) == handleOf(copSlot));
    CHECK(Attack::argument<Handle>(2) == handleOf(copSlot + 1));
}

TEST(thePoliceLeaveAGuestWithoutStarsAlone) {
    policeFrames(0, 100);
    CHECK_EQUAL(Attack::count, 0);
}

namespace {

constexpr int32_t squad = 6;
int32_t squadStart;
int32_t ownStars;
uint64_t toldToAttack[squad]; /* the first half of the handle of whom */
bool mindsNothing[squad];

int32_t officerOf(const NativeContext *context) {
    const int32_t i = slotOf(context->args) - squadStart;
    return i >= 0 && i < squad ? i : -1;
}

/* Six of the police, 10 metres from the player, and a guest that far from the player on the other side. */
Person startSquad(float guestAway) {
    startHost();
    squadStart = putPerson(10.0F);
    for (int32_t i = 1; i < squad; i++) {
        putPerson(10.0F, static_cast<float>(i) * 0.5F);
    }
    for (int32_t i = 0; i < squad; i++) {
        toldToAttack[i] = 0;
        mindsNothing[i] = false;
    }
    test::put(
        menu::natives::pedGroup,
        +[](NativeContext *context) { context->result[0].u = officerOf(context) >= 0 ? 0xa49e591c : 0; });
    test::put(natives::wantedLevel, +[](NativeContext *context) { context->result[0].i = ownStars; });
    test::put(
        natives::pedAttack, +[](NativeContext *context) {
            if (const int32_t i = officerOf(context); i >= 0) {
                toldToAttack[i] = context->args[2].u;
            }
        });
    test::put(
        menu::natives::pedIgnoreEvents, +[](NativeContext *context) {
            if (const int32_t i = officerOf(context); i >= 0) {
                mindsNothing[i] = context->args[2].u != 0;
            }
        });
    test::put(
        natives::pedStopTasks, +[](NativeContext *context) {
            if (const int32_t i = officerOf(context); i >= 0) {
                toldToAttack[i] = 0;
            }
        });
    /* The game has them fight the player here anyway, unless they mind nothing else. */
    test::put(
        menu::natives::pedInCombat, +[](NativeContext *context) {
            const int32_t i = officerOf(context);
            const bool isPlayer = std::memcmp(context->args + 2, &fake::player, sizeof fake::player) == 0;
            const bool isTold = i >= 0 && context->args[2].u == toldToAttack[i];
            context->result[0].u = i >= 0 && ((isPlayer && ownStars > 0 && !mindsNothing[i]) || isTold) ? 1 : 0;
        });
    return Person(handleOf(putPerson(-guestAway, 0.0F, ofMenu)));
}

void squadFrames(const Person &guest, int32_t stars, int32_t count) {
    const Person here[] = {Person(fake::player), guest};
    const int32_t all[] = {0, stars};
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        for (int32_t k = 0; k < squad; k++) { /* as on a console: those who notice the player here go back to them */
            toldToAttack[k] = ownStars > 0 && !mindsNothing[k] ? 0 : toldToAttack[k];
        }
        shepherd.setStars(all);
        shepherd.update(here, {});
    }
}

int32_t whoMindNothing() {
    int32_t count = 0;
    for (const bool each : mindsNothing) {
        count += each ? 1 : 0;
    }
    return count;
}

int32_t afterGuest(const Person &guest) {
    int32_t count = 0;
    for (const uint64_t each : toldToAttack) {
        count += each == guest.handle().lo ? 1 : 0;
    }
    return count;
}

} // namespace

TEST(thePoliceAreSplitBetweenFriends) {
    ownStars = 2;
    const Person guest = startSquad(2.0F); /* further away than the player */
    squadFrames(guest, 2, 200);
    CHECK_EQUAL(afterGuest(guest), squad / 2);
    squadFrames(guest, 2, 600);
    CHECK_EQUAL(afterGuest(guest), squad / 2); /* and they stay with them */
    Street street;
    int32_t told = 0;
    shepherd.write(street);
    for (const StreetMove &move : street.moves) {
        told += move.id != 0 && (move.flags & StreetMove::Fighting) != 0 && move.opponent == 1 ? 1 : 0;
    }
    CHECK_EQUAL(told, squad / 2);
}

TEST(halfOfThePoliceTurnToAGuestWhoGetsStarsLater) {
    ownStars = 2;
    const Person guest = startSquad(2.0F);
    squadFrames(guest, 0, 200);
    CHECK_EQUAL(afterGuest(guest), 0);
    squadFrames(guest, 2, 200);
    CHECK_EQUAL(afterGuest(guest), squad / 2);
}

TEST(allOfThePoliceGoAfterTheOnlyOneWithStars) {
    ownStars = 0;
    const Person guest = startSquad(2.0F);
    squadFrames(guest, 2, 200);
    CHECK_EQUAL(afterGuest(guest), squad);
}

TEST(thePoliceMindEverythingAgainAfterwards) {
    ownStars = 2;
    const Person guest = startSquad(2.0F);
    squadFrames(guest, 2, 200);
    CHECK_EQUAL(whoMindNothing(), squad / 2);
    squadFrames(guest, 0, 200); /* the guest has no stars any more */
    CHECK_EQUAL(whoMindNothing(), 0);
    CHECK_EQUAL(afterGuest(guest), 0);
    squadFrames(guest, 2, 200);
    CHECK_EQUAL(whoMindNothing(), squad / 2);
    shepherd.forget(); /* somebody else makes the streets */
    CHECK_EQUAL(whoMindNothing(), 0);
}

/* Others of the police come to help by themselves, and nobody sent those. */
TEST(nobodyOfThePoliceFightsAGuestWithoutStars) {
    ownStars = 0;
    const Person guest = startSquad(2.0F);
    squadFrames(guest, 0, 60);
    for (uint64_t &each : toldToAttack) {
        each = guest.handle().lo;
    }
    squadFrames(guest, 0, 60);
    CHECK_EQUAL(afterGuest(guest), 0);
}

TEST(thePoliceStayWithWhoeverIsMuchNearer) {
    ownStars = 2;
    const Person guest = startSquad(30.0F);
    squadFrames(guest, 2, 200);
    CHECK_EQUAL(afterGuest(guest), 0);
}

TEST(whoeverIsBetweenTwoPacesDoesNotStumble) {
    startGuest();
    Street street = usualStreet();
    guestFrames(&street, 60);
    GoTo::use();
    for (int32_t i = 0; i < 20; i++) {
        street.moves[2].way[1] = i % 2 == 0 ? 215 : 225;
        guestFrames(&street, 6);
    }
    CHECK(GoTo::count >= 1);
    CHECK(GoTo::count <= 9);
}

/* The game makes one after the other, but their models can load meanwhile. */
TEST(theNextCarsLoadMeanwhile) {
    startGuest();
    ModelLoaded::result = 0;
    StreetLook looks[] = {lookOf(1, StreetLook::Vehicle), lookOf(2, StreetLook::Vehicle), lookOf(3, StreetLook::Vehicle)};
    for (int32_t i = 0; i < count(looks); i++) {
        looks[i].model += static_cast<uint64_t>(i) + 1; /* no other test has them */
    }
    const StreetMove moves[] = {moveOf(1, 30.0F), moveOf(2, 50.0F), moveOf(3, 70.0F)};
    const Street street = streetWith(looks, moves);
    guestFrames(&street, 3);
    CHECK(RequestModel::count >= 4);
    guestFrames(&street, 60);
    CHECK(RequestModel::count <= 5); /* each of them once, and once to make it */
    guestFrames(nullptr, 320); /* the game gives up, and is free for the next test */
}

/* --- Together in one vehicle ------------------------------------------------------------------- */

namespace {

using IntoVehicle = test::Recorded<natives::pedIntoVehicle>;
using GetIn = test::Recorded<menu::natives::pedEnterVehicle>;

LinkBox &box() {
    return host()->shared->link;
}

/* All four are there. */
void connect(int32_t own) {
    openLink({.role = own == 0 ? LinkRole::Host : LinkRole::Guest, .address = "", .code = ""});
    box().answered = box().wishNumber;
    box().status = static_cast<uint32_t>(LinkStatus::Connected);
    box().own = static_cast<uint32_t>(own);
    box().players = 0xf;
    GetIn::use();
}

/* They keep on talking. */
void hearFrom(int32_t player) {
    LinkParcel &in = box().in[player];
    in.number++;
    in.size = 4;
    in.seal = in.rightSeal();
}

OwnVehicle vehicleAt(float x, uint16_t number, bool isDriven = true) {
    OwnVehicle vehicle = {};
    vehicle.model = carModel;
    vehicle.place[0] = packLength(x);
    vehicle.turn = packTurn({.forward = {.y = 1.0F}, .right = {.x = 1.0F}});
    vehicle.number = number;
    vehicle.isDriven = isDriven ? 1 : 0;
    return vehicle;
}

void garageFrames(int32_t player, const OwnVehicle &theirs, int32_t count, bool isGuest = false) {
    for (int32_t i = 0; i < count; i++) {
        hearFrom(player);
        test::frame();
        garage.hear(player, theirs, fake::playerPosition);
        garage.update(isGuest, false);
    }
}

void passengerFrames(const Vehicle &vehicle, int32_t count, uint32_t held = 0) {
    for (int32_t i = 0; i < count; i++) {
        test::frame(held);
        const Passenger::Lift lifts[] = {{.vehicle = vehicle, .name = "Alex"}, {}};
        passenger.update(lifts);
    }
}

} // namespace

TEST(theVehicleOfAGuestIsHere) {
    startHost();
    connect(0);
    garageFrames(1, vehicleAt(20.0F, 1), 60);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    const Vehicle theirs = garage.vehicle(firstOwnVehicle + 1);
    CHECK(theirs);
    CHECK_EQUAL(garage.idOf(theirs), firstOwnVehicle + 1);
    CHECK_EQUAL(hostFrames(60).moves.size(), 0U); /* they tell the others themselves */
    garageFrames(1, vehicleAt(60.0F, 1), 2);
    CHECK(isAbout(things[slotOf(&theirs.handle())].position, fake::playerPosition + Vec3{.x = 60.0F}, 0.5F));
    garageFrames(1, vehicleAt(20.0F, 2), 60); /* another one */
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    CHECK_EQUAL(removed, 1);
    garageFrames(1, {}, 2);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 0);
}

/* As above, for the host in the car of a guest. */
TEST(theHostKeepsTheirSeatWhenTheGuestIsSilent) {
    for (const bool isGone : {false, true}) { /* only silent, or connected anew */
        startHost();
        connect(0);
        garageFrames(1, vehicleAt(20.0F, 1), 60);
        const Vehicle theirs = garage.vehicle(firstOwnVehicle + 1);
        playerRides = slotOf(&theirs.handle());
        playerSeat = seats::passenger;
        garageFrames(1, vehicleAt(20.0F, 1), 5);
        if (isGone) {
            garage.leave();
        }
        for (int32_t i = 0; i < 300; i++) {
            test::frame();
            garage.update(false, false);
        }
        CHECK(!garage.vehicle(firstOwnVehicle + 1));
        garageFrames(1, vehicleAt(20.0F, 1), 120);
        CHECK(garage.vehicle(firstOwnVehicle + 1) == theirs);
        CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    }
}

/* The messages of a friend arrive now a frame early and now a frame late. */
TEST(unevenMessagesDoNotShakeTheCarOfAFriend) {
    constexpr float speed = 20.0F; /* metres per second */
    constexpr int32_t late[] = {0, 1, 2, 2, 1, 0, 1, 0}; /* frames, and never back in time */
    startHost();
    connect(0);
    garageFrames(1, vehicleAt(20.0F, 1), 60);
    const int32_t slot = slotOf(&garage.vehicle(firstOwnVehicle + 1).handle());
    OwnVehicle theirs = vehicleAt(20.0F, 1);
    theirs.way[1] = packLength(speed);
    float slowest = speed;
    float fastest = speed;
    for (int32_t i = 0; i < 180; i++) {
        const int32_t sent = i - late[i % count(late)];
        const float now = speed * static_cast<float>(sent) * frameSeconds();
        theirs.place[1] = packLength(now);
        garageFrames(1, theirs, 1);
        moveTo(slot, things[slot].position + (things[slot].velocity * frameSeconds()));
        if (i >= 90) {
            slowest = std::min(slowest, things[slot].velocity.y);
            fastest = std::max(fastest, things[slot].velocity.y);
        }
    }
    CHECK(fastest - slowest < 2.5F); /* it was 6.2 when each message was taken for the truth */
    /* It stops, and gets to the right place although nothing new is said. */
    const Vec3 end = fake::playerPosition + Vec3{.x = 20.0F, .y = unpackVector(theirs.place).y};
    theirs.way[1] = 0;
    for (int32_t i = 0; i < 90; i++) {
        garageFrames(1, theirs, 1);
        moveTo(slot, things[slot].position + (things[slot].velocity * frameSeconds()));
    }
    CHECK(isAbout(things[slot].position, end, 0.15F));
}

TEST(aParkedOneMakesRoomForTheVehicleOfAFriend) {
    startHost();
    connect(0);
    const int32_t inTheWay = putParked(21.0F);
    const int32_t beside = putParked(25.0F);
    garageFrames(1, vehicleAt(20.0F, 1), 60);
    CHECK(garage.vehicle(firstOwnVehicle + 1));
    CHECK_EQUAL(flags[inTheWay], 0U);
    CHECK(flags[beside] != 0);
}

TEST(aGuestTellsAboutTheirVehicle) {
    startGuest();
    connect(1);
    const int32_t slot = putCar(3.0F);
    OwnVehicle own;
    garageFrames(2, {}, 3, true);
    garage.write(own);
    CHECK_EQUAL(own.model, 0U);
    playerRides = slot;
    playerSeat = seats::passenger; /* it is not theirs */
    garageFrames(2, {}, 3, true);
    CHECK_EQUAL(garage.idOf(Vehicle(handleOf(slot))), 0);
    playerSeat = seats::driver;
    garageFrames(2, {}, 3, true);
    garage.write(own);
    CHECK_EQUAL(own.model, carModel);
    CHECK_EQUAL(own.place[0], 300);
    CHECK_EQUAL(garage.idOf(Vehicle(handleOf(slot))), firstOwnVehicle + 1);
    playerRides = -1; /* it waits for them */
    garageFrames(2, {}, 3, true);
    garage.write(own);
    CHECK_EQUAL(own.model, carModel);
    moveTo(slot, fake::playerPosition + Vec3{.x = 400.0F});
    garageFrames(2, {}, 3, true);
    garage.write(own);
    CHECK_EQUAL(own.model, 0U);
}

TEST(aGuestTakesTheWheelAndTheHostStaysInside) {
    startHost();
    connect(0);
    const int32_t slot = putCar(3.0F);
    playerRides = slot;
    playerSeat = seats::driver;
    hostFrames(60);
    const Vehicle vehicle(handleOf(slot));
    CHECK(shepherd.idOf(vehicle) != 0);
    garage.hear(1, vehicleAt(3.0F, 4), fake::playerPosition);
    CHECK(!garage.adopt(1, vehicle)); /* the host is at the wheel */
    playerSeat = seats::passenger;
    garage.hear(1, vehicleAt(90.0F, 4), fake::playerPosition);
    CHECK(!garage.adopt(1, vehicle)); /* that is another one */
    garage.hear(1, vehicleAt(3.0F, 4), fake::playerPosition);
    CHECK(garage.adopt(1, vehicle));
    shepherd.giveAway(shepherd.idOf(vehicle));
    garageFrames(1, vehicleAt(3.0F, 4), 60);
    CHECK_EQUAL(removed, 0);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 0); /* no second one */
    CHECK(garage.vehicle(firstOwnVehicle + 1) == vehicle);
    CHECK_EQUAL(shepherd.idOf(vehicle), 0);
    garage.leave(1); /* they are gone, and the host is not thrown out */
    CHECK_EQUAL(removed, 0);
}

TEST(theHostTakesTheWheelOfAGuest) {
    startGuest();
    connect(1);
    const int32_t slot = putCar(3.0F);
    const Vehicle vehicle(handleOf(slot));
    playerRides = slot;
    playerSeat = seats::passenger;
    Street street = streetWith({}, {});
    guestFrames(&street, 10);
    const StreetLook looks[] = {lookOf(car, StreetLook::Vehicle)};
    const StreetMove moves[] = {moveOf(car, 3.0F)};
    street = streetWith(looks, moves);
    street.ride = {.vehicle = car, .seat = seats::driver, .unused = 0};
    for (int32_t i = 0; i < 30; i++) {
        test::frame();
        if (crowd.idOf(vehicle) == 0) {
            crowd.offer(vehicle);
        }
        crowd.update(&street, players(1));
    }
    CHECK_EQUAL(crowd.idOf(vehicle), car);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 0);
    crowd.leave();
    CHECK(flags[slot] != 0); /* the player is still in it */
}

TEST(thePlayerDrivesAwayWithTheVehicleOfAFriend) {
    startHost();
    connect(0);
    garageFrames(1, vehicleAt(5.0F, 1), 60);
    const Vehicle theirs = garage.vehicle(firstOwnVehicle + 1);
    playerRides = slotOf(&theirs.handle());
    playerSeat = seats::driver;
    garageFrames(1, vehicleAt(5.0F, 1), 3); /* they still say that they drive */
    CHECK_EQUAL(garage.taken(), 0);
    garageFrames(1, vehicleAt(5.0F, 1, false), 60);
    CHECK_EQUAL(garage.taken(), firstOwnVehicle + 1);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    CHECK_EQUAL(removed, 0);
    garageFrames(1, {}, 3); /* they have understood */
    CHECK_EQUAL(garage.taken(), 0);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
}

TEST(theDriverStaysWhenThePlayerGetsIn) {
    startHost();
    connect(0);
    passenger.forget();
    const int32_t slot = putCar(-3.0F);
    sit(putPerson(-3.0F, 0.0F, ofMenu), slot, seats::driver);
    const Vehicle vehicle(handleOf(slot));
    passengerFrames({}, 3, buttons::triangle); /* nobody is there: it is the game's */
    CHECK_EQUAL(test::frame(buttons::triangle) & buttons::triangle, 0U);
    CHECK_EQUAL(GetIn::count, 0);
    passengerFrames(vehicle, 3);
    CHECK(test::game.message.find("Alex") != std::string::npos);
    passengerFrames(vehicle, 3, buttons::triangle);
    CHECK_EQUAL(GetIn::count, 1);
    CHECK(GetIn::argument<Handle>(2) == vehicle.handle());
    CHECK_EQUAL(GetIn::args[5].i, seats::passenger);
}

/* From there, the game would send them through the door of the driver, and throw the friend out on the way. */
TEST(whoeverStandsAtTheDoorOfTheDriverSitsAtOnce) {
    startHost();
    connect(0);
    passenger.forget();
    IntoVehicle::use();
    const int32_t slot = putCar(3.0F); /* the player is to the left of it */
    sit(putPerson(3.0F, 0.0F, ofMenu), slot, seats::driver);
    const Vehicle vehicle(handleOf(slot));
    passengerFrames(vehicle, 3);
    passengerFrames(vehicle, 3, buttons::triangle);
    CHECK_EQUAL(GetIn::count, 0);
    CHECK_EQUAL(IntoVehicle::count, 1);
    CHECK_EQUAL(IntoVehicle::args[4].i, seats::passenger);
}

/* The game throws a passenger out when the vehicle jerks, and nobody wants that. */
TEST(aPassengerWhoIsThrownOutGetsBackIn) {
    startHost();
    connect(0);
    passenger.forget();
    IntoVehicle::use();
    const int32_t slot = putCar(-3.0F);
    sit(putPerson(-3.0F, 0.0F, ofMenu), slot, seats::driver);
    const Vehicle vehicle(handleOf(slot));
    things[slot].velocity = {.y = 25.0F};
    playerRides = slot;
    playerSeat = seats::passenger;
    passengerFrames(vehicle, 60);
    CHECK_EQUAL(IntoVehicle::count, 0);
    playerRides = -1;
    passengerFrames(vehicle, 1);
    CHECK_EQUAL(IntoVehicle::count, 1);
    CHECK_EQUAL(IntoVehicle::args[4].i, seats::passenger);
    playerRides = slot;
    passengerFrames(vehicle, 60);
    passengerFrames(vehicle, 2, buttons::triangle); /* now they want to */
    playerRides = -1;
    passengerFrames(vehicle, 60);
    CHECK_EQUAL(IntoVehicle::count, 1);
    playerRides = slot; /* and nobody is put back into one that stands, such as by the police */
    passengerFrames(vehicle, 60);
    things[slot].velocity = {};
    passengerFrames(vehicle, 120);
    playerRides = -1;
    passengerFrames(vehicle, 60);
    CHECK_EQUAL(IntoVehicle::count, 1);
}

TEST(aPassengerWhoIsThrownOutByACrashGetsBackIn) {
    startHost();
    connect(0);
    passenger.forget();
    IntoVehicle::use();
    const int32_t slot = putCar(-3.0F);
    sit(putPerson(-3.0F, 0.0F, ofMenu), slot, seats::driver);
    const Vehicle vehicle(handleOf(slot));
    things[slot].velocity = {.y = 25.0F};
    playerRides = slot;
    playerSeat = seats::passenger;
    passengerFrames(vehicle, 60);
    things[slot].velocity = {}; /* it hit something */
    passengerFrames(vehicle, 2);
    playerRides = -1;
    passengerFrames(vehicle, 1);
    CHECK_EQUAL(IntoVehicle::count, 1);
}

TEST(aPassengerDoesNotTakeTheWheelFromAFriend) {
    startHost();
    connect(0);
    passenger.forget();
    const int32_t slot = putCar(3.0F);
    sit(putPerson(3.0F, 0.0F, ofMenu), slot, seats::driver);
    const Vehicle vehicle(handleOf(slot));
    playerRides = slot;
    playerSeat = seats::passenger;
    IntoVehicle::use();
    passengerFrames(vehicle, 120);
    CHECK_EQUAL(IntoVehicle::count, 0);
    playerSeat = seats::driver;
    passengerFrames({}, 120); /* no friend drives it */
    CHECK_EQUAL(IntoVehicle::count, 0);
    passengerFrames(vehicle, 40);
    CHECK_EQUAL(IntoVehicle::count, 1);
    CHECK_EQUAL(IntoVehicle::args[4].i, seats::passenger);
}

TEST(nobodyGetsIntoAFullVehicleOrOneFarAway) {
    startHost();
    connect(0);
    passenger.forget();
    const int32_t slot = putCar(3.0F);
    for (int32_t seat = seats::driver; seat < 3; seat++) {
        sit(putPerson(3.0F, 0.0F, ofMenu), slot, seat);
    }
    passengerFrames(Vehicle(handleOf(slot)), 3);
    passengerFrames(Vehicle(handleOf(slot)), 3, buttons::triangle);
    CHECK_EQUAL(GetIn::count, 0);
    passengerFrames(Vehicle(handleOf(putCar(30.0F))), 3);
    passengerFrames(Vehicle(handleOf(putCar(30.0F))), 3, buttons::triangle);
    CHECK_EQUAL(GetIn::count, 0);
}

/* --- All of it, as in the game ---------------------------------------------------------------- */

namespace {

TimeOfDay clockHere = {.hour = 12, .minute = 0};

template <typename T> void deliver(const T &message, int32_t player) {
    LinkParcel &in = box().in[player];
    in.number++;
    in.size = sizeof message;
    std::memcpy(in.bytes, &message, sizeof message);
    in.seal = in.rightSeal();
}

PeerState alexAt(float x, uint32_t flags) {
    PeerState state = {};
    state.position[0] = fake::playerPosition.x + x;
    state.position[1] = fake::playerPosition.y;
    state.position[2] = fake::playerPosition.z;
    state.forward[1] = 1.0F;
    state.model = lucia;
    state.flags = PeerState::Alive | flags;
    state.opponent = PeerState::nobody;
    state.minutes = 12 * 60;
    std::strcpy(state.name, "Alex");
    return state;
}

/* Through the menu, with friends who are connected. */
void playOnline(const char *how, int32_t own) {
    test::start("link_host_address=192.168.1.20\nlink_host_code=ABCD-2345");
    startCityAgain();
    test::putRest(needs<Friend::needs, menu::natives::pedInMelee, menu::natives::pedMeleeTarget,
                        menu::natives::entityHurtByGroup, natives::timeSet>);
    test::put(addresses::clock, &clockHere);
    GetIn::use();
    test::openMenu();
    CHECK(test::choose("Co-op Menu"));
    CHECK(test::choose("Online"));
    CHECK(test::choose(how));
    box().answered = box().wishNumber;
    box().status = static_cast<uint32_t>(LinkStatus::Connected);
    box().own = static_cast<uint32_t>(own);
    box().players = 0b11;
    test::press(test::openAllCombo); /* the menu goes */
}

template <typename T> T said() {
    T message;
    CHECK(box().out.isWhole());
    CHECK_EQUAL(box().out.size, sizeof message);
    std::memcpy(&message, box().out.bytes, sizeof message);
    return message;
}

int32_t whoSitsIn(const Vehicle &vehicle, int32_t seat) {
    for (int32_t slot = 0; slot < mostPeopleHere; slot++) {
        if (flags[slot] != 0 && things[slot].riding == slotOf(&vehicle.handle()) && things[slot].seat == seat) {
            return slot;
        }
    }
    return -1;
}

} // namespace

TEST(theHostRidesWithAGuest) {
    playOnline("Be the host", 0);
    PlayerMessage message = {};
    message.player = alexAt(-3.0F, PeerState::Riding);
    message.vehicle = vehicleAt(0.0F, 1); /* from them on */
    constexpr uint16_t theirId = firstOwnVehicle + 1;
    message.ride = {.vehicle = theirId, .seat = seats::driver, .unused = 0};
    const auto framesOf = [&](int32_t count, uint32_t held = 0) {
        uint32_t hidden = 0;
        for (int32_t i = 0; i < count; i++) {
            deliver(message, 1);
            hidden = test::frame(held);
        }
        return hidden;
    };
    framesOf(200);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
    const Vehicle theirs = findOnly(EntityKind::Vehicle);
    const int32_t driving = whoSitsIn(theirs, seats::driver);
    CHECK(driving >= 0);
    CHECK_EQUAL(said<StreetMessage>().street.ride.vehicle, 0);

    CHECK_EQUAL(framesOf(3, buttons::triangle) & buttons::triangle, buttons::triangle); /* not for the game */
    CHECK_EQUAL(GetIn::count, 1);
    CHECK(GetIn::argument<Handle>(2) == theirs.handle());
    CHECK_EQUAL(GetIn::args[5].i, seats::passenger);
    playerRides = slotOf(&theirs.handle());
    playerSeat = seats::passenger;
    framesOf(60);
    CHECK_EQUAL(whoSitsIn(theirs, seats::driver), driving);
    const auto own = said<PlayerMessage>(); /* whoever drives makes the streets now */
    CHECK_EQUAL(own.ride.vehicle, theirId);
    CHECK_EQUAL(own.ride.seat, seats::passenger);
    CHECK_EQUAL(own.taken, 0);
    CHECK_EQUAL(framesOf(1, buttons::triangle) & buttons::triangle, 0U); /* and out again */
    CHECK_EQUAL(framesOf(2, buttons::padLeft) & buttons::padLeft, buttons::padLeft); /* it would throw the friend out */
    message.ride = {}; /* the friend got out: now the player may take the wheel */
    message.player = alexAt(5.0F, 0);
    message.vehicle.isDriven = 0;
    framesOf(3);
    CHECK_EQUAL(framesOf(2, buttons::padLeft) & buttons::padLeft, 0U);
}

TEST(aFriendFightsSomebodyOnTheStreet) {
    playOnline("Be the host", 0);
    using HurtByGroup = test::Recorded<menu::natives::entityHurtByGroup>;
    HurtByGroup::use();
    const int32_t victim = putPerson(1.0F);
    PlayerMessage message = {};
    message.player = alexAt(2.0F, 0);
    const auto framesOf = [&](int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            deliver(message, 1);
            test::frame();
        }
    };
    framesOf(100);
    CHECK_EQUAL(Attack::count, 0);
    CHECK_EQUAL(said<StreetMessage>().street.total, 1);
    message.player.foe = said<StreetMessage>().street.looks[0].id;
    message.player.flags |= PeerState::Fighting;
    framesOf(40);
    CHECK_EQUAL(Attack::count, 1);
    CHECK(Attack::argument<Handle>(2) == handleOf(victim));
    framesOf(60);
    CHECK_EQUAL(HurtByGroup::args[2].u, 0U);
    message.player.flags = PeerState::Alive;
    HurtByGroup::use();
    framesOf(1);
    CHECK(HurtByGroup::argument<Handle>(0) == handleOf(victim) || HurtByGroup::count > 1);
}

namespace {

/* The one that stands 30 metres ahead. */
Vehicle crowdCar() {
    for (int32_t slot = mostPeopleHere; slot < mostThings; slot++) {
        if (flags[slot] != 0 && isAbout(things[slot].position, fake::playerPosition + Vec3{.x = 30.0F}, 1.0F)) {
            return Vehicle(handleOf(slot));
        }
    }
    return {};
}

} // namespace

TEST(theHostSeesTheStreetsOfTheDriver) {
    playOnline("Be the host", 0);
    test::putRest(needs<menu::natives::pedDriveAround, menu::natives::pedWander>);
    const int32_t before = putCar(40.0F);
    sit(putPerson(40.0F), before, seats::driver);
    constexpr uint16_t theirId = firstOwnVehicle + 1;
    PlayerMessage alone = {};
    alone.player = alexAt(-3.0F, PeerState::Riding);
    alone.vehicle = vehicleAt(0.0F, 1);
    alone.ride = {.vehicle = theirId, .seat = seats::driver, .unused = 0};
    for (int32_t i = 0; i < 100; i++) {
        deliver(alone, 1);
        test::frame();
    }
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofStreet), 1);
    CHECK_EQUAL(said<StreetMessage>().street.total, 2); /* the host rides with nobody yet */
    playerRides = slotOf(&findOnly(EntityKind::Vehicle).handle());
    playerSeat = seats::passenger;

    constexpr uint16_t theirCar = idsOfEach + 1;
    constexpr uint16_t theirDriver = idsOfEach + 2;
    const StreetLook looks[] = {lookOf(theirCar, StreetLook::Vehicle), lookOf(theirDriver, StreetLook::Person)};
    StreetMove moves[] = {moveOf(theirCar, 30.0F), moveOf(theirDriver, 30.0F)};
    moves[1].vehicle = theirCar;
    moves[1].seat = seats::driver;
    StreetMessage leading = {};
    leading.player = alone.player;
    leading.vehicle = alone.vehicle;
    leading.street = streetWith(looks, moves);
    leading.street.ride = alone.ride;
    for (int32_t i = 0; i < 200; i++) {
        deliver(leading, 1);
        test::frame();
    }
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofStreet), 0);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 2); /* that of the guest, and the one on their streets */

    /* The host gets out, and nothing changes. */
    const Vehicle there = crowdCar();
    playerRides = -1;
    for (int32_t i = 0; i < 200; i++) {
        deliver(leading, 1);
        test::frame();
    }
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 2);
    CHECK(there && crowdCar() == there);
    CHECK_EQUAL(said<PlayerMessage>().player.leader, 1);

    /* The guest drives far away. Whoever was there stays, and the host tells about them. */
    alone.player = leading.player = alexAt(-150.0F, PeerState::Riding);
    for (int32_t i = 0; i < 100; i++) {
        deliver(alone, 1);
        test::frame();
    }
    CHECK_EQUAL(said<StreetMessage>().player.leader, 0);
    CHECK(crowdCar() == there);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1); /* that of the guest is too far away to be seen */
    CHECK_EQUAL(said<StreetMessage>().street.total, 2);
}

namespace {

/* All within 12 metres of the player is the same shop. */
void openShop() {
    test::put(
        menu::natives::interiorAt, +[](NativeContext *context) {
            Vec3 asked;
            std::memcpy(&asked, context->args, sizeof asked);
            context->result[0].i = asked.distance(fake::playerPosition) < 12.0F ? 7 : 0;
        });
}

} // namespace

/* They may be in the middle of a robbery there. */
TEST(theHostHasThePeopleOfAGuestWhoWasInTheShopFirst) {
    playOnline("Be the host", 0);
    test::putRest(needs<menu::natives::pedDriveAround, menu::natives::pedWander>);
    putPerson(6.0F);
    PlayerMessage alone = {};
    alone.player = alexAt(-3.0F, 0);
    for (int32_t i = 0; i < 60; i++) {
        deliver(alone, 1);
        test::frame();
    }
    CHECK_EQUAL(said<StreetMessage>().player.leader, 0);
    CHECK_EQUAL(said<StreetMessage>().player.visit(), 0U);

    openShop();
    alone.player.flags |= 60U << PeerState::visitShift;
    const StreetLook looks[] = {lookOf(idsOfEach + 1, StreetLook::Person), lookOf(idsOfEach + 2, StreetLook::Person)};
    StreetMove moves[] = {moveOf(idsOfEach + 1, 7.0F), moveOf(idsOfEach + 2, -7.0F)};
    moves[1].flags = StreetMove::Dead;
    StreetMessage leading = {};
    leading.player = alone.player;
    leading.street = streetWith(looks, moves);
    for (int32_t i = 0; i < 20; i++) {
        deliver(alone, 1);
        test::frame();
    }
    for (int32_t i = 0; i < 300; i++) {
        deliver(leading, 1);
        test::frame();
    }
    CHECK_EQUAL(said<PlayerMessage>().player.leader, 1);
    CHECK(said<PlayerMessage>().player.visit() > 0);
    CHECK_EQUAL(countOf(EntityKind::Person, ofStreet), 1); /* the own clerk plays the one of the guest */
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 2);   /* the guest, and the dead one of their shop */
}

TEST(theHostKeepsTheOwnPeopleWhenAGuestComesIn) {
    playOnline("Be the host", 0);
    openShop();
    const int32_t clerk = putPerson(6.0F);
    PlayerMessage alone = {};
    alone.player = alexAt(-3.0F, 0);
    for (int32_t i = 0; i < 300; i++) {
        alone.player.flags = PeerState::Alive | (i > 200 ? 1U << PeerState::visitShift : 0U);
        deliver(alone, 1);
        test::frame();
    }
    CHECK_EQUAL(said<StreetMessage>().player.leader, 0);
    CHECK(flags[clerk] != 0);
}

TEST(aGuestHasThePeopleOfTheHostInAShop) {
    playOnline("Join the host", 1);
    test::putRest(needs<menu::natives::pedDriveAround, menu::natives::pedWander>);
    openShop();
    const int32_t clerk = putPerson(6.0F);
    const StreetLook looks[] = {lookOf(1, StreetLook::Person)};
    const StreetMove moves[] = {moveOf(1, 7.0F)};
    StreetMessage message = {};
    message.player = alexAt(-20.0F, 0); /* outside */
    message.street = streetWith(looks, moves);
    for (int32_t i = 0; i < 300; i++) {
        deliver(message, 0);
        test::frame();
    }
    CHECK(flags[clerk] != 0);
    CHECK_EQUAL(countOf(EntityKind::Person, ofStreet), 1);
    message.player = alexAt(-5.0F, 0);
    for (int32_t i = 0; i < 300; i++) {
        deliver(message, 0);
        test::frame();
    }
    CHECK_EQUAL(countOf(EntityKind::Person, ofStreet), 1); /* the own clerk plays the one of the host */
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1);   /* the host */
}

namespace {

constexpr int32_t longVisit = 900; /* frames */

/* The player is in a shop together with whoever makes the streets, who has somebody 7 metres away. */
Street togetherInAShop() {
    startGuest();
    crowd.shareRooms(Crowd::Rooms::Theirs); /* so that nothing is left of the test before */
    openShop();
    const StreetLook looks[] = {lookOf(1, StreetLook::Person)};
    const StreetMove moves[] = {moveOf(1, 7.0F)};
    guestFrames(nullptr, 1);
    crowd.shareRooms(Crowd::Rooms::Together);
    return streetWith(looks, moves);
}

int32_t putStranger(float x) {
    const int32_t slot = putPerson(x);
    const void *const other = archetypes[1]; /* any other model */
    set(slot, archetypeField, other);
    return slot;
}

} // namespace

TEST(theOwnClerkPlaysTheOneOfTheFriend) {
    const Street street = togetherInAShop();
    const int32_t clerk = putPerson(9.0F);
    guestFrames(&street, longVisit);
    CHECK(flags[clerk] != 0);
    CHECK(crowd.person(1).object() == reinterpret_cast<uintptr_t>(objects[clerk]));
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    crowd.shareRooms(Crowd::Rooms::Own);
    guestFrames(&street, 5);
    CHECK(flags[clerk] != 0); /* the friend went out, and the clerk stays */
    CHECK(!crowd.person(1));
}

TEST(whoeverHasTheSamePlacePlaysThemWithAnotherFace) {
    const Street street = togetherInAShop();
    const int32_t clerk = putStranger(7.5F);
    ModelLoaded::result = 0;
    guestFrames(&street, longVisit);
    CHECK(flags[clerk] != 0);
    CHECK(crowd.person(1).object() == reinterpret_cast<uintptr_t>(objects[clerk]));
}

TEST(theOwnPeopleGoOnlyWhenTheOthersAreThere) {
    const Street street = togetherInAShop();
    const int32_t clerk = putStranger(10.0F);
    guestFrames(&street, 120);
    CHECK(flags[clerk] != 0);
    guestFrames(&street, longVisit);
    CHECK_EQUAL(flags[clerk], 0U);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1);
}

TEST(theOwnPeopleStayWhenTheOthersDoNotLoad) {
    const Street street = togetherInAShop();
    const int32_t clerk = putStranger(10.0F);
    ModelLoaded::result = 0;
    guestFrames(&street, 2 * longVisit);
    CHECK(flags[clerk] != 0);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
}

TEST(whoeverDidNotLoadIsTriedAgainAtTheNextVisit) {
    const Street street = togetherInAShop();
    ModelLoaded::result = 0;
    guestFrames(&street, longVisit);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 0);
    ModelLoaded::result = 1;
    crowd.shareRooms(Crowd::Rooms::Own);
    guestFrames(&street, 5);
    crowd.shareRooms(Crowd::Rooms::Together);
    guestFrames(&street, longVisit);
    CHECK_EQUAL(countOf(EntityKind::Person, ofMenu), 1);
}

TEST(theOwnPeopleStayWhenTheFriendHasNobodyInside) {
    togetherInAShop();
    const int32_t clerk = putStranger(10.0F);
    const StreetLook looks[] = {lookOf(1, StreetLook::Person)};
    const StreetMove moves[] = {moveOf(1, -14.0F)}; /* on the street */
    const Street street = streetWith(looks, moves);
    guestFrames(&street, longVisit);
    CHECK(flags[clerk] != 0);
}

TEST(theOwnPeopleStayWhenTheOthersVanish) {
    const Street street = togetherInAShop();
    const int32_t clerk = putStranger(10.0F);
    int32_t made = 0;
    for (int32_t i = 0; i < longVisit; i++) {
        guestFrames(&street, 1);
        for (int32_t slot = 0; slot < mostPeopleHere; slot++) { /* the game takes them away at once */
            if (flags[slot] != 0 && slot != clerk &&
                crowd.person(1).object() == reinterpret_cast<uintptr_t>(objects[slot])) {
                flags[slot] = 0;
                made++;
            }
        }
    }
    CHECK_EQUAL(made, 2); /* and not again and again */
    CHECK(flags[clerk] != 0);
}

TEST(theStreetsStayThoseOfTheHostInAMission) {
    playOnline("Join the host", 1);
    StreetMessage message = {};
    message.player = alexAt(-3.0F, PeerState::OnMission);
    message.street = usualStreet();
    playerRides = putCar(0.0F, 0.0F, ofMenu);
    playerSeat = seats::driver;
    const auto framesOf = [&](int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            deliver(message, 0);
            test::frame();
        }
    };
    framesOf(150);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 2);
    message.player = alexAt(-3.0F, 0);
    framesOf(150);
    const int32_t mine = putCar(25.0F); /* the game puts them there again, and nobody takes them away */
    sit(putPerson(25.0F), mine, seats::driver);
    framesOf(150);
    CHECK(flags[mine] != 0);
}

TEST(aDriverMakesTheStreetsOfTheHostWhoRidesAlong) {
    playOnline("Join the host", 1);
    constexpr uint16_t ownId = firstOwnVehicle + 1;
    StreetMessage alone = {};
    alone.player = alexAt(2.0F, 0);
    alone.street = streetWith({}, {});
    playerRides = putCar(0.0F, 0.0F, ofMenu);
    playerSeat = seats::driver;
    for (int32_t i = 0; i < 150; i++) {
        deliver(alone, 0);
        test::frame();
    }
    CHECK_EQUAL(said<PlayerMessage>().ride.vehicle, ownId); /* nobody has to know about the streets here */
    const int32_t mine = putCar(25.0F);
    sit(putPerson(25.0F), mine, seats::driver);
    PlayerMessage riding = {};
    riding.player = alexAt(0.0F, PeerState::Riding);
    riding.ride = {.vehicle = ownId, .seat = seats::passenger, .unused = 0};
    for (int32_t i = 0; i < 150; i++) {
        deliver(riding, 0);
        test::frame();
    }
    CHECK(flags[mine] != 0);
    const auto own = said<StreetMessage>();
    CHECK_EQUAL(own.vehicle.model, carModel);
    CHECK_EQUAL(own.street.ride.vehicle, ownId);
    CHECK_EQUAL(own.street.total, 2); /* not the own one, which is told beside them */
    CHECK(own.street.moveCount == 2 && own.street.moves[0].id / idsOfEach == 1);

    /* Both get out. The streets stay, as the host says so. */
    playerRides = -1;
    alone.player.leader = 1;
    riding.player = alexAt(2.0F, 0);
    riding.player.leader = 1;
    riding.ride = {};
    for (int32_t i = 0; i < 300; i++) {
        deliver(riding, 0);
        test::frame();
    }
    CHECK(flags[mine] != 0);
    CHECK(said<StreetMessage>().street.total >= 2);
    alone.player.leader = 0; /* until the host has other ones */
    for (int32_t i = 0; i < 300; i++) {
        deliver(alone, 0);
        test::frame();
    }
    CHECK(flags[mine] == 0);
    CHECK_EQUAL(said<PlayerMessage>().ride.vehicle, 0);
}

TEST(theHostTakesACarFromTheStreetsOfAGuest) {
    playOnline("Be the host", 0);
    test::putRest(needs<menu::natives::pedDriveAround, menu::natives::pedWander>);
    constexpr uint16_t theirId = firstOwnVehicle + 1;
    constexpr uint16_t theirCar = idsOfEach + 1;
    PlayerMessage alone = {};
    alone.player = alexAt(-3.0F, PeerState::Riding);
    alone.vehicle = vehicleAt(0.0F, 1);
    alone.ride = {.vehicle = theirId, .seat = seats::driver, .unused = 0};
    for (int32_t i = 0; i < 100; i++) {
        deliver(alone, 1);
        test::frame();
    }
    playerRides = slotOf(&findOnly(EntityKind::Vehicle).handle());
    playerSeat = seats::passenger;
    const StreetLook looks[] = {lookOf(theirCar, StreetLook::Vehicle)};
    const StreetMove moves[] = {moveOf(theirCar, 30.0F)};
    StreetMessage leading = {};
    leading.player = alone.player;
    leading.vehicle = alone.vehicle;
    leading.street = streetWith(looks, moves);
    leading.street.ride = alone.ride;
    const auto framesOf = [&](int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            deliver(leading, 1);
            test::frame();
        }
    };
    framesOf(200);
    const Vehicle wanted = crowdCar();
    CHECK(wanted);
    playerRides = -1;
    framesOf(60);
    playerRides = slotOf(&wanted.handle());
    playerSeat = seats::driver;
    framesOf(60);
    const auto own = said<StreetMessage>(); /* the host has the streets again, with the car */
    CHECK_EQUAL(own.player.leader, 0);
    CHECK(own.street.ride.vehicle != 0 && own.street.ride.vehicle < idsOfEach);
    CHECK_EQUAL(own.street.ride.seat, seats::driver);
    CHECK(flags[slotOf(&wanted.handle())] != 0);
}

TEST(aGuestRidesWithTheHost) {
    playOnline("Join the host", 1);
    StreetMessage message = {};
    message.player = alexAt(-3.0F, PeerState::Riding);
    const StreetLook looks[] = {lookOf(car, StreetLook::Vehicle)};
    const StreetMove moves[] = {moveOf(car, -3.0F)};
    message.street = streetWith(looks, moves);
    message.street.ride = {.vehicle = car, .seat = seats::driver, .unused = 0};
    const auto framesOf = [&](int32_t count, uint32_t held = 0) {
        for (int32_t i = 0; i < count; i++) {
            deliver(message, 0);
            test::frame(held);
        }
    };
    framesOf(200);
    const Vehicle theirs = findOnly(EntityKind::Vehicle);
    const int32_t driving = whoSitsIn(theirs, seats::driver);
    CHECK(driving >= 0);
    framesOf(3, buttons::triangle);
    CHECK_EQUAL(GetIn::count, 1);
    playerRides = slotOf(&theirs.handle());
    playerSeat = seats::passenger;
    framesOf(60);
    CHECK_EQUAL(whoSitsIn(theirs, seats::driver), driving);
    PlayerMessage own = said<PlayerMessage>();
    CHECK_EQUAL(own.ride.vehicle, car);
    CHECK_EQUAL(own.ride.seat, seats::passenger);
    CHECK_EQUAL(own.vehicle.model, 0U); /* it is that of the host */

    /* The host gets out, and the guest drives on. */
    flags[driving] = 0;
    std::memset(riders[slotOf(&theirs.handle()) - mostPeopleHere], 0xff, sizeof riders[0]);
    message.player = alexAt(4.0F, 0);
    message.street.ride = {};
    playerSeat = seats::driver;
    framesOf(20);
    own = said<PlayerMessage>();
    CHECK_EQUAL(own.taken, car);
    CHECK_EQUAL(own.vehicle.model, carModel);
    CHECK_EQUAL(own.ride.vehicle, firstOwnVehicle + 1);
    CHECK_EQUAL(own.ride.seat, seats::driver);
    CHECK_EQUAL(countOf(EntityKind::Vehicle, ofMenu), 1);
}
