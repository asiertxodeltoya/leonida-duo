#include "coop/arms.hpp"

using namespace ol;

uint32_t weaponOf(const Person &person) {
    return areKnown(needs<Inventory::weaponNeeds>) ? static_cast<uint32_t>(person.inventory().currentWeapon()) : 0;
}

/* A weapon arrives some frames after it was given. */
void Arms::hold(const Person &person, uint32_t weapon) {
    constexpr float each = 0.4F; /* seconds */
    constexpr auto bareHands = static_cast<Weapon>(0xa2719263);
    wait_ -= frameSeconds();
    if (wait_ > 0.0F || !areKnown(needs<Inventory::weaponNeeds>)) {
        return;
    }
    wait_ = each;
    const auto wanted = static_cast<Weapon>(weapon);
    const Inventory inventory = person.inventory();
    if (inventory.currentWeapon() == wanted) {
        return;
    }
    if (weapon == 0) {
        inventory.equip(bareHands);
    } else if (inventory.hasWeapon(wanted)) {
        inventory.equip(wanted);
    } else if (given_ != weapon) {
        given_ = weapon;
        inventory.giveWeapon(wanted);
    }
}
