#include "weapon/ammo_abi.hpp"
#include "weapon/weapon.hpp"

using namespace ol;

/* The game counts the rounds in the clip as part of the ammo that somebody has. */

namespace {

using menu::abi::HeldGun;

const HeldGun *heldGun(const Person &person) {
    auto *const find = menu::addresses::heldGun.function<const HeldGun *(uint32_t number)>();
    const uintptr_t object = person.object();
    return find && object ? find(memory::read<uint32_t>(object + ol::values::entityId.get())) : nullptr;
}

uint32_t ammoTypeOf(const Person &person, Weapon weapon) {
    return menu::natives::pedAmmoType.call<uint32_t>(person, weapon);
}

int32_t mostAmmo(const Person &person, Weapon weapon) {
    static int32_t most;
    most = 0;
    menu::natives::pedMaxAmmo.call(person, &most, weapon);
    return most;
}

void setAmmo(const Person &person, uint32_t type, int32_t amount) {
    if (type != 0 && amount > 0) {
        menu::natives::pedSetAmmo.call(person, type, amount, 0);
    }
}

/* Loads from the ammo that was just added, which the gun only knows some frames later. */
void loadSoon() {
    Scheduler::later({.frames = 10}, [] { menu::natives::pedRefillClip.call(Player::current()); });
}

} // namespace

void fillAmmo(Weapon weapon) {
    const Player player = Player::current();
    setAmmo(player, ammoTypeOf(player, weapon), mostAmmo(player, weapon));
}

int32_t loadGun(const Person &person, Weapon weapon) {
    const uint32_t type = ammoTypeOf(person, weapon);
    const int32_t before = type != 0 ? person.inventory().amountOf(static_cast<ItemId>(type)) : 0;
    setAmmo(person, type, mostAmmo(person, weapon));
    menu::natives::pedInfiniteAmmo.call(person, true);
    menu::natives::pedInfiniteClip.call(person, true);
    return before;
}

/* The native for it, 0x29a34b68232d56cb, takes a pointer to an id of the gun and not the weapon: with that the game
 * crashes. */
void emptyGun(const Person &person) {
    const HeldGun *gun = heldGun(person);
    if (gun && gun->clips && gun->currentClip < gun->clipCount) {
        gun->clips[gun->currentClip].rounds = 0;
    }
}

void fillHeldGun() {
    const Player player = Player::current();
    const Weapon weapon = player.inventory().currentWeapon();
    if (weapon == Weapon::None) {
        showProblem("Hold a weapon first.");
        return;
    }
    const HeldGun *gun = heldGun(player);
    const int32_t clipSize = gun ? gun->clipSize : 0;
    setAmmo(player, ammoTypeOf(player, weapon), mostAmmo(player, weapon) + clipSize);
    loadSoon();
}

void refillClip() {
    const Player player = Player::current();
    const Inventory inventory = player.inventory();
    const HeldGun *gun = heldGun(player);
    if (gun && gun->missingRounds() > 0) {
        const uint32_t type = ammoTypeOf(player, inventory.currentWeapon());
        setAmmo(player, type, inventory.amountOf(static_cast<ItemId>(type)) + gun->missingRounds());
        loadSoon();
    }
}
