#include "check.hpp"
#include "fake_entities.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "coop/companion.hpp"
#include "coop/coop.hpp"
#include "coop/disguise.hpp"
#include "coop/friend.hpp"
#include "coop/robbery.hpp"
#include "coop/street.hpp"
#include "core/external_pad.hpp"
#include "core/host.hpp"
#include "core/link_box.hpp"
#include "core/outfit_abi.hpp"
#include "core/person_look.hpp"
#include "core/spawn_abi.hpp"
#include "ol/ol.hpp"
#include "self/self.hpp"
#include "weapon/ammo_abi.hpp"
#include "weapon/weapon.hpp"

#include <cstring>
#include <string>
#include <utility>

using namespace ol;

namespace {

using GoTo = test::Recorded<menu::natives::pedGoTo>;
using StandStill = test::Recorded<menu::natives::pedStandStill>;
using Jump = test::Recorded<menu::natives::pedJump>;
using IgnoreEvents = test::Recorded<menu::natives::pedIgnoreEvents>;
using WantPace = test::Recorded<menu::natives::pedWantPace>;
using Cutscene = test::Recorded<menu::natives::cutscenePlaying>;
using InMelee = test::Recorded<menu::natives::pedInMelee>;
using Ragdoll = test::Recorded<menu::natives::pedRagdoll>;
using OnlyHurtByPlayer = test::Recorded<menu::natives::entityOnlyHurtByPlayer>;
using HurtByGroup = test::Recorded<menu::natives::entityHurtByGroup>;
using MaxHealth = test::Recorded<natives::pedMaxHealth>;
using Attack = test::Recorded<natives::pedAttack>;
using StopTasks = test::Recorded<natives::pedStopTasks>;
using SetTime = test::Recorded<natives::timeSet>;
using SetPosition = test::Recorded<natives::entityMove>;
using Wear = test::Recorded<natives::pedWear>;
using ScreenPosition = test::Recorded<menu::natives::screenPosition>;
using WalkTo = test::Recorded<natives::pedWalkTo>;
using ModelRequest = test::Recorded<natives::modelRequest>;
using ModelLoaded = test::Recorded<natives::modelLoaded>;
using OutfitLoaded = test::Recorded<natives::outfitLoaded>;
using Entities = test::FakeEntities<4>;

constexpr int32_t mine = 0;
constexpr int32_t theirs = 7;
constexpr int32_t partnerSlot = 1;
constexpr uint32_t outInWorld = 0x4;

constexpr uint64_t ike = hashOf("cs_boobie_ike");
constexpr uint32_t accomplice = textKeyOf("accomplice");

constexpr size_t originField = 0x90;
constexpr size_t archetypeField = 0x20;
constexpr size_t modelField = 0x60;
constexpr uint32_t modelPlaces[] = {0x77, 0x78, 0x79};
constexpr int32_t modelCount = 3;
constexpr int32_t slots = 4; /* for people: the first one stays empty */

/* The game's hash table of models, with only those that the tests need. */
struct ModelTable {
    uint32_t unknown1 = 0;
    uint32_t buckets = 1; /* the table starts here */
    uint32_t unknown2 = 0;
    uint32_t count = modelCount;
    const uint64_t *models = nullptr;
    uint64_t unknown3 = 0;
    const uint32_t *places = modelPlaces;
    uint8_t unknown4[0x38] = {};
};

ModelTable modelTable;
uint64_t models[modelCount];
uint64_t &wantedModel = models[0];
Vec3 camera;
Handle partner;
Handle meleeTarget;
TimeOfDay clockHere;
int32_t healths[4]; /* of the player, and of the others by their slot */
int32_t revived;
Vec3 places[slots];
Vec3 &place = places[partnerSlot]; /* of the other one */
bool isThere[slots];
uint32_t outside;
int32_t created;
uint32_t wornVariant; /* of the last one */
int32_t removed;
alignas(8) uint8_t archetypes[slots][0x80]; /* of the player, and of the others by their slot */

void giveModel(int32_t index, uint64_t model) {
    std::memcpy(archetypes[index] + modelField, &model, sizeof model);
}

uint64_t modelOf(int32_t slot) {
    uint64_t model = 0;
    std::memcpy(&model, archetypes[slot] + modelField, sizeof model);
    return model;
}

void tellPartner(NativeContext *context) {
    std::memcpy(context->result, &partner, sizeof partner);
}

void tellMeleeTarget(NativeContext *context) {
    std::memcpy(context->result, &meleeTarget, sizeof meleeTarget);
}

int32_t &healthOf(const NativeContext *context) {
    for (int32_t slot = partnerSlot; slot < count(healths); slot++) {
        const Handle handle = Entities::handle(slot);
        if (std::memcmp(context->args, &handle, sizeof handle) == 0) {
            return healths[slot];
        }
    }
    return healths[0];
}

void tellHealth(NativeContext *context) {
    context->result[0].u = static_cast<uint64_t>(healthOf(context));
}

void setHealth(NativeContext *context) {
    healthOf(context) = static_cast<int32_t>(context->args[2].u);
}

void resurrect(NativeContext *context) {
    healthOf(context) = 1;
    revived++;
}

void tellPosition(NativeContext *context) {
    const Vec3 *position = &place;
    if (std::memcmp(context->args, &fake::player, sizeof fake::player) == 0) {
        position = &fake::playerPosition;
    }
    for (int32_t slot = partnerSlot; slot < slots; slot++) {
        const Handle handle = Entities::handle(slot);
        if (std::memcmp(context->args, &handle, sizeof handle) == 0) {
            position = &places[slot];
        }
    }
    std::memcpy(context->result, position, sizeof *position);
}

/* There is one besides the normal one, and the game answers with that for all others. The id is as in the game. */
detail::GameOutfit findOutfit(uint64_t /*wanted*/, uint32_t variant) {
    constexpr uint64_t normal = 0xabcd00000001;
    return variant == accomplice ? detail::GameOutfit{.id = variant, .variant = variant}
                                 : detail::GameOutfit{.id = normal, .variant = 0};
}

void loadOutfit(const detail::GameOutfit * /*clothes*/, int32_t, void *, detail::OutfitLoadOptions) {}

void releaseOutfit(const detail::GameOutfit * /*clothes*/) {}

uintptr_t createPerson(const detail::PersonOptions *request) {
    created++;
    wornVariant = request->outfit[2];
    int32_t slot = partnerSlot;
    while (isThere[slot]) {
        slot++;
    }
    CHECK(slot < slots);
    isThere[slot] = true;
    for (int32_t i = 0; i < modelCount; i++) {
        if (modelPlaces[i] == request->model) {
            giveModel(slot, models[i]);
        }
    }
    if (slot != partnerSlot) {
        std::memcpy(&places[slot], request->position, sizeof places[slot]);
    }
    return Entities::object(slot);
}

void addPerson(uintptr_t, uint32_t, bool, uintptr_t, int32_t, int32_t, bool, bool, bool) {}

void removeEntity(uintptr_t object) {
    removed++;
    for (int32_t slot = partnerSlot; slot < slots; slot++) {
        if (object == Entities::object(slot)) {
            CHECK(isThere[slot]);
            isThere[slot] = false;
            return;
        }
    }
    CHECK(false);
}

/* All that the online page wants, for tests that do not look at it. */
void putOnlineNeeds() {
    test::putRest(needs<Friend::needs, menu::natives::pedInMelee, menu::natives::pedMeleeTarget,
                        menu::natives::entityHurtByGroup, natives::timeSet>);
    test::put(addresses::clock, &clockHere);
}

/* Jason is played, and the story has nobody beside him. */
void start() {
    test::start();
    putOnlineNeeds();
    GoTo::use();
    ScreenPosition::use();
    StandStill::use();
    Jump::use();
    IgnoreEvents::use();
    WantPace::use();
    Cutscene::use();
    InMelee::use();
    Ragdoll::use();
    OnlyHurtByPlayer::use();
    HurtByGroup::use();
    MaxHealth::use();
    Attack::use();
    StopTasks::use();
    SetTime::use();
    SetPosition::use();
    WalkTo::use();
    ModelRequest::use();
    ModelLoaded::use();
    OutfitLoaded::use();
    MaxHealth::result = 200;
    for (int32_t &health : healths) {
        health = 200;
    }
    revived = 0;
    meleeTarget = {};
    clockHere = {.hour = 12, .minute = 0};
    test::put(natives::entityHealth, tellHealth);
    test::put(natives::entitySetHealth, setHealth);
    test::put(natives::pedResurrect, resurrect);
    test::put(menu::natives::pedMeleeTarget, tellMeleeTarget);
    ModelLoaded::result = 1;
    OutfitLoaded::result = 1;

    Entities::use(EntityKind::Person);
    const void *const own = archetypes[0];
    for (int32_t slot = partnerSlot; slot < slots; slot++) {
        const void *const archetype = archetypes[slot];
        Entities::set(slot, fake::kindField, EntityKind::Person);
        Entities::set(slot, archetypeField, archetype);
        Entities::set(slot, originField, outInWorld);
        isThere[slot] = false;
    }
    std::memcpy(fake::playerObject + archetypeField, &own, sizeof own);
    std::memcpy(fake::playerObject + originField, &outInWorld, sizeof outInWorld);
    giveModel(0, jason);
    giveModel(1, lucia);
    test::put(values::entityArchetype, archetypeField);
    test::put(values::archetypeModel, modelField);
    test::put(values::entityOrigin, originField);

    wantedModel = lucia;
    models[1] = jason;
    models[2] = ike;
    modelTable.models = models;
    test::put(addresses::modelTable, &modelTable.buckets);
    test::put(addresses::outside, &outside);
    test::put(addresses::outfitFind, findOutfit);
    test::put(addresses::outfitLoad, loadOutfit);
    test::put(addresses::outfitRelease, releaseOutfit);
    test::put(addresses::personCreate, createPerson);
    test::put(addresses::personAdd, addPerson);
    test::put(addresses::entityDelete, removeEntity);

    camera = {.x = 0.0F, .y = 1.0F}; /* it looks to the north */
    test::put(addresses::cameraForward, &camera);
    place = fake::playerPosition + Vec3{.x = 2.0F};
    test::put(natives::entityPosition, tellPosition);
    partner = {};
    test::put(menu::natives::pedPartner, tellPartner);
    created = 0;
    removed = 0;
}

void readPads(const GamePad &second) {
    GamePad first = {.leftX = 128, .leftY = 128, .rightX = 128, .rightY = 128, .isConnected = true};
    ol_core_external_pad(&first, mine);
    GamePad other = second;
    ol_core_external_pad(&other, theirs);
}

GamePad push(uint8_t x, uint8_t y, uint32_t held = 0) {
    return {.buttons = held, .leftX = x, .leftY = y, .rightX = 128, .rightY = 128, .isConnected = true};
}

constexpr uint8_t middle = 128;

void framesWith(const GamePad &second, int32_t count = 1) {
    for (int32_t i = 0; i < count; i++) {
        readPads(second);
        test::frame();
    }
}

void switchOn() {
    test::openMenu();
    CHECK(test::choose("Co-op Menu"));
    CHECK(test::choose("Second player"));
}

/* With the partner of the story, who needs no loading. */
void startWithPartner() {
    start();
    partner = Entities::handle(partnerSlot);
    switchOn();
    framesWith(push(middle, middle), 3);
}

Vec3 wayOf() {
    return GoTo::argument<Vec3>(2) - place;
}

bool isAbout(float a, float b) {
    return a - b < 0.05F && b - a < 0.05F;
}

} // namespace

