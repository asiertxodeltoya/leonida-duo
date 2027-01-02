#include "coop/deeds.hpp"

#include "animations/behaviour.hpp"
#include "animations/clip.hpp"
#include "animations/clips.hpp"
#include "animations/people.hpp"
#include "common/bullet.hpp"
#include "common/crouch.hpp"
#include "common/tasks.hpp"
#include "coop/street.hpp"
#include "self/self.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

namespace {

constexpr float betweenShots = 0.06F; /* seconds: no gun is quicker */
constexpr float standing = 0.3F;      /* metres per second */

constexpr uint32_t fishing = textKeyOf("stand_fishing");
constexpr uint32_t drinking = textKeyOf("stand_drink");
constexpr uint32_t smoking = textKeyOf("stand_smoke");
constexpr uint32_t watching = textKeyOf("stand_binoculars");
constexpr uint32_t eating = textKeyOf("stand_eat"); /* a guess: if the game has none, they drink */

constexpr uint32_t smokes[] = {
    textKeyOf("consumable_pocket_cigarettes_001"),
    textKeyOf("consumable_pocket_cigars_001"),
    textKeyOf("consumable_pocket_vape_001"),
    textKeyOf("consumable_pocket_weed_420"),
};

constexpr auto ownGunNeeds = listOf<menu::natives::pedPullTrigger, menu::natives::pedAiming,
                                    menu::natives::pedHarmToPlayer, menu::natives::pedHarmGiven, menu::natives::pedInfiniteAmmo,
                                    menu::natives::pedInfiniteClip, ammoNeeds>;

constexpr auto reloadNeeds = listOf<menu::natives::pedReloading, menu::natives::pedMakeReload, menu::natives::pedReload,
                                    menu::natives::pedSetClip, Inventory::weaponNeeds>;

int32_t itemCount() {
    return foodItems.size() + drinkItems.size() + count(smokes);
}

struct Snack {
    ItemId item;
    uint32_t thing; /* what somebody does with it */
};

Snack snackAt(int32_t index) {
    if (index < foodItems.size()) {
        return {.item = static_cast<ItemId>(foodItems[index].id), .thing = eating};
    }
    index -= foodItems.size();
    if (index < drinkItems.size()) {
        return {.item = static_cast<ItemId>(drinkItems[index].id), .thing = drinking};
    }
    return {.item = static_cast<ItemId>(smokes[index - drinkItems.size()]), .thing = smoking};
}

int32_t clipCount() {
    int32_t size = 0;
    for (const CatalogGroup &group : clipGroups) {
        size += group.entries.size();
    }
    return size;
}

Clip clipAt(int32_t index) {
    for (const CatalogGroup &group : clipGroups) {
        if (index < group.entries.size()) {
            return Clip::of(group.entries[index]);
        }
        index -= group.entries.size();
    }
    return {};
}

bool isInLists(const Clip &clip) {
    for (const CatalogGroup &group : clipGroups) {
        for (const CatalogEntry &entry : group.entries) {
            if (entry.id == clip.id()) {
                return true;
            }
        }
    }
    return false;
}

/* It comes from another console, so only what this menu has is played. */
bool isKnownAct(uint32_t file, uint32_t name) {
    if (file != 0) {
        return isInLists({.file = file, .name = name}) && areKnown(needs<clipNeeds>);
    }
    return (isThingToDo(name) || name == eating) && areKnown(needs<menu::natives::pedDo>);
}

bool isAnyOf(uint32_t weapon, Weapon first, Weapon second) {
    return weapon == static_cast<uint32_t>(first) || weapon == static_cast<uint32_t>(second);
}

void doThing(const Person &person, uint32_t thing) {
    constexpr int32_t untilStopped = -1;
    constexpr float anyTime = -1.0F;
    menu::natives::pedDo.call(person, thing, untilStopped, 1, 0, anyTime, 0);
}

} // namespace

bool isGun(uint32_t weapon) {
    const WeaponInfo *const info = weapon != 0 ? infoOf(static_cast<Weapon>(weapon)) : nullptr;
    return info && info->kind <= WeaponKind::MachineGun;
}

uint32_t toolOf(const PeerState &state) {
    if (state.act[0] != 0) {
        return 0;
    }
    const bool isTool =
        state.act[1] == watching && isAnyOf(state.weapon, Weapon::Binoculars, Weapon::HighTechBinoculars);
    return state.act[1] == fishing ? static_cast<uint32_t>(Weapon::FishingRod) : isTool ? state.weapon : 0;
}

/* --- On the console of the player ------------------------------------------------------------ */

