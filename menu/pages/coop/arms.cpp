#include "coop/arms.hpp"

using namespace ol;

uint32_t weaponOf(const Person &person) {
    return areKnown(needs<Inventory::weaponNeeds>) ? static_cast<uint32_t>(person.inventory().currentWeapon()) : 0;
}

bool Arms::isDone(uint32_t weapon) const {
    constexpr float patience = 2.5F; /* seconds */
    return weapon == wanted_ && (has_ || since_ >= patience);
}

void Arms::show(const Person &person, bool on) {
    if (isHidden_ == on && areKnown(needs<menu::natives::pedWeaponVisible>)) {
        isHidden_ = !on;
        menu::natives::pedWeaponVisible.call(person, on, 0, 0, 0);
    }
}

/* A weapon arrives some frames after it was given. */
void Arms::hold(const Person &person, uint32_t weapon) {
    constexpr float each = 0.4F;     /* seconds */
    constexpr float putsAway = 1.5F; /* seconds: asking again sooner would start it anew */
    constexpr auto bareHands = static_cast<Weapon>(0xa2719263);
    if (weapon != wanted_) {
        wanted_ = weapon;
        since_ = 0.0F;
        wait_ = 0.0F;
        has_ = false;
    }
    wait_ -= frameSeconds();
    since_ += frameSeconds();
    if (wait_ > 0.0F || !areKnown(needs<Inventory::weaponNeeds>)) {
        return;
    }
    wait_ = each;
    const auto wanted = static_cast<Weapon>(weapon);
    const Inventory inventory = person.inventory();
    has_ = inventory.currentWeapon() == wanted;
    if (has_ || weapon != 0) {
        show(person, true);
    }
    if (has_) {
        return;
    }
    if (weapon == 0) {
        if (since_ >= putsAway) {
            show(person, false); /* they do not let go of it, so at least nobody sees it */
        }
        wait_ = putsAway;
        inventory.equip(bareHands);
    } else if (inventory.hasWeapon(wanted)) {
        inventory.equip(wanted);
    } else if (given_ != weapon) {
        given_ = weapon;
        inventory.giveWeapon(wanted);
    }
}