TEST(theOtherProtagonistIsTheOneNotPlayed) {
    CHECK_EQUAL(otherProtagonist(jason), lucia);
    CHECK_EQUAL(otherProtagonist(lucia), jason);
}

TEST(theStickPointsAsSeenFromTheCamera) {
    const Vec3 north = {.x = 0.0F, .y = 1.0F, .z = -0.5F};
    const Vec3 east = {.x = 2.0F, .y = 0.0F};
    CHECK_EQUAL(stickInWorld({}, north).length(), 0.0F);
    CHECK_EQUAL(stickInWorld({.x = 10, .y = -10}, north).length(), 0.0F); /* a worn stick */
    CHECK(isAbout(stickInWorld({.x = 0, .y = -127}, north).y, 1.0F));
    CHECK(isAbout(stickInWorld({.x = 127, .y = 0}, north).x, 1.0F));
    CHECK(isAbout(stickInWorld({.x = 0, .y = -127}, east).x, 1.0F));
    CHECK(isAbout(stickInWorld({.x = 127, .y = 0}, east).y, -1.0F));
    CHECK(isAbout(stickInWorld({.x = -128, .y = -128}, north).length(), 1.0F));
}

TEST(makesTheOtherProtagonist) {
    start();
    switchOn();
    test::frames(8);
    CHECK_EQUAL(ModelRequest::args[0].u, lucia);
    CHECK_EQUAL(created, 1);
    CHECK(companion.person() == Entities::entity(partnerSlot));
    CHECK(!companion.isOfStory());
    test::frames(100);
    CHECK_EQUAL(created, 1);
    CHECK_EQUAL(removed, 0);

    CHECK(test::choose("Second player")); /* off again */
    CHECK_EQUAL(removed, 1);
    CHECK(!companion.person().handle());
    test::frames(100);
    CHECK_EQUAL(created, 1);
}

TEST(theOneMadeGoesWhenThePlayerBecomesThem) {
    start();
    switchOn();
    test::frames(8);
    CHECK_EQUAL(created, 1);
    giveModel(0, lucia);
    wantedModel = jason;
    test::frames(40);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(ModelRequest::args[0].u, jason);
}

TEST(theOneMadeComesAlong) {
    start();
    switchOn();
    test::frames(8);
    CHECK_EQUAL(SetPosition::count, 0);
    place.x += 100.0F;
    test::frame();
    CHECK_EQUAL(SetPosition::count, 1);
    CHECK(SetPosition::argument<Handle>(0) == Entities::handle(partnerSlot));
}

TEST(makesOneWhenThePartnerOfTheStoryIsFarAway) {
    startWithPartner();
    place.x += 100.0F;
    test::frames(40);
    CHECK(companion.isOfStory()); /* they only walked off */
    CHECK_EQUAL(SetPosition::count, 0);
    place.x += 100.0F;
    test::frames(40);
    CHECK_EQUAL(removed, 0);
    CHECK_EQUAL(created, 1);
}

TEST(givesUpWhenTheyDoNotLoad) {
    start();
    ModelLoaded::result = 0;
    switchOn();
    test::frames(1200);
    CHECK_EQUAL(created, 0);
    CHECK_EQUAL(ModelRequest::count, 3);
    CHECK(padSharing() == PadSharing::Off);
}

TEST(takesThePartnerOfTheStoryAndGivesThemBack) {
    startWithPartner();
    CHECK(companion.isOfStory());
    CHECK(companion.person() == Entities::entity(partnerSlot));
    CHECK_EQUAL(created, 0);
    CHECK_EQUAL(IgnoreEvents::args[2].i, 1);
    CHECK_EQUAL(StandStill::count, 0); /* the story goes on with them */

    CHECK(test::choose("Second player"));
    CHECK_EQUAL(IgnoreEvents::args[2].i, 0);
    CHECK_EQUAL(removed, 0);
}

TEST(theSecondControllerWalksThem) {
    startWithPartner();
    CHECK_EQUAL(GoTo::count, 0);
    framesWith(push(middle, 0));
    CHECK_EQUAL(GoTo::count, 1);
    CHECK(GoTo::argument<Handle>(0) == Entities::handle(partnerSlot));
    CHECK(isAbout(wayOf().y, 5.0F));
    CHECK(isAbout(wayOf().x, 0.0F));
    CHECK_EQUAL(GoTo::args[4].f, 2.0F);

    framesWith(push(middle, 0), 5); /* no new place yet, but always the pace */
    CHECK_EQUAL(GoTo::count, 1);
    CHECK_EQUAL(WantPace::count, 6);
    framesWith(push(middle, 0), 10);
    CHECK_EQUAL(GoTo::count, 2);

    framesWith(push(255, middle)); /* a corner does not wait */
    CHECK_EQUAL(GoTo::count, 3);
    CHECK(isAbout(wayOf().x, 5.0F));

    framesWith(push(255, middle, buttons::cross), 4);
    CHECK_EQUAL(GoTo::args[4].f, 3.0F);

    framesWith(push(middle, middle), 5);
    CHECK_EQUAL(StandStill::count, 1);
}

