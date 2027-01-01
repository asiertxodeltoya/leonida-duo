#include "coop/peer.hpp"

#include "coop/arms.hpp"
#include "coop/companion.hpp"
#include "coop/disguise.hpp"
#include "ol/world.hpp"

using namespace ol;

namespace {

/* Also false for what is no number at all. */
bool isWithin(float value, float most) {
    return value >= -most && value <= most;
}

} // namespace

bool isPlainName(const char *name, size_t size) {
    for (size_t i = 0; i < size; i++) {
        const char letter = name[i];
        if (letter == '\0') {
            return true;
        }
        const auto code = static_cast<uint8_t>(letter);
        if (code < 0x20 || code == 0x7f || letter == '~') {
            return false;
        }
    }
    return false; /* without an end */
}

bool PeerState::makesSense() const {
    constexpr float edge = 20000.0F;   /* metres: the map ends sooner */
    constexpr float fastest = 500.0F; /* metres per second */
    for (int32_t i = 0; i < count(position); i++) {
        if (!isWithin(position[i], edge) || !isWithin(velocity[i], fastest)) {
            return false;
        }
    }
    return isWithin(forward[0], 2.0F) && isWithin(forward[1], 2.0F) && isPlainName(name, sizeof name) &&
           castName(model) != nullptr && minutes < 24 * 60;
}

PeerState ownState(uint32_t jumps, const OwnLook &look) {
    const Player player = Player::current();
    const Vec3 position = player.position();
    const Vec3 velocity = player.velocity();
    const Vec3 forward = player.forward();
    uint32_t flags = 0;
    if (player.isAlive()) {
        flags |= PeerState::Alive;
    }
    if (player.vehicle()) {
        flags |= PeerState::Riding;
    }
    if (isInCutscene() || Player::isTeleporting()) {
        flags |= PeerState::Away;
    }
    const TimeOfDay now = World::time();
    const uint64_t played = disguise.protagonist() == lucia ? lucia : jason;
    PeerState state = {
        .position = {position.x, position.y, position.z},
        .velocity = {velocity.x, velocity.y, velocity.z},
        .forward = {forward.x, forward.y},
        .model = look.model != 0 ? look.model : played,
        .outfit = look.outfit,
        .flags = flags,
        .jumps = jumps,
        .name = {},
        .opponent = PeerState::nobody,
        .stars = 0,
        .minutes = static_cast<uint16_t>((now.hour * 60) + now.minute),
        .harm = {},
        .given = {},
        .weapon = weaponOf(player),
        .waypoint = 0,
        .act = {},
        .shots = 0,
        .aim = {},
        .foe = 0,
        .leader = 0,
        .unused1 = 0,
        .unused2 = {},
    };
    copyText(state.name, look.name);
    return state;
}