void Deeds::aim(PeerState &state) {
    constexpr float reach = 300.0F; /* metres */
    constexpr float ahead = 50.0F;
    constexpr float staysUp = 0.5F; /* seconds after a shot, as a message may miss a shorter one */
    sinceShot_ += frameSeconds();
    if (!isGun(state.weapon) || !areKnown(needs<shotNeeds>)) {
        return;
    }
    const bool rides = state.is(PeerState::Riding);
    if (!rides && menu::natives::pedReloading.isKnown() && menu::natives::pedReloading.call<bool>(Player::current())) {
        state.flags |= PeerState::Reloading;
    }
    const bool shoots = isPlayerShooting();
    const bool raises = padInput().isHeld(buttons::l2) && !isMenuOpen() && !rides;
    if (shoots && sinceShot_ >= betweenShots) {
        shots_++;
        sinceShot_ = 0.0F;
    }
    if (!raises && sinceShot_ >= staysUp) {
        return;
    }
    state.flags |= PeerState::Aiming;
    RayEnd end;
    const bool hits = shoots && cameraRay(reach, end) && end.hit;
    const Vec3 target = hits ? end.position : state.place() + (cameraForward() * ahead);
    packVector(state.aim, target - state.place());
}

/* Nothing tells that somebody eats, but then there is one less of it. More than one at once is something else, such as
 * selling them. */
void Deeds::lookIntoBag(const Player &player) {
    constexpr int32_t eachFrame = 3;
    constexpr float takes = 6.0F; /* seconds */
    if (!areKnown(needs<Inventory::itemNeeds>)) {
        return;
    }
    if (owner_ != player) {
        owner_ = player;
        for (int16_t &amount : amounts_) {
            amount = 0;
        }
    }
    const int32_t items = itemCount() < mostItems ? itemCount() : mostItems;
    for (int32_t i = 0; i < eachFrame; i++) {
        nextItem_ = (nextItem_ + 1) % items;
        const Snack snack = snackAt(nextItem_);
        const int32_t has = player.inventory().amountOf(snack.item);
        const auto now = static_cast<int16_t>(clamp(has, 0, INT16_MAX - 1) + 1);
        if (amounts_[nextItem_] == now + 1) {
            meal_ = snack.thing;
            mealFor_ = takes;
        }
        amounts_[nextItem_] = now;
    }
}

/* The game does not tell which one it is, so this asks for those that the menu knows, some in each frame. */
Deeds::Act Deeds::findPlayed(const Player &player) {
    constexpr int32_t eachFrame = 8;
    if (!areKnown(needs<taskNeeds, menu::natives::animationProgress>) || !isDoing(player, TaskKind::ThingToDo)) {
        played_ = {};
        return {};
    }
    if (played_.file != 0) {
        if (Clip{.file = played_.file, .name = played_.name}.progress(player) > 0.0F) {
            return played_;
        }
        played_ = {};
    }
    const int32_t clips = clipCount();
    for (int32_t i = 0; i < eachFrame && clips > 0; i++) {
        nextClip_ = (nextClip_ + 1) % clips;
        const Clip clip = clipAt(nextClip_);
        if (clip && clip.progress(player) > 0.0F) {
            played_ = {.file = clip.file, .name = clip.name};
            break;
        }
    }
    return played_;
}

Deeds::Act Deeds::find(const Player &player, const PeerState &state) {
    constexpr float settles = 1.0F; /* seconds */
    stillFor_ = state.way().length() < standing ? stillFor_ + frameSeconds() : 0.0F;
    lookIntoBag(player);
    mealFor_ -= mealFor_ > 0.0F ? frameSeconds() : 0.0F;
    if (const animated::Doing doing = animated::doingOf(player); doing.clip || doing.thing) {
        return doing.clip ? Act{.file = doing.clip.file, .name = doing.clip.name}
                          : Act{.file = 0, .name = thingNamed(doing.thing)};
    }
    if (state.is(PeerState::Fighting) || state.is(PeerState::Aiming)) {
        return {};
    }
    if (isAnyOf(state.weapon, Weapon::FishingRod, Weapon::FishingRod) && stillFor_ >= settles) {
        return {.file = 0, .name = fishing};
    }
    if (isAnyOf(state.weapon, Weapon::Binoculars, Weapon::HighTechBinoculars) && padInput().isHeld(buttons::l2) &&
        !isMenuOpen()) {
        return {.file = 0, .name = watching};
    }
    if (mealFor_ > 0.0F) {
        return {.file = 0, .name = meal_};
    }
    return findPlayed(player);
}