TEST(theyJumpAndThenWalkOn) {
    startWithPartner();
    framesWith(push(middle, 0));
    CHECK_EQUAL(GoTo::count, 1);
    framesWith(push(middle, 0, buttons::square), 10);
    CHECK_EQUAL(Jump::count, 1);
    CHECK_EQUAL(GoTo::count, 1);
    framesWith(push(middle, 0), 20);
    CHECK_EQUAL(GoTo::count, 2);
}

TEST(theOtherWayOfWalking) {
    startWithPartner();
    CHECK(test::select("Walking"));
    test::press(buttons::padRight);
    framesWith(push(middle, 0));
    CHECK_EQUAL(GoTo::count, 0);
    CHECK_EQUAL(WalkTo::count, 1);
}

TEST(nobodyMovesInACutscene) {
    startWithPartner();
    Cutscene::result = 1;
    framesWith(push(middle, 0), 10);
    CHECK_EQUAL(GoTo::count, 0);
    Cutscene::result = 0;
    framesWith(push(middle, 0));
    CHECK_EQUAL(GoTo::count, 1);
}

TEST(theDeadDoNotWalk) {
    startWithPartner();
    healths[partnerSlot] = 0;
    framesWith(push(middle, 0), 3);
    CHECK_EQUAL(GoTo::count, 0);
}

/* --- Several consoles ------------------------------------------------------------------------ */

namespace {

LinkBox &box() {
    return host()->shared->link;
}

/* What the loader does: this console is the host, and there are as many friends. */
void answer(LinkStatus status, int32_t friends = 0) {
    box().answered = box().wishNumber;
    box().status = static_cast<uint32_t>(status);
    box().own = 0;
    box().players = (2U << static_cast<uint32_t>(friends)) - 1U;
    std::strcpy(box().code, "ABCD2345");
}

template <typename T> void deliver(const T &message, int32_t player) {
    LinkParcel &in = box().in[player];
    in.number++;
    in.size = sizeof message;
    std::memcpy(in.bytes, &message, sizeof message);
    in.seal = in.rightSeal();
}

void arrive(const PeerState &state, int32_t player = 1) {
    if (player == 0) {
        StreetMessage message = {};
        message.player = state;
        deliver(message, player);
        return;
    }
    PlayerMessage message = {};
    message.player = state;
    deliver(message, player);
}

PeerState friendAt(const Vec3 &position, const Vec3 &velocity = {}, const char *name = "Alex") {
    PeerState state = {
        .position = {position.x, position.y, position.z},
        .velocity = {velocity.x, velocity.y, velocity.z},
        .forward = {0.0F, 1.0F},
        .model = lucia,
        .outfit = 0,
        .flags = PeerState::Alive,
        .jumps = 0,
        .name = {},
        .opponent = PeerState::nobody,
        .stars = 0,
        .minutes = 12 * 60,
        .harm = {},
        .given = {},
        .weapon = 0,
        .waypoint = 0,
        .act = {},
        .shots = 0,
        .aim = {},
        .foe = 0,
        .leader = 0,
        .scaredId = 0,
        .scared = 0,
    };
    std::strcpy(state.name, name);
    return state;
}

void framesOf(const PeerState &state, int32_t count) {
    for (int32_t i = 0; i < count; i++) {
        arrive(state);
        test::frame();
    }
}

void openOnline() {
    test::openMenu();
    CHECK(test::choose("Co-op Menu"));
    CHECK(test::choose("Online"));
}

/* A friend is connected and stands beside the player, where `place` is. */
void startConnected() {
    start();
    openOnline();
    CHECK(test::choose("Be the host"));
    answer(LinkStatus::Connected, 1);
    framesOf(friendAt(place), 40);
}

PeerState ownMessage() {
    PeerState own;
    CHECK(box().out.isWhole());
    const bool isHost = box().wish.role == static_cast<uint32_t>(LinkRole::Host);
    CHECK_EQUAL(box().out.size, isHost ? sizeof(StreetMessage) : sizeof(PlayerMessage));
    std::memcpy(&own, box().out.bytes, sizeof own);
    return own;
}

} // namespace

TEST(theHostGetsACodeAndKeepsIt) {
    start();
    openOnline();
    CHECK(test::shows("Off"));
    CHECK(test::choose("Be the host"));
    CHECK_EQUAL(box().wish.role, static_cast<uint32_t>(LinkRole::Host));
    CHECK_EQUAL(std::string(box().wish.code), "");
    CHECK_EQUAL(std::string(box().wish.game), "01.003.001");
    answer(LinkStatus::Waiting);
    test::frames(3);
    CHECK(test::select("Connection"));
    CHECK(test::shows("Waiting for friends"));

    CHECK(test::choose("Disconnect"));
    CHECK_EQUAL(box().wish.role, static_cast<uint32_t>(LinkRole::Off));
    CHECK(test::choose("Be the host"));
    CHECK_EQUAL(std::string(box().wish.code), "ABCD2345");
}

TEST(aGuestNeedsAnAddressAndACode) {
    start();
    openOnline();
    const uint32_t before = box().wishNumber;
    CHECK(test::choose("Join the host"));
    CHECK_EQUAL(box().wishNumber, before);

    test::start("link_host_address=192.168.1.20\nlink_host_code=ABCD-2345");
    putOnlineNeeds();
    openOnline();
    CHECK(test::choose("Join the host"));
    CHECK_EQUAL(box().wish.role, static_cast<uint32_t>(LinkRole::Guest));
    CHECK_EQUAL(std::string(box().wish.address), "192.168.1.20");
    CHECK_EQUAL(std::string(box().wish.code), "ABCD-2345");
}

TEST(theFriendStandsWhereTheyAre) {
    startConnected();
    CHECK_EQUAL(created, 1);
    CHECK_EQUAL(ModelRequest::args[0].u, lucia);
    CHECK_EQUAL(GoTo::count, 0);
    CHECK_EQUAL(SetPosition::count, 0);
    const PeerState own = ownMessage();
    CHECK_EQUAL(own.position[0], fake::playerPosition.x);
    CHECK_EQUAL(own.model, jason);
    CHECK_EQUAL(own.outfit, 0U);
    CHECK(own.is(PeerState::Alive));
    CHECK_EQUAL(std::string(own.name), "");
}

TEST(theFriendWalksRunsAndStops) {
    startConnected();
    const Vec3 slowly = {.x = 0.0F, .y = 1.5F};
    framesOf(friendAt(place, slowly), 1);
    CHECK_EQUAL(GoTo::count, 1);
    CHECK_EQUAL(GoTo::args[4].f, 1.0F);
    CHECK(wayOf().y > 3.0F);
    framesOf(friendAt(place, {.x = 0.0F, .y = 4.0F}), 1);
    CHECK_EQUAL(GoTo::args[4].f, 2.0F);
    framesOf(friendAt(place, {.x = 0.0F, .y = 7.0F}), 1);
    CHECK_EQUAL(GoTo::args[4].f, 3.0F);
    const int32_t before = StandStill::count;
    framesOf(friendAt(place), 5);
    CHECK_EQUAL(StandStill::count, before + 1);

    /* They hurry when they are behind, and jump there when that is too far. */
    framesOf(friendAt(place + Vec3{.y = 4.0F}, slowly), 1);
    CHECK_EQUAL(GoTo::args[4].f, 2.0F);
    framesOf(friendAt(place + Vec3{.y = 30.0F}, slowly), 1);
    CHECK_EQUAL(SetPosition::count, 1);
}

TEST(theFriendJumps) {
    startConnected();
    PeerState state = friendAt(place);
    state.jumps = 1;
    framesOf(state, 5);
    CHECK_EQUAL(Jump::count, 1);
}

TEST(aFriendFarAwayIsOnlyALine) {
    startConnected();
    framesOf(friendAt(fake::playerPosition + Vec3{.x = 700.0F}), 60);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(created, 1);
    CHECK(test::shows("Alex: 700 m"));
}

