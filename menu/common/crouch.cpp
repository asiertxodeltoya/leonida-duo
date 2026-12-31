#include "common/crouch.hpp"

#include "common/entity_data.hpp"

using namespace ol;

/* Does what the game does when it makes somebody stand up or crouch. */
bool setCrouched(const Person &person, bool on) {
    const uintptr_t movement = dataOf(person, menu::addresses::pedMovement);
    auto *const signal = menu::addresses::pedSignalCrouch.function<void(uint32_t count, uintptr_t all, bool *on)>();
    if (!movement || !signal) {
        return false;
    }
    const auto isDone = [movement, on] {
        return (memory::read<uint32_t>(movement + menu::values::movementCrouched.get()) != 0) == on;
    };
    if (isDone()) {
        return true;
    }
    const uintptr_t signals = movement + menu::values::movementSignals.get();
    const auto count = memory::read<uint32_t>(signals);
    const uintptr_t all = memory::readPointer(signals + sizeof(uintptr_t));
    if (count == 0 || !all) {
        return false;
    }
    if (const uintptr_t task = memory::readPointer(movement + menu::values::movementTask.get())) {
        memory::write<uint8_t>(task + menu::values::movementTaskEnds.get(), 1);
    }
    bool wanted = on;
    signal(count, all, &wanted);
    if (!isDone()) {
        memory::write<uint32_t>(movement + menu::values::movementWait.get(), 0);
    }
    return true;
}

bool isCrouched(const Person &person) {
    const uintptr_t movement = dataOf(person, menu::addresses::pedMovement);
    return movement && memory::read<uint32_t>(movement + menu::values::movementCrouched.get()) != 0;
}