void Deeds::tell(PeerState &state) {
    const Player player = Player::current();
    if (player && state.is(PeerState::Alive) && !state.is(PeerState::Away)) {
        aim(state);
        if (!state.is(PeerState::Riding)) {
            if (areKnown(needs<crouchNeeds>) && isCrouched(player)) {
                state.flags |= PeerState::Crouching;
            }
            const Act act = find(player, state);
            state.act[0] = act.file;
            state.act[1] = act.name;
        }
    }
    state.shots = shots_;
}

/* --- On the others --------------------------------------------------------------------------- */

void Replay::begin(const Person &person) {
    constexpr float blend = 0.25F; /* seconds */
    if (file_ == 0) {
        doThing(person, name_);
        hasBegun_ = true;
    } else if ((menu::natives::animationLoaded.call<uint32_t>(file_) & 1U) != 0) {
        Clip{.file = file_, .name = name_}.play(person, blend, true);
        hasBegun_ = true;
    } else {
        menu::natives::animationLoad.call(file_);
    }
}

bool Replay::act(const Person &person, const PeerState &state, bool hasTool) {
    constexpr float near = 1.5F;       /* metres: they have to get there first */
    constexpr float hasStarted = 1.5F; /* seconds */
    const bool isThere = state.way().length() < standing && person.position().distance(state.place()) < near;
    const bool isWanted = isThere && !state.is(PeerState::Fighting) && isKnownAct(state.act[0], state.act[1]);
    const uint32_t file = isWanted ? state.act[0] : 0;
    const uint32_t name = isWanted ? state.act[1] : 0;
    if (file != file_ || name != name_) {
        if (hasBegun_) {
            person.stop();
        }
        file_ = file;
        name_ = name;
        since_ = 0.0F;
        hasBegun_ = false;
        isChecked_ = false;
    }
    if (!isWanted) {
        return false;
    }
    since_ += hasBegun_ ? frameSeconds() : 0.0F;
    if (!hasBegun_) {
        if (hasTool) {
            begin(person);
        }
    } else if (file_ == 0 && name_ == eating && !isChecked_ && since_ >= hasStarted) {
        isChecked_ = true;
        if (areKnown(needs<taskNeeds>) && !isDoing(person, TaskKind::ThingToDo)) {
            doThing(person, drinking);
        }
    }
    return true;
}

void Replay::count(const PeerState &state) {
    constexpr int32_t most = 6;      /* more is late, and too late to be shown */
    constexpr int32_t noShots = 200; /* so many at once are a count that started again */
    const auto more = static_cast<uint16_t>(state.shots - shots_);
    if (knowsShots_ && more < noShots) {
        waiting_ = waiting_ + more > most ? most : waiting_ + more;
    }
    shots_ = state.shots;
    knowsShots_ = true;
}

/* Tells in the log how many of their shots the game really did, as only the console shows that. */
void Replay::watchShots(const Person &person, bool raisesGun) {
    if (raisesGun) {
        raising_ += frameSeconds();
        const bool shoots = menu::natives::pedShooting.isKnown() && menu::natives::pedShooting.call<bool>(person);
        seen_ += shoots && !wasShooting_ ? 1 : 0;
        wasShooting_ = shoots;
        return;
    }
    if (fired_ > 0) {
        char line[64];
        log(TextWriter(line).append("[coop] a friend fired ", fired_, ", seen here: ", seen_).text());
    }
    raising_ = 0.0F;
    fired_ = 0;
    seen_ = 0;
    wasShooting_ = false;
}

/* What they hit is hurt by the console of whoever shot. The gun gets its rounds as soon as they raise it, as the game
 * only knows them some frames later. */
void Replay::prepare(const Person &person, uint32_t weapon) {
    constexpr int32_t kinds = 19;   /* of damage */
    constexpr float arrives = 0.2F; /* seconds */
    if (harmless_ != person) {
        harmless_ = person;
        loaded_ = 0;
        menu::natives::pedHarmToPlayer.call(person, 0.0F);
        for (int32_t kind = 0; kind < kinds; kind++) {
            menu::natives::pedHarmGiven.call(person, kind, 0.0F);
        }
    }
    if (loaded_ != weapon) {
        loaded_ = weapon;
        isFull_ = false;
        char line[64];
        log(TextWriter(line).append("[coop] the gun of a friend had ", loadGun(person, static_cast<Weapon>(weapon)),
                                    " rounds").text());
    }
    if (!isFull_ && raising_ >= arrives) {
        isFull_ = true;
        menu::natives::pedRefillClip.call(person);
    }
}