TEST(theNameIsAboveTheFriend) {
    startConnected();
    test::press(test::openAllCombo); /* the menu has their name too, and the help at first */
    test::game.clock += 60'000'000; /* a minute */
    framesOf(friendAt(place), 3);
    CHECK(!test::shows("Alex")); /* not on the screen */
    ScreenPosition::result = 1;
    framesOf(friendAt(place), 1);
    CHECK(test::shows("Alex"));
    CHECK(ScreenPosition::argument<Vec3>(0).z > place.z + 1.0F);
    framesOf(friendAt(place, {}, ""), 1);
    CHECK(test::shows("Player 2"));
}

TEST(theFriendGoesWithTheConnection) {
    startConnected();
    answer(LinkStatus::Waiting);
    test::frames(3);
    CHECK_EQUAL(removed, 1);
    test::frames(60);
    CHECK_EQUAL(created, 1);
}

TEST(nonsenseFromTheNetworkIsLeftOut) {
    startConnected();
    const int32_t before = SetPosition::count;
    PeerState state = friendAt(place);
    state.position[0] = __builtin_nanf("");
    framesOf(state, 3);
    state = friendAt(place, {.x = 1e30F});
    framesOf(state, 3);
    state = friendAt(place);
    state.model = 12345; /* nobody in the lists */
    framesOf(state, 3);
    framesOf(friendAt(place, {}, "~r~red"), 3);
    state = friendAt(place + Vec3{.x = 50.0F});
    std::memset(state.name, 'x', sizeof state.name); /* without an end */
    framesOf(state, 3);
    CHECK_EQUAL(SetPosition::count, before);
    CHECK_EQUAL(GoTo::count, 0);
    CHECK_EQUAL(removed, 0);

    /* Half a message is none. */
    arrive(friendAt(place + Vec3{.x = 50.0F}));
    box().in[1].seal ^= 1U;
    test::frames(3);
    CHECK_EQUAL(SetPosition::count, before);
}

TEST(threeFriendsAtOnce) {
    start();
    openOnline();
    CHECK(test::choose("Be the host"));
    answer(LinkStatus::Connected, 3);
    const uint64_t characters[] = {lucia, jason, ike};
    const char *const names[] = {"Alex", "Sam", "Kim"};
    const auto framesOfAll = [&](int32_t count, float distance) {
        for (int32_t i = 0; i < count; i++) {
            for (int32_t j = 0; j < 3; j++) {
                const float x = distance + (2.0F * static_cast<float>(j));
                PeerState state = friendAt(fake::playerPosition + Vec3{.x = x}, {}, names[j]);
                state.model = characters[j];
                arrive(state, j + 1);
            }
            test::frame();
        }
    };
    framesOfAll(200, 3.0F);
    CHECK_EQUAL(created, 3); /* one after the other, as the game makes only one at a time */
    CHECK_EQUAL(removed, 0);
    CHECK_EQUAL(modelOf(1), lucia);
    CHECK_EQUAL(modelOf(2), jason);
    CHECK_EQUAL(modelOf(3), ike);

    /* One goes, and the others stay. */
    box().players = 0b1011;
    framesOfAll(100, 3.0F);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(created, 3);
    CHECK(!isThere[2]);

    /* Somebody else gets their place, and what the old one said is not taken for theirs. */
    test::frames(1);
    box().players = 0b1111;
    test::frames(30);
    CHECK_EQUAL(created, 3);
    framesOfAll(100, 3.0F);
    CHECK_EQUAL(created, 4);

    framesOfAll(100, 400.0F);
    CHECK_EQUAL(removed, 4);
    CHECK(test::shows("Alex: 400 m"));
    CHECK(test::shows("Sam: 402 m"));
    CHECK(test::shows("Kim: 404 m"));

    CHECK(test::choose("Disconnect"));
    test::frames(3);
    CHECK(!test::shows("Alex: 400 m"));
}

TEST(aCharacterThatDoesNotLoadBecomesAnother) {
    startConnected();
    PeerState state = friendAt(place);
    state.model = hashOf("cs_dodo_steve"); /* the table does not have them */
    for (int32_t i = 0; i < 600 && created < 2; i++) {
        framesOf(state, 1);
    }
    framesOf(state, 100);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(created, 2);
    CHECK_EQUAL(modelOf(partnerSlot + 1), jason);
}

/* --- Fighting -------------------------------------------------------------------------------- */

TEST(whatThePlayerDoesToAFriendIsTold) {
    startConnected();
    CHECK_EQUAL(OnlyHurtByPlayer::count, 1);
    CHECK_EQUAL(ownMessage().harm[1], 0);
    healths[partnerSlot] = 150; /* a blow */
    framesOf(friendAt(place), 3);
    CHECK_EQUAL(ownMessage().harm[1], 250);
    CHECK_EQUAL(ownMessage().harm[0], 0);
    CHECK_EQUAL(healths[partnerSlot], 200); /* ready for the next one */
    healths[partnerSlot] = 199;
    framesOf(friendAt(place), 3);
    CHECK_EQUAL(ownMessage().harm[1], 255);
}

TEST(aFriendWhoDiesOnlyHereGetsUpAgain) {
    startConnected();
    healths[partnerSlot] = 0;
    framesOf(friendAt(place), 3);
    CHECK_EQUAL(ownMessage().harm[1], 1000);
    CHECK_EQUAL(revived, 0);
    for (int32_t i = 0; i < 600 && revived == 0; i++) {
        framesOf(friendAt(place), 1);
    }
    framesOf(friendAt(place), 100);
    CHECK_EQUAL(revived, 1);
    CHECK_EQUAL(healths[partnerSlot], 200);
    CHECK_EQUAL(ownMessage().harm[1], 1000); /* and that is not a hit */
    CHECK_EQUAL(created, 1);
}

TEST(aFriendWhoDiesLiesThereUntilTheyAreBack) {
    startConnected();
    PeerState state = friendAt(place);
    state.flags = 0;
    framesOf(state, 200);
    CHECK_EQUAL(healths[partnerSlot], 0);
    CHECK_EQUAL(removed, 0);
    CHECK_EQUAL(ownMessage().harm[1], 0);
    healths[partnerSlot] = 200; /* of the next one */
    framesOf(friendAt(place), 100);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(created, 2);
}

TEST(whatAFriendDoesHurtsThePlayer) {
    start();
    openOnline();
    CHECK(test::choose("Be the host"));
    answer(LinkStatus::Connected, 1);
    PeerState state = friendAt(place);
    state.harm[0] = 65500; /* from before this console was there */
    framesOf(state, 40);
    CHECK_EQUAL(healths[0], 200);
    state.harm[0] = static_cast<uint16_t>(65500 + 100); /* it begins again after the highest number */
    framesOf(state, 5);
    CHECK_EQUAL(healths[0], 180);
    state.harm[2] = 500; /* somebody else */
    framesOf(state, 5);
    CHECK_EQUAL(healths[0], 180);
    state.harm[0] = 40000; /* no hit is as hard as that */
    framesOf(state, 5);
    CHECK_EQUAL(healths[0], 180);

    CHECK(test::choose("Friends can hurt me"));
    state.harm[0] += 100;
    framesOf(state, 5);
    CHECK_EQUAL(healths[0], 180);
    CHECK(test::choose("Friends can hurt me"));
    framesOf(state, 5);
    CHECK_EQUAL(healths[0], 180); /* what was before does not count later */
    state.harm[0] += 1000;
    framesOf(state, 5);
    CHECK_EQUAL(healths[0], 0);
}

TEST(aFriendFightsThePlayer) {
    startConnected();
    PeerState state = friendAt(fake::playerPosition + Vec3{.x = 2.0F});
    state.flags |= PeerState::Fighting;
    framesOf(state, 5);
    CHECK_EQUAL(Attack::count, 0); /* somebody who is not here */
    state.opponent = 0;
    framesOf(state, 30);
    CHECK_EQUAL(Attack::count, 1);
    CHECK(Attack::argument<Handle>(0) == Entities::handle(partnerSlot));
    CHECK(Attack::argument<Handle>(2) == fake::player);
    CHECK_EQUAL(GoTo::count, 0);

    /* Those who stand for friends do not hurt by themselves. */
    CHECK(HurtByGroup::argument<Handle>(0) == fake::player);
    CHECK_EQUAL(HurtByGroup::args[2].u, 0U);
    CHECK_EQUAL(HurtByGroup::args[3].u, groupOfPlayer);

    const int32_t before = StopTasks::count;
    framesOf(friendAt(place), 5);
    CHECK_EQUAL(StopTasks::count, before + 1);

    CHECK(test::choose("Disconnect"));
    CHECK_EQUAL(HurtByGroup::args[2].u, 1U);
}

