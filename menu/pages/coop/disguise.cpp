#include "coop/disguise.hpp"

#include "coop/companion.hpp"
#include "ol/weapon_list.hpp"

using namespace ol;

namespace {

constexpr uint32_t settleFrames = 60;

bool isProtagonist(uint64_t model) {
    return model == lucia || model == jason;
}

/* The game may be about to change them by itself. */
bool isBusy(const Player &player) {
    return !player.isAlive() || player.vehicle() || Player::isTeleporting() || isInCutscene();
}

} // namespace

Disguise disguise;

/* --- Weapons --------------------------------------------------------------------------------- */

void Disguise::Weapons::remember(const Person &person) {
    if (!areKnown(::needs<Inventory::weaponNeeds>)) {
        return;
    }
    const List<const WeaponInfo> all = allWeapons();
    const Inventory inventory = person.inventory();
    for (int32_t i = 0; i < all.size() && i < most; i++) {
        had_[i] = all[i].kind != WeaponKind::Tool && inventory.hasWeapon(all[i].weapon);
    }
    held_ = inventory.currentWeapon();
    step_ = Step::Give;
    since_ = frameNumber();
}

void Disguise::Weapons::update(const Person &person) {
    if (step_ == Step::None || frameNumber() - since_ < settleFrames) {
        return;
    }
    const List<const WeaponInfo> all = allWeapons();
    const Inventory inventory = person.inventory();
    since_ = frameNumber();
    if (step_ == Step::Equip) {
        step_ = Step::None;
        inventory.equip(held_);
        return;
    }
    bool isAnyGiven = false;
    for (int32_t i = 0; i < all.size() && i < most; i++) {
        if (had_[i] && !inventory.hasWeapon(all[i].weapon)) {
            isAnyGiven |= inventory.giveWeapon(all[i].weapon, 1);
        }
    }
    step_ = isAnyGiven && infoOf(held_) ? Step::Equip : Step::None;
}

/* --- The look -------------------------------------------------------------------------------- */

uint64_t Disguise::protagonist() const {
    return protagonist_ != 0 ? protagonist_ : Player::current().model();
}

void Disguise::dropOwnClothes() {
    if (own_) {
        own_.release();
        own_ = {};
    }
}

/* The game makes the player anew for a save, for the other character, and sometimes for a change by this. */
void Disguise::noticeBody(const Player &player) {
    constexpr uint32_t ownChangeFrames = 120;
    const Body now = {.handle = player.handle(), .object = player.object()};
    const bool isOwnChange = changedAt_ != 0 && frameNumber() - changedAt_ < ownChangeFrames;
    if (now != body_) {
        body_ = now;
        if (!isOwnChange) {
            worn_ = {};
            failed_ = {};
            dropOwnClothes();
            weapons_.forget();
            busyAt_ = frameNumber();
        }
    }
    if (worn_ == Look() && isProtagonist(player.model())) {
        protagonist_ = player.model();
    }
}

Disguise::Look Disguise::fitting(const Look &wanted) const {
    const uint64_t model = wanted.model != 0 ? wanted.model : protagonist();
    const uint32_t outfit = wanted.outfit != 0 && Outfit::exists(model, wanted.outfit) ? wanted.outfit : 0;
    if (model == protagonist() && outfit == 0) {
        return {}; /* in the clothes that they have in the story */
    }
    return {.model = model, .outfit = outfit};
}

void Disguise::begin(const Look &look) {
    coming_ = look;
    loadStart_ = frameNumber();
    if (look == Look() && own_) {
        loading_ = own_;
        loading_.load();
    } else {
        loading_ = Outfit::startLoading(look == Look() ? protagonist() : look.model, look.outfit);
    }
    if (!loading_) {
        fail();
    }
}

void Disguise::fail() {
    if (loading_) {
        loading_.release();
        loading_ = {};
    }
    failed_ = coming_;
    if (coming_ == Look()) {
        dropOwnClothes(); /* the next try is with the usual ones */
    } else {
        showHelp("This look did not load. Try another one.");
    }
}

void Disguise::finish(const Player &player) {
    constexpr uint32_t mostFrames = 300;
    if (!loading_.isLoaded()) {
        if (frameNumber() - loadStart_ > mostFrames) {
            fail();
        }
        return;
    }
    if (worn_ == Look() && !own_) {
        own_ = player.outfit();
        if (own_) {
            own_.load();
        }
    }
    weapons_.remember(player);
    player.wear(loading_);
    loading_.release();
    loading_ = {};
    worn_ = coming_;
    failed_ = {};
    seen_ = {};
    changedAt_ = frameNumber();
    if (worn_ == Look()) {
        dropOwnClothes();
    }
}

/* Such as after a shop, or by a mission. What the game says about the clothes is only compared with what it said before,
 * as nobody knows whether it calls them by the same name. */
bool Disguise::isDressedAnew(const Player &player) {
    constexpr uint32_t framesBetween = 15;
    if (frameNumber() % framesBetween != 0 || frameNumber() - changedAt_ < settleFrames) {
        return false;
    }
    const Outfit now = player.outfit();
    if (!now) {
        return false;
    }
    if (!seen_ || now == seen_) {
        seen_ = now;
        sameAt_ = frameNumber();
        return false;
    }
    return frameNumber() - sameAt_ > settleFrames;
}

void Disguise::update(const Look &wanted) {
    const Player player = Player::current();
    if (!player || !areKnown(::needs<needs>)) {
        busyAt_ = frameNumber();
        return;
    }
    noticeBody(player);
    if (isBusy(player)) {
        busyAt_ = frameNumber();
        return;
    }
    if (frameNumber() - busyAt_ < settleFrames) {
        return;
    }
    if (loading_) {
        finish(player);
        return;
    }
    weapons_.update(player);
    const Look look = isStopping_ ? Look() : fitting(wanted);
    const bool isNew = look != worn_ || (worn_ != Look() && isDressedAnew(player));
    if (isNew && (look == Look() || look != failed_)) {
        begin(look);
    }
}

bool Disguise::stop() {
    constexpr uint32_t mostFrames = 600; /* such as in a vehicle; then it stays */
    if (!isStopping_) {
        isStopping_ = true;
        stopStart_ = frameNumber();
    }
    return (worn_ == Look() && !loading_) || frameNumber() - stopStart_ > mostFrames;
}