void Replay::shoot(const Person &person, const PeerState &state, bool raisesGun) {
    constexpr int32_t leastHarm = 1;
    constexpr float ownSpeed = -1.0F;
    constexpr float fromHands = 0.8F; /* metres */
    constexpr float outOfVehicle = 2.0F;
    constexpr float patience = 0.6F; /* seconds: some never get it up, such as while they run */
    constexpr float usual = -1.0F;   /* as the scripts of the game have it */
    constexpr int32_t rightHand = 0;
    constexpr Vec3 shoulder = {.z = 0.5F};
    count(state);
    watchShots(person, raisesGun);
    const auto weapon = static_cast<Weapon>(state.weapon);
    const bool hasGun = isGun(state.weapon) && !person.vehicle() &&
                        areKnown(needs<ownGunNeeds, Inventory::weaponNeeds>) &&
                        person.inventory().currentWeapon() == weapon;
    if (hasGun && (raisesGun || waiting_ > 0)) {
        prepare(person, state.weapon);
    }
    untilShot_ -= untilShot_ > 0.0F ? frameSeconds() : 0.0F;
    if (waiting_ == 0 || untilShot_ > 0.0F) {
        return;
    }
    if (!isGun(state.weapon) || !areKnown(needs<bulletNeeds, menu::addresses::weaponFind, Inventory::weaponNeeds>)) {
        waiting_ = 0;
        return;
    }
    if (person.inventory().currentWeapon() != weapon || !canFire(weapon)) {
        waiting_ = 1; /* it is on its way into their hands */
        return;
    }
    const Vec3 target = state.place() + unpackVector(state.aim);
    if (hasGun) {
        if (raisesGun && raising_ < patience && !menu::natives::pedAiming.call<bool>(person)) {
            return;
        }
        menu::natives::pedPullTrigger.call(person, target, true, usual, rightHand, usual);
        waiting_--;
        fired_++;
        untilShot_ = betweenShots;
        return;
    }
    waiting_--;
    untilShot_ = betweenShots;
    const Vec3 start = person.position() + shoulder;
    const Vec3 way = target - start;
    const float skipped = person.vehicle() ? outOfVehicle : fromHands;
    if (way.length() > skipped) {
        menu::natives::bullet.call(start + (way.normalized() * skipped), target, leastHarm, true, weapon, person, true,
                                   ownSpeed, true);
    }
}

/* The game only lets somebody reload who lacks rounds. */
void Replay::beginReload(const Person &person, uint32_t weapon) {
    prepare(person, weapon);
    isReloading_ = true;
    hasReloaded_ = false;
    wasOrdered_ = false;
    reloadsFor_ = 0.0F;
    menu::natives::pedInfiniteClip.call(person, false);
    menu::natives::pedSetClip.call(person, weapon, 0);
    menu::natives::pedMakeReload.call(person);
}

void Replay::endReload(const Person &person) {
    isReloading_ = false;
    menu::natives::pedInfiniteClip.call(person, true);
    menu::natives::pedRefillClip.call(person);
    log(!hasReloaded_ ? "[coop] a friend reloaded, but they did not here"
        : wasOrdered_ ? "[coop] a friend reloaded, and so did they here, by an order"
                      : "[coop] a friend reloaded, and so did they here");
}

bool Replay::reload(const Person &person, const PeerState &state) {
    constexpr float begins = 0.3F;  /* seconds */
    constexpr float gaveUp = 0.8F;
    constexpr float longest = 5.0F;
    constexpr float standing = 0.5F; /* metres per second */
    if (!areKnown(needs<ownGunNeeds, reloadNeeds>)) {
        return false;
    }
    const bool hasGun = isGun(state.weapon) && person.inventory().currentWeapon() == static_cast<Weapon>(state.weapon);
    if (!hasGun || !state.is(PeerState::Reloading)) {
        if (isReloading_) {
            endReload(person);
        }
        return false;
    }
    if (!isReloading_) {
        if (waiting_ > 0) {
            return false; /* they fired these before */
        }
        beginReload(person, state.weapon);
    }
    reloadsFor_ += frameSeconds();
    const bool stands = state.way().horizontalLength() < standing;
    const bool does = menu::natives::pedReloading.call<bool>(person);
    hasReloaded_ |= does;
    if (!hasReloaded_ && !wasOrdered_ && stands && reloadsFor_ >= begins) {
        wasOrdered_ = true; /* it stops what they do, so only while they stand */
        menu::natives::pedReload.call(person, true);
    }
    return stands && (does || (!hasReloaded_ && reloadsFor_ < gaveUp)) && reloadsFor_ < longest;
}

void Replay::crouch(const Person &person, bool on) {
    constexpr float each = 0.3F; /* seconds */
    untilCrouch_ -= untilCrouch_ > 0.0F ? frameSeconds() : 0.0F;
    if (untilCrouch_ <= 0.0F && areKnown(needs<crouchNeeds>) && isCrouched(person) != on) {
        untilCrouch_ = each;
        setCrouched(person, on);
    }
}