TEST(tellsWhomThePlayerFights) {
    startConnected();
    CHECK(!ownMessage().is(PeerState::Fighting));
    InMelee::result = 1;
    framesOf(friendAt(place), 2);
    CHECK(ownMessage().is(PeerState::Fighting));
    CHECK_EQUAL(ownMessage().opponent, PeerState::nobody);
    meleeTarget = Entities::handle(partnerSlot);
    framesOf(friendAt(place), 2);
    CHECK_EQUAL(ownMessage().opponent, 1);
}

/* --- Shots, and what else they do ------------------------------------------------------------- */

namespace {

using Bullet = test::Recorded<menu::natives::bullet>;
using Shooting = test::Recorded<menu::natives::pedShooting>;
using DoThing = test::Recorded<menu::natives::pedDo>;
using ShowWeapon = test::Recorded<menu::natives::pedWeaponVisible>;

constexpr auto pistol = static_cast<uint32_t>(Weapon::GirardiES18);
constexpr uint32_t fishing = textKeyOf("stand_fishing");
uint32_t inHands;  /* of the friend */
uint32_t ownHands; /* of the player */
bool letsGo;       /* whether they change what is in their hands */
int32_t apples;

void startArmed(uint32_t weapon) {
    startConnected();
    test::putRest(needs<Inventory::weaponNeeds, Inventory::itemNeeds, shotNeeds, menu::natives::bullet,
                        menu::natives::pedDo, menu::natives::pedWeaponVisible, menu::addresses::weaponFind>);
    ShowWeapon::use();
    Bullet::use();
    Shooting::use();
    DoThing::use();
    inHands = weapon;
    ownHands = weapon;
    letsGo = true;
    test::put(natives::pedHasWeapon, +[](NativeContext *context) { context->result[0].u = 1; });
    test::put(
        natives::pedEquipWeapon, +[](NativeContext *context) {
            constexpr uint32_t bareHands = 0xa2719263;
            if (letsGo) {
                inHands = context->args[2].u == bareHands ? 0 : static_cast<uint32_t>(context->args[2].u);
            }
        });
    test::put(
        natives::pedCurrentWeapon, +[](NativeContext *context) {
            const bool isPlayer = context->args[0].u == fake::player.lo;
            *reinterpret_cast<uint32_t *>(context->args[2].u) = isPlayer ? ownHands : inHands;
        });
    test::put(menu::addresses::weaponFind, +[](Weapon /*weapon*/) { return uintptr_t{1}; });
    static InventoryData bag;
    static const InventoryData *component[4] = {nullptr, nullptr, nullptr, &bag};
    test::put(addresses::inventoryOf, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(component); });
    apples = 3;
    test::put(
        addresses::inventoryAmount, +[](const void * /*contents*/, ItemId item) {
            return item == static_cast<ItemId>(foodItems[0].id) ? apples : 0;
        });
}

} // namespace

TEST(theShotsOfAFriendAreSeen) {
    startArmed(pistol);
    PeerState state = friendAt(place);
    state.weapon = pistol;
    state.shots = 500; /* from before */
    state.flags |= PeerState::Aiming;
    state.aim[1] = 2000;
    framesOf(state, 10);
    state.shots += 2;
    framesOf(state, 30);
    const int32_t first = Bullet::count; /* the first number that is known may be the 0 of friendAt */
    state.shots += 3;
    framesOf(state, 60);
    CHECK_EQUAL(Bullet::count, first + 3);
    CHECK(isAbout(Bullet::argument<Vec3>(2).y, place.y + 20.0F));
    CHECK_EQUAL(Bullet::args[4].i, 1); /* their own console tells what it hurts */
    CHECK_EQUAL(Bullet::args[6].u, pistol);
    CHECK(Bullet::argument<Handle>(7) == Entities::handle(partnerSlot));

    state.shots += 400; /* it counts anew */
    framesOf(state, 60);
    CHECK_EQUAL(Bullet::count, first + 3);
    state.weapon = static_cast<uint32_t>(Weapon::HaunersHAT); /* it would hurt people here */
    state.shots += 1;
    framesOf(state, 60);
    CHECK_EQUAL(Bullet::count, first + 3);
}

using WalkAiming = test::Recorded<menu::natives::pedWalkAiming>;

/* They point it 20 metres to the north. */
PeerState aimingAt(const Vec3 &position, const Vec3 &velocity = {}) {
    PeerState state = friendAt(position, velocity);
    state.weapon = pistol;
    state.flags |= PeerState::Aiming;
    state.aim[1] = 2000;
    return state;
}

TEST(aFriendRaisesTheirGun) {
    constexpr int32_t pace = 6;
    startArmed(pistol);
    WalkAiming::use();
    PeerState state = aimingAt(place);
    framesOf(state, 40);
    CHECK_EQUAL(WalkAiming::count, 1);
    CHECK(WalkAiming::argument<Handle>(0) == Entities::handle(partnerSlot));
    CHECK(isAbout(WalkAiming::argument<Vec3>(2).y, place.y + 4.0F)); /* a place of their own would end it at once */
    CHECK(isAbout(WalkAiming::argument<Vec3>(4).y, place.y + 20.0F));
    CHECK_EQUAL(WalkAiming::args[pace].f, 0.0F);
    const int32_t stood = StandStill::count;

    state.aim[0] = 2000; /* they turn */
    framesOf(state, 12);
    CHECK_EQUAL(WalkAiming::count, 2);
    CHECK(isAbout(WalkAiming::argument<Vec3>(4).x, place.x + 20.0F));
    CHECK_EQUAL(StandStill::count, stood);

    state.flags &= ~PeerState::Aiming;
    framesOf(state, 60);
    CHECK_EQUAL(WalkAiming::count, 2);
    CHECK_EQUAL(StandStill::count, stood + 1);
}

TEST(aFriendWalksWithTheirGunUp) {
    constexpr int32_t pace = 6;
    startArmed(pistol);
    WalkAiming::use();
    framesOf(aimingAt(place), 40);
    const int32_t walked = GoTo::count;
    framesOf(aimingAt(place, {.x = 1.5F}), 12); /* to the side */
    CHECK_EQUAL(GoTo::count, walked);
    CHECK_EQUAL(WalkAiming::args[pace].f, 1.0F);
    CHECK(WalkAiming::argument<Vec3>(2).x > place.x + 3.0F);
    CHECK(isAbout(WalkAiming::argument<Vec3>(4).y, place.y + 20.0F));

    PeerState state = friendAt(place, {.x = 1.5F}); /* and on, with it down */
    state.weapon = pistol;
    framesOf(state, 2);
    CHECK_EQUAL(GoTo::count, walked + 1);
}

TEST(onlyAGunInTheirHandsIsRaised) {
    startArmed(pistol);
    WalkAiming::use();
    letsGo = false;
    inHands = 0; /* it does not arrive */
    framesOf(aimingAt(place), 60);
    CHECK_EQUAL(WalkAiming::count, 0);
    letsGo = true;
    PeerState state = aimingAt(place);
    state.weapon = static_cast<uint32_t>(Weapon::FishingRod);
    framesOf(state, 60);
    CHECK_EQUAL(WalkAiming::count, 0);
}

/* A fall or a hit ends what they were told. */
TEST(aFriendAimsAgainAfterAFall) {
    startArmed(pistol);
    WalkAiming::use();
    framesOf(aimingAt(place), 40);
    const int32_t before = WalkAiming::count;
    Ragdoll::result = 1;
    framesOf(aimingAt(place), 5);
    CHECK_EQUAL(WalkAiming::count, before);
    Ragdoll::result = 0;
    framesOf(aimingAt(place), 1);
    CHECK_EQUAL(WalkAiming::count, before + 1);
}

using Trigger = test::Recorded<menu::natives::pedPullTrigger>;
using GunIsUp = test::Recorded<menu::natives::pedAiming>;
using HarmToPlayer = test::Recorded<menu::natives::pedHarmToPlayer>;
using HarmGiven = test::Recorded<menu::natives::pedHarmGiven>;
using SetAmmo = test::Recorded<menu::natives::pedSetAmmo>;
using Reloads = test::Recorded<menu::natives::pedReloading>;
using OrderReload = test::Recorded<menu::natives::pedReload>;
using FillClip = test::Recorded<menu::natives::pedRefillClip>;
using EndlessAmmo = test::Recorded<menu::natives::pedInfiniteAmmo>;
using EndlessClip = test::Recorded<menu::natives::pedInfiniteClip>;

constexpr int32_t fullGun = 90;
menu::abi::HeldGun gunInHands;
menu::abi::HeldGun::Clip magazine;

void useGunOfFriend() {
    test::putRest(needs<ammoNeeds>);
    WalkAiming::use();
    Trigger::use();
    GunIsUp::use();
    HarmToPlayer::use();
    HarmGiven::use();
    SetAmmo::use();
    FillClip::use();
    EndlessAmmo::use();
    EndlessClip::use();
    Reloads::use();
    OrderReload::use();
    gunInHands = {};
    gunInHands.clips = &magazine;
    gunInHands.clipCount = 1;
    gunInHands.clipSize = 12;
    magazine.rounds = 12;
    test::put(menu::addresses::heldGun, +[](uint32_t /*number*/) { return &std::as_const(gunInHands); });
    test::put(menu::natives::pedAmmoType, +[](NativeContext *context) { context->result[0].u = 77; });
    test::put(
        menu::natives::pedMaxAmmo, +[](NativeContext *context) {
            *reinterpret_cast<int32_t *>(context->args[2].u) = fullGun;
            context->result[0].u = 1;
        });
}

/* A friend who aims, and whose gun is not up yet. */
PeerState startAiming() {
    startArmed(pistol);
    useGunOfFriend();
    const PeerState state = aimingAt(place);
    framesOf(state, 30);
    return state;
}

TEST(aFriendFiresTheirOwnGun) {
    PeerState state = startAiming();
    GunIsUp::result = 1;
    state.shots++;
    framesOf(state, 20);
    CHECK_EQUAL(Trigger::count, 1);
    CHECK_EQUAL(Bullet::count, 0); /* not a second one beside it */
    CHECK(Trigger::argument<Handle>(0) == Entities::handle(partnerSlot));
    CHECK(isAbout(Trigger::argument<Vec3>(2).y, place.y + 20.0F));
    CHECK_EQUAL(HarmToPlayer::count, 1); /* their own console tells what it hurts */
    CHECK_EQUAL(HarmToPlayer::args[2].f, 0.0F);
    CHECK_EQUAL(HarmGiven::count, 19);
    CHECK_EQUAL(HarmGiven::args[2].i, 18);
    CHECK_EQUAL(HarmGiven::args[3].f, 0.0F);

    state.shots += 3;
    framesOf(state, 40);
    CHECK_EQUAL(Trigger::count, 4);
    CHECK_EQUAL(HarmToPlayer::count, 1);
}

TEST(aFriendFiresOnceTheGunIsUp) {
    startArmed(pistol);
    useGunOfFriend();
    PeerState state = friendAt(place);
    state.weapon = pistol;
    framesOf(state, 40);
    state = aimingAt(place);
    state.shots++; /* as they raise it */
    framesOf(state, 12);
    CHECK_EQUAL(Trigger::count + Bullet::count, 0);
    GunIsUp::result = 1;
    framesOf(state, 2);
    CHECK_EQUAL(Trigger::count, 1);
    CHECK_EQUAL(Bullet::count, 0);
}

/* An empty one would only click. */
TEST(aFriendGetsRoundsBeforeTheyFire) {
    const PeerState state = startAiming();
    CHECK_EQUAL(SetAmmo::count, 1);
    CHECK_EQUAL(SetAmmo::args[2].u, 77U);
    CHECK_EQUAL(SetAmmo::args[3].i, fullGun);
    CHECK_EQUAL(EndlessAmmo::count, 1);
    CHECK_EQUAL(EndlessClip::count, 1);
    CHECK_EQUAL(FillClip::count, 1);
    CHECK(FillClip::argument<Handle>(0) == Entities::handle(partnerSlot));
    framesOf(state, 60);
    CHECK_EQUAL(SetAmmo::count, 1);
    CHECK_EQUAL(FillClip::count, 1);
}

TEST(aFriendReloads) {
    PeerState state = startAiming();
    const int32_t orders = WalkAiming::count;
    state.flags |= PeerState::Reloading;
    framesOf(state, 3);
    CHECK_EQUAL(magazine.rounds, 0); /* or the game sees no reason to */
    CHECK_EQUAL(OrderReload::count, 1);
    CHECK_EQUAL(EndlessClip::args[2].u, 0U);
    Reloads::result = 1;
    framesOf(state, 60);
    CHECK_EQUAL(OrderReload::count, 1);
    CHECK_EQUAL(WalkAiming::count, orders); /* which would end it */

    Reloads::result = 0;
    state.flags &= ~PeerState::Reloading;
    framesOf(state, 3);
    CHECK_EQUAL(EndlessClip::args[2].u, 1U);
    CHECK_EQUAL(FillClip::count, 2);
    CHECK_EQUAL(WalkAiming::count, orders + 1);
}

/* They stand still for it, so whoever runs would fall too far behind. */
TEST(aFriendReloadsWhileTheyWalkButNotWhileTheyRun) {
    PeerState state = startAiming();
    state.flags |= PeerState::Reloading;
    state.velocity[1] = 1.5F;
    framesOf(state, 5);
    CHECK_EQUAL(OrderReload::count, 1);
    state.flags &= ~PeerState::Reloading;
    framesOf(state, 3);
    const int32_t orders = WalkAiming::count;
    state.flags |= PeerState::Reloading;
    state.velocity[1] = 5.0F;
    framesOf(state, 100);
    CHECK_EQUAL(OrderReload::count, 1);
    CHECK(WalkAiming::count > orders); /* they go on */
}

/* Each order begins anew, so too many of them keep the gun down. */
TEST(aFriendWhoWalksGetsTimeToRaiseTheirGun) {
    startArmed(pistol);
    useGunOfFriend();
    PeerState state = friendAt(place);
    state.weapon = pistol;
    framesOf(state, 40);
    state = aimingAt(place);
    state.velocity[1] = 1.0F;
    for (int32_t i = 0; i < 24; i++) {
        state.aim[0] = static_cast<int16_t>(state.aim[0] + 200); /* they turn all the time */
        framesOf(state, 1);
    }
    CHECK_EQUAL(WalkAiming::count, 1);

    GunIsUp::result = 1;
    framesOf(state, 10);
    const int32_t before = WalkAiming::count;
    state.aim[0] = static_cast<int16_t>(state.aim[0] - 400); /* a bit to the side */
    framesOf(state, 20);
    CHECK_EQUAL(WalkAiming::count, before);
}

/* Such as while they run. The shot is seen all the same. */
TEST(aGunThatStaysDownStillHasItsShots) {
    PeerState state = startAiming();
    framesOf(state, 30);
    state.shots++;
    framesOf(state, 10);
    CHECK_EQUAL(Trigger::count, 1);
    CHECK_EQUAL(Bullet::count, 0);
}

/* From the message of a friend to the clerk, and the other way round. */
TEST(friendsRobAShopTogether) {
    using Cower = test::Recorded<menu::natives::pedCower>;
    static bool isCowering;
    static uintptr_t tasks[0x668 / sizeof(uintptr_t)];
    isCowering = false;
    constexpr int32_t clerk = 3;
    constexpr size_t cellField = 0xb0;
    constexpr size_t placeField = 0xa0;
    startConnected();
    test::putRest(needs<Robbery::needs>);
    test::put(values::entityCell, cellField);
    test::put(values::entityPlace, placeField);
    test::put(menu::natives::interiorAt, +[](NativeContext *context) { context->result[0].i = 7; });
    Cower::use();
    test::put(menu::addresses::personTasks, +[](uint32_t /*number*/) { return reinterpret_cast<uintptr_t>(tasks); });
    test::put(
        menu::addresses::taskFind, +[](uintptr_t /*first*/, uintptr_t /*second*/, TaskKind kind, bool /*inBoth*/) {
            return static_cast<uintptr_t>(kind == TaskKind::Cower && isCowering ? 1 : 0);
        });
    places[clerk] = fake::playerPosition + Vec3{.y = 5.0F};
    isThere[clerk] = true;
    Entities::set(clerk, placeField, places[clerk]);
    Entities::set(clerk, originField, outInWorld | (2U << 18U));
    framesOf(friendAt(place), 60);
    CHECK_EQUAL(Cower::count, 0);
    CHECK_EQUAL(ownMessage().scaredId, 0);

    PeerState state = friendAt(place);
    state.scaredId = 4;
    state.scared = packScare({.kind = Scare::Threatened, .place = places[clerk]}, state.place());
    framesOf(state, 30);
    CHECK_EQUAL(Cower::count, 1);
    CHECK(Cower::argument<Handle>(0) == Entities::handle(clerk));
    CHECK_EQUAL(ownMessage().scaredId, 0);

    framesOf(friendAt(place), 60 * 30); /* long after that */
    isCowering = true;
    framesOf(friendAt(place), 30);
    isCowering = false;
    const PeerState own = ownMessage();
    CHECK(own.scaredId != 0);
    CHECK(unpackScare(own.scared, own.place()).kind == Scare::Afraid);
}

TEST(tellsTheShotsOfThePlayer) {
    startArmed(pistol);
    framesOf(friendAt(place), 2);
    CHECK_EQUAL(ownMessage().shots, 0);
    CHECK_EQUAL(ownMessage().weapon, pistol);
    CHECK(!ownMessage().is(PeerState::Aiming));
    Shooting::result = 1;
    framesOf(friendAt(place), 1);
    Shooting::result = 0;
    framesOf(friendAt(place), 5);
    CHECK_EQUAL(ownMessage().shots, 1);
    CHECK(ownMessage().is(PeerState::Aiming)); /* for a moment, so that every console hears of it */
    CHECK(ownMessage().aim[1] > 1000);
    framesOf(friendAt(place), 60);
    CHECK(!ownMessage().is(PeerState::Aiming));
    CHECK_EQUAL(ownMessage().shots, 1);
}

TEST(theOthersHearThatThePlayerReloads) {
    startArmed(pistol);
    useGunOfFriend();
    framesOf(friendAt(place), 10);
    CHECK(!ownMessage().is(PeerState::Reloading));
    Reloads::result = 1;
    framesOf(friendAt(place), 10);
    CHECK(ownMessage().is(PeerState::Reloading));
    Reloads::result = 0;
    framesOf(friendAt(place), 10);
    CHECK(!ownMessage().is(PeerState::Reloading));
}

TEST(aFriendFishes) {
    startArmed(0);
    PeerState state = friendAt(place);
    state.act[1] = fishing;
    framesOf(state, 60);
    CHECK_EQUAL(DoThing::count, 1);
    CHECK(DoThing::argument<Handle>(0) == Entities::handle(partnerSlot));
    CHECK_EQUAL(DoThing::args[2].u, fishing);
    const int32_t before = StopTasks::count;
    const int32_t walked = GoTo::count;
    state = friendAt(place, {.x = 1.5F});
    state.act[1] = fishing; /* they walk away */
    framesOf(state, 5);
    CHECK_EQUAL(StopTasks::count, before + 1);
    CHECK(GoTo::count > walked);
    state = friendAt(place);
    state.act[1] = 0x12345678; /* nothing that this menu knows */
    framesOf(state, 30);
    state.act[0] = 0x12345678;
    framesOf(state, 30);
    CHECK_EQUAL(DoThing::count, 1);
}

TEST(aFriendTakesTheRodBeforeTheyFish) {
    startArmed(pistol);
    letsGo = false;
    PeerState state = friendAt(place);
    state.weapon = pistol;
    framesOf(state, 30);
    state.weapon = static_cast<uint32_t>(Weapon::FishingRod);
    state.act[1] = fishing;
    framesOf(state, 40);
    CHECK_EQUAL(DoThing::count, 0); /* with a pistol in their hands */
    letsGo = true;
    framesOf(state, 60);
    CHECK_EQUAL(inHands, static_cast<uint32_t>(Weapon::FishingRod));
    CHECK_EQUAL(DoThing::count, 1);
    CHECK_EQUAL(ShowWeapon::count, 0);
}

TEST(aWeaponThatStaysInTheirHandsIsHidden) {
    startArmed(pistol);
    letsGo = false;
    framesOf(friendAt(place), 300);
    CHECK_EQUAL(ShowWeapon::count, 1);
    CHECK(ShowWeapon::argument<Handle>(0) == Entities::handle(partnerSlot));
    CHECK_EQUAL(ShowWeapon::args[2].u, 0U);
    PeerState state = friendAt(place);
    state.weapon = pistol;
    framesOf(state, 60);
    CHECK_EQUAL(ShowWeapon::count, 2);
    CHECK_EQUAL(ShowWeapon::args[2].u, 1U);
}

TEST(tellsWhatThePlayerDoes) {
    startArmed(static_cast<uint32_t>(Weapon::FishingRod));
    framesOf(friendAt(place), 80);
    CHECK_EQUAL(ownMessage().act[1], fishing);
    ownHands = 0;
    framesOf(friendAt(place), 80);
    CHECK_EQUAL(ownMessage().act[1], 0U);
    apples--;
    framesOf(friendAt(place), 40);
    CHECK_EQUAL(ownMessage().act[1], textKeyOf("stand_eat"));
    framesOf(friendAt(place), 400);
    CHECK_EQUAL(ownMessage().act[1], 0U);
    apples -= 2; /* sold */
    framesOf(friendAt(place), 40);
    CHECK_EQUAL(ownMessage().act[1], 0U);
}

TEST(nobodyIsMovedWhileTheyLieThere) {
    startConnected();
    Ragdoll::result = 1;
    framesOf(friendAt(place + Vec3{.y = 4.0F}, {.x = 0.0F, .y = 1.5F}), 60);
    CHECK_EQUAL(GoTo::count, 0);
    Ragdoll::result = 0;
    framesOf(friendAt(place + Vec3{.y = 4.0F}, {.x = 0.0F, .y = 1.5F}), 1);
    CHECK_EQUAL(GoTo::count, 1);
}

TEST(aGuestGoesByTheClockOfTheHost) {
    start();
    test::start("link_host_address=192.168.1.20\nlink_host_code=ABCD-2345");
    putOnlineNeeds();
    SetTime::use();
    clockHere = {.hour = 23, .minute = 55};
    openOnline();
    CHECK(test::choose("Join the host"));
    answer(LinkStatus::Connected, 1);
    box().own = 1;
    PeerState state = friendAt({.x = 900.0F});
    state.minutes = 3; /* only some minutes later */
    const auto framesOfHost = [&] {
        for (int32_t i = 0; i < 300; i++) {
            arrive(state, 0);
            test::frame();
        }
    };
    framesOfHost();
    CHECK_EQUAL(SetTime::count, 0);
    state.minutes = (6 * 60) + 30;
    framesOfHost();
    CHECK(SetTime::count > 0);
    CHECK_EQUAL(SetTime::args[0].u, 6U);
    CHECK_EQUAL(SetTime::args[1].u, 30U);
}

TEST(tellsTheFriendsNameAndLook) {
    test::start("link_name=Robin");
    putOnlineNeeds();
    test::put(addresses::outfitFind, findOutfit);
    openOnline();
    CHECK(test::choose("Character"));
    CHECK(test::choose("Story Characters (381)"));
    CHECK(test::choose("Boobie Ike"));
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("Outfit"));
    CHECK(test::shows("Accomplice"));
    CHECK(!test::shows("Alien")); /* the character does not have it */
    CHECK(test::choose("Accomplice"));
    test::press(buttons::circle);
    CHECK(test::choose("Be the host"));
    answer(LinkStatus::Connected, 1);
    test::frames(3);
    PeerState own = ownMessage();
    CHECK_EQUAL(std::string(own.name), "Robin");
    CHECK_EQUAL(own.model, ike);
    CHECK_EQUAL(own.outfit, accomplice);

    /* Another character has other clothes. */
    CHECK(test::choose("Character"));
    CHECK(test::choose("Whom I play"));
    test::frames(3);
    own = ownMessage();
    CHECK(own.model != ike);
    CHECK_EQUAL(own.outfit, 0U);
}

TEST(theFriendWearsTheirOutfit) {
    startConnected();
    PeerState state = friendAt(place);
    state.outfit = accomplice;
    framesOf(state, 100);
    CHECK_EQUAL(created, 2);
    CHECK_EQUAL(removed, 1);
    CHECK_EQUAL(wornVariant, accomplice);
    framesOf(state, 100);
    CHECK_EQUAL(created, 2);

    state.outfit = textKeyOf("alien"); /* which the character does not have */
    framesOf(state, 100);
    CHECK_EQUAL(created, 3);
    CHECK_EQUAL(wornVariant, 0U);
}

TEST(theFriendStaysUntilTheOtherOneIsThere) {
    startConnected();
    PeerState state = friendAt(place);
    state.model = ike;
    ModelLoaded::result = 0;
    framesOf(state, 200);
    CHECK_EQUAL(ModelRequest::args[0].u, ike);
    CHECK(isThere[partnerSlot]);
    CHECK_EQUAL(removed, 0);
    const Vec3 further = place + Vec3{.x = 1.0F}; /* they go on meanwhile */
    place = further;
    state = friendAt(further);
    state.model = ike;
    ModelLoaded::result = 1;
    for (int32_t i = 0; i < 100 && created < 2; i++) {
        CHECK(isThere[partnerSlot]);
        framesOf(state, 1);
    }
    CHECK_EQUAL(created, 2);
    CHECK_EQUAL(removed, 1);
    CHECK(!isThere[partnerSlot]);
    CHECK(isThere[partnerSlot + 1]);
    CHECK_EQUAL(modelOf(partnerSlot + 1), ike);
    CHECK_EQUAL(SetPosition::count, 1);
    CHECK_EQUAL(SetPosition::argument<Vec3>(2).x, further.x);
    framesOf(state, 200);
    CHECK_EQUAL(created, 2);
}

TEST(aFriendWhoIsChoosingIsMadeOnce) {
    startConnected();
    PeerState state = friendAt(place);
    for (int32_t i = 0; i < 12; i++) {
        state.model = i % 2 == 0 ? ike : jason;
        framesOf(state, 20); /* they look at each for less than a second */
    }
    CHECK_EQUAL(created, 1);
    framesOf(state, 100);
    CHECK_EQUAL(created, 2);
    CHECK_EQUAL(removed, 1);
}

TEST(theListsHaveEverybodyOnce) {
    int32_t people = 0;
    for (const CatalogGroup &group : castGroups) {
        CHECK(group.entries.size() <= Catalog::mostEntries);
        for (const CatalogEntry &entry : group.entries) {
            people++;
            CHECK_EQUAL(std::string(castName(entry.id)), entry.name);
        }
    }
    CHECK(people > 700);
    CHECK(!castName(0));
    CHECK(!castName(hashOf("cs_tomas_kid")));
}

TEST(onlyOneWayOfPlayingTogether) {
    startConnected();
    test::press(buttons::circle);
    CHECK(test::choose("Second player"));
    CHECK_EQUAL(box().wish.role, static_cast<uint32_t>(LinkRole::Off));
    CHECK(padSharing() == PadSharing::Separate);
    CHECK(test::choose("Online"));
    CHECK(test::choose("Be the host"));
    CHECK(padSharing() == PadSharing::Off);
}

/* --- The own looks --------------------------------------------------------------------------- */

namespace {

constexpr uint64_t ownClothes = 0x5000;

detail::WornOutfit wornOutfit;
const detail::WornOutfit *wornOutfits[] = {&wornOutfit};
detail::Look playerLook;

uintptr_t findLook(uint32_t /*id*/) {
    return reinterpret_cast<uintptr_t>(&playerLook);
}

/* What the game does when somebody puts on other clothes. */
void dressPlayer(uint64_t id, uint32_t variant) {
    wornOutfit.id = id;
    wornOutfit.variant = variant;
}

void startWithLook() {
    start();
    test::putRest(needs<Disguise::needs>);
    Wear::use();
    playerLook = {};
    playerLook.outfitCount = 1;
    playerLook.outfits = reinterpret_cast<uintptr_t>(wornOutfits);
    test::put(addresses::personLook, findLook);
    dressPlayer(ownClothes, 7);
    test::frames(70);
}

void becomeIke() {
    openOnline();
    CHECK(test::choose("Character"));
    CHECK(test::choose("Story Characters (381)"));
    CHECK(test::choose("Boobie Ike"));
    test::press(buttons::circle);
    test::press(buttons::circle);
    test::frames(3);
    dressPlayer(Wear::args[2].u, static_cast<uint32_t>(Wear::args[3].u));
    test::frames(100);
}

} // namespace

TEST(thePlayerLooksLikeTheirCharacter) {
    startWithLook();
    CHECK_EQUAL(Wear::count, 0); /* nothing by itself */
    becomeIke();
    CHECK_EQUAL(Wear::count, 1);
    CHECK(Wear::argument<Handle>(0) == fake::player);
    CHECK_EQUAL(disguise.protagonist(), jason);

    /* The other protagonist is still the one that the story lacks. */
    giveModel(0, ike);
    test::frames(100);
    CHECK_EQUAL(Wear::count, 1);
    CHECK_EQUAL(disguise.protagonist(), jason);

    CHECK(test::choose("Character"));
    CHECK(test::choose("Whom I play"));
    test::frames(3);
    CHECK_EQUAL(Wear::count, 2);
    CHECK_EQUAL(Wear::args[2].u, ownClothes); /* what they wore before */
    CHECK_EQUAL(Wear::args[3].u, 7U);
}

TEST(theLookIsPutOnAgainAfterAShop) {
    startWithLook();
    becomeIke();
    test::frames(300);
    CHECK_EQUAL(Wear::count, 1);
    dressPlayer(ownClothes, 9);
    for (int32_t i = 0; i < 150 && Wear::count < 2; i++) {
        test::frame();
    }
    CHECK_EQUAL(Wear::count, 2);
    dressPlayer(Wear::args[2].u, static_cast<uint32_t>(Wear::args[3].u));
    test::frames(300);
    CHECK_EQUAL(Wear::count, 2);
}

TEST(theLookIsOnlyForTheFriendsWhenTheyWant) {
    startWithLook();
    openOnline();
    CHECK(test::choose("See myself like that")); /* off */
    CHECK(test::choose("Character"));
    CHECK(test::choose("Story Characters (381)"));
    CHECK(test::choose("Boobie Ike"));
    test::frames(100);
    CHECK_EQUAL(Wear::count, 0);
    test::press(buttons::circle);
    test::press(buttons::circle);
    CHECK(test::choose("See myself like that"));
    test::frames(3);
    CHECK_EQUAL(Wear::count, 1);
}

TEST(theLookWaitsForTheEndOfAScene) {
    startWithLook();
    Cutscene::result = 1;
    becomeIke();
    CHECK_EQUAL(Wear::count, 0);
    Cutscene::result = 0;
    test::frames(70);
    CHECK_EQUAL(Wear::count, 1);
}

TEST(aLookThatDoesNotLoadIsLeftOut) {
    startWithLook();
    OutfitLoaded::result = 0;
    becomeIke();
    test::frames(400);
    CHECK_EQUAL(Wear::count, 0);
    CHECK(test::shows("This look did not load."));
    OutfitLoaded::result = 1;
    test::frames(200);
    CHECK_EQUAL(Wear::count, 0); /* until they choose again */
}

/* R3 and D-pad Right for the friends, R3 and D-pad Left for all of OpenLeonidaMenu. */
TEST(bothMenusHaveTheirOwnButtons) {
    test::start();
    test::frame();
    CHECK(test::game.message.find("co-op") != std::string::npos);
    CHECK_EQUAL(test::frame(test::openAllCombo), test::openAllCombo); /* the game sees neither of them */
    test::frame();
    CHECK(test::shows(">Vehicles<"));
    CHECK(test::shows(">Weapons<"));
    test::press(test::openAllCombo);
    CHECK_EQUAL(test::frame(test::openCombo), test::openCombo);
    test::frame();
    CHECK(test::shows(">Online<"));
    CHECK(!test::shows(">Vehicles<"));
    test::press(buttons::circle);
    CHECK(!test::shows(">Online<"));
}
